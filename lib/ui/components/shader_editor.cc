#include "vulkgraph/ui/components/shader_editor.hh"
#include "panel_text.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/util/io/file.hh"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <imgui.h>
#include <imgui_internal.h>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <string_view>
#include <utility>

namespace vulkgraph::ui {

static void addKeywords(TextEditor::LanguageDefinition &lang,
                        std::initializer_list<const char *> words) {
  for (const char *word : words) {
    lang.mKeywords.insert(word);
  }
}

static void addIdentifiers(TextEditor::LanguageDefinition &lang,
                           std::initializer_list<const char *> words,
                           const std::string &declaration) {
  for (const char *word : words) {
    TextEditor::Identifier identifier;
    identifier.mDeclaration = declaration;
    lang.mIdentifiers.insert_or_assign(word, identifier);
  }
}

static void addPreprocIdentifiers(TextEditor::LanguageDefinition &lang,
                                  std::initializer_list<const char *> words,
                                  const std::string &declaration) {
  for (const char *word : words) {
    TextEditor::Identifier identifier;
    identifier.mDeclaration = declaration;
    lang.mPreprocIdentifiers.insert_or_assign(word, identifier);
  }
}

auto ShaderEditor::makeGlslLanguageDefinition()
    -> TextEditor::LanguageDefinition {
  auto lang = TextEditor::LanguageDefinition::GLSL();

  addKeywords(lang, {
                        "attribute",
                        "const",
                        "uniform",
                        "varying",
                        "buffer",
                        "shared",
                        "coherent",
                        "volatile",
                        "restrict",
                        "readonly",
                        "writeonly",
                        "atomic_uint",
                        "layout",
                        "centroid",
                        "flat",
                        "smooth",
                        "noperspective",
                        "patch",
                        "sample",
                        "invariant",
                        "precise",
                        "break",
                        "continue",
                        "do",
                        "for",
                        "while",
                        "switch",
                        "case",
                        "default",
                        "if",
                        "else",
                        "subroutine",
                        "in",
                        "out",
                        "inout",
                        "true",
                        "false",
                        "discard",
                        "return",
                        "lowp",
                        "mediump",
                        "highp",
                        "precision",
                        "struct",
                        "void",
                        "bool",
                        "int",
                        "uint",
                        "float",
                        "double",
                        "bvec2",
                        "bvec3",
                        "bvec4",
                        "ivec2",
                        "ivec3",
                        "ivec4",
                        "uvec2",
                        "uvec3",
                        "uvec4",
                        "vec2",
                        "vec3",
                        "vec4",
                        "dvec2",
                        "dvec3",
                        "dvec4",
                        "mat2",
                        "mat3",
                        "mat4",
                        "mat2x2",
                        "mat2x3",
                        "mat2x4",
                        "mat3x2",
                        "mat3x3",
                        "mat3x4",
                        "mat4x2",
                        "mat4x3",
                        "mat4x4",
                        "dmat2",
                        "dmat3",
                        "dmat4",
                        "dmat2x2",
                        "dmat2x3",
                        "dmat2x4",
                        "dmat3x2",
                        "dmat3x3",
                        "dmat3x4",
                        "dmat4x2",
                        "dmat4x3",
                        "dmat4x4",
                        "sampler1D",
                        "sampler2D",
                        "sampler3D",
                        "samplerCube",
                        "sampler2DRect",
                        "sampler1DArray",
                        "sampler2DArray",
                        "samplerCubeArray",
                        "samplerBuffer",
                        "sampler2DMS",
                        "sampler2DMSArray",
                        "isampler1D",
                        "isampler2D",
                        "isampler3D",
                        "isamplerCube",
                        "isampler2DRect",
                        "isampler1DArray",
                        "isampler2DArray",
                        "isamplerCubeArray",
                        "isamplerBuffer",
                        "isampler2DMS",
                        "isampler2DMSArray",
                        "usampler1D",
                        "usampler2D",
                        "usampler3D",
                        "usamplerCube",
                        "usampler2DRect",
                        "usampler1DArray",
                        "usampler2DArray",
                        "usamplerCubeArray",
                        "usamplerBuffer",
                        "usampler2DMS",
                        "usampler2DMSArray",
                        "sampler1DShadow",
                        "sampler2DShadow",
                        "samplerCubeShadow",
                        "sampler2DRectShadow",
                        "sampler1DArrayShadow",
                        "sampler2DArrayShadow",
                        "samplerCubeArrayShadow",
                        "image1D",
                        "image2D",
                        "image3D",
                        "imageCube",
                        "image2DRect",
                        "image1DArray",
                        "image2DArray",
                        "imageCubeArray",
                        "imageBuffer",
                        "image2DMS",
                        "image2DMSArray",
                        "iimage1D",
                        "iimage2D",
                        "iimage3D",
                        "iimageCube",
                        "iimage2DRect",
                        "iimage1DArray",
                        "iimage2DArray",
                        "iimageCubeArray",
                        "iimageBuffer",
                        "iimage2DMS",
                        "iimage2DMSArray",
                        "uimage1D",
                        "uimage2D",
                        "uimage3D",
                        "uimageCube",
                        "uimage2DRect",
                        "uimage1DArray",
                        "uimage2DArray",
                        "uimageCubeArray",
                        "uimageBuffer",
                        "uimage2DMS",
                        "uimage2DMSArray",
                    });

  addIdentifiers(lang,
                 {
                     "gl_VertexID",
                     "gl_InstanceID",
                     "gl_DrawID",
                     "gl_BaseVertex",
                     "gl_BaseInstance",
                     "gl_Position",
                     "gl_PointSize",
                     "gl_ClipDistance",
                     "gl_CullDistance",
                     "gl_FragCoord",
                     "gl_FrontFacing",
                     "gl_PointCoord",
                     "gl_FragDepth",
                     "gl_SampleID",
                     "gl_SamplePosition",
                     "gl_SampleMask",
                     "gl_Layer",
                     "gl_ViewportIndex",
                     "gl_PrimitiveID",
                     "gl_InvocationID",
                     "gl_PatchVerticesIn",
                     "gl_TessLevelOuter",
                     "gl_TessLevelInner",
                     "gl_WorkGroupID",
                     "gl_LocalInvocationID",
                     "gl_GlobalInvocationID",
                     "gl_LocalInvocationIndex",
                     "gl_NumWorkGroups",
                     "gl_WorkGroupSize",
                 },
                 "GLSL built-in variable");

  addIdentifiers(lang,
                 {
                     "radians",
                     "degrees",
                     "sin",
                     "cos",
                     "tan",
                     "asin",
                     "acos",
                     "atan",
                     "sinh",
                     "cosh",
                     "tanh",
                     "asinh",
                     "acosh",
                     "atanh",
                     "pow",
                     "exp",
                     "log",
                     "exp2",
                     "log2",
                     "sqrt",
                     "inversesqrt",
                     "abs",
                     "sign",
                     "floor",
                     "trunc",
                     "round",
                     "roundEven",
                     "ceil",
                     "fract",
                     "mod",
                     "modf",
                     "min",
                     "max",
                     "clamp",
                     "mix",
                     "step",
                     "smoothstep",
                     "isnan",
                     "isinf",
                     "floatBitsToInt",
                     "floatBitsToUint",
                     "intBitsToFloat",
                     "uintBitsToFloat",
                     "fma",
                     "frexp",
                     "ldexp",
                 },
                 "GLSL math function");

  addIdentifiers(lang,
                 {
                     "length",
                     "distance",
                     "dot",
                     "cross",
                     "normalize",
                     "faceforward",
                     "reflect",
                     "refract",
                     "matrixCompMult",
                     "outerProduct",
                     "transpose",
                     "determinant",
                     "inverse",
                 },
                 "GLSL vector/matrix function");

  addIdentifiers(lang,
                 {
                     "lessThan",
                     "lessThanEqual",
                     "greaterThan",
                     "greaterThanEqual",
                     "equal",
                     "notEqual",
                     "any",
                     "all",
                     "not",
                 },
                 "GLSL vector relational function");

  addIdentifiers(lang,
                 {
                     "textureSize",
                     "textureQueryLod",
                     "textureQueryLevels",
                     "textureSamples",
                     "texture",
                     "textureProj",
                     "textureLod",
                     "textureOffset",
                     "texelFetch",
                     "texelFetchOffset",
                     "textureProjOffset",
                     "textureLodOffset",
                     "textureProjLod",
                     "textureProjLodOffset",
                     "textureGrad",
                     "textureGradOffset",
                     "textureProjGrad",
                     "textureProjGradOffset",
                     "textureGather",
                     "textureGatherOffset",
                     "textureGatherOffsets",
                 },
                 "GLSL texture function");

  addIdentifiers(lang,
                 {
                     "dFdx",
                     "dFdy",
                     "fwidth",
                     "dFdxFine",
                     "dFdyFine",
                     "fwidthFine",
                     "dFdxCoarse",
                     "dFdyCoarse",
                     "fwidthCoarse",
                 },
                 "GLSL derivative function");

  addIdentifiers(lang,
                 {
                     "packUnorm2x16",
                     "packSnorm2x16",
                     "packUnorm4x8",
                     "packSnorm4x8",
                     "unpackUnorm2x16",
                     "unpackSnorm2x16",
                     "unpackUnorm4x8",
                     "unpackSnorm4x8",
                     "packDouble2x32",
                     "unpackDouble2x32",
                     "packHalf2x16",
                     "unpackHalf2x16",
                 },
                 "GLSL packing function");

  addIdentifiers(lang,
                 {
                     "barrier",
                     "memoryBarrier",
                     "memoryBarrierAtomicCounter",
                     "memoryBarrierBuffer",
                     "memoryBarrierShared",
                     "memoryBarrierImage",
                     "groupMemoryBarrier",
                     "subgroupBarrier",
                     "subgroupMemoryBarrier",
                     "subgroupMemoryBarrierBuffer",
                     "subgroupMemoryBarrierShared",
                     "subgroupMemoryBarrierImage",
                 },
                 "GLSL synchronization function");

  addIdentifiers(lang,
                 {
                     "atomicAdd",
                     "atomicMin",
                     "atomicMax",
                     "atomicAnd",
                     "atomicOr",
                     "atomicXor",
                     "atomicExchange",
                     "atomicCompSwap",
                     "atomicCounter",
                     "atomicCounterIncrement",
                     "atomicCounterDecrement",
                 },
                 "GLSL atomic function");

  addIdentifiers(lang,
                 {
                     "imageSize",
                     "imageSamples",
                     "imageLoad",
                     "imageStore",
                     "imageAtomicAdd",
                     "imageAtomicMin",
                     "imageAtomicMax",
                     "imageAtomicAnd",
                     "imageAtomicOr",
                     "imageAtomicXor",
                     "imageAtomicExchange",
                     "imageAtomicCompSwap",
                 },
                 "GLSL image function");

  addIdentifiers(lang,
                 {
                     "EmitStreamVertex",
                     "EndStreamPrimitive",
                     "EmitVertex",
                     "EndPrimitive",
                     "interpolateAtCentroid",
                     "interpolateAtSample",
                     "interpolateAtOffset",
                 },
                 "GLSL shader-stage function");

  addPreprocIdentifiers(lang,
                        {
                            "define",
                            "undef",
                            "if",
                            "ifdef",
                            "ifndef",
                            "else",
                            "elif",
                            "endif",
                            "error",
                            "pragma",
                            "extension",
                            "version",
                            "line",
                            "include",
                            "__LINE__",
                            "__FILE__",
                            "__VERSION__",
                            "GL_ES",
                            "GL_core_profile",
                            "GL_compatibility_profile",
                            "GL_ARB_separate_shader_objects",
                            "GL_ARB_shading_language_420pack",
                            "GL_ARB_explicit_attrib_location",
                            "GL_ARB_explicit_uniform_location",
                            "GL_ARB_enhanced_layouts",
                            "GL_EXT_scalar_block_layout",
                            "GL_EXT_nonuniform_qualifier",
                            "GL_EXT_buffer_reference",
                            "GL_EXT_shader_explicit_arithmetic_types",
                            "GL_GOOGLE_include_directive",
                            "GL_GOOGLE_cpp_style_line_directive",
                        },
                        "GLSL preprocessor identifier");

  return lang;
}

auto ShaderEditor::makeEditor() -> TextEditor {
  TextEditor ed;
  ed.SetLanguageDefinition(makeGlslLanguageDefinition());
  ed.SetShowWhitespaces(false);
  ed.SetTabSize(4);
  ed.SetImGuiChildIgnored(true);
  return ed;
}

ShaderEditor::ShaderEditor(ImFont &codeFont, const core::Device &device)
    : UiComponent("Shader Editor", true, PanelRegion::Workspace),
      code_font_(codeFont), device_(device), vert_editor_(makeEditor()),
      frag_editor_(makeEditor()) {}

void ShaderEditor::attachGraph(exec::Graph &graph) {
  pipeline_sources_.clear();
  const auto passes = graph.passes();
  pipeline_sources_.reserve(passes.size());
  for (const auto &pass : passes) {
    const auto capability =
        pass.get().capability<exec::GraphicsPipelineCapability>();
    if (capability) {
      pipeline_sources_.push_back({pass.get(), capability->get()});
    }
  }
  if (loaded_target_key_.empty()) {
    reloadFromPipeline();
  } else {
    reloadFromPipelineIfChanged();
  }
}

void ShaderEditor::detachGraph() noexcept { pipeline_sources_.clear(); }

void ShaderEditor::update() {
  reloadFromPipelineIfChanged();
  const auto targets = collectTargets();
  refreshFileBackedShaders(targets);
}

auto ShaderEditor::collectTargets() -> std::vector<PipelineTarget> {
  std::vector<PipelineTarget> targets{};

  for (const auto &source : pipeline_sources_) {
    const auto &pass = source.pass.get();
    auto pipeline = source.capability.get().pipeline();
    if (!pipeline) {
      continue;
    }

    const auto &name = pipeline->get().name();
    targets.push_back(PipelineTarget{
        .passName = pass.name(),
        .pipelineName = name.empty() ? std::string{"<unnamed pipeline>"} : name,
        .pipeline = pipeline->get(),
    });
  }

  return targets;
}

auto ShaderEditor::activeTarget() -> std::optional<PipelineTarget> {
  auto targets = collectTargets();

  if (targets.empty()) {
    selected_pass_name_.clear();
    return std::nullopt;
  }

  for (const auto &target : targets) {
    if (target.passName == selected_pass_name_) {
      return target;
    }
  }

  selected_pass_name_ = targets.front().passName;
  return targets.front();
}

auto ShaderEditor::activePipeline()
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
  const auto target = activeTarget();
  if (!target) {
    return std::nullopt;
  }

