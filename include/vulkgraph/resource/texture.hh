#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/resource/image.hh"
#include "vulkgraph/resource/image_view.hh"
#include <optional>

namespace vulkgraph::res {

class Texture {
public:
  virtual ~Texture() = default;

  Texture(const Texture &) = delete;
  auto operator=(const Texture &) -> Texture & = delete;

  virtual void destroy() noexcept;

  [[nodiscard]] auto width() const noexcept -> uint32_t {
    return hasImage() ? image_.width() : 0;
  }
  [[nodiscard]] auto height() const noexcept -> uint32_t {
    return hasImage() ? image_.height() : 0;
  }
  [[nodiscard]] auto format() const noexcept -> VkFormat {
    return image_.format();
  }
  [[nodiscard]] auto usage() const noexcept -> VkImageUsageFlags {
    return image_.usage();
  }
  [[nodiscard]] auto layout() const noexcept -> VkImageLayout {
    return image_.layout();
  }
  [[nodiscard]] auto image() const noexcept -> VkImage {
    return image_.image();
  }
  [[nodiscard]] auto imageView() const noexcept -> VkImageView {
    return image_view_.imageView();
  }
  [[nodiscard]] auto imageResource() const noexcept -> const Image & {
    return image_;
  }
  [[nodiscard]] auto viewResource() const noexcept -> const ImageView & {
    return image_view_;
  }
  [[nodiscard]] auto hasImage() const noexcept -> bool {
    return image_.isValid();
  }
  [[nodiscard]] auto hasImageView() const noexcept -> bool {
    return imageView() != VK_NULL_HANDLE;
  }
  [[nodiscard]] auto valid() const noexcept -> bool {
    return hasImage() && hasImageView();
  }
  [[nodiscard]] virtual auto descriptorInfo() const noexcept
      -> VkDescriptorImageInfo {
    return {VK_NULL_HANDLE, imageView(), layout()};
  }

protected:
  explicit Texture(const core::Device &device);

  auto create(const ImageDesc &image,
              const std::optional<ImageViewDesc> &view = std::nullopt)
      -> Image &;

private:
  // components
  Image image_;
  ImageView image_view_;
};

} // namespace vulkgraph::res
