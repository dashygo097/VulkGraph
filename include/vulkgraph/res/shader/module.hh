#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/util/shader/glsl.hh"
#include "vulkgraph/util/shader/reflection.hh"
#include "vulkgraph/util/shader/slang.hh"
#include "vulkgraph/util/shader/spirv.hh"
#include <filesystem>
#include <optional>

namespace vulkgraph::res {

enum class ShaderModuleSourceKind {
  Spirv,
  Glsl,
  Slang,
};

struct ShaderModuleDesc {
  ShaderModuleSourceKind sourceKind{ShaderModuleSourceKind::Spirv};

  util::SpvCompileDesc spvCompile{};
  util::GlslCompileDesc glslCompile{};
  util::SlangCompileDesc slangCompile{};
  std::string spvEntryPoint{"main"};

  [[nodiscard]] static auto spirvFile(const std::filesystem::path &path)
      -> ShaderModuleDesc {
    ShaderModuleDesc desc{};
    desc.sourceKind = ShaderModuleSourceKind::Spirv;
    desc.spvCompile.path = path;
    return desc;
  }

  [[nodiscard]] static auto glsl(const util::GlslCompileDesc &compileDesc)
      -> ShaderModuleDesc {
    ShaderModuleDesc desc{};
    desc.sourceKind = ShaderModuleSourceKind::Glsl;
    desc.glslCompile = compileDesc;
    return desc;
  }

  [[nodiscard]] static auto glsl(util::GlslCompileDesc &&compileDesc)
      -> ShaderModuleDesc {
    ShaderModuleDesc desc{};
    desc.sourceKind = ShaderModuleSourceKind::Glsl;
    desc.glslCompile = std::move(compileDesc);
    return desc;
  }

  [[nodiscard]] static auto slang(const util::SlangCompileDesc &compile)
      -> ShaderModuleDesc {
    ShaderModuleDesc desc{};
    desc.sourceKind = ShaderModuleSourceKind::Slang;
    desc.slangCompile = compile;
    return desc;
  }

  [[nodiscard]] static auto slang(util::SlangCompileDesc &&compile)
      -> ShaderModuleDesc {
    ShaderModuleDesc desc{};
    desc.sourceKind = ShaderModuleSourceKind::Slang;
    desc.slangCompile = std::move(compile);
    return desc;
  }

  [[nodiscard]] static auto vertexGlslFile(const std::filesystem::path &path)
      -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslFile(shaderc_glsl_vertex_shader,
                                                path.string()));
  }

  [[nodiscard]] static auto fragmentGlslFile(const std::filesystem::path &path)
      -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslFile(shaderc_glsl_fragment_shader,
                                                path.string()));
  }

  [[nodiscard]] static auto computeGlslFile(const std::filesystem::path &path)
      -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslFile(shaderc_glsl_compute_shader,
                                                path.string()));
  }

  [[nodiscard]] static auto computeSlangFile(const std::filesystem::path &path)
      -> ShaderModuleDesc {
    return slang(util::SlangCompileDesc::computeFile(path.string()));
  }

  [[nodiscard]] static auto
  vertexGlslSource(const std::string &source,
                   const std::string &label = "vertex") -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslSource(shaderc_glsl_vertex_shader,
                                                  source, label));
  }

  [[nodiscard]] static auto
  fragmentGlslSource(const std::string &source,
                     const std::string &label = "fragment")
      -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslSource(shaderc_glsl_fragment_shader,
                                                  source, label));
  }

  [[nodiscard]] static auto
  computeGlslSource(const std::string &source,
                    const std::string &label = "compute") -> ShaderModuleDesc {
    return glsl(util::GlslCompileDesc::glslSource(shaderc_glsl_compute_shader,
                                                  source, label));
  }

  [[nodiscard]] static auto
  computeSlangSource(const std::string &source,
                     const std::string &label = "compute") -> ShaderModuleDesc {
    return slang(util::SlangCompileDesc::computeSource(source, label));
  }

  void setEntryPoint(const std::string &entryPoint) {
    switch (sourceKind) {
    case ShaderModuleSourceKind::Spirv:
      spvEntryPoint = entryPoint;
      break;
    case ShaderModuleSourceKind::Glsl:
      glslCompile.entryPoint = entryPoint;
      break;
    case ShaderModuleSourceKind::Slang:
      slangCompile.entryPoint = entryPoint;
      break;
    }
  }

  [[nodiscard]] auto entryPoint() const noexcept -> const std::string & {
    if (sourceKind == ShaderModuleSourceKind::Glsl) {
      return glslCompile.entryPoint;
    }
    if (sourceKind == ShaderModuleSourceKind::Slang) {
      return slangCompile.entryPoint;
    }
    return spvEntryPoint;
  }

  [[nodiscard]] auto label() const -> std::string {
    if (sourceKind == ShaderModuleSourceKind::Glsl) {
      return glslCompile.label;
    }

    if (sourceKind == ShaderModuleSourceKind::Slang) {
      return slangCompile.label;
    }

    return spvCompile.path.string();
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    switch (sourceKind) {
    case ShaderModuleSourceKind::Spirv:
      return spvCompile.isValid() && !spvEntryPoint.empty();
    case ShaderModuleSourceKind::Glsl:
      return glslCompile.isValid();
    case ShaderModuleSourceKind::Slang:
      return slangCompile.isValid();
    }

    return false;
  }
};

class ShaderModule {
public:
  explicit ShaderModule(const core::Device &device);
  ~ShaderModule();

  ShaderModule(const ShaderModule &) = delete;
  auto operator=(const ShaderModule &) -> ShaderModule & = delete;

  void create();
  void destroy();
  void update(const ShaderModuleDesc &desc);

  [[nodiscard]] auto module() const noexcept -> VkShaderModule {
    return vk_module_;
  }

  [[nodiscard]] auto reflection() const noexcept
      -> const std::optional<util::SpvReflection> & {
    return reflection_;
  }

  [[nodiscard]] auto valid() const noexcept -> bool {
    return vk_module_ != VK_NULL_HANDLE;
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  ShaderModuleDesc desc_{};
  VkShaderModule vk_module_{VK_NULL_HANDLE};

  std::optional<util::SpvReflection> reflection_{};
};

} // namespace vulkgraph::res
