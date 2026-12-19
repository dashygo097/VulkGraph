#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipeline/attachment.hh"
#include <algorithm>

namespace vulkgraph::pipe {

struct OffscreenTargetDesc {
  std::optional<AttachmentDesc> color{};
  std::optional<AttachmentDesc> depthStencil{};
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
  VkClearDepthStencilValue depthClear{1.0f, 0};
  std::optional<uint32_t> framebufferDivisor{};

  [[nodiscard]] auto isValid() const noexcept -> bool;
  [[nodiscard]] auto extent() const noexcept -> VkExtent2D {
    return color ? color->extent
                 : (depthStencil ? depthStencil->extent : VkExtent2D{});
  }
  [[nodiscard]] auto resolve(VkExtent2D framebuffer) const
      -> OffscreenTargetDesc;

  [[nodiscard]] static auto colorOnly(VkExtent2D extent, VkFormat format)
      -> OffscreenTargetDesc;
  [[nodiscard]] static auto sampledColorOnly(VkExtent2D extent, VkFormat format)
      -> OffscreenTargetDesc;
  [[nodiscard]] static auto sampledColorDepth(VkExtent2D extent, VkFormat color,
                                              VkFormat depth)
      -> OffscreenTargetDesc;
  [[nodiscard]] static auto shadowMap(VkExtent2D extent,
                                      VkFormat format = VK_FORMAT_D32_SFLOAT)
      -> OffscreenTargetDesc;
};

class OffscreenTarget {
public:
  explicit OffscreenTarget(const core::Device &device) : device_(device) {}
  ~OffscreenTarget() = default;

  OffscreenTarget(const OffscreenTarget &) = delete;
  auto operator=(const OffscreenTarget &) -> OffscreenTarget & = delete;

  void update(const OffscreenTargetDesc &desc);
  void resize(VkExtent2D framebuffer);
  void destroy() noexcept;

  [[nodiscard]] auto colorClear() const noexcept -> VkClearColorValue {
    return desc_.colorClear;
  }
  [[nodiscard]] auto depthClear() const noexcept -> VkClearDepthStencilValue {
    return desc_.depthClear;
  }
  [[nodiscard]] auto extent() const noexcept -> VkExtent2D {
    return desc_.extent();
  }
  [[nodiscard]] auto hasColor() const noexcept -> bool {
    return color_ != nullptr;
  }
  [[nodiscard]] auto hasDepthStencil() const noexcept -> bool {
    return depth_stencil_ != nullptr;
  }
  [[nodiscard]] auto color() const -> const Attachment &;
  [[nodiscard]] auto depthStencil() const -> const Attachment &;

private:
  // dependencies
  const core::Device &device_;

  // components
  OffscreenTargetDesc desc_{};
  std::unique_ptr<Attachment> color_;
  std::unique_ptr<Attachment> depth_stencil_;
};

inline auto OffscreenTargetDesc::isValid() const noexcept -> bool {
  if ((framebufferDivisor && *framebufferDivisor == 0) ||
      (!color && !depthStencil) ||
      (color && (!color->isValid() ||
                 (color->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0)) ||
      (depthStencil && (!depthStencil->isValid() ||
                        (depthStencil->usage &
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0))) {
    return false;
  }
  return !color || !depthStencil ||
         (color->extent.width == depthStencil->extent.width &&
          color->extent.height == depthStencil->extent.height);
}

inline auto OffscreenTargetDesc::resolve(VkExtent2D framebuffer) const
    -> OffscreenTargetDesc {
  auto desc = *this;
  if (!framebufferDivisor) {
    return desc;
  }
  VkExtent2D extent{};
  if (*framebufferDivisor != 0 && framebuffer.width != 0 &&
      framebuffer.height != 0) {
    extent = {std::max(1U, framebuffer.width / *framebufferDivisor),
              std::max(1U, framebuffer.height / *framebufferDivisor)};
  }
  if (desc.color) {
    desc.color->extent = extent;
  }
  if (desc.depthStencil) {
    desc.depthStencil->extent = extent;
  }
  return desc;
}

inline auto OffscreenTargetDesc::colorOnly(VkExtent2D extent, VkFormat format)
    -> OffscreenTargetDesc {
  return {.color = AttachmentDesc::color(extent, format)};
}

inline auto OffscreenTargetDesc::sampledColorOnly(VkExtent2D extent,
                                                  VkFormat format)
    -> OffscreenTargetDesc {
  return {.color = AttachmentDesc::color(extent, format).sampled()};
}

inline auto OffscreenTargetDesc::sampledColorDepth(VkExtent2D extent,
                                                   VkFormat color,
                                                   VkFormat depth)
    -> OffscreenTargetDesc {
  return {.color = AttachmentDesc::color(extent, color).sampled(),
          .depthStencil = AttachmentDesc::depthStencil(extent, depth)};
}

inline auto OffscreenTargetDesc::shadowMap(VkExtent2D extent, VkFormat format)
    -> OffscreenTargetDesc {
  return {.depthStencil =
              AttachmentDesc::depthStencil(extent, format).sampled()};
}

} // namespace vulkgraph::pipe
