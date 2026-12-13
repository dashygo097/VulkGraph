#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::exec {

RenderEngine::RenderEngine(core::Window &window) noexcept : window_(window) {}

RenderEngine::~RenderEngine() {
  if (device_) {
    device_->waitIdle();
  }
}

void RenderEngine::update(const RenderEngineDesc &desc) {
  if (instance_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine has already been initialized");
  }
  if (!desc.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid render engine config");
  }

  auto instanceDesc = desc.instance;
  instanceDesc.presentation = true;
  instance_ = std::make_unique<core::Instance>();
  instance_->update(instanceDesc);

  surface_ = std::make_unique<core::Surface>(*instance_, window_);
  device_ = std::make_unique<core::Device>(*instance_, *surface_);
  device_->update(desc.device);
  if (!device_->supportsGraphics() || !device_->supportsPresent()) {
    VULKGRAPH_EXEC_ERROR(
        "render engine requires graphics and present queue support");
  }

  swapchain_ = std::make_unique<core::Swapchain>(*surface_, *device_);
  auto swapchainDesc = desc.swapchain;
  if (swapchainDesc.extent.width == 0 || swapchainDesc.extent.height == 0) {
    swapchainDesc.extent = {window_.width(), window_.height()};
  }
  swapchain_->update(swapchainDesc);
  (void)window_.consumeFramebufferResized();

  auto commandPoolDesc = desc.commandPool;
  commandPoolDesc.queueRole = core::CommandQueueRole::Graphics;
  command_pool_ = std::make_unique<core::CommandPool>(*device_);
  command_pool_->update(commandPoolDesc);

  for (uint32_t slot = 0; slot < desc.framesInFlight; ++slot) {
    profilers_.push_back(
        std::make_unique<Profiler>(*device_, *command_pool_, desc.profiler));
  }
  executor_ =
      std::make_unique<Executor>(*device_, *command_pool_, desc.framesInFlight);
  presentation_ = std::make_unique<Presentation>(*executor_, *swapchain_);
  executor_->setProfiler(profiler());
  scene_ = std::make_unique<scene::Scene>(*device_, *command_pool_,
                                          executor_->framesInFlight());
  graph_ = std::make_unique<Graph>(*executor_, swapchain_->extent2D());
}

void RenderEngine::rebuildGraph() {
  if (!executor_ || !swapchain_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderEngine must be updated before rebuilding graph");
  }
  graph_ = std::make_unique<Graph>(*executor_, swapchain_->extent2D());
}

void RenderEngine::create() {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine must be updated before create");
  }
  graph_->create();
}

void RenderEngine::record() {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine must be updated before record");
  }
  profiler().beginScope(executor_->commandBuffer(), "render_graph");
  graph_->record();
  profiler().endScope(executor_->commandBuffer());
}

auto RenderEngine::acquire() -> VkResult {
  if (!presentation_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine must be updated before acquire");
  }
  profiler_slot_ = executor_->frameSlot();
  executor_->waitForFrame();
  completed_profile_ = profiler().collect();
  executor_->setProfiler(profiler());
  return presentation_->acquire();
}

auto RenderEngine::present() -> VkResult {
  if (!presentation_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine must be updated before present");
  }
  return presentation_->present();
}

auto RenderEngine::resize() -> bool {
  if (!swapchain_ || !presentation_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine must be updated before resize");
  }
  device_->waitIdle();
  window_.waitUntilDrawable();
  (void)window_.consumeFramebufferResized();
  if (window_.shouldClose()) {
    return false;
  }

  const auto previousFormat = swapchain_->format();
  swapchain_->recreate({window_.width(), window_.height()});
  presentation_->update();
  if (swapchain_->format() == previousFormat) {
    if (graph_) {
      graph_->resize(swapchain_->extent2D());
    }
    return false;
  }
  return true;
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

auto RenderEngine::executor() -> Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::executor() requested before update");
  }
  return *executor_;
}

auto RenderEngine::presentation() -> Presentation & {
  if (!presentation_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderEngine::presentation() requested before update");
  }
  return *presentation_;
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

auto RenderEngine::executor() const -> const Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::executor() requested before update");
  }
  return *executor_;
}

auto RenderEngine::presentation() const -> const Presentation & {
  if (!presentation_) {
    VULKGRAPH_EXEC_ERROR(
        "RenderEngine::presentation() requested before update");
  }
  return *presentation_;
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
