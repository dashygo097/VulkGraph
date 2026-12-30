#pragma once

#include "vulkgraph/util/shader/result.hh"
#include <cstdint>
#include <shaderc/shaderc.h>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::util {

struct GlslCompileDesc {
  shaderc_shader_kind stage{shaderc_glsl_vertex_shader};

  std::string path{};
  std::string source{};
  std::string label{"shader"};
  std::string entryPoint{"main"};

  shaderc_optimization_level optimization{
      shaderc_optimization_level_performance};
  bool generateDebugInfo{false};
  bool warningsAsErrors{false};

  uint32_t targetEnvVersion{shaderc_env_version_vulkan_1_0};
  std::vector<std::pair<std::string, std::string>> macros{};
  std::vector<std::string> searchPaths{};

  [[nodiscard]] static auto glslFile(shaderc_shader_kind stage,
                                     const std::string &path)
      -> GlslCompileDesc {
    GlslCompileDesc desc{};
    desc.stage = stage;
    desc.path = path;
    desc.label = path;
    return desc;
  }

  [[nodiscard]] static auto glslSource(shaderc_shader_kind stage,
                                       const std::string &source,
                                       const std::string &label = "shader")
      -> GlslCompileDesc {
    GlslCompileDesc desc{};
    desc.stage = stage;
    desc.source = source;
    desc.label = label;
    return desc;
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return (!path.empty() || !source.empty()) && !entryPoint.empty();
  }
};

class GlslCompiler {
public:
  GlslCompiler() = delete;

  [[nodiscard]] static auto compile(const GlslCompileDesc &desc)
      -> ShaderCompileResult;
};

} // namespace vulkgraph::util
