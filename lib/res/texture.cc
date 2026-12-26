#include "vulkgraph/res/texture.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::res {

Texture::Texture(const core::Device &device)
    : image_(device), image_view_(device) {}

void Texture::destroy() noexcept {
  image_view_.destroy();
  image_.destroy();
}

void Texture::create(const ImageDesc &desc,
                     const std::optional<ImageViewDesc> &view) {
  if (!desc.isValid() || desc.layout != VK_IMAGE_LAYOUT_UNDEFINED) {
    VULKGRAPH_RES_ERROR(
        "Texture creation requires a valid image with UNDEFINED "
        "initial layout");
  }
  Texture::destroy();
  try {
    image_.update(desc);
    auto viewDesc = view ? *view : ImageViewDesc::fromImage(image_);
    viewDesc.image = image();
    image_view_.update(viewDesc);
  } catch (...) {
    Texture::destroy();
    throw;
  }
}

} // namespace vulkgraph::res
