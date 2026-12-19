#include "vulkgraph/util/shader/glsl.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"
#include <shaderc/shaderc.hpp>

namespace vulkgraph::util {

auto GlslCompiler::compile(const GlslCompileDesc &desc) -> ShaderCompileResult {
  ShaderCompileResult result{};

  if (!desc.isValid()) {
    result.error = "invalid shader compile descriptor";
    return result;
  }

  std::error_code error;
  const auto source =
      desc.source.empty() ? File::readText(desc.path, error) : desc.source;
  if (error) {
    result.error =
        "could not read GLSL source '" + desc.path + "': " + error.message();
    return result;
  }
  if (source.empty()) {
    result.error = "shader source is empty: " + desc.label;
    return result;
  }

  shaderc::Compiler compiler;
  shaderc::CompileOptions options;
  options.SetSourceLanguage(shaderc_source_language_glsl);
  options.SetOptimizationLevel(desc.optimization);
  options.SetTargetEnvironment(shaderc_target_env_vulkan,
                               desc.targetEnvVersion);

  for (const auto &[name, value] : desc.macros) {
    options.AddMacroDefinition(name, value);
  }

  if (desc.generateDebugInfo) {
    options.SetGenerateDebugInfo();
  }

  if (desc.warningsAsErrors) {
    options.SetWarningsAsErrors();
  }

  VULKGRAPH_UTIL_DEBUG("Compiling shader: {}", desc.label);

  auto compiled = compiler.CompileGlslToSpv(
      source, desc.stage, desc.label.c_str(), desc.entryPoint.c_str(), options);

  if (compiled.GetCompilationStatus() != shaderc_compilation_status_success) {
    result.success = false;
    result.error = compiled.GetErrorMessage();
    return result;
  }

  result.success = true;
  result.spv = {compiled.cbegin(), compiled.cend()};
  return result;
}

} // namespace vulkgraph::util
