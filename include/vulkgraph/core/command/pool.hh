#pragma once

#include "vulkgraph/core/command/buffer.hh"
#include "vulkgraph/core/device.hh"
#include <cstdint>
#include <vector>

namespace vulkgraph::core {

enum class CommandQueueRole {
  Graphics,
  Compute,
  Transfer,
};

struct CommandPoolDesc {
  CommandQueueRole queueRole{CommandQueueRole::Graphics};
  VkCommandPoolCreateFlags flags{
      VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    switch (queueRole) {
    case CommandQueueRole::Graphics:
    case CommandQueueRole::Compute:
    case CommandQueueRole::Transfer:
      return true;
    }

    return false;
  }
};

class CommandPool {
public:
  explicit CommandPool(const Device &device);
  ~CommandPool();

  CommandPool(const CommandPool &) = delete;
  auto operator=(const CommandPool &) -> CommandPool & = delete;

  void update(const CommandPoolDesc &desc);

  [[nodiscard]] auto allocate() const -> CommandBuffer;
  [[nodiscard]] auto allocate(uint32_t count) const
      -> std::vector<CommandBuffer>;

  [[nodiscard]] auto commandPool() const noexcept -> VkCommandPool {
    return vk_command_pool_;
  }
  [[nodiscard]] auto queueRole() const noexcept -> CommandQueueRole {
    return queue_role_;
  }
  [[nodiscard]] auto queueFamily() const noexcept -> uint32_t {
    return queue_family_;
  }
  [[nodiscard]] auto queue() const noexcept -> VkQueue { return queue_; }

  [[nodiscard]] auto queueFlags() const -> VkQueueFlags;

  [[nodiscard]] auto flags() const noexcept -> VkCommandPoolCreateFlags {
    return flags_;
  }

private:
  // dependencies
  const Device &device_;

  // components
  CommandQueueRole queue_role_{CommandQueueRole::Graphics};
  VkCommandPoolCreateFlags flags_{0};
  VkCommandPool vk_command_pool_{VK_NULL_HANDLE};
  uint32_t queue_family_{VK_QUEUE_FAMILY_IGNORED};
  VkQueue queue_{VK_NULL_HANDLE};
};
} // namespace vulkgraph::core
