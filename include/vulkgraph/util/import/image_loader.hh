#pragma once

#include "vulkgraph/util/import/data.hh"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace vulkgraph::util {

class ImageLoader {
public:
  ImageLoader() = delete;

  [[nodiscard]] static auto load(const std::filesystem::path &path,
                                 bool forceRgba = true) -> ImageData;
  [[nodiscard]] static auto decode(const std::vector<std::byte> &encoded,
                                   bool forceRgba = true,
                                   std::string_view source = "memory")
      -> ImageData;
};

} // namespace vulkgraph::util
