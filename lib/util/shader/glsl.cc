#include "vulkgraph/util/shader/glsl.hh"
#include "shaders/library.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"
#include <filesystem>
#include <memory>
#include <shaderc/shaderc.hpp>
#include <string_view>

namespace vulkgraph::util {

namespace {

struct GlslInclude {
  shaderc_include_result result{};
  std::string name{};
  std::string source{};
};

class GlslIncluder final : public shaderc::CompileOptions::IncluderInterface {
public:
  explicit GlslIncluder(const GlslCompileDesc &desc) noexcept : desc_(desc) {}
  ~GlslIncluder() override = default;

  auto GetInclude(const char *requestedSource, shaderc_include_type type,
                  const char *requestingSource, size_t depth)
      -> shaderc_include_result * override {
    auto include = std::make_unique<GlslInclude>();
    const std::filesystem::path requested{requestedSource};
    constexpr std::string_view libraryRoot{"vulkgraph/"};

    const auto readLibrary = [&include](std::string_view path) -> bool {
      for (const auto &[name, source] : shaders::glslLibrary) {
        if (name == path) {
          include->name = name;
          include->source = source;
          return true;
        }
      }
      return false;
    };

    const auto readFile =
        [&include](const std::filesystem::path &path) -> bool {
      std::error_code error;
      const auto absolute = std::filesystem::absolute(path, error);
      if (error) {
        return false;
      }
      auto source = File::readText(absolute, error);
      if (error) {
        return false;
      }
      include->name = absolute.lexically_normal().generic_string();
      include->source = std::move(source);
      return true;
    };

    if (type == shaderc_include_type_relative) {
      if (requested.is_absolute()) {
        readFile(requested);
      } else {
        const std::filesystem::path requester =
            depth == 1 ? desc_.path : requestingSource;
        if (!requester.empty()) {
          const auto path = requester.parent_path() / requested;
          if (depth == 1 || requester.is_absolute()) {
            readFile(path);
          } else {
            readLibrary(path.lexically_normal().generic_string());
          }
        }
      }
    } else if (std::string_view{requestedSource}.substr(
                   0, libraryRoot.size()) == libraryRoot) {
      readLibrary(requestedSource);
    } else if (!requested.is_absolute()) {
      for (const auto &root : desc_.searchPaths) {
        if (readFile(std::filesystem::path{root} / requested)) {
          break;
        }
      }
    }

    if (include->name.empty()) {
      include->source = std::string{"could not resolve GLSL include '"} +
                        requestedSource + "'";
    }
    include->result = {include->name.c_str(), include->name.size(),
                       include->source.c_str(), include->source.size(),
                       include.get()};
    return &include.release()->result;
  }

  void ReleaseInclude(shaderc_include_result *result) override {
    const std::unique_ptr<GlslInclude> include{
        static_cast<GlslInclude *>(result->user_data)};
  }

private:
  // dependencies
  const GlslCompileDesc &desc_;
};

} // namespace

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
  options.SetIncluder(std::make_unique<GlslIncluder>(desc));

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
