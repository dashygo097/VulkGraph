#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vulkgraph::util {

struct ShaderCompileResult {
  bool success{false};
  std::vector<uint32_t> spv{};
  std::string error{};

  [[nodiscard]] explicit operator bool() const noexcept { return success; }
};

} // namespace vulkgraph::util
