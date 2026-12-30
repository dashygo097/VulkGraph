#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/ui/components/camera_panel.hh"
#include "vulkgraph/ui/components/exec_graph_panel.hh"
#include "vulkgraph/ui/components/filesystem_panel.hh"
#include "vulkgraph/ui/components/fps_panel.hh"
#include "vulkgraph/ui/components/inspector_panel.hh"
#include "vulkgraph/ui/components/logging_panel.hh"
#include "vulkgraph/ui/components/resources_panel.hh"
#include "vulkgraph/ui/components/scene_panel.hh"
#include "vulkgraph/ui/components/shader_editor.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/components/viewport_panel.hh"
#include "vulkgraph/ui/font.hh"
#include "vulkgraph/ui/scene_editor.hh"
#include "vulkgraph/ui/selection.hh"
#include "vulkgraph/ui/theme.hh"
#include "vulkgraph/util/input/input_tracer.hh"
#include "vulkgraph/util/io/filesystem.hh"
#include "vulkgraph/util/serialization/snapshot.hh"
#include "vulkgraph/util/shader/reflection.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vulkgraph::exec {
class RenderEngine;
} // namespace vulkgraph::exec

namespace vulkgraph::ui {

enum class LayoutMode {
  FullScreen,
  Standard,
};

struct UiDesc {
  LayoutMode layoutMode{LayoutMode::Standard};
  ThemeDesc theme{};
  FontDesc font{};

  bool viewportFlipY{false};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return (layoutMode == LayoutMode::FullScreen ||
            layoutMode == LayoutMode::Standard) &&
           theme.isValid() && font.isValid();
  }
};

struct UiSnapshot : util::Snapshot<UiSnapshot> {
  LayoutMode layoutMode{LayoutMode::Standard};
  ThemeSnapshot theme{};
  bool viewportFlipY{false};
  FontSnapshot font{};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return (layoutMode == LayoutMode::FullScreen ||
            layoutMode == LayoutMode::Standard) &&
           theme.isValid() && font.isValid();
  }
};

class UI {
public:
  explicit UI(core::Window &window, const core::Instance &instance,
              const core::Device &device, pipe::PipelineCache &pipelineCache,
              scene::Scene &scene, const scene::ResourceTree &resources,
              const util::FileSystem &fs, scene::Camera &camera,
              const util::InputTracer &input, util::Timer &timer);
  ~UI();

  UI(const UI &) = delete;
  auto operator=(const UI &) -> UI & = delete;

  void update(const UiDesc &desc);
  [[nodiscard]] auto selection() const noexcept -> const Selection & {
    return selection_;
  }
  [[nodiscard]] auto valid() const noexcept -> bool { return created_; }

  void restore(const UiSnapshot &snapshot);
  [[nodiscard]] auto snapshot() const noexcept -> UiSnapshot;

  void layoutMode(LayoutMode mode) noexcept { layout_mode_ = mode; }

  void switchLayoutMode() noexcept {
    switch (layout_mode_) {
    case LayoutMode::FullScreen:
      layout_mode_ = LayoutMode::Standard;
      break;
    case LayoutMode::Standard:
      layout_mode_ = LayoutMode::FullScreen;
      break;
    }
  }

  void viewportAspect(float ratio) noexcept;
  [[nodiscard]] auto viewportAspect() const noexcept -> float;

  void requestViewportFocus() noexcept { viewport_focus_requested_ = true; }

  [[nodiscard]] auto layoutMode() const noexcept -> LayoutMode {
    return layout_mode_;
  }

  [[nodiscard]] auto viewport() const noexcept -> const VkViewport & {
    return viewport_;
  }

  [[nodiscard]] auto viewportFocused() const noexcept -> bool {
    return viewport_focused_;
  }

  [[nodiscard]] auto viewportHovered() const noexcept -> bool {
    return viewport_hovered_;
  }

  [[nodiscard]] auto theme() const noexcept -> ThemeSnapshot {
    return theme_.snapshot();
  }
  [[nodiscard]] auto font() const noexcept -> FontSnapshot {
    return font_.snapshot();
  }

