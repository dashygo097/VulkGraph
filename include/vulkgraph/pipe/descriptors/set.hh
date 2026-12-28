#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipe/descriptors/set_layout.hh"
#include <cstdint>

namespace vulkgraph::pipe {

class DescriptorPool;

class DescriptorSet {
public:
  explicit DescriptorSet(const core::Device &device, const DescriptorPool &pool,
                         const DescriptorSetLayout &layout);
  ~DescriptorSet();

  DescriptorSet(const DescriptorSet &) = delete;
  auto operator=(const DescriptorSet &) -> DescriptorSet & = delete;

  DescriptorSet(DescriptorSet &&other) noexcept;
  auto operator=(DescriptorSet &&) -> DescriptorSet & = delete;

  void create();
  void destroy() noexcept;

  [[nodiscard]] auto type(uint32_t binding) const -> VkDescriptorType;
  [[nodiscard]] auto has(uint32_t binding) const -> bool;
  [[nodiscard]] auto begin() const noexcept {
    return layout_.bindings().cbegin();
  }
  [[nodiscard]] auto end() const noexcept { return layout_.bindings().cend(); }

  [[nodiscard]] auto set() const noexcept -> VkDescriptorSet { return set_; }
  [[nodiscard]] auto valid() const noexcept -> bool {
    return set_ != VK_NULL_HANDLE;
  }

private:
  // dependencies
  const core::Device &device_;
  const DescriptorPool &pool_;
  const DescriptorSetLayout &layout_;

  // components
  VkDescriptorSet set_{VK_NULL_HANDLE};
};

} // namespace vulkgraph::pipe
