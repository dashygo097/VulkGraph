#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include <cstdint>
#include <vector>

namespace vulkgraph::pipe {

struct DescriptorPoolDesc {
  std::vector<VkDescriptorPoolSize> poolSizes{};
  uint32_t maxSets{0};
  VkDescriptorPoolCreateFlags flags{
      VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT};
};

class DescriptorPool {
public:
  explicit DescriptorPool(const core::Device &device,
                          const std::vector<DescriptorSetLayout> &setLayouts);
  ~DescriptorPool();

  DescriptorPool(const DescriptorPool &) = delete;
  auto operator=(const DescriptorPool &) -> DescriptorPool & = delete;

  DescriptorPool(DescriptorPool &&) = delete;
  auto operator=(DescriptorPool &&) -> DescriptorPool & = delete;

  void create();
  void destroy();
  void update(const DescriptorPoolDesc &desc);

  [[nodiscard]] auto allocate(uint32_t set, uint32_t count)
      -> std::vector<DescriptorSet>;
  [[nodiscard]] auto allocates(uint32_t number)
      -> std::vector<std::vector<DescriptorSet>>;

  [[nodiscard]] auto flags() const noexcept -> VkDescriptorPoolCreateFlags {
    return desc_.flags;
  }

  [[nodiscard]] auto pool() const noexcept -> VkDescriptorPool { return pool_; }

  [[nodiscard]] auto valid() const noexcept -> bool {
    return pool_ != VK_NULL_HANDLE;
  }

private:
  // dependencies
  const core::Device &device_;
  const std::vector<DescriptorSetLayout> &set_layouts_;

  // components
  DescriptorPoolDesc desc_{};
  VkDescriptorPool pool_{VK_NULL_HANDLE};
};

} // namespace vulkgraph::pipe
