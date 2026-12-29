#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/core/surface.hh"
#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vulkgraph::ui {
class UI;
} // namespace vulkgraph::ui

namespace vulkgraph::exec {

struct RenderEngineDesc {
  core::InstanceDesc instance{.presentation = true};
  core::DeviceDesc device{};
  core::SwapchainDesc swapchain{};
  core::CommandPoolDesc commandPool{.queueRole =
                                        core::CommandQueueRole::Graphics};
  ProfilerDesc profiler{.enableGpuTimestamps = true};

  uint32_t framesInFlight{2};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return instance.isValid() && instance.presentation && device.isValid() &&
           swapchain.isValid() && commandPool.isValid() &&
           commandPool.queueRole == core::CommandQueueRole::Graphics &&
           profiler.isValid() && framesInFlight > 0;
  }
};

class RenderEngine {
public:
  explicit RenderEngine(core::Window &window) noexcept;
  ~RenderEngine();

  RenderEngine(const RenderEngine &) = delete;
  auto operator=(const RenderEngine &) -> RenderEngine & = delete;

  void create();
  void update(const RenderEngineDesc &desc);
  void attach(ui::UI &ui);
  void present(const Pass &source);
  [[nodiscard]] auto beginFrame(uint64_t frame = 0) -> bool;
  void endFrame();
  void waitIdle() const;

  [[nodiscard]] auto completedProfile() const noexcept
      -> const ProfileReport & {
    return completed_profile_;
  }

  [[nodiscard]] auto completedFrame() const noexcept -> uint64_t {
    return completed_frame_;
  }

  [[nodiscard]] auto instance() -> core::Instance &;
  [[nodiscard]] auto surface() -> core::Surface &;
  [[nodiscard]] auto device() -> core::Device &;
  [[nodiscard]] auto pipelineCache() -> pipe::PipelineCache &;
  [[nodiscard]] auto swapchain() -> core::Swapchain &;
  [[nodiscard]] auto commandPool() -> core::CommandPool &;
  [[nodiscard]] auto scene() -> scene::Scene &;
  [[nodiscard]] auto resources() -> scene::ResourceTree &;
  [[nodiscard]] auto executor() -> Executor &;
  [[nodiscard]] auto profiler() -> Profiler &;
  [[nodiscard]] auto graph() -> Graph &;

  [[nodiscard]] auto instance() const -> const core::Instance &;
  [[nodiscard]] auto surface() const -> const core::Surface &;
  [[nodiscard]] auto device() const -> const core::Device &;
  [[nodiscard]] auto swapchain() const -> const core::Swapchain &;
  [[nodiscard]] auto commandPool() const -> const core::CommandPool &;
  [[nodiscard]] auto scene() const -> const scene::Scene &;
  [[nodiscard]] auto resources() const -> const scene::ResourceTree &;
  [[nodiscard]] auto executor() const -> const Executor &;
  [[nodiscard]] auto profiler() const -> const Profiler &;
  [[nodiscard]] auto graph() const -> const Graph &;

private:
  // dependencies
  core::Window &window_;

  // components
  std::unique_ptr<core::Instance> instance_{};
  std::unique_ptr<core::Surface> surface_{};
  std::unique_ptr<core::Device> device_{};
  std::unique_ptr<pipe::PipelineCache> pipeline_cache_{};
  std::unique_ptr<core::Swapchain> swapchain_{};
  std::unique_ptr<core::CommandPool> command_pool_{};
  std::unique_ptr<scene::ResourceTree> resources_{};
  std::optional<scene::Scene> scene_{};
  std::vector<std::unique_ptr<Profiler>> profilers_{};
  uint32_t profiler_slot_{0};
  ProfileReport completed_profile_{};
  std::unique_ptr<Executor> executor_{};
  std::unique_ptr<Graph> graph_{};

  // states
  std::optional<std::reference_wrapper<ui::UI>> ui_{};
  std::optional<std::reference_wrapper<PresentCapability>> presenter_{};
  std::vector<std::pair<uint64_t, double>> submitted_timings_{};
  std::optional<util::Timer> record_timer_{};
  uint64_t frame_number_{0};
  uint64_t completed_frame_{0};
  bool acquired_suboptimal_{false};
  bool created_{false};

  // helpers
  [[nodiscard]] auto presentation()
      -> std::optional<std::reference_wrapper<Pass>>;
  void resize();
};

} // namespace vulkgraph::exec
