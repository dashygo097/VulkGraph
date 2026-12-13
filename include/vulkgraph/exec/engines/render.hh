#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/core/surface.hh"
#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/scene/scene.hh"
#include <cstdint>
#include <memory>
#include <vector>

namespace vulkgraph::exec {

struct RenderEngineDesc {
  core::InstanceDesc instance{};
  core::DeviceDesc device{};
  core::SwapchainDesc swapchain{};
  core::CommandPoolDesc commandPool{};
  ProfilerDesc profiler{.enableGpuTimestamps = true};
  uint32_t framesInFlight{2};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return instance.isValid() && device.isValid() && swapchain.isValid() &&
           commandPool.isValid() && profiler.isValid() && framesInFlight > 0;
  }
};

class RenderEngine {
public:
  explicit RenderEngine(core::Window &window) noexcept;
  ~RenderEngine();

  RenderEngine(const RenderEngine &) = delete;
  auto operator=(const RenderEngine &) -> RenderEngine & = delete;

  void update(const RenderEngineDesc &desc);
  void rebuildGraph();
  void create();
  void record();
  [[nodiscard]] auto acquire() -> VkResult;
  [[nodiscard]] auto present() -> VkResult;
  [[nodiscard]] auto resize() -> bool;
  void waitIdle() const;

  [[nodiscard]] auto completedProfile() const noexcept
      -> const ProfileReport & {
    return completed_profile_;
  }

  [[nodiscard]] auto instance() -> core::Instance &;
  [[nodiscard]] auto surface() -> core::Surface &;
  [[nodiscard]] auto device() -> core::Device &;
  [[nodiscard]] auto swapchain() -> core::Swapchain &;
  [[nodiscard]] auto commandPool() -> core::CommandPool &;
  [[nodiscard]] auto scene() -> scene::Scene &;
  [[nodiscard]] auto executor() -> Executor &;
  [[nodiscard]] auto presentation() -> Presentation &;
  [[nodiscard]] auto profiler() -> Profiler &;
  [[nodiscard]] auto graph() -> Graph &;

  [[nodiscard]] auto instance() const -> const core::Instance &;
  [[nodiscard]] auto surface() const -> const core::Surface &;
  [[nodiscard]] auto device() const -> const core::Device &;
  [[nodiscard]] auto swapchain() const -> const core::Swapchain &;
  [[nodiscard]] auto commandPool() const -> const core::CommandPool &;
  [[nodiscard]] auto scene() const -> const scene::Scene &;
  [[nodiscard]] auto executor() const -> const Executor &;
  [[nodiscard]] auto presentation() const -> const Presentation &;
  [[nodiscard]] auto profiler() const -> const Profiler &;
  [[nodiscard]] auto graph() const -> const Graph &;

private:
  // dependencies
  core::Window &window_;

  // components
  std::unique_ptr<core::Instance> instance_{};
  std::unique_ptr<core::Surface> surface_{};
  std::unique_ptr<core::Device> device_{};
  std::unique_ptr<core::Swapchain> swapchain_{};
  std::unique_ptr<core::CommandPool> command_pool_{};
  std::unique_ptr<scene::Scene> scene_{};
  std::vector<std::unique_ptr<Profiler>> profilers_{};
  uint32_t profiler_slot_{0};
  ProfileReport completed_profile_{};
  std::unique_ptr<Executor> executor_{};
  std::unique_ptr<Presentation> presentation_{};
  std::unique_ptr<Graph> graph_{};
};

} // namespace vulkgraph::exec
