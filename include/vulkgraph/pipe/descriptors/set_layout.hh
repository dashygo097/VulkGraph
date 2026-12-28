#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/util/shader/reflection.hh"
#include <cstdint>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace vulkgraph::pipe {

class DescriptorSetLayout {
public:
  explicit DescriptorSetLayout(const core::Device &device) noexcept;
  ~DescriptorSetLayout() = default;

  DescriptorSetLayout(const DescriptorSetLayout &) = delete;
  auto operator=(const DescriptorSetLayout &) -> DescriptorSetLayout & = delete;

  DescriptorSetLayout(DescriptorSetLayout &&) noexcept = default;
  auto operator=(DescriptorSetLayout &&) -> DescriptorSetLayout & = delete;

  void create();
  void destroy() noexcept;
  void reflect(const util::SpvReflection &shader, uint32_t set);

  [[nodiscard]] auto
  supports(const std::vector<VkDescriptorSetLayoutBinding> &bindings) const
      -> bool;

  [[nodiscard]] auto bindings() const noexcept
      -> const std::vector<VkDescriptorSetLayoutBinding> & {
    return bindings_;
  }

  [[nodiscard]] auto layout() const noexcept -> VkDescriptorSetLayout {
    return static_cast<VkDescriptorSetLayout>(layout_.get());
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  std::vector<VkDescriptorSetLayoutBinding> bindings_{};
  vk::UniqueDescriptorSetLayout layout_{};
};

} // namespace vulkgraph::pipe
