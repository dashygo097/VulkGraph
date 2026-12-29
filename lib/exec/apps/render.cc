#include "vulkgraph/exec/apps/render.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"

namespace vulkgraph::exec {

RenderApplication::~RenderApplication() {
  if (ui_) {
    ui_->unbindGraph();
  }
}

auto RenderApplication::hasUI() const noexcept -> bool {
  return static_cast<bool>(ui_);
}

auto RenderApplication::fs() -> util::FileSystem & {
  if (!fs_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::fs() requested before initialization");
  }

  return *fs_;
}

auto RenderApplication::fs() const -> const util::FileSystem & {
  if (!fs_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::fs() requested before initialization");
  }

  return *fs_;
}

auto RenderApplication::engine() -> RenderEngine & {
  if (!engine_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::engine() requested before initialization");
  }

  return *engine_;
}

auto RenderApplication::engine() const -> const RenderEngine & {
  if (!engine_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::engine() requested before initialization");
  }

  return *engine_;
}

auto RenderApplication::window() noexcept -> core::Window & { return window_; }

auto RenderApplication::window() const noexcept -> const core::Window & {
  return window_;
}

auto RenderApplication::inputTracer() -> util::InputTracer & {
  if (!input_tracer_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::inputTracer() requested before initialization");
  }

  return *input_tracer_;
}

auto RenderApplication::inputTracer() const -> const util::InputTracer & {
  if (!input_tracer_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::inputTracer() requested before initialization");
  }

  return *input_tracer_;
}

auto RenderApplication::camera() -> scene::Camera & {
  if (!camera_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::camera() requested before initialization");
  }

  return *camera_;
}

auto RenderApplication::camera() const -> const scene::Camera & {
  if (!camera_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::camera() requested before initialization");
  }

  return *camera_;
}

auto RenderApplication::timer() -> util::Timer & {
  if (!timer_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::timer() requested before initialization");
  }

  return *timer_;
}

auto RenderApplication::timer() const -> const util::Timer & {
  if (!timer_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::timer() requested before initialization");
  }

  return *timer_;
}

auto RenderApplication::ui() -> ui::UI & {
  if (!ui_) {
    VULKGRAPH_EXEC_ERROR("UI requested before initialization");
  }

  return *ui_;
}

auto RenderApplication::ui() const -> const ui::UI & {
  if (!ui_) {
    VULKGRAPH_EXEC_ERROR("UI requested before initialization");
  }

  return *ui_;
}

void RenderApplication::run() {
  initVulkan();

  try {
    mainLoop();
    if (!ctx.cacheDirectory.empty()) {
      const auto &cache = engine_->pipelineCache();
      const auto savedCache = cache.snapshot();
      if (!savedCache.bytes.empty()) {
        const auto path = fs_->userRoot() / ctx.cacheDirectory /
                          ("vulkgraph-pipelines-" + cache.key() + ".bin");
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error || !util::File::writeBytes(path, savedCache.bytes, error)) {
          VULKGRAPH_EXEC_WARN("Could not save pipeline cache '{}': {}",
                              path.string(), error.message());
        }
      }
    }
    static_cast<void>(snapshot().save(snapshotPath()));
  } catch (...) {
    if (engine_) {
      engine_->waitIdle();
    }
    static_cast<void>(snapshot().save(snapshotPath()));
    throw;
  }
}

