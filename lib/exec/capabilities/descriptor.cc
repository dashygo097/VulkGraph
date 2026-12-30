#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <algorithm>
#include <vulkan/vulkan_to_string.hpp>

namespace vulkgraph::exec {

DescriptorCapability::DescriptorCapability(const core::Device &device,
                                           std::string name)
    : device_(device), name_(std::move(name)), layout_(device, set_layouts_) {}

DescriptorCapability::DescriptorCapability(const core::Device &device,
                                           util::SpvReflection shader,
                                           std::string name)
    : device_(device), name_(std::move(name)), layout_(device, set_layouts_),
      shader_(std::move(shader)) {}

void DescriptorCapability::onUpdate() {
  if (shader_) {
    resetDescriptors();
    reflectDescriptors(*shader_);
    createLayouts();
  }
}

void DescriptorCapability::onCreate() {
  if (layout_.layout() == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Configure descriptor layouts before creating a pass");
  }
}

void DescriptorCapability::reflectDescriptors(
    const util::SpvReflection &shader) {
  layout_.reflect(shader);

  if (shader.stage() == VK_SHADER_STAGE_COMPUTE_BIT) {
    bind_point_ = VK_PIPELINE_BIND_POINT_COMPUTE;
  }

  for (const auto &entry : shader.descriptorSets()) {
    const auto index = entry.first;
    while (index >= set_layouts_.size()) {
      set_layouts_.emplace_back(device_);
    }
    set_layouts_[index].reflect(shader, index);
  }
}

void DescriptorCapability::createLayouts() {
  for (auto &layout : set_layouts_) {
    layout.create();
  }
  layout_.create();
}

void DescriptorCapability::resetDescriptors() noexcept {
  sets_.clear();
  uploads_.clear();
  layout_.destroy();
  set_layouts_.clear();
  resources_.clear();
  bind_point_ = VK_PIPELINE_BIND_POINT_GRAPHICS;
}

auto DescriptorCapability::type(uint32_t set, uint32_t binding) const
    -> VkDescriptorType {
  if (set >= set_layouts_.size()) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' has no descriptor set {} for binding {}",
                         name_, set, binding);
  }
  const auto &bindings = set_layouts_[set].bindings();
  const auto entry = std::find_if(bindings.begin(), bindings.end(),
                                  [binding](const auto &value) -> bool {
                                    return value.binding == binding;
                                  });
  if (entry == bindings.end()) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' has no descriptor at set {}, binding {}",
                         name_, set, binding);
  }
  return entry->descriptorType;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::Buffer &buffer)
    -> DescriptorCapability & {
  bind(set, binding, buffer.slice(0, buffer.size()));
  if (const auto *input = dynamic_cast<const res::UniformBuffer *>(&buffer)) {
    resources_[{set, binding}]
        .emplace<std::reference_wrapper<const res::UniformBuffer>>(*input);
  }
  return *this;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::BufferSlice &slice)
    -> DescriptorCapability & {
  const auto type = this->type(set, binding);
  if (type != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER &&
      type != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects {}, received a buffer", name_,
        set, binding, vk::to_string(static_cast<vk::DescriptorType>(type)));
  }
  const auto usage = type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                         ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT
                         : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
  if (!slice.valid() || (slice.usage() & usage) == 0) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects a valid {} range "
        "with the matching buffer usage",
        name_, set, binding,
        vk::to_string(static_cast<vk::DescriptorType>(type)));
  }
  resources_[{set, binding}].emplace<res::BufferSlice>(slice);
  return *this;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const res::Texture &texture)
    -> DescriptorCapability & {
  const auto type = this->type(set, binding);
  if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ||
      type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects {}, received a texture", name_,
        set, binding, vk::to_string(static_cast<vk::DescriptorType>(type)));
  }
  const auto usage = type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                         ? VK_IMAGE_USAGE_STORAGE_BIT
                         : VK_IMAGE_USAGE_SAMPLED_BIT;
  if (!texture.valid() || (texture.usage() & usage) == 0) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' set {}, binding {} expects a valid texture "
                         "with {} usage",
                         name_, set, binding,
                         vk::to_string(static_cast<vk::DescriptorType>(type)));
  }
  const VkDescriptorImageInfo info{texture.sampler(), texture.imageView(),
                                   texture.layout()};
  resources_[{set, binding}].emplace<VkDescriptorImageInfo>(info);
  return *this;
}

