#pragma once

#include "TextEditor.h"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/res/shader/module.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vulkgraph::ui {

struct ShaderEditorFileState {
  std::string path{};
  std::filesystem::file_time_type write_time{};
  std::string disk_text{};
  std::string synced_text{};
  bool file_backed{false};
  bool conflict{false};
};

struct ShaderEditorPipelineState {
  ShaderEditorFileState vert{};
  ShaderEditorFileState frag{};
};

class ShaderEditor final : public UiComponent {
public:
  explicit ShaderEditor(ImFont &codeFont, const core::Device &device);
  ~ShaderEditor() override = default;

  void attachGraph(exec::Graph &graph);
  void detachGraph() noexcept;
  void update();
  void font(ImFont &codeFont) noexcept { code_font_ = codeFont; }

private:
  void render() override;
  void applyTheme(const Theme &theme, ThemeColorSpace target) override;

  struct PipelineTarget {
    std::string passName{};
    std::string pipelineName{};
    std::reference_wrapper<pipe::GraphicsPipeline> pipeline;

    [[nodiscard]] auto label() const -> std::string {
      return passName + " / " + pipelineName;
    }
  };

  struct PipelineSource {
    std::reference_wrapper<const exec::Pass> pass;
    std::reference_wrapper<exec::GraphicsPipelineCapability> capability;
  };

  // dependencies
  std::reference_wrapper<ImFont> code_font_;
  const core::Device &device_;
  std::vector<PipelineSource> pipeline_sources_{};

  // components
  TextEditor vert_editor_;
  TextEditor frag_editor_;

  // state
  std::string selected_pass_name_{};
  std::string loaded_target_key_{};
  uint64_t loaded_revision_{0};
  std::string status_message_{};
  ImVec4 error_color_{};
  bool status_is_error_{false};
  int active_tab_{0};
  double last_file_probe_time_{0.0};
  ShaderEditorFileState vert_file_{};
  ShaderEditorFileState frag_file_{};
  std::unordered_map<std::string, ShaderEditorPipelineState> pipeline_files_{};

  // pipeline control
  [[nodiscard]] auto collectTargets() -> std::vector<PipelineTarget>;
  [[nodiscard]] auto activeTarget() -> std::optional<PipelineTarget>;
  [[nodiscard]] auto activePipeline()
      -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>>;
  [[nodiscard]] auto hasPipeline() const -> bool;
  [[nodiscard]] auto activeTargetKey() -> std::string;

  void reloadFromPipeline();
  void reloadFromPipelineIfChanged();
  void refreshFileBackedShaders(const std::vector<PipelineTarget> &targets);
  [[nodiscard]] auto applyToPipeline(bool saveFiles) -> bool;
  void apply(const PipelineTarget &target,
             std::vector<pipe::GraphicsShaderStageDesc> shaders);
  void renderTargetSelector(const std::vector<PipelineTarget> &targets);

  // editor state
  [[nodiscard]] auto currentEditor() noexcept -> TextEditor &;
  [[nodiscard]] auto currentEditor() const noexcept -> const TextEditor &;
  [[nodiscard]] auto currentFileState() noexcept -> ShaderEditorFileState &;
  [[nodiscard]] auto currentFileState() const noexcept
      -> const ShaderEditorFileState &;
  void setStatus(std::string msg, bool isError = false);

  // shader helpers
  [[nodiscard]] static auto
  findShader(std::vector<pipe::GraphicsShaderStageDesc> &shaders,
             VkShaderStageFlagBits stage)
      -> std::optional<std::reference_wrapper<pipe::GraphicsShaderStageDesc>>;

  [[nodiscard]] static auto
  findShader(const std::vector<pipe::GraphicsShaderStageDesc> &shaders,
             VkShaderStageFlagBits stage)
      -> std::optional<
          std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>;

  [[nodiscard]] static auto shaderSource(
      std::optional<std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>
          shader) -> std::string;

  [[nodiscard]] static auto shaderPath(
      std::optional<std::reference_wrapper<const pipe::GraphicsShaderStageDesc>>
          shader) -> std::string;

  [[nodiscard]] static auto fileWriteTime(const std::string &path)
      -> std::optional<std::filesystem::file_time_type>;

  // text editor helpers
  [[nodiscard]] static auto makeEditor() -> TextEditor;
  [[nodiscard]] static auto makeGlslLanguageDefinition()
      -> TextEditor::LanguageDefinition;
  [[nodiscard]] static auto parseErrors(const std::string &log,
                                        const std::string &label)
      -> TextEditor::ErrorMarkers;
};

} // namespace vulkgraph::ui
