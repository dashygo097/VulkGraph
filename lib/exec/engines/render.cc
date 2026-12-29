#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/ui/ui.hh"

namespace vulkgraph::exec {

RenderEngine::RenderEngine(core::Window &window) noexcept : window_(window) {}

RenderEngine::~RenderEngine() {
  if (device_) {
    device_->waitIdle();
  }
}

void RenderEngine::create() {
  if (created_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine is already created");
  }
  auto &renderGraph = graph();
  const auto presentPass = presentation();
  if (!presentPass) {
    VULKGRAPH_EXEC_ERROR(
        "Connect a pass to the swapchain before creating the render engine");
  }
  if (ui_ && !presentPass->get().capability<UiPass>()) {
    VULKGRAPH_EXEC_ERROR("The attached UI requires a UI presentation pass");
  }

  renderGraph.create();
  if (ui_) {
    try {
      ui_->get().bindGraph(renderGraph, presentPass->get());
    } catch (...) {
      renderGraph.destroy();
      throw;
    }
  }
  presenter_ = presentPass->get().capability<PresentCapability>();
  created_ = true;
}

void RenderEngine::attach(ui::UI &ui) {
  if (created_ || ui_ || presentation()) {
    VULKGRAPH_EXEC_ERROR("Attach UI before configuring swapchain presentation");
  }
  ui_ = ui;
}

void RenderEngine::update(const RenderEngineDesc &desc) {
  if (instance_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine has already been initialized");
  }

  if (!desc.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid render engine config");
  }

  instance_ = std::make_unique<core::Instance>();
  instance_->update(desc.instance);

  surface_ = std::make_unique<core::Surface>(*instance_, window_);

  device_ = std::make_unique<core::Device>(*instance_, *surface_);
  device_->update(desc.device);

  if (!device_->enablePresent()) {
    VULKGRAPH_EXEC_ERROR("render engine requires present queue to be {}",
                         device_->ignorePresent() ? "supported and enabled"
                                                  : "enabled");
  }

  pipeline_cache_ = std::make_unique<pipe::PipelineCache>(*device_);
  pipeline_cache_->create();

  swapchain_ = std::make_unique<core::Swapchain>(*surface_, *device_);
  auto swapchainDesc = desc.swapchain;

  if (swapchainDesc.extent.width == 0 || swapchainDesc.extent.height == 0) {
    swapchainDesc.extent = {window_.width(), window_.height()};
  }

  swapchain_->update(swapchainDesc);

  (void)window_.consumeFramebufferResized();

  command_pool_ = std::make_unique<core::CommandPool>(*device_);
  command_pool_->update(desc.commandPool);

  for (uint32_t slot = 0; slot < desc.framesInFlight; ++slot) {
    auto profiler = std::make_unique<Profiler>(*device_, *command_pool_);
    profiler->update(desc.profiler);
    profilers_.push_back(std::move(profiler));
  }

  executor_ =
      std::make_unique<Executor>(*device_, *command_pool_, desc.framesInFlight);
  executor_->setProfiler(profiler());

  resources_ = std::make_unique<scene::ResourceTree>(*device_, *command_pool_,
                                                     desc.framesInFlight);
  scene_.emplace(*resources_);

  graph_ = std::make_unique<Graph>(*executor_, *device_, *command_pool_);

  submitted_timings_.resize(desc.framesInFlight);
}

void RenderEngine::present(const Pass &source) {
  auto &renderGraph = graph();
  auto presentPass = presentation();

  if (!presentPass && ui_) {
    auto &pass = renderGraph.addPass<UiPass>("ui", *device_, *swapchain_,
                                             ui_->get(), *executor_);
    pass.update();
    presentPass = pass;
  } else if (!presentPass) {
    auto &pass = renderGraph.addPass<PresentPass>(
        "present", *executor_, *device_, *pipeline_cache_, *swapchain_);
    pass.update({});
    presentPass = pass;
  }

  renderGraph.sample(presentPass->get(), source, 0, 0);
}

auto RenderEngine::presentation()
    -> std::optional<std::reference_wrapper<Pass>> {
  std::optional<std::reference_wrapper<Pass>> presentPass;
  for (const auto entry : graph().passes()) {
    if (!entry.get().capability<PresentCapability>()) {
      continue;
    }
    if (presentPass) {
      VULKGRAPH_EXEC_ERROR("The swapchain requires a single presentation pass");
    }
    presentPass = entry;
  }

  return presentPass;
}

auto RenderEngine::beginFrame(uint64_t frame) -> bool {
  if (!created_ || record_timer_) {
    VULKGRAPH_EXEC_ERROR(
        "Begin a frame on a created render engine with no active frame");
  }

  if (window_.consumeFramebufferResized()) {
    resize();
  }

  if (window_.shouldClose()) {
    return false;
  }

  const auto result = presenter_->get().acquire();
  switch (result) {
  case VK_SUCCESS:
  case VK_SUBOPTIMAL_KHR:
    break;
  case VK_NOT_READY:
  case VK_TIMEOUT:
    return false;
  case VK_ERROR_OUT_OF_DATE_KHR:
    resize();
    return false;
  case VK_ERROR_SURFACE_LOST_KHR:
    VULKGRAPH_EXEC_ERROR("The render window surface was lost");
  default:
    VULKGRAPH_EXEC_ERROR("Swapchain acquire failed: {}",
                         static_cast<int>(result));
  }

  acquired_suboptimal_ = result == VK_SUBOPTIMAL_KHR;
  profiler_slot_ = executor_->frameSlot();
  completed_profile_ = profiler().collect();
  executor_->setProfiler(profiler());
  executor_->beginRecording();
  frame_number_ = frame ? frame : frame_number_ + 1;

  const auto [submittedFrame, recordMs] = submitted_timings_[profiler_slot_];
  completed_frame_ = submittedFrame;

  if (submittedFrame) {
    completed_profile_.cpuSamples.push_back(
        {.name = "Record", .milliseconds = recordMs});
    if (profiler().logReport()) {
      for (const auto &sample : completed_profile_.gpuSamples) {
        VULKGRAPH_EXEC_TRACE("GPU {}: {:.6f} ms", sample.name,
                             sample.milliseconds);
      }
    }
  }

  record_timer_.emplace();
  return true;
}

void RenderEngine::endFrame() {
  if (!record_timer_) {
    VULKGRAPH_EXEC_ERROR("Begin a render engine frame before ending it");
  }

  profiler().beginScope(executor_->commandBuffer(), "render_graph");
  graph_->record();
  profiler().endScope(executor_->commandBuffer());

  record_timer_->sample();
  const double milliseconds = record_timer_->elapsedMilliseconds();

  const auto result = presenter_->get().present();
  submitted_timings_[profiler_slot_] = {frame_number_, milliseconds};
  record_timer_.reset();

  switch (result) {
  case VK_SUCCESS:
    if (acquired_suboptimal_) {
      resize();
    }
    return;
  case VK_NOT_READY:
  case VK_TIMEOUT:
    return;
  case VK_ERROR_OUT_OF_DATE_KHR:
  case VK_SUBOPTIMAL_KHR:
    resize();
    return;
  case VK_ERROR_SURFACE_LOST_KHR:
    VULKGRAPH_EXEC_ERROR("The render window surface was lost");
  default:
    VULKGRAPH_EXEC_ERROR("Swapchain presentation failed: {}",
                         static_cast<int>(result));
  }
}

void RenderEngine::resize() {
  window_.waitUntilDrawable();

  (void)window_.consumeFramebufferResized();

  if (window_.shouldClose()) {
    return;
  }

  device_->waitIdle();

  swapchain_->recreate({window_.width(), window_.height()});

  graph_->resize(swapchain_->extent2D());
}

void RenderEngine::waitIdle() const {
  if (device_) {
    device_->waitIdle();
  }
}

auto RenderEngine::instance() -> core::Instance & {
  if (!instance_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::instance() requested before update");
  }
  return *instance_;
}

auto RenderEngine::surface() -> core::Surface & {
  if (!surface_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::surface() requested before update");
  }
  return *surface_;
}

auto RenderEngine::device() -> core::Device & {
  if (!device_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::device() requested before update");
  }
  return *device_;
}

auto RenderEngine::pipelineCache() -> pipe::PipelineCache & {
  if (!pipeline_cache_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderEngine::pipelineCache() requested before update");
  }
  return *pipeline_cache_;
}

auto RenderEngine::swapchain() -> core::Swapchain & {
  if (!swapchain_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::swapchain() requested before update");
  }
  return *swapchain_;
}

auto RenderEngine::commandPool() -> core::CommandPool & {
  if (!command_pool_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::commandPool() requested before update");
  }
  return *command_pool_;
}

auto RenderEngine::scene() -> scene::Scene & {
  if (!scene_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::scene() requested before update");
  }
  return *scene_;
}

auto RenderEngine::resources() -> scene::ResourceTree & {
  if (!resources_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::resources() requested before update");
  }
  return *resources_;
}

auto RenderEngine::executor() -> Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::executor() requested before update");
  }
  return *executor_;
}

