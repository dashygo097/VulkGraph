#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <limits>
#include <utility>

namespace vulkgraph::pipe {

DescriptorPool::DescriptorPool(
    const core::Device &device,
    const std::vector<DescriptorSetLayout> &setLayouts)
    : device_(device), set_layouts_(setLayouts) {}

DescriptorPool::~DescriptorPool() { destroy(); }

void DescriptorPool::create() {
  destroy();

  if (desc_.maxSets == 0) {
    VULKGRAPH_PIPE_TRACE(
        "Descriptor pool creation skipped because maxSets is 0");
    return;
  }

  if (desc_.poolSizes.empty()) {
    VULKGRAPH_PIPE_ERROR(
        "Cannot create descriptor pool with maxSets={} and no pool sizes",
        desc_.maxSets);
  }

  for (const auto &poolSize : desc_.poolSizes) {
    if (poolSize.descriptorCount == 0) {
      VULKGRAPH_PIPE_ERROR("Descriptor pool size for type {} has zero count",
                           static_cast<int>(poolSize.type));
    }
  }

  VULKGRAPH_PIPE_DEBUG("Creating descriptor pool(maxSets={}, poolSizes={})",
                       desc_.maxSets, desc_.poolSizes.size());

  VkDescriptorPoolCreateInfo poolInfo{};
  poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  poolInfo.flags = desc_.flags;
  poolInfo.maxSets = desc_.maxSets;
  poolInfo.poolSizeCount = static_cast<uint32_t>(desc_.poolSizes.size());
  poolInfo.pPoolSizes = desc_.poolSizes.data();

  const VkResult result =
      vkCreateDescriptorPool(device_.device(), &poolInfo, nullptr, &pool_);

  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create descriptor pool. VkResult: {}",
                         static_cast<int>(result));
  }

  VULKGRAPH_PIPE_DEBUG("Descriptor pool created successfully.");
}

void DescriptorPool::destroy() {
  if (pool_ != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(device_.device(), pool_, nullptr);
    pool_ = VK_NULL_HANDLE;
  }
}

void DescriptorPool::update(const DescriptorPoolDesc &desc) {
  desc_ = desc;
  create();
}

auto DescriptorPool::allocate(uint32_t set, uint32_t count)
    -> std::vector<DescriptorSet> {
  if (!valid()) {
    VULKGRAPH_PIPE_ERROR(
        "Cannot allocate descriptor sets without a valid pool");
  }

  if (count == 0 || count > desc_.maxSets) {
    VULKGRAPH_PIPE_ERROR(
        "Descriptor set count must be nonzero and fit the pool");
  }

  if ((desc_.flags & VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT) == 0) {
    VULKGRAPH_PIPE_ERROR(
        "DescriptorSet requires a pool supporting individual frees");
  }

  if (set >= set_layouts_.size()) {
    VULKGRAPH_PIPE_ERROR("No descriptor set layout at index {}", set);
  }

  std::vector<DescriptorSet> sets{};
  sets.reserve(count);

  for (uint32_t index = 0; index < count; ++index) {
    sets.emplace_back(device_, *this, set_layouts_[set]).create();
  }

  return sets;
}

auto DescriptorPool::allocates(uint32_t number)
    -> std::vector<std::vector<DescriptorSet>> {
  constexpr auto maxCount = std::numeric_limits<uint32_t>::max();
  if (number == 0 || set_layouts_.size() > maxCount / number) {
    VULKGRAPH_PIPE_ERROR("Invalid descriptor pool set count");
  }

  DescriptorPoolDesc capacity{};
  capacity.maxSets = static_cast<uint32_t>(set_layouts_.size()) * number;
  for (const auto &layout : set_layouts_) {
    if (layout.layout() == VK_NULL_HANDLE) {
      VULKGRAPH_PIPE_ERROR(
          "Create descriptor set layouts before allocating sets");
    }
    for (const auto &binding : layout.bindings()) {
      if (binding.descriptorCount > maxCount / number) {
        VULKGRAPH_PIPE_ERROR("Invalid descriptor pool size");
      }
      const auto count = binding.descriptorCount * number;
      const auto size =
          std::find_if(capacity.poolSizes.begin(), capacity.poolSizes.end(),
                       [&binding](const VkDescriptorPoolSize &entry) -> bool {
                         return entry.type == binding.descriptorType;
                       });
      if (size == capacity.poolSizes.end()) {
        capacity.poolSizes.push_back({binding.descriptorType, count});
      } else {
        if (count > maxCount - size->descriptorCount) {
          VULKGRAPH_PIPE_ERROR("Descriptor pool size overflow");
        }
        size->descriptorCount += count;
      }
    }
  }
  update(capacity);

  std::vector<std::vector<DescriptorSet>> sets(number);
  for (uint32_t set = 0; set < set_layouts_.size(); ++set) {
    auto copies = allocate(set, number);
    for (uint32_t frame = 0; frame < number; ++frame) {
      sets[frame].push_back(std::move(copies[frame]));
    }
  }
  return sets;
}

} // namespace vulkgraph::pipe