auto DescriptorCapability::bind(uint32_t set, uint32_t binding,
                                const pipe::OffscreenTarget &target,
                                VkImageAspectFlagBits aspect)
    -> DescriptorCapability & {
  const auto expected = type(set, binding);
  if (expected != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects {}, received a render target",
        name_, set, binding,
        vk::to_string(static_cast<vk::DescriptorType>(expected)));
  }
  const bool color = aspect == VK_IMAGE_ASPECT_COLOR_BIT;
  if ((color && !target.hasColor()) || (!color && !target.hasDepthStencil())) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects a combined image sampler, "
        "but the target has no {} attachment",
        name_, set, binding,
        vk::to_string(static_cast<vk::ImageAspectFlagBits>(aspect)));
  }
  const auto &attachment = color ? target.color() : target.depthStencil();
  if (!(attachment.aspects() & aspect) ||
      !(attachment.usage() & VK_IMAGE_USAGE_SAMPLED_BIT)) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' set {}, binding {} expects a sampled {} attachment", name_,
        set, binding,
        vk::to_string(static_cast<vk::ImageAspectFlagBits>(aspect)));
  }
  resources_[{set, binding}]
      .emplace<std::pair<std::reference_wrapper<const pipe::OffscreenTarget>,
                         VkImageAspectFlagBits>>(std::cref(target), aspect);
  return *this;
}

auto DescriptorCapability::buffer(uint32_t set, uint32_t binding) const
    -> std::optional<res::BufferSlice> {
  if (const auto resource = resources_.find({set, binding});
      resource != resources_.end()) {
    if (const auto *slice = std::get_if<res::BufferSlice>(&resource->second)) {
      return *slice;
    }
  }
  return std::nullopt;
}

void DescriptorCapability::onDestroy() noexcept {
  sets_.clear();
  uploads_.clear();
}

void DescriptorCapability::onBegin(VkCommandBuffer commands) {
  if (set_layouts_.empty()) {
    return;
  }
  std::vector<VkWriteDescriptorSet> writes;
  std::vector<VkDescriptorBufferInfo> buffers;
  std::vector<VkDescriptorImageInfo> images;
  writes.reserve(resources_.size());
  buffers.reserve(resources_.size());
  images.reserve(resources_.size());
  for (uint32_t index = 0; index < set_layouts_.size(); ++index) {
    const auto &set = sets_.at(index, commands);
    if (!set.valid()) {
      VULKGRAPH_EXEC_ERROR("Descriptor set {} is not allocated", index);
    }
    for (const auto &binding : set) {
      const auto resource = resources_.find({index, binding.binding});
      if (resource == resources_.end()) {
        VULKGRAPH_EXEC_ERROR(
            "Pass '{}' set {}, binding {} has no resource for {}", name_, index,
            binding.binding,
            vk::to_string(
                static_cast<vk::DescriptorType>(binding.descriptorType)));
      }
      VkWriteDescriptorSet write{};
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = set.set();
      write.dstBinding = binding.binding;
      write.descriptorType = binding.descriptorType;
      write.descriptorCount = binding.descriptorCount;
      if (const auto *buffer =
              std::get_if<res::BufferSlice>(&resource->second)) {
        buffers.push_back({buffer->buffer(), buffer->offset(), buffer->size()});
        write.pBufferInfo = &buffers.back();
      } else if (const auto *input = std::get_if<
                     std::reference_wrapper<const res::UniformBuffer>>(
                     &resource->second)) {
        const auto &source = input->get();
        auto &upload =
            uploads_.try_emplace(std::pair{set.set(), binding.binding}, device_)
                .first->second;
        if (upload.size() != source.size()) {
          upload.update(source.size(), source.usage(),
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        true);
        }
        upload.write(source.mapped(), source.size());
        buffers.push_back({upload.buffer(), 0, upload.size()});
        write.pBufferInfo = &buffers.back();
      } else if (const auto *input = std::get_if<std::pair<
                     std::reference_wrapper<const pipe::OffscreenTarget>,
                     VkImageAspectFlagBits>>(&resource->second)) {
        const auto &target = input->first.get();
        const auto &attachment = input->second == VK_IMAGE_ASPECT_COLOR_BIT
                                     ? target.color()
                                     : target.depthStencil();
        images.push_back({attachment.sampler(), attachment.sampledView(),
                          attachment.outputLayout()});
        write.pImageInfo = &images.back();
      } else {
        write.pImageInfo =
            std::get_if<VkDescriptorImageInfo>(&resource->second);
      }
      writes.push_back(write);
    }
  }
  if (!writes.empty()) {
    vkUpdateDescriptorSets(device_.device(),
                           static_cast<uint32_t>(writes.size()), writes.data(),
                           0, nullptr);
  }
  for (uint32_t index = 0; index < set_layouts_.size(); ++index) {
    const auto handle = sets_.at(index, commands).set();
    vkCmdBindDescriptorSets(commands, bind_point_, layout_.layout(), index, 1,
                            &handle, 0, nullptr);
  }
}

} // namespace vulkgraph::exec
