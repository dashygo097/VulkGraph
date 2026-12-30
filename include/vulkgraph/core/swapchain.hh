#pragma once

#include "vulkgraph/core/command/buffer.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/surface.hh"
#include "vulkgraph/core/sync/semaphore.hh"
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>
#include <vulkan/vulkan_core.h>

namespace vulkgraph::core {

struct SwapchainDesc {
  VkPresentModeKHR presentMode{VK_PRESENT_MODE_FIFO_KHR};
  VkExtent2D extent{};
  uint32_t minImageCount{0};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    switch (presentMode) {
    case VK_PRESENT_MODE_IMMEDIATE_KHR:
    case VK_PRESENT_MODE_MAILBOX_KHR:
    case VK_PRESENT_MODE_FIFO_KHR:
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
      return true;
    default:
      return false;
    }
  }
};

class Swapchain {
public:
  explicit Swapchain(const Surface &surface, const Device &device);
  ~Swapchain();

  Swapchain(const Swapchain &) = delete;
  auto operator=(const Swapchain &) -> Swapchain & = delete;

  void update(const SwapchainDesc &desc);
  void resize(VkExtent2D extent, bool force = false);
  [[nodiscard]] auto acquire(CommandBuffer &commands,
                             uint64_t timeout = UINT64_MAX) -> VkResult;
  [[nodiscard]] auto present(CommandBuffer &commands) -> VkResult;

  [[nodiscard]] auto imageIndex() const -> uint32_t;
  [[nodiscard]] auto acquired() const noexcept -> bool {
    return acquired_commands_ != VK_NULL_HANDLE;
  }

  [[nodiscard]] auto swapchain() const noexcept -> VkSwapchainKHR {
    return vk_swapchain_;
  }

  [[nodiscard]] auto format() const noexcept -> VkFormat {
    return surface_format_.format;
  }

  [[nodiscard]] auto width() const noexcept -> uint32_t {
    return extent_.width;
  }
  [[nodiscard]] auto height() const noexcept -> uint32_t {
    return extent_.height;
  }
  [[nodiscard]] auto extent2D() const noexcept -> VkExtent2D { return extent_; }

  [[nodiscard]] auto images() const noexcept -> const std::vector<VkImage> & {
    return images_;
  }
  [[nodiscard]] auto imageCount() const noexcept -> size_t {
    return images_.size();
  }
  [[nodiscard]] auto imageView(size_t index) const -> VkImageView {
    return views_.at(index);
  }

  [[nodiscard]] auto presentMode() const noexcept -> VkPresentModeKHR {
    return present_mode_;
  }

private:
  // dependencies
  const Surface &surface_;
  const Device &device_;

  // components
  SwapchainDesc desc_{};
  VkSwapchainKHR vk_swapchain_{VK_NULL_HANDLE};
  std::map<VkCommandBuffer, Semaphore> available_{};
  std::vector<Semaphore> render_finished_{};

  // state
  VkCommandBuffer acquired_commands_{VK_NULL_HANDLE};
  uint32_t acquired_image_{0};
  bool suboptimal_{false};
  VkSurfaceFormatKHR surface_format_{};
  VkSurfaceTransformFlagBitsKHR transform_{};
  VkExtent2D extent_{};
  std::vector<VkImage> images_{};
  std::vector<VkImageView> views_{};
  VkPresentModeKHR present_mode_{VK_PRESENT_MODE_MAX_ENUM_KHR};

  void create(VkExtent2D requestedExtent, bool force);
  void destroy();
};

} // namespace vulkgraph::core