  return target->pipeline;
}

auto ShaderEditor::hasPipeline() const -> bool {
  for (const auto &source : pipeline_sources_) {
    if (source.capability.get().pipeline()) {
      return true;
    }
  }

  return false;
}

auto ShaderEditor::activeTargetKey() -> std::string {
  const auto target = activeTarget();
  if (!target) {
    return {};
  }

  return target->label();
}

auto ShaderEditor::currentEditor() noexcept -> TextEditor & {
  return active_tab_ == 0 ? vert_editor_ : frag_editor_;
}

auto ShaderEditor::currentEditor() const noexcept -> const TextEditor & {
  return active_tab_ == 0 ? vert_editor_ : frag_editor_;
}

auto ShaderEditor::currentFileState() noexcept -> ShaderEditorFileState & {
  return active_tab_ == 0 ? vert_file_ : frag_file_;
}

auto ShaderEditor::currentFileState() const noexcept
    -> const ShaderEditorFileState & {
  return active_tab_ == 0 ? vert_file_ : frag_file_;
}

void ShaderEditor::setStatus(std::string msg, bool isError) {
  status_message_ = std::move(msg);
  status_is_error_ = isError;
  vert_editor_.SetErrorMarkers({});
  frag_editor_.SetErrorMarkers({});
  const auto pipeline = isError ? activePipeline() : std::nullopt;
  if (!pipeline) {
    return;
  }
  const auto &shaders = pipeline->get().shaders();
  const auto vert = findShader(shaders, VK_SHADER_STAGE_VERTEX_BIT);
  const auto frag = findShader(shaders, VK_SHADER_STAGE_FRAGMENT_BIT);
  if (vert && frag) {
    const auto &vertexLabel = vert->get().module.glslCompile.label;
    const auto &fragmentLabel = frag->get().module.glslCompile.label;
    if (vertexLabel != fragmentLabel) {
      vert_editor_.SetErrorMarkers(parseErrors(status_message_, vertexLabel));
      frag_editor_.SetErrorMarkers(parseErrors(status_message_, fragmentLabel));
    }
  }
}

