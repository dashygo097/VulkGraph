#pragma once

#include "vulkgraph/util/shader/result.hh"
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::util {

enum class SlangShaderStage {
  Vertex,
  Fragment,
  Compute,
};

struct SlangCompileDesc {
  SlangShaderStage stage{SlangShaderStage::Compute};

  std::string path{};
  std::string source{};
  std::string label{"shader"};
  std::string moduleName{"shader"};
  std::string entryPoint{"main"};

  std::vector<std::string> searchPaths{};
  std::vector<std::pair<std::string, std::string>> macros{};

  bool generateDebugInfo{false};
  bool warningsAsErrors{false};
  bool skipSpirvValidation{false};

  [[nodiscard]] static auto computeFile(const std::string &path)
      -> SlangCompileDesc {
    SlangCompileDesc desc{};
    desc.stage = SlangShaderStage::Compute;
    desc.path = path;
    desc.label = path;
    return desc;
  }

  [[nodiscard]] static auto computeSource(const std::string &source,
                                          const std::string &label = "compute")
      -> SlangCompileDesc {
    SlangCompileDesc desc{};
    desc.stage = SlangShaderStage::Compute;
    desc.source = source;
    desc.label = label;
    return desc;
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return (!path.empty() || !source.empty()) && !entryPoint.empty() &&
           !moduleName.empty();
  }
};

class SlangCompiler {
public:
  SlangCompiler() = delete;

  [[nodiscard]] static auto compile(const SlangCompileDesc &desc)
      -> ShaderCompileResult;
};

} // namespace vulkgraph::util
