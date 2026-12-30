#include "vulkgraph/exec/engines/compute.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::exec {

ComputeEngine::~ComputeEngine() {
  if (device_) {
    device_->waitIdle();
  }
}

void ComputeEngine::update(const ComputeEngineDesc &desc) {
  if (instance_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine has already been initialized");
  }

  if (!desc.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid compute engine config");
  }

  instance_ = std::make_unique<core::Instance>();
  instance_->update(desc.instance);

  device_ = std::make_unique<core::Device>(*instance_);
  device_->update(desc.device);

  pipeline_cache_ = std::make_unique<pipe::PipelineCache>(*device_);
  pipeline_cache_->create();

  command_pool_ = std::make_unique<core::CommandPool>(*device_);
  command_pool_->update(desc.commandPool);

  descriptor_pool_ = std::make_unique<pipe::DescriptorPool>(*device_);
  timer_ = std::make_unique<util::Timer>();

  profiler_ = std::make_unique<Profiler>(*device_, *command_pool_);
  profiler_->update(desc.profiler);
  graph_ = std::make_unique<Graph>();
}

void ComputeEngine::create() {
  if (!graph_ || commands_) {
    VULKGRAPH_EXEC_ERROR("Create the compute engine once after update");
  }

  auto commands =
      std::make_unique<core::CommandBuffer>(command_pool_->allocate());
  graph_->create(command_pool_->queueFlags());
  try {
    std::vector<std::reference_wrapper<pipe::DescriptorSets>> requests;
    for (Pass &pass : graph_->executionOrder()) {
      if (const auto sets = pass.resource<pipe::DescriptorSets>()) {
        requests.push_back(*sets);
      }
    }
    descriptor_pool_->allocate(requests, {commands->buffer()});
  } catch (...) {
    graph_->destroy();
    throw;
  }
  commands_ = std::move(commands);
}

void ComputeEngine::submit() {
  if (!commands_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be created before submit");
  }

  record(false);
  commands_->submit();
}

void ComputeEngine::wait() {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be updated before wait");
  }
  if (commands_) {
    if (const auto result = commands_->wait(); result != VK_SUCCESS) {
      VULKGRAPH_EXEC_ERROR("Compute submission wait failed: {}",
                           static_cast<int>(result));
    }
  }
}

void ComputeEngine::record(bool capture) {
  commands_->reset();
  commands_->begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  const auto commands = commands_->buffer();
  if (capture) {
    profiler_->beginCapture(commands);
    profiler_->beginScope(commands, std::nullopt);
  }
  for (const Pass &pass : std::as_const(*graph_).executionOrder()) {
    if (capture) {
      profiler_->beginScope(commands, std::string_view{pass.name()});
    }
    graph_->record(commands, pass);
    if (capture) {
      profiler_->endScope(commands);
    }
  }
  if (capture) {
    profiler_->endScope(commands);
    profiler_->endCapture();
  }
  commands_->end();
}

auto ComputeEngine::benchmark(uint32_t warmupRuns, uint32_t measuredRuns)
    -> ProfileReport {
  if (!commands_ || measuredRuns == 0) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine benchmark requires a created engine and measured runs");
  }

  for (uint32_t run = 0; run < warmupRuns; ++run) {
    (void)execute(false);
  }

  std::vector<ProfileReport> captures{};
  captures.reserve(measuredRuns);
  for (uint32_t run = 0; run < measuredRuns; ++run) {
    captures.push_back(execute(true));
  }
  return ProfileReport::aggregate({captures.cbegin(), captures.cend()});
}

auto ComputeEngine::execute(bool capture) -> ProfileReport {
  if (!commands_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be created before execute");
  }

  try {
    record(capture);
    if (capture) {
      timer_->reset();
    }
    commands_->submitAndWait();
    double submitWaitMs = 0.0;

    if (capture) {
      timer_->sample();
      submitWaitMs = timer_->elapsedMilliseconds();
    }

    if (!capture) {
      return {};
    }

    auto report = profiler_->collect();
    report.cpuSamples.front().name = "compute_graph.record";
    report.cpuSamples.push_back(ProfileSample{
        .name = "compute_graph.submit_wait",
        .milliseconds = submitWaitMs,
        .minMilliseconds = submitWaitMs,
        .medianMilliseconds = submitWaitMs,
        .maxMilliseconds = submitWaitMs,
    });
    return report;
  } catch (...) {
    device_->waitIdle();
    throw;
  }
}

auto ComputeEngine::pipelineCache() -> pipe::PipelineCache & {
  if (!pipeline_cache_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::pipelineCache() requested before initialization");
  }
  return *pipeline_cache_;
}

auto ComputeEngine::graph() -> Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::graph() requested before initialization");
  }
  return *graph_;
}

auto ComputeEngine::instance() const -> const core::Instance & {
  if (!instance_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::instance() requested before initialization");
  }
  return *instance_;
}

auto ComputeEngine::device() const -> const core::Device & {
  if (!device_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::device() requested before initialization");
  }
  return *device_;
}

auto ComputeEngine::commandPool() const -> const core::CommandPool & {
  if (!command_pool_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::commandPool() requested before initialization");
  }
  return *command_pool_;
}

auto ComputeEngine::graph() const -> const Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::graph() requested before initialization");
  }
  return *graph_;
}

} // namespace vulkgraph::exec