auto ShaderEditor::findShader(
    std::vector<pipe::GraphicsShaderStageDesc> &shaders,
    VkShaderStageFlagBits stage)
    -> std::optional<std::reference_wrapper<pipe::GraphicsShaderStageDesc>> {
  for (auto &shader : shaders) {
    if (shader.stage == stage) {
      return shader;
    }
  }

  return std::nullopt;
}

auto ShaderEditor::findShader(
    const std::vector<pipe::GraphicsShaderStageDesc> &shaders,
    VkShaderStageFlagBits stage)
    -> std::optional<
        std::reference_wrapper<const pipe::GraphicsShaderStageDesc>> {
  for (const auto &shader : shaders) {
    if (shader.stage == stage) {
      return shader;
    }
  }

  return std::nullopt;
}

auto ShaderEditor::fileWriteTime(const std::string &path)
    -> std::optional<std::filesystem::file_time_type> {
  if (path.empty()) {
    return std::nullopt;
  }

  std::error_code ec;
  const auto time = std::filesystem::last_write_time(path, ec);
  if (ec) {
    return std::nullopt;
  }

  return time;
}

auto ShaderEditor::shaderPath(
    std::optional<std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>
        shader) -> std::string {
  if (!shader) {
    return {};
  }

  const auto &module = shader->get().module;
  if (module.sourceKind != res::ShaderModuleSourceKind::Glsl) {
    return {};
  }

  return module.glslCompile.path;
}

