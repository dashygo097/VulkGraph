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

} // namespace vulkgraph::pipe
