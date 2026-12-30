#include "vulkgraph/pipe/attachment.hh"
#include "vulkgraph/logger.hh"
#include <utility>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::pipe {

void Attachment::update(const AttachmentDesc &desc) {
  const auto format = static_cast<vk::Format>(desc.format);
  const bool hasDepth = vk::hasDepthComponent(format);
  const bool hasStencil = vk::hasStencilComponent(format);
  const bool color = (desc.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0;
  if (!desc.isValid() || color == (hasDepth || hasStencil)) {
    VULKGRAPH_PIPE_ERROR("Attachment has an invalid extent, format, or usage");
  }

  VkImageAspectFlags aspects = 0;
  if (color) {
    aspects = VK_IMAGE_ASPECT_COLOR_BIT;
  } else {
    aspects = (hasDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
              (hasStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
  }
  if (desc.extent.width == 0) {
    destroy();
    desc_ = desc;
    aspects_ = aspects;
    return;
  }

  auto image = std::make_unique<res::Image>(device_);
  image->update(res::ImageDesc::empty2D(desc.extent.width, desc.extent.height,
                                        desc.format, desc.usage, aspects));
  auto viewDesc = res::ImageViewDesc::fromImage(*image);
  auto view = std::make_unique<res::ImageView>(device_);
  view->update(viewDesc);

  std::unique_ptr<res::ImageView> sampledView;
  std::unique_ptr<res::Sampler> sampler;
  if (desc.sampler) {
    if (hasDepth && hasStencil) {
      viewDesc.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
      sampledView = std::make_unique<res::ImageView>(device_);
      sampledView->update(viewDesc);
    }
    sampler = std::make_unique<res::Sampler>(device_);
    sampler->update(*desc.sampler);
  }

  destroy();
  desc_ = desc;
  aspects_ = aspects;
  image_ = std::move(image);
  view_ = std::move(view);
  sampled_view_ = std::move(sampledView);
  sampler_ = std::move(sampler);
}

void Attachment::destroy() noexcept {
  sampler_.reset();
  sampled_view_.reset();
  view_.reset();
  image_.reset();
}

void Attachment::transition(VkCommandBuffer commands, VkImageLayout from,
                            VkImageLayout to) const {
  const auto scope = [](VkImageLayout layout)
      -> std::pair<VkPipelineStageFlags, VkAccessFlags> {
    switch (layout) {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
      return {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
      return {VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                  VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
      return {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_SHADER_READ_BIT};
    default:
      return {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
              VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    }
  };
  const auto [sourceStage, sourceAccess] = scope(from);
  const auto [destinationStage, destinationAccess] = scope(to);

  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = sourceAccess;
  barrier.dstAccessMask = destinationAccess;
  barrier.oldLayout = from;
  barrier.newLayout = to;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image();
  barrier.subresourceRange = {aspects(), 0, 1, 0, 1};
  vkCmdPipelineBarrier(commands, sourceStage, destinationStage, 0, 0, nullptr,
                       0, nullptr, 1, &barrier);
}

auto Attachment::outputLayout() const noexcept -> VkImageLayout {
  if (desc_.finalLayout != VK_IMAGE_LAYOUT_UNDEFINED) {
    return desc_.finalLayout;
  }

  if ((desc_.usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0) {
    return VK_IMAGE_LAYOUT_GENERAL;
  }

  const bool color = (desc_.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0;
  if ((desc_.usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0) {
    return color ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                 : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  }
  return color ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
               : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
}

auto Attachment::renderingInfo(VkAttachmentLoadOp loadOp,
                               VkClearValue clear) const noexcept
    -> VkRenderingAttachmentInfo {
  VkRenderingAttachmentInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
  info.imageView = view();
  info.imageLayout = (aspects() & VK_IMAGE_ASPECT_COLOR_BIT) != 0
                         ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                         : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  info.loadOp = loadOp;
  info.storeOp = storeOp();
  info.clearValue = clear;
  return info;
}

} // namespace vulkgraph::pipe