auto ShaderEditor::shaderSource(
    std::optional<std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>
        shader) -> std::string {
  if (!shader) {
    return {};
  }

  const auto &module = shader->get().module;

  if (module.sourceKind != res::ShaderModuleSourceKind::Glsl) {
    return {};
  }

  if (!module.glslCompile.source.empty()) {
    return module.glslCompile.source;
  }

  std::error_code error;
  return util::File::readText(module.glslCompile.path, error);
}

void ShaderEditor::reloadFromPipelineIfChanged() {
  auto pipeline = activePipeline();

  if (!pipeline) {
    if (!loaded_target_key_.empty()) {
      reloadFromPipeline();
    }

    return;
  }

  const auto &shaders = pipeline->get().shaders();
  if (loaded_target_key_ != activeTargetKey() ||
      loaded_revision_ != pipeline->get().revision() ||
      vert_file_.path !=
          shaderPath(findShader(shaders, VK_SHADER_STAGE_VERTEX_BIT)) ||
      frag_file_.path !=
          shaderPath(findShader(shaders, VK_SHADER_STAGE_FRAGMENT_BIT))) {
    reloadFromPipeline();
  }
}

void ShaderEditor::reloadFromPipeline() {
  auto pipeline = activePipeline();

  if (!pipeline) {
    selected_pass_name_.clear();
    loaded_target_key_.clear();
    const std::string message = "// No graphics pipeline available.\n";
    vert_editor_.SetText(message);
    frag_editor_.SetText(message);
    vert_file_ = ShaderEditorFileState{.synced_text = message};
    frag_file_ = ShaderEditorFileState{.synced_text = message};
    setStatus("No graphics pipeline available.", true);
    return;
  }

  const auto &shaders = pipeline->get().shaders();
  loaded_target_key_ = activeTargetKey();
  loaded_revision_ = pipeline->get().revision();

  const auto vert = findShader(shaders, VK_SHADER_STAGE_VERTEX_BIT);
  const auto frag = findShader(shaders, VK_SHADER_STAGE_FRAGMENT_BIT);

  const std::string vertSource = shaderSource(vert);
  const std::string fragSource = shaderSource(frag);
  const std::string vertPath = shaderPath(vert);
  const std::string fragPath = shaderPath(frag);
  const auto vertWriteTime = fileWriteTime(vertPath);
  const auto fragWriteTime = fileWriteTime(fragPath);

  if (!vert) {
    vert_editor_.SetText("// Selected pipeline has no vertex shader stage.\n");
  } else if (vertSource.empty()) {
    vert_editor_.SetText("// Vertex shader is not GLSL source-backed.\n");
  } else {
    vert_editor_.SetText(vertSource);
  }

  if (!frag) {
    frag_editor_.SetText(
        "// Selected pipeline has no fragment shader stage.\n");
  } else if (fragSource.empty()) {
    frag_editor_.SetText("// Fragment shader is not GLSL source-backed.\n");
  } else {
    frag_editor_.SetText(fragSource);
  }

  std::error_code vertError;
  std::error_code fragError;
  vert_file_ = ShaderEditorFileState{
      .path = vertPath,
      .write_time = vertWriteTime.value_or(std::filesystem::file_time_type{}),
      .disk_text = vertPath.empty() ? std::string{}
                                    : util::File::readText(vertPath, vertError),
      .synced_text = vertSource,
      .file_backed = !vertPath.empty(),
      .conflict = false,
  };

  frag_file_ = ShaderEditorFileState{
      .path = fragPath,
      .write_time = fragWriteTime.value_or(std::filesystem::file_time_type{}),
      .disk_text = fragPath.empty() ? std::string{}
                                    : util::File::readText(fragPath, fragError),
      .synced_text = fragSource,
      .file_backed = !fragPath.empty(),
      .conflict = false,
  };

  vert_file_.synced_text = vert_editor_.GetText();
  frag_file_.synced_text = frag_editor_.GetText();

  pipeline_files_[loaded_target_key_] = ShaderEditorPipelineState{
      .vert = vert_file_,
      .frag = frag_file_,
  };

  if (vertError || fragError) {
    setStatus("Could not read " + (vertError ? vertPath : fragPath) + ": " +
                  (vertError ? vertError : fragError).message(),
              true);
  } else {
    setStatus("Loaded target: " + loaded_target_key_, false);
  }
}