  [[nodiscard]] auto fragmentReflection() const -> util::SpvReflection;
  void configureRenderer(VkFormat colorFormat, uint32_t framesInFlight);
  void shutdownRenderer() noexcept;
  void attach(exec::RenderEngine &engine, const exec::Pass &source);
  void bindGraph(exec::RenderEngine &engine);
  void unbindGraph() noexcept;
  void addPanel(std::unique_ptr<UiComponent> panel);
  [[nodiscard]] auto viewportAcceptsInput() const -> bool;
  void profile(uint64_t frame, exec::ProfileReport report);
  void prepare(exec::RenderEngine &engine);
  void prepare(uint32_t frameIndex, VkDescriptorSet viewportTexture);
  void recordReadback(VkCommandBuffer commandBuffer);
  void render(VkCommandBuffer commandBuffer);

private:
  void create();
  void destroy() noexcept;

  // dependencies
  const core::Instance &instance_;
  const core::Device &device_;
  pipe::PipelineCache &pipeline_cache_;
  const scene::ResourceTree &resources_;
  const util::FileSystem &fs_;
  const util::InputTracer &input_;
  core::Window &window_;
  scene::Scene &scene_;
  scene::Camera &camera_;
  util::Timer &timer_;
  std::optional<std::reference_wrapper<const exec::UiPass>> pass_{};

  // components
  std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context_{
      nullptr, &ImGui::DestroyContext};
  std::vector<uint32_t> vertex_spirv_;
  std::vector<uint32_t> fragment_spirv_;
  std::unique_ptr<TexturePreview> preview_;
  Font font_{};
  SceneEditor scene_editor_;
  std::unique_ptr<ViewportPanel> viewport_panel_;
  std::unique_ptr<ResourcesPanel> resources_panel_;
  std::unique_ptr<ExecGraphPanel> graph_panel_;
  std::unique_ptr<FileSystemPanel> filesystem_panel_;
  std::unique_ptr<CameraPanel> camera_panel_;
  std::unique_ptr<ScenePanel> scene_panel_;
  std::unique_ptr<InspectorPanel> inspector_panel_;
  std::unique_ptr<FPSPanel> fps_panel_;
  std::unique_ptr<ShaderEditor> shader_editor_;
  std::unique_ptr<LoggingPanel> logging_panel_;
  std::vector<std::unique_ptr<UiComponent>> panels_{};

  // state
  uint32_t frames_in_flight_{0};
  LayoutMode layout_mode_{LayoutMode::Standard};
  Theme theme_{};
  ThemeColorSpace theme_color_space_{ThemeColorSpace::Srgb};
  bool viewport_flip_y_{false};
  Selection selection_{};
  VkViewport viewport_{};
  bool viewport_input_blocked_{false};
  bool viewport_focused_{false};
  bool viewport_hovered_{false};
  bool viewport_focus_requested_{false};
  bool platform_initialized_{false};
  VkFormat color_format_{VK_FORMAT_UNDEFINED};
  bool created_{false};
  bool frame_started_{false};
  ImGuiID dockspace_id_{0};
  bool dock_layout_dirty_{false};
  float dpi_scale_{1.0f};
  bool theme_dirty_{true};
  std::vector<std::reference_wrapper<UiComponent>> dock_components_{};
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  std::shared_ptr<const core::Window::EventHandler> platform_events_{};
#endif

  // helpers
  void updateTheme();
  void select(Selection selection);
  void renderFullScreen();
  void renderDockspace();
  void setupDockingLayout();
  void resetDockingLayout() noexcept;
  void renderMainMenu();
  void renderStatusBar();
  void renderWorkspacePanels();
  void renderThemeControls();
};

} // namespace vulkgraph::ui

VULKGRAPH_SNAPSHOT_FIELDS(vulkgraph::ui::UiSnapshot,
                          VULKGRAPH_SNAPSHOT_FIELD(layoutMode),
                          VULKGRAPH_SNAPSHOT_FIELD(viewportFlipY),
                          VULKGRAPH_SNAPSHOT_FIELD(theme),
                          VULKGRAPH_SNAPSHOT_FIELD(font));
