#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::core {
CommandPool::CommandPool(const Device &device) : device_(device) {}

void CommandPool::update(const CommandPoolDesc &desc) {
  if (vk_command_pool_ != VK_NULL_HANDLE) {
    VULKGRAPH_CORE_ERROR("Command pool is already initialized");
  }
  if (device_.device() == VK_NULL_HANDLE) {
    VULKGRAPH_CORE_ERROR("Command pool requires an initialized device");
  }
  if (!desc.isValid()) {
    VULKGRAPH_CORE_ERROR("Invalid command pool descriptor");
  }

  uint32_t family = VK_QUEUE_FAMILY_IGNORED;
  VkQueue queue = VK_NULL_HANDLE;
  switch (desc.queueRole) {
  case CommandQueueRole::Graphics:
    if (!device_.enableGraphics()) {
      VULKGRAPH_CORE_ERROR("Cannot create graphics command pool: queue {}",
                           device_.supportGraphics() ? "disabled"
                                                     : "unsupported");
    }
    family = device_.graphicsFamily();
    queue = device_.graphicsQueue();
    break;
  case CommandQueueRole::Compute:
    if (!device_.enableCompute()) {
      VULKGRAPH_CORE_ERROR("Cannot create compute command pool: queue {}",
                           device_.supportCompute() ? "disabled"
                                                    : "unsupported");
    }
    family = device_.computeFamily();
    queue = device_.computeQueue();
    break;
  case CommandQueueRole::Transfer:
    if (!device_.enableTransfer()) {
      VULKGRAPH_CORE_ERROR("Cannot create transfer command pool: queue {}",
                           device_.supportTransfer() ? "disabled"
                                                     : "unsupported");
    }
    family = device_.transferFamily();
    queue = device_.transferQueue();
    break;
  }

  VkCommandPoolCreateInfo poolInfo{};
  poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  poolInfo.flags = desc.flags;
  poolInfo.queueFamilyIndex = family;

  VkCommandPool pool{VK_NULL_HANDLE};
  if (vkCreateCommandPool(device_.device(), &poolInfo, nullptr, &pool) !=
      VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to create command pool!");
  }

  vk_command_pool_ = pool;
  queue_role_ = desc.queueRole;
  flags_ = desc.flags;
  queue_family_ = family;
  queue_ = queue;
  VULKGRAPH_CORE_DEBUG("Command pool created successfully.");
}

CommandPool::~CommandPool() {
  if (vk_command_pool_ != VK_NULL_HANDLE) {
    vkDestroyCommandPool(device_.device(), vk_command_pool_, nullptr);
  }
}

auto CommandPool::queueFlags() const -> VkQueueFlags {
  const auto supported = device_.queueFamilies().at(queue_family_).queueFlags;
  switch (queue_role_) {
  case CommandQueueRole::Graphics:
    return supported | VK_QUEUE_TRANSFER_BIT;
  case CommandQueueRole::Compute:
    return (supported | VK_QUEUE_TRANSFER_BIT) &
           ~VkQueueFlags{VK_QUEUE_GRAPHICS_BIT};
  case CommandQueueRole::Transfer:
    return VK_QUEUE_TRANSFER_BIT;
  }
  return 0;
}

auto CommandPool::allocate() const -> CommandBuffer {
  return CommandBuffer{device_, *this};
}

auto CommandPool::allocate(uint32_t count) const -> std::vector<CommandBuffer> {
  if (count == 0) {
    VULKGRAPH_CORE_ERROR("Command buffer count must be nonzero");
  }

  std::vector<CommandBuffer> buffers{};
  buffers.reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    buffers.emplace_back(device_, *this);
  }
  return buffers;
}

} // namespace vulkgraph::core
