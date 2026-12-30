#include "vulkgraph/exec/apps/compute.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"

namespace vulkgraph::exec {

ComputeApplication::ComputeApplication()
    : fs_(std::make_unique<util::FileSystem>()),
      timer_(std::make_unique<util::Timer>()),
      engine_(std::make_unique<ComputeEngine>()) {}

void ComputeApplication::run() {
  initialize();

  try {
    auto report = engine_->execute();
    if (ctx.engine.profiler.logReport) {
      report.log();
    }
    afterExecute(report);
    savePipelineCache();
  } catch (...) {
    engine_->device().waitIdle();
    throw;
  }
}

void ComputeApplication::benchmark(uint32_t warmupRuns, uint32_t measuredRuns) {
  initialize();

  try {
    auto report = engine_->benchmark(warmupRuns, measuredRuns);
    if (ctx.engine.profiler.logReport) {
      report.log();
    }
    afterExecute(report);
    savePipelineCache();
  } catch (...) {
    engine_->device().waitIdle();
    throw;
  }
}

void ComputeApplication::initialize() {
  configure();

  if (!ctx.isValid()) {
    VULKGRAPH_EXEC_ERROR("invalid compute app config");
  }

  fs_->update(ctx.fs);

  timer_->start();
  engine_->update(ctx.engine);

  if (!ctx.cacheDirectory.empty()) {
    auto &cache = engine_->pipelineCache();
    const auto path = fs_->userRoot() / ctx.cacheDirectory /
                      ("vulkgraph-pipelines-" + cache.key() + ".bin");
    std::error_code error;
    const pipe::PipelineCacheSnapshot savedCache{
        util::File::readBytes(path, error)};
    if (!error && !savedCache.bytes.empty()) {
      cache.restore(savedCache);
    } else if (error && error != std::errc::no_such_file_or_directory) {
      VULKGRAPH_EXEC_WARN("Could not read pipeline cache '{}': {}",
                          path.string(), error.message());
    }
  }

  createResources();

  buildGraph();

  engine_->create();
}

void ComputeApplication::savePipelineCache() {
  if (ctx.cacheDirectory.empty()) {
    return;
  }

  const auto &cache = engine_->pipelineCache();
  const auto savedCache = cache.snapshot();
  if (savedCache.bytes.empty()) {
    return;
  }

  const auto path = fs_->userRoot() / ctx.cacheDirectory /
                    ("vulkgraph-pipelines-" + cache.key() + ".bin");
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  if (error || !util::File::writeBytes(path, savedCache.bytes, error)) {
    VULKGRAPH_EXEC_WARN("Could not save pipeline cache '{}': {}", path.string(),
                        error.message());
  }
}

auto ComputeApplication::fs() -> util::FileSystem & { return *fs_; }

auto ComputeApplication::fs() const -> const util::FileSystem & { return *fs_; }

auto ComputeApplication::engine() -> ComputeEngine & { return *engine_; }

auto ComputeApplication::engine() const -> const ComputeEngine & {
  return *engine_;
}

auto ComputeApplication::timer() -> util::Timer & { return *timer_; }

auto ComputeApplication::timer() const -> const util::Timer & {
  return *timer_;
}

} // namespace vulkgraph::exec
