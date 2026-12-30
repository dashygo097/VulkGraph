#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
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

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return instance.isValid() && !instance.presentation && device.isValid() &&
           commandPool.isValid() &&
           commandPool.queueRole == core::CommandQueueRole::Compute &&
           profiler.isValid();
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
  [[nodiscard]] auto execute(bool capture = true) -> ProfileReport;
  [[nodiscard]] auto benchmark(uint32_t warmupRuns, uint32_t measuredRuns)
      -> ProfileReport;

  [[nodiscard]] auto pipelineCache() -> pipe::PipelineCache &;
  [[nodiscard]] auto graph() -> Graph &;

  [[nodiscard]] auto instance() const -> const core::Instance &;
  [[nodiscard]] auto device() const -> const core::Device &;
  [[nodiscard]] auto commandPool() const -> const core::CommandPool &;
  [[nodiscard]] auto graph() const -> const Graph &;

private:
  // components
  std::unique_ptr<core::Instance> instance_{};
  std::unique_ptr<core::Device> device_{};
  std::unique_ptr<pipe::PipelineCache> pipeline_cache_{};
  std::unique_ptr<core::CommandPool> command_pool_{};
  std::unique_ptr<pipe::DescriptorPool> descriptor_pool_{};
  std::unique_ptr<Graph> graph_{};
  std::unique_ptr<core::CommandBuffer> commands_{};
  std::unique_ptr<Profiler> profiler_{};
  std::unique_ptr<util::Timer> timer_{};

  void record(bool capture);
};

} // namespace vulkgraph::exec
