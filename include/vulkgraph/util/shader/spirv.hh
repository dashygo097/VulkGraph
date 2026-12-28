#pragma once

#include "vulkgraph/util/shader/result.hh"
#include <filesystem>

namespace vulkgraph::util {

struct SpvCompileDesc {
  std::filesystem::path path{};

  [[nodiscard]] auto isValid() const noexcept -> bool { return !path.empty(); }
};

class SpvCompiler {
public:
  SpvCompiler() = delete;

  [[nodiscard]] static auto compile(const SpvCompileDesc &desc)
      -> ShaderCompileResult;
};

} // namespace vulkgraph::util
