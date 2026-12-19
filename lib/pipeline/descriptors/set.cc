#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipeline/attachment.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/resource/buffer.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include <algorithm>
#include <utility>

namespace vulkgraph::pipe {

DescriptorSet::DescriptorSet(const core::Device &device,
                             const DescriptorPool &pool)
    : device_(device), pool_(pool) {}

DescriptorSet::~DescriptorSet() { destroy(); }

auto DescriptorSet::texture(uint32_t binding, const res::Texture &texture,
                            const res::Sampler &sampler) -> DescriptorSet & {
  if ((texture.usage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: texture requires SAMPLED usage", binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         VkDescriptorImageInfo{sampler.sampler(), texture.imageView(),
                               texture.layout()});
  return *this;
}

auto DescriptorSet::storageImage(uint32_t binding, const res::Texture &texture)
    -> DescriptorSet & {
  if ((texture.usage() & VK_IMAGE_USAGE_STORAGE_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: storage image requires STORAGE usage",
        binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
         VkDescriptorImageInfo{VK_NULL_HANDLE, texture.imageView(),
                               texture.layout()});
  return *this;
}

auto DescriptorSet::texture(uint32_t binding, const res::Texture2D &texture)
    -> DescriptorSet & {
  if ((texture.usage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: texture requires SAMPLED usage", binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         texture.descriptorInfo());
  return *this;
}

auto DescriptorSet::texture(uint32_t binding, const res::Cubemap &cubemap)
    -> DescriptorSet & {
  if ((cubemap.usage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: texture requires SAMPLED usage", binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         cubemap.descriptorInfo());
  return *this;
}

auto DescriptorSet::texture(uint32_t binding, const Attachment &attachment)
    -> DescriptorSet & {
  if ((attachment.usage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: attachment requires SAMPLED usage",
        binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         attachment.descriptorInfo());
  return *this;
}

auto DescriptorSet::uniform(uint32_t binding, const res::Buffer &buffer)
    -> DescriptorSet & {
  if (!buffer.isValid()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set binding {}: uniform buffer is invalid",
                         binding);
  }
  return uniform(binding, buffer.slice(0, buffer.size()));
}

auto DescriptorSet::uniform(uint32_t binding, const res::BufferSlice &slice)
    -> DescriptorSet & {
  if (!slice.valid() ||
      (slice.usage() & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: expected a valid buffer range with "
        "UNIFORM_BUFFER usage",
        binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, slice.descriptorInfo());
  return *this;
}

auto DescriptorSet::storage(uint32_t binding, const res::Buffer &buffer)
    -> DescriptorSet & {
  if (!buffer.isValid()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set binding {}: storage buffer is invalid",
                         binding);
  }
  return storage(binding, buffer.slice(0, buffer.size()));
}

auto DescriptorSet::storage(uint32_t binding, const res::BufferSlice &slice)
    -> DescriptorSet & {
  if (!slice.valid() ||
      (slice.usage() & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set binding {}: expected a valid buffer range with "
        "STORAGE_BUFFER usage",
        binding);
  }
  assign(binding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, slice.descriptorInfo());
  return *this;
}

DescriptorSet::DescriptorSet(DescriptorSet &&other) noexcept
    : device_(other.device_), pool_(other.pool_), desc_(std::move(other.desc_)),
      layout_(std::exchange(other.layout_, VK_NULL_HANDLE)),
      set_(std::exchange(other.set_, VK_NULL_HANDLE)),
      buffers_(std::move(other.buffers_)), images_(std::move(other.images_)),
      writes_(std::move(other.writes_)) {
  writes_.clear();
}

void DescriptorSet::update(const DescriptorSetDesc &desc) {
  if (valid()) {
    VULKGRAPH_PIPE_ERROR(
        "Destroy the descriptor set before updating its layout");
  }
  if (!desc.isValid()) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set bindings require nonzero counts and stages "
        "and unique indices");
  }
  desc_ = desc;
  create();
}

void DescriptorSet::create() {
  if (!pool_.valid()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set allocation requires a valid pool");
  }
  if ((pool_.flags() & VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT) ==
      0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor pool must support freeing individual sets");
  }

  std::vector<VkDescriptorSetLayoutBinding> bindings;
  bindings.reserve(desc_.bindings.size());
  for (const auto &binding : desc_.bindings) {
    bindings.push_back(binding.layout);
  }

  VkDescriptorSetLayoutCreateInfo layoutInfo{};
  layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
  layoutInfo.pBindings = bindings.data();
  VkDescriptorSetLayout layout = VK_NULL_HANDLE;
  const auto layoutResult = vkCreateDescriptorSetLayout(
      device_.device(), &layoutInfo, nullptr, &layout);
  if (layoutResult != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create descriptor set layout. VkResult: {}",
                         static_cast<int>(layoutResult));
  }

  destroy();

  VkDescriptorSetAllocateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  info.descriptorPool = pool_.pool();
  info.descriptorSetCount = 1;
  info.pSetLayouts = &layout;
  const auto result = vkAllocateDescriptorSets(device_.device(), &info, &set_);
  if (result != VK_SUCCESS) {
    set_ = VK_NULL_HANDLE;
    vkDestroyDescriptorSetLayout(device_.device(), layout, nullptr);
    VULKGRAPH_PIPE_ERROR("Failed to allocate descriptor set. VkResult: {}",
                         static_cast<int>(result));
  }
  layout_ = layout;
}

void DescriptorSet::destroy() noexcept {
  if (valid() && pool_.valid()) {
    vkFreeDescriptorSets(device_.device(), pool_.pool(), 1, &set_);
  }
  set_ = VK_NULL_HANDLE;
  if (layout_ != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(device_.device(), layout_, nullptr);
    layout_ = VK_NULL_HANDLE;
  }
  writes_.clear();
  for (auto &buffer : buffers_) {
    buffer.dirty = true;
  }
  for (auto &image : images_) {
    image.dirty = true;
  }
}

void DescriptorSet::assign(uint32_t binding, VkDescriptorType type,
                           VkDescriptorBufferInfo info) {
  images_.erase(std::remove_if(images_.begin(), images_.end(),
                               [binding](const auto &image) -> bool {
                                 return image.binding == binding;
                               }),
                images_.end());
  const auto existing = std::find_if(buffers_.begin(), buffers_.end(),
                                     [binding](const auto &buffer) -> bool {
                                       return buffer.binding == binding;
                                     });
  if (existing == buffers_.end()) {
    buffers_.push_back({binding, type, info});
    writes_.reserve(buffers_.size() + images_.size());
  } else {
    *existing = {binding, type, info};
  }
}

void DescriptorSet::assign(uint32_t binding, VkDescriptorType type,
                           VkDescriptorImageInfo info) {
  buffers_.erase(std::remove_if(buffers_.begin(), buffers_.end(),
                                [binding](const auto &buffer) -> bool {
                                  return buffer.binding == binding;
                                }),
                 buffers_.end());
  const auto existing = std::find_if(images_.begin(), images_.end(),
                                     [binding](const auto &image) -> bool {
                                       return image.binding == binding;
                                     });
  if (existing == images_.end()) {
    images_.push_back({binding, type, info});
    writes_.reserve(buffers_.size() + images_.size());
  } else {
    *existing = {binding, type, info};
  }
}

auto DescriptorSet::buffers(VkDescriptorType type) const
    -> std::vector<std::pair<uint32_t, VkDescriptorBufferInfo>> {
  std::vector<std::pair<uint32_t, VkDescriptorBufferInfo>> result;
  for (const auto &binding : buffers_) {
    if (binding.type == type) {
      result.emplace_back(binding.binding, binding.info);
    }
  }
  return result;
}

void DescriptorSet::flush() {
  if (!valid() || !pool_.valid()) {
    VULKGRAPH_PIPE_ERROR(
        "Cannot update a descriptor set without a valid allocation");
  }

  if (buffers_.size() + images_.size() != desc_.bindings.size()) {
    for (const auto &declaration : desc_.bindings) {
      const auto binding = declaration.layout.binding;
      const auto buffer = std::find_if(buffers_.begin(), buffers_.end(),
                                       [binding](const auto &value) -> bool {
                                         return value.binding == binding;
                                       });
      const auto image = std::find_if(images_.begin(), images_.end(),
                                      [binding](const auto &value) -> bool {
                                        return value.binding == binding;
                                      });
      if (buffer == buffers_.end() && image == images_.end()) {
        VULKGRAPH_PIPE_ERROR(
            "Descriptor set binding {}: expected a {} resource", binding,
            DescriptorBinding::typeName(declaration.layout.descriptorType));
      }
    }
  }

  writes_.clear();
  for (const auto &buffer : buffers_) {
    if (!buffer.dirty) {
      continue;
    }
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = buffer.binding;
    write.descriptorType = buffer.type;
    write.descriptorCount = 1;
    write.pBufferInfo = &buffer.info;
    writes_.push_back(write);
  }
  for (const auto &image : images_) {
    if (!image.dirty) {
      continue;
    }
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = image.binding;
    write.descriptorType = image.type;
    write.descriptorCount = 1;
    write.pImageInfo = &image.info;
    writes_.push_back(write);
  }

  if (!writes_.empty()) {
    vkUpdateDescriptorSets(device_.device(),
                           static_cast<uint32_t>(writes_.size()),
                           writes_.data(), 0, nullptr);
    for (auto &buffer : buffers_) {
      buffer.dirty = false;
    }
    for (auto &image : images_) {
      image.dirty = false;
    }
  }
}

} // namespace vulkgraph::pipe