void ShaderEditor::refreshFileBackedShaders(
    const std::vector<PipelineTarget> &targets) {
  const double now = ImGui::GetTime();
  const bool probeContent = now - last_file_probe_time_ >= 0.25;
  if (probeContent) {
    last_file_probe_time_ = now;
  }

  struct FileChange {
    std::filesystem::file_time_type writeTime{};
    std::string diskText{};
  };

  auto initFileState =
      [](ShaderEditorFileState &state,
         std::optional<
             std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>
             shader) -> void {
    const std::string path = shaderPath(shader);
    if (path.empty()) {
      return;
    }

    if (state.file_backed && state.path == path) {
      return;
    }

    std::error_code error;
    const auto diskText = util::File::readText(path, error);
    if (error) {
      return;
    }
    state = ShaderEditorFileState{
        .path = path,
        .write_time =
            fileWriteTime(path).value_or(std::filesystem::file_time_type{}),
        .disk_text = diskText,
        .synced_text = diskText,
        .file_backed = true,
        .conflict = false,
    };
  };

  auto changedFile =
      [probeContent](
          const ShaderEditorFileState &state) -> std::optional<FileChange> {
    if (!state.file_backed) {
      return std::nullopt;
    }

    const auto time = fileWriteTime(state.path);
    const bool timeChanged = time && *time != state.write_time;
    if (!timeChanged && !probeContent) {
      return std::nullopt;
    }

    std::error_code error;
    const auto diskText = util::File::readText(state.path, error);
    if (error || diskText == state.disk_text) {
      return std::nullopt;
    }

    return FileChange{.writeTime = time.value_or(state.write_time),
                      .diskText = diskText};
  };

  for (const auto &target : targets) {
    const std::string key = target.label();
    const bool active = key == loaded_target_key_;
    auto &state = pipeline_files_[key];

    if (active) {
      state.vert = vert_file_;
      state.frag = frag_file_;
    } else {
      const auto &shaders = target.pipeline.get().shaders();
      initFileState(state.vert,
                    findShader(shaders, VK_SHADER_STAGE_VERTEX_BIT));
      initFileState(state.frag,
                    findShader(shaders, VK_SHADER_STAGE_FRAGMENT_BIT));
    }

    const auto vertChange = changedFile(state.vert);
    const auto fragChange = changedFile(state.frag);
    const bool vertChanged = vertChange.has_value();
    const bool fragChanged = fragChange.has_value();
    if (!vertChanged && !fragChanged) {
      continue;
    }

    const bool editorDirty =
        active && (vert_editor_.GetText() != state.vert.synced_text ||
                   frag_editor_.GetText() != state.frag.synced_text);

    if (editorDirty) {
      state.vert.conflict = state.vert.conflict || vertChanged;
      state.frag.conflict = state.frag.conflict || fragChanged;
      vert_file_ = state.vert;
      frag_file_ = state.frag;
      setStatus("Shader file changed on disk; save to resolve.", true);
      continue;
    }

    if (vertChanged) {
      state.vert.write_time = vertChange->writeTime;
      state.vert.disk_text = vertChange->diskText;

      if (active) {
        vert_editor_.SetText(vertChange->diskText);
        state.vert.synced_text = vert_editor_.GetText();
      } else {
        state.vert.synced_text = vertChange->diskText;
      }

      state.vert.conflict = false;
    }

    if (fragChanged) {
      state.frag.write_time = fragChange->writeTime;
      state.frag.disk_text = fragChange->diskText;

      if (active) {
        frag_editor_.SetText(fragChange->diskText);
        state.frag.synced_text = frag_editor_.GetText();
      } else {
        state.frag.synced_text = fragChange->diskText;
      }

      state.frag.conflict = false;
    }

    auto &pipeline = target.pipeline.get();
    auto candidate = pipeline.shaders();
    if (auto vert = findShader(candidate, VK_SHADER_STAGE_VERTEX_BIT);
        vert && vertChanged) {
      vert->get().module.glslCompile.source = state.vert.synced_text;
    }
    if (auto frag = findShader(candidate, VK_SHADER_STAGE_FRAGMENT_BIT);
        frag && fragChanged) {
      frag->get().module.glslCompile.source = state.frag.synced_text;
    }

    try {
      apply(target, std::move(candidate));
      if (active) {
        loaded_revision_ = pipeline.revision();
      }
      setStatus("Hot reloaded: " + target.label(), false);
    } catch (const std::exception &error) {
      setStatus("Failed to hot reload: " + target.label() + ": " + error.what(),
                true);
    }
    if (active) {
      vert_file_ = state.vert;
      frag_file_ = state.frag;
    }
  }
}

