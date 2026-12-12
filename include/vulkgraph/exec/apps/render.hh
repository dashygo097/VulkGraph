#pragma once

#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/ui/theme.hh"
#include "vulkgraph/ui/ui.hh"
#include "vulkgraph/util/asset.hh"
#include "vulkgraph/util/input_tracer.hh"
#include "vulkgraph/util/snapshot.hh"
#include "vulkgraph/util/timer.hh"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace vulkgraph::exec {

struct RenderAppDesc {
  util::AssetDesc asset{};
  core::WindowDesc window{};
  RenderEngineDesc engine{};
  scene::CameraDesc camera{};
  std::optional<ui::UiDesc> ui{};

  [[nodiscard]] static auto
  windowed(std::string appName, std::string windowTitle, uint32_t width = 1200,
           uint32_t height = 900, uint32_t framesInFlight = 2)
      -> RenderAppDesc {
    RenderAppDesc desc{};
    desc.engine.instance.name = std::move(appName);
    desc.window.title = std::move(windowTitle);
    desc.window.width = width;
    desc.window.height = height;
    desc.engine.framesInFlight = framesInFlight;
    return desc;
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return asset.isValid() && window.isValid() && engine.isValid() &&
           camera.isValid() && (!ui || ui->isValid());
  }
};

struct RenderAppSnapshot : util::Snapshot {
  core::WindowSnapshot window{};
  scene::CameraSnapshot camera{};
  std::optional<ui::UiSnapshot> ui{};

private:
  [[nodiscard]] auto toToml() const -> toml::table override;
  [[nodiscard]] auto fromToml(const toml::table &data) -> bool override;
};

class RenderApplication {
public:
  explicit RenderApplication() = default;
  virtual ~RenderApplication();

  RenderApplication(const RenderApplication &) = delete;
  auto operator=(const RenderApplication &) -> RenderApplication & = delete;

  void run();
  [[nodiscard]] auto snapshot() const -> RenderAppSnapshot;
  [[nodiscard]] auto hasUI() const noexcept -> bool;

protected:
  RenderAppDesc ctx{};

  [[nodiscard]] auto assetSystem() -> util::AssetSystem &;
  [[nodiscard]] auto assetSystem() const -> const util::AssetSystem &;
  [[nodiscard]] auto engine() -> RenderEngine &;
  [[nodiscard]] auto engine() const -> const RenderEngine &;
  [[nodiscard]] auto window() noexcept -> core::Window &;
  [[nodiscard]] auto window() const noexcept -> const core::Window &;
  [[nodiscard]] auto inputTracer() -> util::InputTracer &;
  [[nodiscard]] auto inputTracer() const -> const util::InputTracer &;
  [[nodiscard]] auto camera() -> scene::Camera &;
  [[nodiscard]] auto camera() const -> const scene::Camera &;
  [[nodiscard]] auto timer() -> util::Timer &;
  [[nodiscard]] auto timer() const -> const util::Timer &;
  [[nodiscard]] auto ui() -> ui::UI &;
  [[nodiscard]] auto ui() const -> const ui::UI &;

  [[nodiscard]] auto resolve(std::string_view path) const
      -> std::filesystem::path {
    return assetSystem().resolve(path);
  }

  virtual void configure() {}
  virtual void onDraw() {}
  virtual void createResources() {}
  virtual void buildGraph() = 0;
  void present(const Pass &source);
  [[nodiscard]] virtual auto shouldClose() const -> bool { return false; }

  [[nodiscard]] virtual auto snapshotPath() const -> std::filesystem::path {
    return "snapshot.toml";
  }

private:
  // components
  std::unique_ptr<util::AssetSystem> asset_system_{};
  core::Window window_{};
  std::unique_ptr<RenderEngine> engine_{};
  std::unique_ptr<util::InputTracer> input_tracer_{};
  std::unique_ptr<util::Timer> timer_{};
  std::unique_ptr<scene::Camera> camera_{};
  std::unique_ptr<ui::UI> ui_{};
  std::optional<std::reference_wrapper<const Pass>> presentation_source_{};

  // helpers
  void initVulkan();

  void mainLoop();
  void drawFrame();
  void createGraph();
  void recreateSwapchain();
  void handlePresentationResult(VkResult result);

  [[nodiscard]] auto loadSnapshot() const -> std::optional<RenderAppSnapshot>;
};

