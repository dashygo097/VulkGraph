#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/ui/ui.hh"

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
  executor_->setProfiler(profiler());

  presentation_ = std::make_unique<Presentation>(*executor_, *swapchain_);

  resources_ = std::make_unique<scene::ResourceTree>(*device_, *command_pool_,
                                                     desc.framesInFlight);
  scene_.emplace(*resources_);

  graph_ = std::make_unique<Graph>(*executor_);
  graph_->resize(swapchain_->extent2D());

  submitted_timings_.resize(desc.framesInFlight);
}

void RenderEngine::output(const Pass &source) {
  if (created_ || output_source_) {
    VULKGRAPH_EXEC_ERROR("Set the render engine output once, before create");
  }
  const auto producer = graph().getPass<Pass>(source.name());
  if (!producer || &producer->get() != &source ||
      !source.capability<RenderTargetCapability>()) {
    VULKGRAPH_EXEC_ERROR(
        "Presentation source '{}' must be a render target in the graph",
        source.name());
  }
  output_source_ = source;
}

void RenderEngine::create(
    std::optional<std::reference_wrapper<ui::UI>> editor) {
  auto &renderGraph = graph();
  if (created_) {
    VULKGRAPH_EXEC_ERROR("RenderEngine is already created");
  }
  if (!output_source_) {
    VULKGRAPH_EXEC_ERROR("Select a render engine output before create");
  }
  if (output_pass_) {
    if (editor.has_value() != editor_.has_value() ||
        (editor && &editor->get() != &editor_->get())) {
      VULKGRAPH_EXEC_ERROR("The render engine output is already configured");
    }
  } else {
    editor_ = editor;
    Pass &output = editor_ ? static_cast<Pass &>(renderGraph.ui(
                                 "ui", {}, *presentation_, editor_->get()))
                           : renderGraph.present("present", {}, *presentation_);
    renderGraph.sample(output, output_source_->get(), 0, 0);
    output_pass_ = output;
  }

  renderGraph.create();
  try {
    if (editor_) {
      editor_->get().bindGraph(renderGraph, output_source_->get(),
                               output_pass_->get());
    }
  } catch (...) {
    renderGraph.destroy();
    throw;
  }
  created_ = true;
}

auto RenderEngine::beginFrame(
    uint64_t frame, std::optional<std::reference_wrapper<scene::Camera>> camera)
    -> bool {
  if (!created_ || frame_start_) {
    VULKGRAPH_EXEC_ERROR(
        "Begin a frame on a created render engine with no active frame");
  }
  if (window_.consumeFramebufferResized()) {
    resize();
  }
  if (window_.shouldClose()) {
    return false;
  }

  profiler_slot_ = executor_->frameSlot();
  executor_->waitForFrame();
  completed_profile_ = profiler().collect();
  executor_->setProfiler(profiler());
  const auto result = presentation_->acquire();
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
  frame_number_ = frame ? frame : frame_number_ + 1;
  const auto [submittedFrame, recordMs] = submitted_timings_[profiler_slot_];
  if (submittedFrame) {
    completed_profile_.cpuSamples.push_back(
        {.name = "Record", .milliseconds = recordMs});
    if (profiler().logReport()) {
      for (const auto &sample : completed_profile_.gpuSamples) {
        VULKGRAPH_EXEC_TRACE("GPU {}: {:.6f} ms", sample.name,
                             sample.milliseconds);
      }
    }
    if (editor_) {
      editor_->get().profile(submittedFrame, completed_profile_);
    }
  }

  frame_start_ = std::chrono::steady_clock::now();
  const auto extent = swapchain_->extent2D();
  const float outputRatio = static_cast<float>(extent.width) / extent.height;
  const auto constraint =
      camera ? camera->get().constrainedAspect(outputRatio) : std::nullopt;
  float viewportRatio = outputRatio;
  if (editor_) {
    auto &editor = editor_->get();
    editor.viewportAspect(constraint.value_or(0.0f));
    static_cast<UiPass &>(output_pass_->get()).prepare();
    const auto &viewport = editor.viewport();
    viewportRatio =
        viewport.height > 0.0f ? viewport.width / viewport.height : 0.0f;
  }
  if (camera) {
    if (const float ratio = constraint.value_or(viewportRatio); ratio > 0.0f) {
      camera->get().aspect(ratio);
    }
    if (!editor_ || editor_->get().viewportAcceptsInput()) {
      camera->get().track();
    }
  }
  return true;
}

void RenderEngine::endFrame() {
  if (!frame_start_) {
    VULKGRAPH_EXEC_ERROR("Begin a render engine frame before ending it");
  }
  profiler().beginScope(executor_->commandBuffer(), "render_graph");
  graph_->record();
  profiler().endScope(executor_->commandBuffer());
  const double milliseconds =
      std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - *frame_start_)
          .count();

  const auto result = presentation_->present();
  submitted_timings_[profiler_slot_] = {frame_number_, milliseconds};
  frame_start_.reset();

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
  presentation_->update();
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
