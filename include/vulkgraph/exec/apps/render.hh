#pragma once

#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/ui/theme.hh"
#include "vulkgraph/ui/ui.hh"
#include "vulkgraph/util/input/input_tracer.hh"
#include "vulkgraph/util/io/asset.hh"
#include "vulkgraph/util/serialization/snapshot.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

struct RenderAppSnapshot : util::Snapshot<RenderAppSnapshot> {
  core::WindowSnapshot window{};
  scene::CameraSnapshot camera{};
  std::optional<ui::UiSnapshot> ui{};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return window.isValid() && camera.isValid() && (!ui || ui->isValid());
  }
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

  // helpers
  void initVulkan();
  void mainLoop();

  [[nodiscard]] auto loadSnapshot() const -> std::optional<RenderAppSnapshot>;
};

} // namespace vulkgraph::exec

VULKGRAPH_SNAPSHOT_FIELDS(vulkgraph::exec::RenderAppSnapshot,
                          VULKGRAPH_SNAPSHOT_FIELD(window),
                          VULKGRAPH_SNAPSHOT_FIELD(camera),
                          VULKGRAPH_SNAPSHOT_FIELD(ui));
