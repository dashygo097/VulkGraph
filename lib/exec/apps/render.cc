#include "vulkgraph/exec/apps/render.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/logger.hh"
#include <chrono>

namespace vulkgraph::exec {

RenderApplication::~RenderApplication() {
  if (ui_) {
    ui_->unbindGraph();
  }
}

auto RenderApplication::hasUI() const noexcept -> bool {
  return static_cast<bool>(ui_);
}

auto RenderApplication::assetSystem() -> util::AssetSystem & {
  if (!asset_system_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::assetSystem() requested before initialization");
  }
  return *asset_system_;
}

auto RenderApplication::assetSystem() const -> const util::AssetSystem & {
  if (!asset_system_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderApplication::assetSystem() requested before initialization");
  }
  return *asset_system_;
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

  // asset
  asset_system_ = std::make_unique<util::AssetSystem>();
  asset_system_->update(ctx.asset);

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

  submitted_timings_.resize(engine_->executor().framesInFlight());

  const auto extent = engine_->swapchain().extent2D();

  const float outputRatio = static_cast<float>(extent.width) / extent.height;
  camera_->aspect(
      camera_->constrainedAspect(outputRatio).value_or(outputRatio));

  // user resources
  createResources();

  if (ctx.ui) {
    ui_ = std::make_unique<ui::UI>(
        window_, engine().instance(), engine().device(), engine().scene(),
        *asset_system_, *camera_, *input_tracer_, *timer_);
    ui_->update(*ctx.ui);
    if (saved && saved->ui) {
      ui_->restore(*saved->ui);
    }
  }
  createGraph();
}

void RenderApplication::present(const Pass &source) {
  if (presentation_source_) {
    VULKGRAPH_EXEC_ERROR("A presentation source is already selected");
  }
  const auto producer = engine().graph().getPass<Pass>(source.name());
  if (!producer || &producer->get() != &source ||
      !source.capability<RenderTargetCapability>()) {
    VULKGRAPH_EXEC_ERROR(
        "Presentation source '{}' must be a render target in the graph",
        source.name());
  }
  presentation_source_ = std::cref(source);
}

void RenderApplication::createGraph() {
  presentation_source_.reset();
  buildGraph();
  if (!presentation_source_) {
    VULKGRAPH_EXEC_ERROR("RenderApplication requires a presentation source");
  }
  const auto &source = presentation_source_->get();

  Pass &output = ui_ ? static_cast<Pass &>(engine().graph().ui(
                           "ui", {}, engine_->presentation(), *ui_))
                     : static_cast<Pass &>(engine().graph().present(
                           "present", {}, engine_->presentation()));
  engine().graph().sample(output, source, 0, 0);
  engine_->create();
  if (ui_) {
    ui_->bindGraph(engine().graph(), source, output);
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

    if (window_.consumeFramebufferResized()) {
      recreateSwapchain();
      if (window_.shouldClose()) {
        break;
      }
    }

    timer_->update();
    drawFrame();

    timer_->endFrame();
  }

  engine_->waitIdle();
}

void RenderApplication::drawFrame() {
  const auto acquired = engine_->acquire();
  if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
    handlePresentationResult(acquired);
    return;
  }

  auto &[submittedFrame, recordMs] =
      submitted_timings_[engine_->executor().frameSlot()];
  if (submittedFrame != 0) {
    const auto &completed = engine_->completedProfile();
    if (ctx.engine.profiler.logReport) {
      for (const auto &sample : completed.gpuSamples) {
        VULKGRAPH_EXEC_TRACE("GPU {}: {:.6f} ms", sample.name,
                             sample.milliseconds);
      }
    }
    if (ui_) {
      auto report = completed;
      report.cpuSamples.push_back({.name = "Record", .milliseconds = recordMs});
      ui_->profile(submittedFrame, std::move(report));
    }
  }

  const auto cpuStart = std::chrono::steady_clock::now();
  const auto extent = engine_->swapchain().extent2D();
  const float outputRatio = static_cast<float>(extent.width) / extent.height;
  const auto constraint = camera_->constrainedAspect(outputRatio);
  float viewportRatio = outputRatio;
  if (ui_) {
    ui_->viewportAspect(constraint.value_or(0.0f));
    engine().graph().getPass<UiPass>("ui")->get().prepare();
    const auto &viewport = ui_->viewport();
    viewportRatio =
        viewport.height > 0.0f ? viewport.width / viewport.height : 0.0f;
  }
  if (const float ratio = constraint.value_or(viewportRatio); ratio > 0.0f) {
    camera_->aspect(ratio);
  }
  if (!ui_ || ui_->viewportAcceptsInput()) {
    camera_->track();
  }
  onDraw();
  engine_->record();
  const auto cpuEnd = std::chrono::steady_clock::now();

  const auto presented = engine_->present();
  submittedFrame = timer_->frameCount() + 1;
  recordMs =
      std::chrono::duration<double, std::milli>(cpuEnd - cpuStart).count();
  handlePresentationResult(presented);
}

void RenderApplication::handlePresentationResult(VkResult result) {
  switch (result) {
  case VK_SUCCESS:
  case VK_NOT_READY:
  case VK_TIMEOUT:
    break;
  case VK_ERROR_OUT_OF_DATE_KHR:
  case VK_SUBOPTIMAL_KHR:
    recreateSwapchain();
    break;
  case VK_ERROR_SURFACE_LOST_KHR:
    VULKGRAPH_EXEC_ERROR("The render window surface was lost");
  default:
    VULKGRAPH_EXEC_ERROR("Swapchain operation failed: {}",
                         static_cast<int>(result));
  }
}

void RenderApplication::recreateSwapchain() {
  if (!engine_->resize()) {
    return;
  }

  if (ui_) {
    ui_->unbindGraph();
  }
  presentation_source_.reset();
  engine_->rebuildGraph();
  createGraph();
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
    saved.ui = ui::UiSnapshot{ctx.ui->layoutMode, theme.snapshot(),
                              ctx.ui->viewportFlipY};
  }
  if (!saved.load(path)) {
    return std::nullopt;
  }
  return saved;
}

} // namespace vulkgraph::exec
