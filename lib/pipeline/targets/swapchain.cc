#include "vulkgraph/pipeline/targets/swapchain.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::pipe {

void SwapchainTarget::update(const SwapchainTargetDesc &desc) {
  if (swapchain_.imageCount() == 0) {
    VULKGRAPH_PIPE_ERROR("SwapchainTarget requires a created swapchain");
  }

  std::unique_ptr<Attachment> depthStencil;
  if (desc.depthStencil) {
    auto attachment = *desc.depthStencil;
    attachment.extent = extent();
    if ((attachment.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
      VULKGRAPH_PIPE_ERROR(
          "SwapchainTarget requires a depth/stencil format and usage");
    }
    depthStencil = std::make_unique<Attachment>(device_);
    depthStencil->update(attachment);
  }
  desc_ = desc;
  depth_stencil_ = std::move(depthStencil);
  created_ = true;
}

void SwapchainTarget::resize() {
  if (!depth_stencil_) {
    return;
  }
  const auto previous = depth_stencil_->extent();
  const auto current = extent();
  if (previous.width == current.width && previous.height == current.height) {
    return;
  }
  auto desc = *desc_.depthStencil;
  desc.extent = current;
  depth_stencil_->update(desc);
}

void SwapchainTarget::destroy() noexcept {
  created_ = false;
  depth_stencil_.reset();
}

auto SwapchainTarget::imageView(size_t index) const -> VkImageView {
  if (!created_ || swapchain_.imageCount() == 0) {
    VULKGRAPH_PIPE_ERROR("SwapchainTarget requires a drawable swapchain");
  }
  return swapchain_.imageView(index);
}

auto SwapchainTarget::colorInfo(size_t index) const
    -> VkRenderingAttachmentInfo {
  VkRenderingAttachmentInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
  info.imageView = imageView(index);
  info.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  info.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  info.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  info.clearValue.color = desc_.colorClear;
  return info;
}

auto SwapchainTarget::depthStencil() const -> const Attachment & {
  if (!depth_stencil_) {
    VULKGRAPH_PIPE_ERROR("SwapchainTarget has no depth/stencil attachment");
  }
  return *depth_stencil_;
}

} // namespace vulkgraph::pipe
