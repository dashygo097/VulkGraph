#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/pipe/attachment.hh"

namespace vulkgraph::pipe {

struct SwapchainTargetDesc {
  std::optional<AttachmentDesc> depthStencil{};
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
  VkClearDepthStencilValue depthClear{1.0f, 0};

  [[nodiscard]] static auto colorDepth(VkFormat depthFormat)
      -> SwapchainTargetDesc {
    return {.depthStencil = AttachmentDesc::depthStencil({}, depthFormat)};
  }
};

class SwapchainTarget {
public:
  explicit SwapchainTarget(const core::Device &device,
                           const core::Swapchain &swapchain)
      : device_(device), swapchain_(swapchain) {}
  ~SwapchainTarget() = default;

  SwapchainTarget(const SwapchainTarget &) = delete;
  auto operator=(const SwapchainTarget &) -> SwapchainTarget & = delete;

  void update(const SwapchainTargetDesc &desc = {});
  void resize();
  void destroy() noexcept;
  void begin(VkCommandBuffer commands, uint32_t imageIndex) const;
  void end(VkCommandBuffer commands, uint32_t imageIndex) const;

  [[nodiscard]] auto depthClear() const noexcept -> VkClearDepthStencilValue {
    return desc_.depthClear;
  }
  [[nodiscard]] auto extent() const noexcept -> VkExtent2D {
    return swapchain_.extent2D();
  }
  [[nodiscard]] auto format() const noexcept -> VkFormat {
    return swapchain_.format();
  }
  [[nodiscard]] auto image(size_t index) const -> VkImage {
    return swapchain_.images().at(index);
  }
  [[nodiscard]] auto imageView(size_t index) const -> VkImageView;
  [[nodiscard]] auto colorInfo(size_t index) const -> VkRenderingAttachmentInfo;
  [[nodiscard]] auto hasDepthStencil() const noexcept -> bool {
    return depth_stencil_ != nullptr;
  }
  [[nodiscard]] auto depthStencil() const -> const Attachment &;

private:
  // dependencies
  const core::Device &device_;
  const core::Swapchain &swapchain_;

  // components
  SwapchainTargetDesc desc_{};
  std::unique_ptr<Attachment> depth_stencil_;
  bool created_{false};
};

} // namespace vulkgraph::pipe