inline auto RenderAppSnapshot::fromToml(const toml::table &data) -> bool {
  auto next = *this;
  const auto readValue = [](toml::node_view<const toml::node> node,
                            auto &field) -> bool {
    if (!node) {
      return true;
    }
    using Value = std::remove_reference_t<decltype(field)>;
    if constexpr (std::is_same_v<Value, bool>) {
      if (!node.is_boolean()) {
        return false;
      }
    } else if constexpr (std::is_integral_v<Value>) {
      if (!node.is_integer()) {
        return false;
      }
    }
    const auto value = node.value<Value>();
    if (!value) {
      return false;
    }
    field = *value;
    return true;
  };
  const auto readVector = [](toml::node_view<const toml::node> node,
                             glm::vec3 &field) -> bool {
    if (!node) {
      return true;
    }
    const auto *array = node.as_array();
    if (!array || array->size() != 3) {
      return false;
    }
    const auto x = (*array)[0].value<float>();
    const auto y = (*array)[1].value<float>();
    const auto z = (*array)[2].value<float>();
    if (!x || !y || !z) {
      return false;
    }
    field = glm::vec3{*x, *y, *z};
    return true;
  };

  const auto windowData = data["window"];
  const auto cameraData = data["camera"];
  if ((windowData && !windowData.is_table()) ||
      (cameraData && !cameraData.is_table())) {
    return false;
  }
  if (!readValue(windowData["width"], next.window.width) ||
      !readValue(windowData["height"], next.window.height)) {
    return false;
  }

  auto &pose = next.camera;
  if (!readValue(cameraData["locked"], pose.locked) ||
      !readValue(cameraData["movementSpeed"], pose.movementSpeed) ||
      !readValue(cameraData["mouseSensitivity"], pose.mouseSensitivity) ||
      !readValue(cameraData["fov"], pose.fov) ||
      !readValue(cameraData["aspectRatio"], pose.aspectRatio) ||
      !readValue(cameraData["nearPlane"], pose.nearPlane) ||
      !readValue(cameraData["farPlane"], pose.farPlane) ||
      !readVector(cameraData["pos"], pose.pos) ||
      !readVector(cameraData["worldUp"], pose.worldUp) ||
      !readValue(cameraData["yaw"], pose.yaw) ||
      !readValue(cameraData["pitch"], pose.pitch)) {
    return false;
  }

  if (const auto uiData = data["ui"]) {
    const auto themeData = uiData["theme"];
    if (!uiData.is_table() || (themeData && !themeData.is_table())) {
      return false;
    }

    auto state = next.ui.value_or(ui::UiSnapshot{});
    auto mode = static_cast<int64_t>(state.layoutMode);
    if (!readValue(uiData["layoutMode"], mode) ||
        (mode != ui::LayoutMode::Standard &&
         mode != ui::LayoutMode::FullScreen) ||
        !readValue(uiData["viewportFlipY"], state.viewportFlipY)) {
      return false;
    }
    state.layoutMode = static_cast<ui::LayoutMode>(mode);

    auto &theme = state.theme;
    auto accent = static_cast<uint8_t>(theme.accent);
    auto density = static_cast<uint8_t>(theme.density);
    if (!readValue(themeData["accent"], accent) ||
        !readValue(themeData["rounding"], theme.rounding) ||
        !readValue(themeData["alpha"], theme.alpha) ||
        !readValue(themeData["dark"], theme.dark) ||
        !readValue(themeData["density"], density) ||
        !readValue(themeData["scale"], theme.scale) ||
        !readValue(themeData["textScale"], theme.textScale) ||
        !readValue(themeData["controlBorders"], theme.controlBorders)) {
      return false;
    }
    theme.accent = static_cast<ui::ThemeAccent>(accent);
    theme.density = static_cast<ui::ThemeDensity>(density);
    next.ui = state;
  }

  if (!next.window.isValid() || !pose.isValid() ||
      (next.ui && !next.ui->isValid())) {
    return false;
  }
  *this = next;
  return true;
}

inline auto RenderAppSnapshot::toToml() const -> toml::table {
  const auto vector = [](const glm::vec3 &value) -> toml::array {
    return toml::array{value.x, value.y, value.z};
  };
  toml::table data{
      {"window",
       toml::table{{"width", window.width}, {"height", window.height}}},
      {"camera",
       toml::table{
           {"locked", camera.locked},
           {"movementSpeed", camera.movementSpeed},
           {"mouseSensitivity", camera.mouseSensitivity},
           {"fov", camera.fov},
           {"aspectRatio", camera.aspectRatio},
           {"nearPlane", camera.nearPlane},
           {"farPlane", camera.farPlane},
           {"pos", vector(camera.pos)},
           {"worldUp", vector(camera.worldUp)},
           {"yaw", camera.yaw},
           {"pitch", camera.pitch},
       }},
  };

  if (ui) {
    const auto &theme = ui->theme;
    data.insert("ui", toml::table{
                          {"layoutMode", static_cast<int64_t>(ui->layoutMode)},
                          {"viewportFlipY", ui->viewportFlipY},
                          {"theme",
                           toml::table{
                               {"accent", static_cast<int64_t>(theme.accent)},
                               {"rounding", theme.rounding},
                               {"alpha", theme.alpha},
                               {"dark", theme.dark},
                               {"density", static_cast<int64_t>(theme.density)},
                               {"scale", theme.scale},
                               {"textScale", theme.textScale},
                               {"controlBorders", theme.controlBorders},
                           }},
                      });
  }
  return data;
}

} // namespace vulkgraph::exec
