#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/res/image.hh"
#include "vulkgraph/res/image_view.hh"
#include "vulkgraph/res/sampler.hh"
#include <memory>
#include <optional>

namespace vulkgraph::pipe {

struct AttachmentDesc {
  VkExtent2D extent{};
  VkFormat format{VK_FORMAT_UNDEFINED};
  VkImageUsageFlags usage{0};
  VkImageLayout finalLayout{VK_IMAGE_LAYOUT_UNDEFINED};
  VkAttachmentStoreOp storeOp{VK_ATTACHMENT_STORE_OP_STORE};
  std::optional<res::SamplerDesc> sampler{};

  [[nodiscard]] static auto color(VkExtent2D extent, VkFormat format)
      -> AttachmentDesc {
    return {.extent = extent,
            .format = format,
            .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
  }
  [[nodiscard]] static auto depthStencil(VkExtent2D extent, VkFormat format)
      -> AttachmentDesc {
    return {.extent = extent,
            .format = format,
            .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE};
  }

  auto sampled() -> AttachmentDesc & {
    usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!sampler) {
      sampler = (usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0
                    ? res::SamplerDesc::nearestClampToEdge()
                    : res::SamplerDesc::linearClampToEdge();
    }
    return *this;
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    constexpr auto attachmentUsage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    const auto role = usage & attachmentUsage;
    return (extent.width == 0) == (extent.height == 0) &&
           format != VK_FORMAT_UNDEFINED &&
           (role == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT ||
            role == VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
           (!sampler || (usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0);
  }
};

class Attachment {
public:
  explicit Attachment(const core::Device &device) : device_(device) {}
  ~Attachment() = default;

  Attachment(const Attachment &) = delete;
  auto operator=(const Attachment &) -> Attachment & = delete;

  void update(const AttachmentDesc &desc);
  void destroy() noexcept;
  void transition(VkCommandBuffer commands, VkImageLayout from,
                  VkImageLayout to) const;

  [[nodiscard]] auto outputLayout() const noexcept -> VkImageLayout;
  [[nodiscard]] auto renderingInfo(VkAttachmentLoadOp loadOp,
                                   VkClearValue clear = {}) const noexcept
      -> VkRenderingAttachmentInfo;

  [[nodiscard]] auto format() const noexcept -> VkFormat {
    return desc_.format;
  }
  [[nodiscard]] auto extent() const noexcept -> VkExtent2D {
    return desc_.extent;
  }
  [[nodiscard]] auto usage() const noexcept -> VkImageUsageFlags {
    return desc_.usage;
  }
  [[nodiscard]] auto storeOp() const noexcept -> VkAttachmentStoreOp {
    constexpr auto retainedUsage = VK_IMAGE_USAGE_SAMPLED_BIT |
                                   VK_IMAGE_USAGE_STORAGE_BIT |
                                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    return (desc_.usage & retainedUsage) != 0 ? VK_ATTACHMENT_STORE_OP_STORE
                                              : desc_.storeOp;
  }
  [[nodiscard]] auto image() const noexcept -> VkImage {
    return image_ ? image_->image() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto view() const noexcept -> VkImageView {
    return view_ ? view_->imageView() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto sampledView() const noexcept -> VkImageView {
    return sampled_view_ ? sampled_view_->imageView() : view();
  }
  [[nodiscard]] auto sampler() const noexcept -> VkSampler {
    return sampler_ ? sampler_->sampler() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto aspects() const noexcept -> VkImageAspectFlags {
    return aspects_;
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  AttachmentDesc desc_{};
  VkImageAspectFlags aspects_{0};
  std::unique_ptr<res::Image> image_;
  std::unique_ptr<res::ImageView> view_;
  std::unique_ptr<res::ImageView> sampled_view_;
  std::unique_ptr<res::Sampler> sampler_;
};

} // namespace vulkgraph::pipe
