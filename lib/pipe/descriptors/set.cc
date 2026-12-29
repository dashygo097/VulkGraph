#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
#include <algorithm>
#include <utility>

namespace vulkgraph::pipe {

DescriptorSet::DescriptorSet(const core::Device &device,
                             const DescriptorPool &pool,
                             const DescriptorSetLayout &layout)
    : device_(device), pool_(pool), layout_(layout) {}

DescriptorSet::~DescriptorSet() { destroy(); }

DescriptorSet::DescriptorSet(DescriptorSet &&other) noexcept
    : device_(other.device_), pool_(other.pool_), layout_(other.layout_),
      set_(std::exchange(other.set_, VK_NULL_HANDLE)) {}

void DescriptorSet::create() {
  if (!pool_.valid()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set allocation requires a valid pool");
  }

  if ((pool_.flags() & VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT) ==
      0) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor pool must support freeing individual sets");
  }

  const auto layout = layout_.layout();
  if (layout == VK_NULL_HANDLE) {
    VULKGRAPH_PIPE_ERROR("Descriptor set allocation requires a valid layout");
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
    VULKGRAPH_PIPE_ERROR("Failed to allocate descriptor set. VkResult: {}",
                         static_cast<int>(result));
  }
}

void DescriptorSet::destroy() noexcept {
  if (valid() && pool_.valid()) {
    vkFreeDescriptorSets(device_.device(), pool_.pool(), 1, &set_);
  }

  set_ = VK_NULL_HANDLE;
}

auto DescriptorSet::has(uint32_t binding) const -> bool {
  return std::any_of(begin(), end(), [binding](const auto &layout) -> bool {
    return layout.binding == binding;
  });
}

auto DescriptorSet::type(uint32_t binding) const -> VkDescriptorType {
  const auto entry =
      std::find_if(begin(), end(), [binding](const auto &value) -> bool {
        return value.binding == binding;
      });

  if (entry == end()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set has no binding {}", binding);
  }

  return entry->descriptorType;
}

} // namespace vulkgraph::pipe
