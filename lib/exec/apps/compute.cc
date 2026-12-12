#include "vulkgraph/exec/apps/compute.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::exec {

void ComputeApplication::run() {
  initialize();
  try {
    auto report = engine_.execute();
    if (ctx.engine.profiler.logReport) {
      report.log();
    }
    afterExecute(report);
  } catch (...) {
    engine_.device().waitIdle();
    throw;
  }
}

void ComputeApplication::benchmark(uint32_t warmupRuns, uint32_t measuredRuns) {
  initialize();
  try {
    auto report = engine_.benchmark(warmupRuns, measuredRuns);
    if (ctx.engine.profiler.logReport) {
      report.log();
    }
    afterExecute(report);
  } catch (...) {
    engine_.device().waitIdle();
    throw;
  }
}

void ComputeApplication::initialize() {
  configure();
  if (!ctx.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid compute app config");
  }

  asset_system_ = std::make_unique<util::AssetSystem>();
  asset_system_->update(ctx.asset);
  timer_ = std::make_unique<util::Timer>();
  engine_.update(ctx.engine);
  createResources();
  buildGraph();
  engine_.create();
}

auto ComputeApplication::assetSystem() -> util::AssetSystem & {
  if (!asset_system_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeApplication::assetSystem() requested before initialization");
  }
  return *asset_system_;
}

auto ComputeApplication::assetSystem() const -> const util::AssetSystem & {
  if (!asset_system_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeApplication::assetSystem() requested before initialization");
  }
  return *asset_system_;
}

auto ComputeApplication::engine() -> ComputeEngine & { return engine_; }

auto ComputeApplication::engine() const -> const ComputeEngine & {
  return engine_;
}

auto ComputeApplication::timer() -> util::Timer & {
  if (!timer_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeApplication::timer() requested before initialization");
  }
  return *timer_;
}

auto ComputeApplication::timer() const -> const util::Timer & {
  if (!timer_) {
    VULKGRAPH_EXEC_ERROR(
        "ComputeApplication::timer() requested before initialization");
  }
  return *timer_;
}

} // namespace vulkgraph::exec
