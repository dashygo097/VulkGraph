#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipeline/attachment.hh"
#include "vulkgraph/pipeline/descriptors/binding.hh"
#include "vulkgraph/resource/buffer.hh"
#include "vulkgraph/resource/sampler.hh"
#include "vulkgraph/resource/texture.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace vulkgraph::pipe {

struct DescriptorSetDesc {
  std::vector<DescriptorBinding> bindings{};

  auto binding(uint32_t index, VkDescriptorType type, VkShaderStageFlags stages,
               uint32_t count = 1) -> DescriptorSetDesc & {
    bindings.push_back({.layout = {index, type, count, stages}});
    return *this;
  }

  auto uniform(uint32_t index, VkShaderStageFlags stages)
      -> DescriptorSetDesc & {
    return binding(index, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, stages);
  }

  auto storage(uint32_t index, VkShaderStageFlags stages)
      -> DescriptorSetDesc & {
    return binding(index, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, stages);
  }

  auto storageImage(uint32_t index, VkShaderStageFlags stages)
      -> DescriptorSetDesc & {
    return binding(index, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, stages);
  }

  auto texture(uint32_t index, VkShaderStageFlags stages)
      -> DescriptorSetDesc & {
    return binding(index, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, stages);
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    for (std::size_t index = 0; index < bindings.size(); ++index) {
      const auto &binding = bindings[index].layout;
      if (binding.descriptorCount == 0 || binding.stageFlags == 0) {
        return false;
      }
      for (std::size_t previous = 0; previous < index; ++previous) {
        if (bindings[previous].layout.binding == binding.binding) {
          return false;
        }
      }
    }
    return true;
  }
};

class DescriptorPool;

class DescriptorSet {
public:
  explicit DescriptorSet(const core::Device &device,
                         const DescriptorPool &pool);
  ~DescriptorSet();

  DescriptorSet(const DescriptorSet &) = delete;
  auto operator=(const DescriptorSet &) -> DescriptorSet & = delete;

  DescriptorSet(DescriptorSet &&other) noexcept;
  auto operator=(DescriptorSet &&) -> DescriptorSet & = delete;

  void create();
  void destroy() noexcept;
  void update(const DescriptorSetDesc &desc);
  void flush();

  auto uniform(uint32_t binding, const res::Buffer &buffer) -> DescriptorSet &;
  auto uniform(uint32_t binding, const res::BufferSlice &slice)
      -> DescriptorSet &;
  auto storage(uint32_t binding, const res::Buffer &buffer) -> DescriptorSet &;
  auto storage(uint32_t binding, const res::BufferSlice &slice)
      -> DescriptorSet &;
  auto storageImage(uint32_t binding, const res::Texture &texture)
      -> DescriptorSet &;
  auto texture(uint32_t binding, const res::Texture &texture,
               const res::Sampler &sampler) -> DescriptorSet &;
  auto texture(uint32_t binding, const res::Texture2D &texture)
      -> DescriptorSet &;
  auto texture(uint32_t binding, const res::Cubemap &cubemap)
      -> DescriptorSet &;
  auto texture(uint32_t binding, const Attachment &attachment)
      -> DescriptorSet &;

  [[nodiscard]] auto buffers(VkDescriptorType type) const
      -> std::vector<std::pair<uint32_t, VkDescriptorBufferInfo>>;

  [[nodiscard]] auto set() const noexcept -> VkDescriptorSet { return set_; }
  [[nodiscard]] auto layout() const noexcept -> VkDescriptorSetLayout {
    return layout_;
  }
  [[nodiscard]] auto valid() const noexcept -> bool {
    return set_ != VK_NULL_HANDLE;
  }

private:
  template <typename Info> struct Binding {
    uint32_t binding;
    VkDescriptorType type;
    Info info{};
    bool dirty{true};
  };

  // dependencies
  const core::Device &device_;
  const DescriptorPool &pool_;

  // components
  DescriptorSetDesc desc_{};
  VkDescriptorSetLayout layout_{VK_NULL_HANDLE};
  VkDescriptorSet set_{VK_NULL_HANDLE};
  std::vector<Binding<VkDescriptorBufferInfo>> buffers_{};
  std::vector<Binding<VkDescriptorImageInfo>> images_{};
  std::vector<VkWriteDescriptorSet> writes_{};

  void assign(uint32_t binding, VkDescriptorType type,
              VkDescriptorBufferInfo info);
  void assign(uint32_t binding, VkDescriptorType type,
              VkDescriptorImageInfo info);
};

} // namespace vulkgraph::pipe
