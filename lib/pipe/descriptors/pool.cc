#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/logger.hh"
#include <limits>
#include <map>
#include <set>
#include <utility>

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

void DescriptorPool::allocate(
    const std::vector<std::reference_wrapper<DescriptorSets>> &groups,
    const std::vector<VkCommandBuffer> &commands) {
  if (valid()) {
    VULKGRAPH_PIPE_ERROR("Descriptor pool already allocated");
  }
  if (groups.empty()) {
    return;
  }

  constexpr auto limit = std::numeric_limits<uint32_t>::max();
  if (commands.size() > limit) {
    VULKGRAPH_PIPE_ERROR("Too many command buffers for descriptor allocation");
  }
  std::set<VkCommandBuffer> buffers;
  for (const auto command : commands) {
    if (command == VK_NULL_HANDLE || !buffers.insert(command).second) {
      VULKGRAPH_PIPE_ERROR(
          "Descriptor allocation requires distinct command buffers");
    }
  }
  const auto copies =
      commands.empty() ? 1U : static_cast<uint32_t>(commands.size());
  DescriptorPoolDesc capacity{};
  std::map<VkDescriptorType, uint64_t> counts;
  for (const DescriptorSets &group : groups) {
    if (!group.empty() ||
        group.layouts().size() > (limit - capacity.maxSets) / copies) {
      VULKGRAPH_PIPE_ERROR("Invalid descriptor set allocation");
    }
    capacity.maxSets += static_cast<uint32_t>(group.layouts().size()) * copies;
    for (const DescriptorSetLayout &layout : group.layouts()) {
      if (layout.layout() == VK_NULL_HANDLE) {
        VULKGRAPH_PIPE_ERROR(
            "Create descriptor set layouts before allocating sets");
      }
      for (const auto &binding : layout.bindings()) {
        auto &count = counts[binding.descriptorType];
        count += static_cast<uint64_t>(binding.descriptorCount) * copies;
        if (count > limit) {
          VULKGRAPH_PIPE_ERROR("Descriptor pool size overflow");
        }
      }
    }
  }
  for (const auto &[type, count] : counts) {
    capacity.poolSizes.push_back({type, static_cast<uint32_t>(count)});
  }

  update(capacity);
  try {
    for (DescriptorSets &group : groups) {
      for (uint32_t copy = 0; copy < copies; ++copy) {
        const auto command = commands.empty() ? VK_NULL_HANDLE : commands[copy];
        for (const DescriptorSetLayout &layout : group.layouts()) {
          DescriptorSet set(device_, *this, layout);
          set.create();
          group.add(command, std::move(set));
        }
      }
    }
  } catch (...) {
    for (DescriptorSets &group : groups) {
      group.clear();
    }
    destroy();
    throw;
  }
}

} // namespace vulkgraph::pipe
