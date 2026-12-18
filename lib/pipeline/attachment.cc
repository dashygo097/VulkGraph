#include "vulkgraph/pipeline/attachment.hh"
#include "vulkgraph/logger.hh"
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

auto Attachment::descriptorInfo() const noexcept -> VkDescriptorImageInfo {
  return {sampler_ ? sampler_->sampler() : VK_NULL_HANDLE,
          sampled_view_ ? sampled_view_->imageView() : view(), outputLayout()};
}

} // namespace vulkgraph::pipe
