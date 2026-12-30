#include "vulkgraph/exec/capabilities/present.hh"

namespace vulkgraph::exec {

PresentCapability::PresentCapability(const core::Device &device,
                                     const core::Swapchain &swapchain,
                                     const VkClearColorValue &color)
    : swapchain_(swapchain), clear_(color), target_(device, swapchain) {}

void PresentCapability::onCreate() { target_.update({.colorClear = clear_}); }

void PresentCapability::onDestroy() noexcept { target_.destroy(); }

void PresentCapability::onResize(VkExtent2D) { target_.resize(); }

void PresentCapability::onBegin(VkCommandBuffer commands) {
  target_.begin(commands, swapchain_.imageIndex());
}

void PresentCapability::onEnd(VkCommandBuffer commands) const {
  target_.end(commands, swapchain_.imageIndex());
}

} // namespace vulkgraph::exec
