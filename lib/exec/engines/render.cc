#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/time/timer.hh"
#include <functional>
#include <string_view>

namespace vulkgraph::exec {
namespace {

template <typename T>
auto component(const std::unique_ptr<T> &object, std::string_view name) -> T & {
  if (!object) {
    VULKGRAPH_EXEC_ERROR("RenderEngine::{} requires update", name);
  }
  return *object;
}

} // namespace

RenderEngine::RenderEngine(
    std::optional<std::reference_wrapper<core::Window>> window) noexcept
    : window_(window) {}

RenderEngine::~RenderEngine() { waitIdle(); }

void RenderEngine::update(const RenderEngineDesc &desc) {
  if (instance_ || !desc.isValid() || (window_ && !desc.swapchain.isValid())) {
    VULKGRAPH_EXEC_ERROR(
        "RenderEngine requires an initial, valid configuration");
  }

  auto instanceDesc = desc.instance;
  instanceDesc.presentation = window_.has_value();
  instance_ = std::make_unique<core::Instance>();
  instance_->update(instanceDesc);

  if (window_) {
    surface_ = std::make_unique<core::Surface>(*instance_, window_->get());
  }
  device_ = surface_ ? std::make_unique<core::Device>(*instance_, *surface_)
                     : std::make_unique<core::Device>(*instance_);
  device_->update(desc.device);

  if (window_) {
    if (!device_->enablePresent()) {
      VULKGRAPH_EXEC_ERROR("Windowed rendering requires a presentation queue");
    }

    auto &window = window_->get();
    auto swapchainDesc = desc.swapchain;
    if (swapchainDesc.extent.width == 0 || swapchainDesc.extent.height == 0) {
      swapchainDesc.extent = {window.width(), window.height()};
    }
    swapchain_ = std::make_unique<core::Swapchain>(*surface_, *device_);
    swapchain_->update(swapchainDesc);
    (void)window.consumeFramebufferResized();
  }

  pipeline_cache_ = std::make_unique<pipe::PipelineCache>(*device_);
  pipeline_cache_->create();

  command_pool_ = std::make_unique<core::CommandPool>(*device_);
  command_pool_->update(desc.commandPool);
  resources_ = std::make_unique<scene::ResourceTree>(*device_, *command_pool_);
  scene_ = std::make_unique<scene::Scene>(*resources_);
  descriptor_pool_ = std::make_unique<pipe::DescriptorPool>(*device_);
  submitted_frames_.resize(window_ ? desc.framesInFlight : 1);

  for (uint32_t slot = 0; slot < framesInFlight(); ++slot) {
    auto profiler = std::make_unique<Profiler>(*device_, *command_pool_);
    profiler->update(desc.profiler);
    profilers_.push_back(std::move(profiler));
  }
  graph_ = std::make_unique<Graph>();
}

void RenderEngine::create(VkExtent2D extent) {
  if (!graph_ || !commands_.empty()) {
    VULKGRAPH_EXEC_ERROR("Create the render engine once after update");
  }

  if (swapchain_) {
    extent = swapchain_->extent2D();
  }

  if (extent.width == 0 || extent.height == 0) {
    VULKGRAPH_EXEC_ERROR("RenderEngine requires a nonzero framebuffer extent");
  }

  auto commands = command_pool_->allocate(framesInFlight());
  graph_->create(command_pool_->queueFlags());
  try {
    graph_->resize(extent);
    std::vector<std::reference_wrapper<pipe::DescriptorSets>> requests;
    for (Pass &pass : graph_->executionOrder()) {
      if (const auto sets = pass.resource<pipe::DescriptorSets>()) {
        requests.push_back(*sets);
      }
    }
    std::vector<VkCommandBuffer> handles;
    handles.reserve(commands.size());
    for (const auto &buffer : commands) {
      handles.push_back(buffer.buffer());
    }
    descriptor_pool_->allocate(requests, handles);
  } catch (...) {
    graph_->destroy();
    throw;
  }
  commands_ = std::move(commands);
}

void RenderEngine::present(const Pass &source) {
  if (!swapchain_ || !graph_ || !commands_.empty()) {
    VULKGRAPH_EXEC_ERROR("Select the presentation source after windowed update "
                         "and before create");
  }

  graph_
      ->addPass<PresentPass>("present", *device_, *pipeline_cache_, *swapchain_,
                             source)
      .update({});
}

auto RenderEngine::descriptor(const Pass &pass, uint32_t set) const
    -> VkDescriptorSet {
  if (!frame_active_) {
    VULKGRAPH_EXEC_ERROR("Render descriptors require an active frame");
  }
  const auto sets = pass.resource<const pipe::DescriptorSets>();
  if (!sets) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' has no descriptor sets", pass.name());
  }
  return sets->get().at(set, commands_[frame_slot_].buffer()).set();
}