auto RenderEngine::profiler() -> Profiler & {
  if (profilers_.empty()) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::profiler() requested before update");
  }
  return *profilers_[profiler_slot_];
}

auto RenderEngine::graph() -> Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::graph() requested before update");
  }
  return *graph_;
}

auto RenderEngine::instance() const -> const core::Instance & {
  if (!instance_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::instance() requested before update");
  }
  return *instance_;
}

auto RenderEngine::surface() const -> const core::Surface & {
  if (!surface_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::surface() requested before update");
  }
  return *surface_;
}

auto RenderEngine::device() const -> const core::Device & {
  if (!device_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::device() requested before update");
  }
  return *device_;
}

auto RenderEngine::swapchain() const -> const core::Swapchain & {
  if (!swapchain_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::swapchain() requested before update");
  }
  return *swapchain_;
}

auto RenderEngine::commandPool() const -> const core::CommandPool & {
  if (!command_pool_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::commandPool() requested before update");
  }
  return *command_pool_;
}

auto RenderEngine::scene() const -> const scene::Scene & {
  if (!scene_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::scene() requested before update");
  }
  return *scene_;
}

auto RenderEngine::resources() const -> const scene::ResourceTree & {
  if (!resources_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::resources() requested before update");
  }
  return *resources_;
}

auto RenderEngine::executor() const -> const Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::executor() requested before update");
  }
  return *executor_;
}

auto RenderEngine::profiler() const -> const Profiler & {
  if (profilers_.empty()) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::profiler() requested before update");
  }
  return *profilers_[profiler_slot_];
}

auto RenderEngine::graph() const -> const Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::graph() requested before update");
  }
  return *graph_;
}

} // namespace vulkgraph::exec
