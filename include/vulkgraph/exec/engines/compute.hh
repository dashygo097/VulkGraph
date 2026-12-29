#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cstdint>
#include <memory>

namespace vulkgraph::exec {

struct ComputeEngineDesc {
  core::InstanceDesc instance{.presentation = false};
  core::DeviceDesc device{};
  core::CommandPoolDesc commandPool{core::CommandQueueRole::Compute};
  ProfilerDesc profiler{};

  uint32_t framesInFlight{1};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return instance.isValid() && !instance.presentation && device.isValid() &&
           commandPool.isValid() &&
           commandPool.queueRole == core::CommandQueueRole::Compute &&
           profiler.isValid() && framesInFlight > 0;
  }
};

class ComputeEngine {
public:
  explicit ComputeEngine() = default;
  ~ComputeEngine();

  ComputeEngine(const ComputeEngine &) = delete;
  auto operator=(const ComputeEngine &) -> ComputeEngine & = delete;

  void update(const ComputeEngineDesc &desc);
  void create();
  void submit();
  void wait();
  [[nodiscard]] auto execute() -> ProfileReport;
  [[nodiscard]] auto benchmark(uint32_t warmupRuns, uint32_t measuredRuns)
      -> ProfileReport;

  [[nodiscard]] auto instance() -> core::Instance &;
  [[nodiscard]] auto device() -> core::Device &;
  [[nodiscard]] auto pipelineCache() -> pipe::PipelineCache &;
  [[nodiscard]] auto commandPool() -> core::CommandPool &;
  [[nodiscard]] auto executor() -> Executor &;
  [[nodiscard]] auto graph() -> Graph &;
  [[nodiscard]] auto profiler() -> Profiler &;

  [[nodiscard]] auto instance() const -> const core::Instance &;
  [[nodiscard]] auto device() const -> const core::Device &;
  [[nodiscard]] auto commandPool() const -> const core::CommandPool &;
  [[nodiscard]] auto executor() const -> const Executor &;
  [[nodiscard]] auto graph() const -> const Graph &;
  [[nodiscard]] auto profiler() const -> const Profiler &;

private:
  // components
  std::unique_ptr<core::Instance> instance_{};
  std::unique_ptr<core::Device> device_{};
  std::unique_ptr<pipe::PipelineCache> pipeline_cache_{};
  std::unique_ptr<core::CommandPool> command_pool_{};
  std::unique_ptr<Profiler> profiler_{};
  std::unique_ptr<Executor> executor_{};
  std::unique_ptr<Graph> graph_{};
  std::unique_ptr<util::Timer> timer_{};

  // helpers
  [[nodiscard]] auto execute(bool capture) -> ProfileReport;
};

} // namespace vulkgraph::exec
