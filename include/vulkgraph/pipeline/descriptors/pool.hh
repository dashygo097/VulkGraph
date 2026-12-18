#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include <algorithm>
#include <limits>
#include <vector>

namespace vulkgraph::pipe {

struct DescriptorPoolDesc {
  std::vector<VkDescriptorPoolSize> poolSizes{};
  uint32_t maxSets{0};
  VkDescriptorPoolCreateFlags flags{
      VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT};

  [[nodiscard]] static auto sets(const std::vector<DescriptorSetDesc> &descs,
                                 uint32_t copies) -> DescriptorPoolDesc {
    constexpr auto maxCount = std::numeric_limits<uint32_t>::max();
    if (copies == 0 || descs.size() > maxCount / copies) {
      VULKGRAPH_PIPE_ERROR("Invalid descriptor pool set count");
    }

    DescriptorPoolDesc capacity{};
    capacity.maxSets = static_cast<uint32_t>(descs.size()) * copies;
    for (const auto &set : descs) {
      for (const auto &binding : set.bindings) {
        const auto &layout = binding.layout;
        if (layout.descriptorCount == 0 ||
            layout.descriptorCount > maxCount / copies) {
          VULKGRAPH_PIPE_ERROR("Invalid descriptor pool size");
        }
        const auto count = layout.descriptorCount * copies;
        const auto size =
            std::find_if(capacity.poolSizes.begin(), capacity.poolSizes.end(),
                         [&layout](const VkDescriptorPoolSize &entry) -> bool {
                           return entry.type == layout.descriptorType;
                         });
        if (size == capacity.poolSizes.end()) {
          capacity.poolSizes.push_back({layout.descriptorType, count});
        } else {
          if (count > maxCount - size->descriptorCount) {
            VULKGRAPH_PIPE_ERROR("Descriptor pool size overflow");
          }
          size->descriptorCount += count;
        }
      }
    }

    return capacity;
  }
};

class DescriptorPool {
public:
  explicit DescriptorPool(const core::Device &device);
  ~DescriptorPool();

  DescriptorPool(const DescriptorPool &) = delete;
  auto operator=(const DescriptorPool &) -> DescriptorPool & = delete;

  DescriptorPool(DescriptorPool &&) = delete;
  auto operator=(DescriptorPool &&) -> DescriptorPool & = delete;

  void create();
  void destroy();
  void update(const DescriptorPoolDesc &desc);

  [[nodiscard]] auto allocate(const DescriptorSetDesc &desc, uint32_t count)
      -> std::vector<DescriptorSet>;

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

  // components
  DescriptorPoolDesc desc_{};
  VkDescriptorPool pool_{VK_NULL_HANDLE};
};

} // namespace vulkgraph::pipe
