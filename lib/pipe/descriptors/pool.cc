#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::pipe {

DescriptorPool::DescriptorPool(const core::Device &device) : device_(device) {}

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

auto DescriptorPool::allocate(const DescriptorSetDesc &desc, uint32_t count)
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
  std::vector<DescriptorSet> sets{};
  sets.reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    sets.emplace_back(device_, *this).update(desc);
  }
  return sets;
}

} // namespace vulkgraph::pipe