void ShaderEditor::apply(const PipelineTarget &target,
                         std::vector<pipe::GraphicsShaderStageDesc> shaders) {
  auto &pipeline = target.pipeline.get();
  std::vector<std::unique_ptr<res::ShaderModule>> modules;
  modules.reserve(shaders.size());
  for (const auto &shader : shaders) {
    auto module = std::make_unique<res::ShaderModule>(device_);
    module->update(shader.module);
    modules.push_back(std::move(module));
  }

  device_.waitIdle();
  pipeline.shaders().swap(shaders);
  pipeline.shaderModules().swap(modules);
  try {
    pipeline.create();
  } catch (...) {
    pipeline.shaders().swap(shaders);
    pipeline.shaderModules().swap(modules);
    throw;
  }
}

auto ShaderEditor::applyToPipeline(bool saveFiles) -> bool {
  const auto target = activeTarget();
  if (!target) {
    setStatus("No graphics pipeline available.", true);
    return false;
  }

  auto &pipeline = target->pipeline.get();
  auto candidate = pipeline.shaders();
  auto vert = findShader(candidate, VK_SHADER_STAGE_VERTEX_BIT);
  auto frag = findShader(candidate, VK_SHADER_STAGE_FRAGMENT_BIT);
  if (!vert || !frag ||
      vert->get().module.sourceKind != res::ShaderModuleSourceKind::Glsl ||
      frag->get().module.sourceKind != res::ShaderModuleSourceKind::Glsl) {
    setStatus("Editing requires GLSL vertex and fragment stages.", true);
    return false;
  }

  const auto vertexSource = vert_editor_.GetText();
  const auto fragmentSource = frag_editor_.GetText();
  if (vertexSource.empty() || fragmentSource.empty()) {
    setStatus("Both shader stages require source text.", true);
    return false;
  }
  vert->get().module.glslCompile.source = vertexSource;
  frag->get().module.glslCompile.source = fragmentSource;

  try {
    apply(*target, std::move(candidate));
  } catch (const std::exception &error) {
    setStatus("Shader compilation failed: " + std::string(error.what()), true);
    return false;
  }

  loaded_revision_ = pipeline.revision();
  auto sync = [saveFiles](ShaderEditorFileState &file,
                          const std::string &source) -> std::error_code {
    file.synced_text = source;
    if (saveFiles && file.file_backed) {
      std::error_code error;
      if (!util::File::writeText(file.path, source, error)) {
        return error;
      }
      file.disk_text = source;
      file.conflict = false;
      if (const auto time = fileWriteTime(file.path)) {
        file.write_time = *time;
      }
    }
    return {};
  };

  const auto vertexError = sync(vert_file_, vertexSource);
  const auto fragmentError = sync(frag_file_, fragmentSource);
  pipeline_files_[loaded_target_key_] = {vert_file_, frag_file_};
  if (vertexError || fragmentError) {
    setStatus("Applied shaders but could not save " +
                  (vertexError ? vert_file_.path : frag_file_.path) + ": " +
                  (vertexError ? vertexError : fragmentError).message(),
              true);
    return false;
  }

  setStatus(saveFiles ? "Saved and applied shaders." : "Applied shaders.",
            false);
  return true;
}

