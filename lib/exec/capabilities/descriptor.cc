#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>

namespace vulkgraph::exec {

DescriptorCapability::DescriptorCapability(const core::Device &device) noexcept
    : layout_(device, set_layouts_), device_(device),
      descriptor_pool_(device, set_layouts_) {}

void DescriptorCapability::reflectDescriptors(
    const util::SpvReflection &shader) {
  layout_.reflect(shader);
  for (const auto &entry : shader.descriptorSets()) {
    const auto index = entry.first;
    if (index >= device_.properties().limits.maxBoundDescriptorSets) {
      VULKGRAPH_EXEC_ERROR("Shader descriptor set {} exceeds device limits",
                           index);
    }
    while (index >= set_layouts_.size()) {
      set_layouts_.emplace_back(device_);
    }
    set_layouts_[index].reflect(shader, index);
  }
}

void DescriptorCapability::allocateDescriptors(uint32_t frames) {
  for (auto &layout : set_layouts_) {
    layout.create();
  }
  layout_.create();
  descriptor_sets_ = descriptor_pool_.allocates(frames);
  resources_.resize(frames);
  dirty_.assign(frames, true);
}

void DescriptorCapability::createDescriptors() {
  if (layout_.layout() == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR(
        "Descriptor layout must be configured before creating the pass");
  }
  if (descriptor_pool_.valid() || descriptor_sets_.empty() ||
      descriptor_sets_.front().empty()) {
    return;
  }
  descriptor_pool_.create();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.create();
    }
  }
  std::fill(dirty_.begin(), dirty_.end(), true);
}

void DescriptorCapability::destroyDescriptors() noexcept {
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
  std::fill(dirty_.begin(), dirty_.end(), true);
}

void DescriptorCapability::resetDescriptors() noexcept {
  descriptor_sets_.clear();
  descriptor_pool_.destroy();
  layout_.destroy();
  set_layouts_.clear();
  resources_.clear();
  dirty_.clear();
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::Buffer &buffer)
    -> DescriptorCapability & {
  return bind(set, binding, buffer.slice(0, buffer.size()));
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::BufferSlice &slice)
    -> DescriptorCapability & {
  const auto type = descriptorSets().at(set).type(binding);
  if (type != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER &&
      type != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
    VULKGRAPH_EXEC_ERROR("Set {}, binding {} does not accept a buffer", set,
                         binding);
  }
  const auto usage = type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                         ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT
                         : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
  if (!slice.valid() || (slice.usage() & usage) == 0) {
    VULKGRAPH_EXEC_ERROR("Invalid buffer range for set {}, binding {}", set,
                         binding);
  }
  const VkDescriptorBufferInfo info{slice.buffer(), slice.offset(),
                                    slice.size()};
  for (auto &resources : resources_) {
    resources.insert_or_assign({set, binding}, info);
  }
  std::fill(dirty_.begin(), dirty_.end(), true);
  return *this;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const std::vector<res::UniformBuffer> &buffers)
    -> DescriptorCapability & {
  if (descriptor_sets_.empty() || buffers.size() != descriptor_sets_.size() ||
      descriptorSets().at(set).type(binding) !=
          VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
    VULKGRAPH_EXEC_ERROR(
        "Set {}, binding {} requires one uniform buffer per frame", set,
        binding);
  }
  for (size_t frame = 0; frame < buffers.size(); ++frame) {
    const auto &buffer = buffers[frame];
    resources_[frame].insert_or_assign(
        {set, binding},
        VkDescriptorBufferInfo{buffer.buffer(), 0, buffer.size()});
  }
  std::fill(dirty_.begin(), dirty_.end(), true);
  return *this;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::Texture &texture)
    -> DescriptorCapability & {
  const auto type = descriptorSets().at(set).type(binding);
  if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ||
      type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
    VULKGRAPH_EXEC_ERROR("Set {}, binding {} does not accept an image", set,
                         binding);
  }
  const auto usage = type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                         ? VK_IMAGE_USAGE_STORAGE_BIT
                         : VK_IMAGE_USAGE_SAMPLED_BIT;
  if (!texture.valid() || (texture.usage() & usage) == 0) {
    VULKGRAPH_EXEC_ERROR("Invalid texture for set {}, binding {}", set,
                         binding);
  }
  const VkDescriptorImageInfo info{texture.sampler(), texture.imageView(),
                                   texture.layout()};
  for (auto &resources : resources_) {
    resources.insert_or_assign({set, binding}, info);
  }
  std::fill(dirty_.begin(), dirty_.end(), true);
  return *this;
}

void DescriptorCapability::bind(uint32_t set, uint32_t binding, uint32_t frame,
                                const pipe::Attachment &attachment) {
  if (descriptorSets(frame).at(set).type(binding) !=
      VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) {
    VULKGRAPH_EXEC_ERROR("Set {}, binding {} does not accept an attachment",
                         set, binding);
  }
  resources_.at(frame).insert_or_assign(
      {set, binding},
      VkDescriptorImageInfo{attachment.sampler(), attachment.sampledView(),
                            attachment.outputLayout()});
  dirty_.at(frame) = true;
}

void DescriptorCapability::flushDescriptors(uint32_t frame) {
  if (layout_.layout() == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Descriptor sets must be configured before recording");
  }
  if (!dirty_.at(frame)) {
    return;
  }

  const auto &sets = descriptorSets(frame);
  const auto &resources = resources_[frame];
  std::vector<VkWriteDescriptorSet> writes;
  writes.reserve(resources.size());
  for (uint32_t index = 0; index < sets.size(); ++index) {
    const auto &set = sets[index];
    if (!set.valid()) {
      VULKGRAPH_EXEC_ERROR("Descriptor set {} is not allocated", index);
    }
    for (const auto &binding : set) {
      const auto resource = resources.find({index, binding.binding});
      if (resource == resources.end()) {
        VULKGRAPH_EXEC_ERROR(
            "Descriptor set {}, binding {} requires a resource", index,
            binding.binding);
      }
      VkWriteDescriptorSet write{};
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = set.set();
      write.dstBinding = binding.binding;
      write.descriptorType = binding.descriptorType;
      write.descriptorCount = binding.descriptorCount;
      write.pBufferInfo =
          std::get_if<VkDescriptorBufferInfo>(&resource->second);
      write.pImageInfo = std::get_if<VkDescriptorImageInfo>(&resource->second);
      writes.push_back(write);
    }
  }
  if (!writes.empty()) {
    vkUpdateDescriptorSets(device_.device(),
                           static_cast<uint32_t>(writes.size()), writes.data(),
                           0, nullptr);
  }
  dirty_[frame] = false;
}

} // namespace vulkgraph::exec