void RenderApplication::initVulkan() {
  configure();

  if (!ctx.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid app config");
  }

  // file system
  fs_ = std::make_unique<util::FileSystem>();
  fs_->update(ctx.fs);

  // window
  window_.update(ctx.window);
  window_.waitUntilDrawable();

  // input
  input_tracer_ = std::make_unique<util::InputTracer>(&window_.nativeWindow());
  input_tracer_->installCallbacks();

  // timer and camera
  timer_ = std::make_unique<util::Timer>();

  camera_ = std::make_unique<scene::Camera>(*timer_, *input_tracer_);
  camera_->update(ctx.camera);

  const auto saved = loadSnapshot();
  if (saved) {
    window_.restore(saved->window);
    camera_->restore(saved->camera);
  }

  engine_ = std::make_unique<RenderEngine>(window_);
  engine_->update(ctx.engine);

  if (!ctx.cacheDirectory.empty()) {
    auto &cache = engine_->pipelineCache();
    const auto path = fs_->userRoot() / ctx.cacheDirectory /
                      ("vulkgraph-pipelines-" + cache.key() + ".bin");
    std::error_code error;
    const pipe::PipelineCacheSnapshot savedCache{
        util::File::readBytes(path, error)};
    if (!error && !savedCache.bytes.empty()) {
      cache.restore(savedCache);
    } else if (error && error != std::errc::no_such_file_or_directory) {
      VULKGRAPH_EXEC_WARN("Could not read pipeline cache '{}': {}",
                          path.string(), error.message());
    }
  }

  const auto extent = engine_->swapchain().extent2D();

  const float outputRatio = static_cast<float>(extent.width) / extent.height;
  camera_->aspect(
      camera_->constrainedAspect(outputRatio).value_or(outputRatio));

  // user resources
  createResources();

  if (ctx.ui) {
    ui_ = std::make_unique<ui::UI>(window_, engine_->instance(),
                                   engine_->device(), engine_->pipelineCache(),
                                   engine_->scene(), engine_->resources(), *fs_,
                                   *camera_, *input_tracer_, *timer_);
    ui_->update(*ctx.ui);
    if (saved && saved->ui) {
      ui_->restore(*saved->ui);
    }
  }

  buildGraph();

  if (ui_) {
    auto &graph = engine_->graph();
    auto &pass = graph.ui("ui", {}, engine_->presentation(), *ui_);
    engine_->create(pass);
    ui_->bindGraph(graph, engine_->output(), pass);
    ui_pass_ = pass;
  } else {
    engine_->create();
  }
}

void RenderApplication::mainLoop() {
  timer_->start();

  while (!window_.shouldClose() && !shouldClose()) {
    timer_->beginFrame();
    input_tracer_->beginFrame();

    window_.pollEvents();
    if (window_.shouldClose()) {
      break;
    }

    input_tracer_->update();

    timer_->sample();

    if (engine_->beginFrame(timer_->frameCount() + 1)) {
      const auto extent = engine_->swapchain().extent2D();
      const float outputRatio =
          static_cast<float>(extent.width) / extent.height;
      const auto constraint = camera_->constrainedAspect(outputRatio);

      if (ui_) {
        if (const auto completed = engine_->completedFrame()) {
          ui_->profile(completed, engine_->completedProfile());
        }

        ui_->viewportAspect(constraint.value_or(0.0f));
        const auto frame = engine_->executor().frameSlot();
        const auto &sets = ui_pass_->get().descriptorSets(frame);

        ui_->prepare(frame, sets.front().set());
      }

      if (constraint || !ui_) {
        camera_->aspect(constraint.value_or(outputRatio));
      } else if (const float aspect = ui_->viewportAspect(); aspect > 0.0f) {
        camera_->aspect(aspect);
      }

      if (!ui_ || ui_->viewportAcceptsInput()) {
        camera_->track();
      }

      onDraw();
      engine_->endFrame();
    }

    timer_->endFrame();
  }

  engine_->waitIdle();
}

auto RenderApplication::snapshot() const -> RenderAppSnapshot {
  RenderAppSnapshot saved;
  saved.window = window_.snapshot();

  if (camera_ && camera_->valid()) {
    saved.camera = camera_->snapshot();
  }

  if (ui_) {
    saved.ui = ui().snapshot();
  }

  return saved;
}

auto RenderApplication::loadSnapshot() const
    -> std::optional<RenderAppSnapshot> {
  const auto path = snapshotPath();
  if (!std::filesystem::exists(path)) {
    return std::nullopt;
  }

  auto saved = snapshot();

  if (ctx.ui) {
    ui::Theme theme;
    theme.update(ctx.ui->theme);
    ui::Font font;
    font.update(ctx.ui->font);
    saved.ui = ui::UiSnapshot{.layoutMode = ctx.ui->layoutMode,
                              .theme = theme.snapshot(),
                              .viewportFlipY = ctx.ui->viewportFlipY,
                              .font = font.snapshot()};
  }

  if (!saved.load(path)) {
    VULKGRAPH_EXEC_WARN("Failed to load snapshot: {}", path.string());
    return std::nullopt;
  }

  return saved;
}

} // namespace vulkgraph::exec