void ShaderEditor::renderTargetSelector(
    const std::vector<PipelineTarget> &targets) {
  const bool hasTargets = !targets.empty();
  const auto active = activeTarget();
  const std::string selectedLabel =
      active ? active->label() : std::string{"No editable passes"};

  if (!hasTargets) {
    ImGui::BeginDisabled();
  }

  ImGui::SetNextItemWidth(-1.0f);
  if (ImGui::BeginCombo("##shader_target", selectedLabel.c_str())) {
    for (const auto &target : targets) {
      const bool selected = target.passName == selected_pass_name_;

      if (panelSelectable(target.label().c_str(), selected)) {
        selected_pass_name_ = target.passName;
        reloadFromPipeline();
      }

      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }

    ImGui::EndCombo();
  }

  if (!hasTargets) {
    ImGui::EndDisabled();
  }
}

auto ShaderEditor::parseErrors(const std::string &log, const std::string &label)
    -> TextEditor::ErrorMarkers {
  TextEditor::ErrorMarkers markers;
  if (label.empty()) {
    return markers;
  }
  const std::string prefix = label + ":";
  const bool sourceIdentified =
      log.find("compilation failed '" + label + "'") != std::string::npos;
  std::istringstream stream(log);
  std::string line;
  while (std::getline(stream, line)) {
    int number = 0;
    const auto source = line.find(prefix);
    if (source != std::string::npos) {
      std::sscanf(line.c_str() + source + prefix.size(), "%d:", &number);
    } else if (sourceIdentified) {
      std::sscanf(line.c_str(), "ERROR: %*d:%d:", &number);
    }
    if (number > 0) {
      auto &message = markers[number];
      if (!message.empty()) {
        message += '\n';
      }
      message += line.substr(source == std::string::npos ? 0 : source);
    }
  }
  return markers;
}

void ShaderEditor::applyTheme(const Theme &theme, ThemeColorSpace target) {
  using Ink = TextEditor::PaletteIndex;
  TextEditor::Palette palette{};
  const auto &colors = ImGui::GetStyle().Colors;
  const auto text = ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_Text]);
  const auto muted =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_TextDisabled]);
  const auto accent =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_CheckMark]);
  palette.fill(text);
  palette[static_cast<size_t>(Ink::Background)] =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_ChildBg]);
  palette[static_cast<size_t>(Ink::Selection)] =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_TextSelectedBg]);
  palette[static_cast<size_t>(Ink::LineNumber)] = muted;
  palette[static_cast<size_t>(Ink::Comment)] = muted;
  palette[static_cast<size_t>(Ink::MultiLineComment)] = muted;
  palette[static_cast<size_t>(Ink::KnownIdentifier)] = accent;
  palette[static_cast<size_t>(Ink::Breakpoint)] = accent;
  palette[static_cast<size_t>(Ink::CurrentLineFill)] =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_Header]);
  palette[static_cast<size_t>(Ink::CurrentLineFillInactive)] = 0;
  palette[static_cast<size_t>(Ink::CurrentLineEdge)] =
      ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_Border]);
  palette[static_cast<size_t>(Ink::Keyword)] =
      ImGui::ColorConvertFloat4ToU32(theme.color(ThemeColor::Keyword, target));
  palette[static_cast<size_t>(Ink::Number)] =
      ImGui::ColorConvertFloat4ToU32(theme.color(ThemeColor::Number, target));
  palette[static_cast<size_t>(Ink::String)] =
      ImGui::ColorConvertFloat4ToU32(theme.color(ThemeColor::String, target));
  palette[static_cast<size_t>(Ink::CharLiteral)] =
      palette[static_cast<size_t>(Ink::String)];
  palette[static_cast<size_t>(Ink::PreprocIdentifier)] =
      ImGui::ColorConvertFloat4ToU32(theme.color(ThemeColor::Constant, target));
  palette[static_cast<size_t>(Ink::Preprocessor)] =
      palette[static_cast<size_t>(Ink::Keyword)];
  error_color_ = theme.color(ThemeColor::Error, target);
  auto marker = error_color_;
  marker.w = 0.18f;
  palette[static_cast<size_t>(Ink::ErrorMarker)] =
      ImGui::ColorConvertFloat4ToU32(marker);
  vert_editor_.SetPalette(palette);
  frag_editor_.SetPalette(palette);
}