auto RenderEngine::beginFrame(uint64_t frame) -> bool {
  if (commands_.empty() || frame_active_ ||
      (swapchain_ && swapchain_->acquired())) {
    VULKGRAPH_EXEC_ERROR(
        "Begin a frame on a created render engine with no active frame");
  }

  if (swapchain_) {
    auto &window = window_->get();
    if (window.consumeFramebufferResized() ||
        presentation_result_ == VK_ERROR_OUT_OF_DATE_KHR ||
        presentation_result_ == VK_SUBOPTIMAL_KHR) {
      resize(presentation_result_ == VK_ERROR_OUT_OF_DATE_KHR);
      presentation_result_ = VK_SUCCESS;
    }
    if (window.shouldClose()) {
      return false;
    }
    const auto result = swapchain_->acquire(commands_[frame_slot_]);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
      presentation_result_ = result;
      return false;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
      return false;
    }
    completed_profile_ = profilers_[frame_slot_]->collect();
    completed_frame_ = submitted_frames_[frame_slot_];
  }

  frame_number_ = frame ? frame : frame_number_ + 1;
  frame_active_ = true;
  return true;
}

void RenderEngine::endFrame() {
  if (!frame_active_) {
    VULKGRAPH_EXEC_ERROR("Begin a render engine frame before ending it");
  }

  auto &buffer = commands_[frame_slot_];
  buffer.reset();
  buffer.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  const auto commands = buffer.buffer();
  auto &profile = *profilers_[frame_slot_];
  profile.beginCapture(commands);
  profile.beginScope(commands, std::nullopt);

  for (const Pass &pass : std::as_const(*graph_).executionOrder()) {
    profile.beginScope(commands, std::string_view{pass.name()});
    graph_->record(commands, pass);
    profile.endScope(commands);
  }

  profile.endScope(commands);
  profile.endCapture();
  buffer.end();
  frame_active_ = false;

  if (swapchain_) {
    presentation_result_ = swapchain_->present(buffer);
    submitted_frames_[frame_slot_] = frame_number_;
    frame_slot_ = (frame_slot_ + 1) % framesInFlight();
  } else {
    buffer.submitAndWait();
    completed_profile_ = profile.collect();
    completed_frame_ = frame_number_;
  }
}

void RenderEngine::resize(bool force) {
  auto &window = window_->get();
  window.waitUntilDrawable();
  (void)window.consumeFramebufferResized();
  if (window.shouldClose()) {
    return;
  }

  const auto previous = swapchain_->extent2D();
  const auto format = swapchain_->format();
  swapchain_->resize({window.width(), window.height()}, force);
  const auto extent = swapchain_->extent2D();

  if (previous.width != extent.width || previous.height != extent.height ||
      format != swapchain_->format()) {
    util::Timer timer;
    graph_->resize(extent);
    timer.sample();
    VULKGRAPH_EXEC_DEBUG("Graph resize to {}x{} took {:.2f} ms", extent.width,
                         extent.height, timer.elapsedMilliseconds());
  }
}

void RenderEngine::waitIdle() const {
  if (device_) {
    device_->waitIdle();
  }
}

auto RenderEngine::instance() const -> const core::Instance & {
  return component(instance_, "instance");
}

auto RenderEngine::device() const -> const core::Device & {
  return component(device_, "device");
}

auto RenderEngine::swapchain() const -> const core::Swapchain & {
  return component(swapchain_, "swapchain");
}

auto RenderEngine::commandPool() const -> const core::CommandPool & {
  return component(command_pool_, "commandPool");
}

auto RenderEngine::scene() -> scene::Scene & {
  return component(scene_, "scene");
}

auto RenderEngine::scene() const -> const scene::Scene & {
  return component(scene_, "scene");
}

auto RenderEngine::resources() -> scene::ResourceTree & {
  return component(resources_, "resources");
}

auto RenderEngine::resources() const -> const scene::ResourceTree & {
  return component(resources_, "resources");
}

auto RenderEngine::pipelineCache() -> pipe::PipelineCache & {
  return component(pipeline_cache_, "pipelineCache");
}

auto RenderEngine::graph() -> Graph & { return component(graph_, "graph"); }

auto RenderEngine::graph() const -> const Graph & {
  return component(graph_, "graph");
}

auto RenderEngine::pipelineCache() const -> const pipe::PipelineCache & {
  return component(pipeline_cache_, "pipelineCache");
}

} // namespace vulkgraph::exec
