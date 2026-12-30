#pragma once

#include "vulkgraph/exec/engines/compute.hh"
#include "vulkgraph/util/io/filesystem.hh"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

namespace vulkgraph::exec {

struct ComputeAppDesc {
  util::FileSystemDesc fs{};
  ComputeEngineDesc engine{};
  std::filesystem::path cacheDirectory{".cache"};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return fs.isValid() && engine.isValid();
  }
};

class ComputeApplication {
public:
  explicit ComputeApplication();
  virtual ~ComputeApplication() = default;

  ComputeApplication(const ComputeApplication &) = delete;
  auto operator=(const ComputeApplication &) -> ComputeApplication & = delete;

  void run();
  void benchmark(uint32_t warmupRuns, uint32_t measuredRuns);

protected:
  ComputeAppDesc ctx{};

  [[nodiscard]] auto fs() -> util::FileSystem &;
  [[nodiscard]] auto engine() -> ComputeEngine &;
  [[nodiscard]] auto timer() -> util::Timer &;

  [[nodiscard]] auto fs() const -> const util::FileSystem &;
  [[nodiscard]] auto engine() const -> const ComputeEngine &;
  [[nodiscard]] auto timer() const -> const util::Timer &;

  [[nodiscard]] auto resolve(std::string_view path) const
      -> std::filesystem::path {
    return fs().resolve(path);
  }

  virtual void configure() {}
  virtual void createResources() {}
  virtual void buildGraph() = 0;
  virtual void afterExecute(const ProfileReport &) {}

private:
  // components
  std::unique_ptr<util::FileSystem> fs_{};
  std::unique_ptr<util::Timer> timer_{};
  std::unique_ptr<ComputeEngine> engine_{};

  // helpers
  void initialize();
  void savePipelineCache();
};

} // namespace vulkgraph::exec