auto ShaderEditor::render() -> void {
  const auto targets = collectTargets();
  const auto &style = ImGui::GetStyle();
  renderTargetSelector(targets);

  if (ImGui::BeginTabBar("ShaderTabs")) {
    if (ImGui::BeginTabItem("Vertex")) {
      active_tab_ = 0;
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Fragment")) {
      active_tab_ = 1;
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }

  auto &editor = currentEditor();
  auto &fileState = currentFileState();
  const std::string_view applyLabel = "Apply";
  const float availableWidth = ImGui::GetContentRegionAvail().x;
  const float actionWidth =
      ImGui::CalcTextSize(applyLabel.data()).x + style.FramePadding.x * 2.0f;
  const float historyWidth =
      ImGui::CalcTextSize("Undo").x + ImGui::CalcTextSize("Redo").x +
      style.FramePadding.x * 4.0f + style.ItemSpacing.x * 2.0f;

  ImGui::BeginDisabled(!hasPipeline());
  if (ImGui::Button(applyLabel.data())) {
    (void)applyToPipeline(false);
  }
  const bool canSave = vert_file_.file_backed || frag_file_.file_backed;
  if (canSave) {
    ImGui::SameLine();
    if (ImGui::Button("Save & Apply")) {
      (void)applyToPipeline(true);
    }
  }
  ImGui::EndDisabled();

  const float saveWidth = canSave ? ImGui::CalcTextSize("Save & Apply").x +
                                        style.FramePadding.x * 2.0f +
                                        style.ItemSpacing.x
                                  : 0.0f;
  if (actionWidth + saveWidth + historyWidth <= availableWidth) {
    ImGui::SameLine();
  }
  ImGui::BeginDisabled(!editor.CanUndo());
  if (ImGui::Button("Undo")) {
    editor.Undo();
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(!editor.CanRedo());
  if (ImGui::Button("Redo")) {
    editor.Redo();
  }
  ImGui::EndDisabled();

  const float spacingY = style.ItemSpacing.y;
  const float footerHeight = ImGui::GetTextLineHeightWithSpacing();
  const float availableHeight = ImGui::GetContentRegionAvail().y;
  const size_t statusLines =
      1 + static_cast<size_t>(status_is_error_) +
      static_cast<size_t>(
          std::count(status_message_.begin(), status_message_.end(), '\n'));
  const float statusHeight =
      status_message_.empty()
          ? 0.0f
          : std::min(ImGui::GetTextLineHeightWithSpacing() *
                         static_cast<float>(std::min(statusLines, size_t{5})),
                     std::max(1.0f, availableHeight * 0.25f));
  const float codeHeight = std::max(1.0f, availableHeight - footerHeight -
                                              statusHeight - spacingY * 2.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  if (ImGui::BeginChild("##shader_source", ImVec2(0.0f, codeHeight),
                        ImGuiChildFlags_None,
                        ImGuiWindowFlags_HorizontalScrollbar |
                            ImGuiWindowFlags_AlwaysHorizontalScrollbar |
                            ImGuiWindowFlags_NoMove)) {
    ImGui::PushFont(&code_font_.get(), 0.0f);
    const auto origin = ImGui::GetCursorScreenPos();
    editor.Render("##shader_source", ImVec2(0.0f, 0.0f));
    if (ImGui::IsWindowFocused() && !editor.IsReadOnly()) {
      const auto &clip = ImGui::GetCurrentWindowRead()->InnerClipRect;
      const float lineHeight = ImGui::GetTextLineHeight();
      const float lineY =
          origin.y + editor.GetCursorPosition().mLine * lineHeight;
      auto &ime = ImGui::GetCurrentContext()->PlatformImeData;
      ime.WantTextInput = true;
      ime.WantVisible = true;
      ime.ViewportId = ImGui::GetWindowViewport()->ID;
      ime.InputLineHeight = lineHeight;
      ime.InputPos = {
          clip.Min.x,
          std::clamp(lineY, clip.Min.y,
                     std::max(clip.Min.y, clip.Max.y - lineHeight))};
    }
    ImGui::PopFont();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();

  if (!status_message_.empty()) {
    if (ImGui::BeginChild("##shader_status", ImVec2(0.0f, statusHeight))) {
      if (status_is_error_) {
        ImGui::PushStyleColor(ImGuiCol_Text, error_color_);
        panelText("Error");
        ImGui::PopStyleColor();
      }
      panelMessage(status_message_,
                   status_is_error_ ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    }
    ImGui::EndChild();
  }

  const auto coords = editor.GetCursorPosition();
  const bool dirty = editor.GetText() != fileState.synced_text;
  std::array<char, 96> info{};
  std::snprintf(info.data(), info.size(), "%s%sLn %d   Col %d",
                dirty ? "Modified   " : "",
                fileState.conflict ? "Disk conflict   " : "", coords.mLine + 1,
                coords.mColumn + 1);
  panelText(info.data(), ImGuiCol_TextDisabled);
}

} // namespace vulkgraph::ui
