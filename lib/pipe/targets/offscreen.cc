#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::pipe {

void OffscreenTarget::update(const OffscreenTargetDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_PIPE_ERROR(
        "OffscreenTarget requires valid attachments with matching extents");
  }

  std::unique_ptr<Attachment> color;
  std::unique_ptr<Attachment> depthStencil;

  if (desc.color) {
    color = std::make_unique<Attachment>(device_);
    color->update(*desc.color);
  }

  if (desc.depthStencil) {
    depthStencil = std::make_unique<Attachment>(device_);
    depthStencil->update(*desc.depthStencil);
  }

  desc_ = desc;
  color_ = std::move(color);
  depth_stencil_ = std::move(depthStencil);
}

void OffscreenTarget::resize(VkExtent2D framebuffer) {
  if (!color_ && !depth_stencil_) {
    VULKGRAPH_PIPE_ERROR("Offscreen target must be created before resize");
  }
  if (framebuffer.width == 0 || framebuffer.height == 0) {
    VULKGRAPH_PIPE_ERROR(
        "Offscreen target resize requires a drawable framebuffer");
  }

  const auto desc = desc_.resolve(framebuffer);
  const auto extent = desc.extent();
  const auto previous = desc_.extent();

  if (extent.width == previous.width && extent.height == previous.height) {
    return;
  }

  update(desc);
}

void OffscreenTarget::destroy() noexcept {
  depth_stencil_.reset();
  color_.reset();
}

auto OffscreenTarget::color() const -> const Attachment & {
  if (!color_) {
    VULKGRAPH_PIPE_ERROR("OffscreenTarget has no color attachment");
  }
  return *color_;
}

auto OffscreenTarget::depthStencil() const -> const Attachment & {
  if (!depth_stencil_) {
    VULKGRAPH_PIPE_ERROR("OffscreenTarget has no depth/stencil attachment");
  }
  return *depth_stencil_;
}

void OffscreenTarget::begin(VkCommandBuffer commands, VkAttachmentLoadOp loadOp,
                            VkImageAspectFlags aspects) const {
  if (extent().width == 0 || extent().height == 0) {
    VULKGRAPH_PIPE_ERROR("Resolve the framebuffer extent before rendering");
  }
  const bool load = loadOp == VK_ATTACHMENT_LOAD_OP_LOAD;
  VkRenderingAttachmentInfo colorInfo{};
  VkRenderingAttachmentInfo depthInfo{};
  VkRenderingInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
  info.renderArea.extent = extent();
  info.layerCount = 1;

  if (color_ && (aspects & VK_IMAGE_ASPECT_COLOR_BIT)) {
    colorInfo = color_->renderingInfo(loadOp, {.color = colorClear()});
    const auto from = load ? color_->outputLayout() : VK_IMAGE_LAYOUT_UNDEFINED;
    color_->transition(commands, from, colorInfo.imageLayout);
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &colorInfo;
  }
  if (depth_stencil_ && (depth_stencil_->aspects() & aspects)) {
    depthInfo =
        depth_stencil_->renderingInfo(loadOp, {.depthStencil = depthClear()});
    const auto from =
        load ? depth_stencil_->outputLayout() : VK_IMAGE_LAYOUT_UNDEFINED;
    depth_stencil_->transition(commands, from, depthInfo.imageLayout);
    if (depth_stencil_->aspects() & aspects & VK_IMAGE_ASPECT_DEPTH_BIT) {
      info.pDepthAttachment = &depthInfo;
    }
    if (depth_stencil_->aspects() & aspects & VK_IMAGE_ASPECT_STENCIL_BIT) {
      info.pStencilAttachment = &depthInfo;
    }
  }
  if (!info.pColorAttachments && !info.pDepthAttachment &&
      !info.pStencilAttachment) {
    VULKGRAPH_PIPE_ERROR("Offscreen rendering requires at least one attachment");
  }

  device_.cmdBeginRendering()(commands, &info);
  const auto size = extent();
  const VkViewport viewport{0, 0, static_cast<float>(size.width),
                            static_cast<float>(size.height), 0, 1};
  const VkRect2D scissor{{0, 0}, size};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  vkCmdSetScissor(commands, 0, 1, &scissor);
}

void OffscreenTarget::end(VkCommandBuffer commands,
                          VkImageAspectFlags aspects) const {
  device_.cmdEndRendering()(commands);
  if (color_ && (aspects & VK_IMAGE_ASPECT_COLOR_BIT) &&
      color_->outputLayout() != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
    color_->transition(commands, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       color_->outputLayout());
  }
  constexpr auto depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  if (depth_stencil_ && (depth_stencil_->aspects() & aspects) &&
      depth_stencil_->outputLayout() != depthLayout) {
    depth_stencil_->transition(commands, depthLayout, depth_stencil_->outputLayout());
  }
}

} // namespace vulkgraph::pipe
