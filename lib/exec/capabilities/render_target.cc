#include "vulkgraph/exec/capabilities/render_target.hh"

namespace vulkgraph::exec {

namespace {
const pipe::OffscreenTargetDesc emptyTarget{};
constexpr VkImageAspectFlags allAspects = VK_IMAGE_ASPECT_COLOR_BIT |
                                          VK_IMAGE_ASPECT_DEPTH_BIT |
                                          VK_IMAGE_ASPECT_STENCIL_BIT;
} // namespace

RenderTargetCapability::RenderTargetCapability(
    const VkImageAspectFlags &aspects)
    : desc_(emptyTarget), aspects_(aspects),
      load_op_(VK_ATTACHMENT_LOAD_OP_LOAD) {}

RenderTargetCapability::RenderTargetCapability(
    const core::Device &device, const pipe::OffscreenTargetDesc &desc)
    : desc_(desc), aspects_(allAspects), target_(std::in_place, device) {}

void RenderTargetCapability::onUpdate() {
  if (target_) {
    target_->update(desc_);
  }
}

void RenderTargetCapability::onCreate() {
  if (target_ && !target_->hasColor() && !target_->hasDepthStencil()) {
    target_->update(desc_);
  }
}

void RenderTargetCapability::onDestroy() noexcept {
  if (target_) {
    target_->destroy();
  }
}

void RenderTargetCapability::onResize(VkExtent2D extent) {
  if (target_) {
    target_->resize(extent);
  }
}

void RenderTargetCapability::onBegin(VkCommandBuffer commands) {
  target().begin(commands, load_op_, aspects_);
}

void RenderTargetCapability::onEnd(VkCommandBuffer commands) const {
  target().end(commands, aspects_);
}

} // namespace vulkgraph::exec
