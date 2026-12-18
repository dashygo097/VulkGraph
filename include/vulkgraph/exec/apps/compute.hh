#pragma once

#include "vulkgraph/exec/engines/compute.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/asset.hh"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

namespace vulkgraph::exec {

struct ComputeAppDesc {
  util::AssetDesc asset{};
  ComputeEngineDesc engine{};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return asset.isValid() && engine.isValid();
  }
};

class ComputeApplication {
public:
  ComputeApplication() = default;
  virtual ~ComputeApplication() = default;

  ComputeApplication(const ComputeApplication &) = delete;
  auto operator=(const ComputeApplication &) -> ComputeApplication & = delete;

  void run();
  void benchmark(uint32_t warmupRuns, uint32_t measuredRuns);

protected:
  ComputeAppDesc ctx{};

  [[nodiscard]] auto engine() -> ComputeEngine &;
  [[nodiscard]] auto engine() const -> const ComputeEngine &;
  [[nodiscard]] auto assetSystem() -> util::AssetSystem &;
  [[nodiscard]] auto assetSystem() const -> const util::AssetSystem &;
  [[nodiscard]] auto timer() -> util::Timer &;
  [[nodiscard]] auto timer() const -> const util::Timer &;
  [[nodiscard]] auto resolve(std::string_view path) const
      -> std::filesystem::path {
    return assetSystem().resolve(path);
  }

  virtual void configure() {}
  virtual void createResources() {}
  virtual void buildGraph() = 0;
  virtual void afterExecute(const ProfileReport &) {}

private:
  // components
  std::unique_ptr<util::AssetSystem> asset_system_{};
  std::unique_ptr<util::Timer> timer_{};
  ComputeEngine engine_{};

  void initialize();
};

} // namespace vulkgraph::exec
