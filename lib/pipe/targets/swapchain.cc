#include "vulkgraph/pipe/targets/swapchain.hh"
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

void SwapchainTarget::begin(VkCommandBuffer commands,
                            uint32_t imageIndex) const {
  const auto color = colorInfo(imageIndex);
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image(imageIndex);
  barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                       nullptr, 0, nullptr, 1, &barrier);

  VkRenderingAttachmentInfo depth{};
  VkRenderingInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
  info.renderArea.extent = extent();
  info.layerCount = 1;
  info.colorAttachmentCount = 1;
  info.pColorAttachments = &color;
  if (hasDepthStencil()) {
    const auto &attachment = depthStencil();
    depth = attachment.renderingInfo(VK_ATTACHMENT_LOAD_OP_CLEAR,
                                     {.depthStencil = depthClear()});
    attachment.transition(commands, VK_IMAGE_LAYOUT_UNDEFINED,
                          depth.imageLayout);
    if (attachment.aspects() & VK_IMAGE_ASPECT_DEPTH_BIT) {
      info.pDepthAttachment = &depth;
    }
    if (attachment.aspects() & VK_IMAGE_ASPECT_STENCIL_BIT) {
      info.pStencilAttachment = &depth;
    }
  }
  device_.cmdBeginRendering()(commands, &info);
  const auto size = extent();
  const VkViewport viewport{
      0, 0, static_cast<float>(size.width), static_cast<float>(size.height),
      0, 1};
  const VkRect2D scissor{{0, 0}, size};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  vkCmdSetScissor(commands, 0, 1, &scissor);
}

void SwapchainTarget::end(VkCommandBuffer commands, uint32_t imageIndex) const {
  device_.cmdEndRendering()(commands);
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image(imageIndex);
  barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);

  constexpr auto depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  if (hasDepthStencil() && depthStencil().outputLayout() != depthLayout) {
    depthStencil().transition(commands, depthLayout,
                              depthStencil().outputLayout());
  }
}

} // namespace vulkgraph::pipe
