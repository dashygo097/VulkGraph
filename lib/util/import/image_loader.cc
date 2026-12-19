#define STB_IMAGE_IMPLEMENTATION
#include "vulkgraph/util/import/image_loader.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"
#include <limits>
#include <memory>
#include <stb_image.h>

namespace vulkgraph::util {

auto ImageLoader::load(const std::filesystem::path &path, bool forceRgba)
    -> ImageData {
  std::error_code error;
  const auto encoded = File::readBytes(path, error);
  if (error) {
    VULKGRAPH_UTIL_ERROR("Failed to read image '{}': {}", path.string(),
                         error.message());
  }
  return decode(encoded, forceRgba, path.string());
}

auto ImageLoader::decode(const std::vector<std::byte> &encoded, bool forceRgba,
                         std::string_view source) -> ImageData {
  if (encoded.empty()) {
    VULKGRAPH_UTIL_ERROR("Image '{}' is empty", source);
  }
  if (encoded.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    VULKGRAPH_UTIL_ERROR("Encoded image '{}' exceeds the decoder limit",
                         source);
  }

  int width{}, height{}, channels{};

  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
      stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(encoded.data()),
                            static_cast<int>(encoded.size()), &width, &height,
                            &channels, forceRgba ? STBI_rgb_alpha : 0),
      &stbi_image_free};
  if (!pixels) {
    const auto *reason = stbi_failure_reason();
    VULKGRAPH_UTIL_ERROR("Failed to decode image '{}': {}", source,
                         reason ? reason : "unknown error");
  }
  if (width <= 0 || height <= 0 || channels < STBI_grey ||
      channels > STBI_rgb_alpha) {
    VULKGRAPH_UTIL_ERROR("Image '{}' has invalid dimensions or channels",
                         source);
  }

  ImageData result{};
  result.width = static_cast<uint32_t>(width);
  result.height = static_cast<uint32_t>(height);
  result.channels = forceRgba ? 4U : static_cast<uint32_t>(channels);

  const uint64_t size =
      uint64_t{result.width} * result.height * result.channels;

  if (size > result.pixels.max_size()) {
    VULKGRAPH_UTIL_ERROR("Image '{}' exceeds addressable memory", source);
  }

  result.pixels.assign(pixels.get(), pixels.get() + static_cast<size_t>(size));

  return result;
}

} // namespace vulkgraph::util
