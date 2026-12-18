#pragma once

#include <filesystem>

namespace vulkgraph::util {

[[nodiscard]] auto executablePath() -> std::filesystem::path;
[[nodiscard]] auto executableDir() -> std::filesystem::path;

} // namespace vulkgraph::util
