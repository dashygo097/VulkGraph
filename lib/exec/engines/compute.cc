#include "vulkgraph/exec/engines/compute.hh"
#include "vulkgraph/logger.hh"
#include <vector>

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

  profiler_ = std::make_unique<Profiler>(*device_, *command_pool_);
  profiler_->update(desc.profiler);

  executor_ =
      std::make_unique<Executor>(*device_, *command_pool_, desc.framesInFlight);

  timer_ = std::make_unique<util::Timer>();

  graph_ = std::make_unique<Graph>(*executor_, *device_, *command_pool_,
                                   *pipeline_cache_);
}

void ComputeEngine::create() {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be updated before create");
  }

  graph_->create();
}

void ComputeEngine::submit() {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be updated before submit");
  }

  executor_->clearProfiler();
  executor_->waitForFrame();
  executor_->beginRecording();

  graph_->record();

  executor_->submit();
}

void ComputeEngine::wait() {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be updated before wait");
  }

  executor_->waitForPendingSubmissions();
}

auto ComputeEngine::execute() -> ProfileReport { return execute(true); }

auto ComputeEngine::benchmark(uint32_t warmupRuns, uint32_t measuredRuns)
    -> ProfileReport {
  if (!graph_ || measuredRuns == 0) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine benchmark requires a created engine and measured runs");
  }

  try {
    for (uint32_t run = 0; run < warmupRuns; ++run) {
      (void)execute(false);
    }

    std::vector<ProfileReport> captures{};
    captures.reserve(measuredRuns);
    for (uint32_t run = 0; run < measuredRuns; ++run) {
      captures.push_back(execute(true));
    }
    return ProfileReport::aggregate(captures);
  } catch (...) {
    device_->waitIdle();
    throw;
  }
}

auto ComputeEngine::execute(bool capture) -> ProfileReport {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR("ComputeEngine must be updated before execute");
  }

  try {
    if (capture) {
      executor_->setProfiler(*profiler_);
    } else {
      executor_->clearProfiler();
    }

    executor_->waitForFrame();
    executor_->beginRecording();
    if (capture) {
      timer_->reset();
      profiler_->beginScope(executor_->commandBuffer(), "compute_graph");
    }
    graph_->record();

    double recordMs = 0.0;
    if (capture) {
      profiler_->endScope(executor_->commandBuffer());
      timer_->sample();
      recordMs = timer_->elapsedMilliseconds();
      timer_->reset();
    }

    executor_->submitAndWait();
    double submitWaitMs = 0.0;

    if (capture) {
      timer_->sample();
      submitWaitMs = timer_->elapsedMilliseconds();
    }

    if (!capture) {
      return {};
    }

    auto report = profiler_->collect();
    report.cpuSamples.push_back(ProfileSample{
        .name = "compute_graph.record",
        .milliseconds = recordMs,
        .minMilliseconds = recordMs,
        .medianMilliseconds = recordMs,
        .maxMilliseconds = recordMs,
    });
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

auto ComputeEngine::instance() -> core::Instance & {
  if (!instance_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::instance() requested before initialization");
  }
  return *instance_;
}

auto ComputeEngine::device() -> core::Device & {
  if (!device_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::device() requested before initialization");
  }
  return *device_;
}

auto ComputeEngine::pipelineCache() -> pipe::PipelineCache & {
  if (!pipeline_cache_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::pipelineCache() requested before initialization");
  }
  return *pipeline_cache_;
}

auto ComputeEngine::commandPool() -> core::CommandPool & {
  if (!command_pool_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::commandPool() requested before initialization");
  }
  return *command_pool_;
}

auto ComputeEngine::executor() -> Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::executor() requested before initialization");
  }
  return *executor_;
}

auto ComputeEngine::graph() -> Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::graph() requested before initialization");
  }
  return *graph_;
}

auto ComputeEngine::profiler() -> Profiler & {
  if (!profiler_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::profiler() requested before initialization");
  }
  return *profiler_;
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

auto ComputeEngine::executor() const -> const Executor & {
  if (!executor_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::executor() requested before initialization");
  }
  return *executor_;
}

auto ComputeEngine::graph() const -> const Graph & {
  if (!graph_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::graph() requested before initialization");
  }
  return *graph_;
}

auto ComputeEngine::profiler() const -> const Profiler & {
  if (!profiler_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeEngine::profiler() requested before initialization");
  }
  return *profiler_;
}

} // namespace vulkgraph::exec
