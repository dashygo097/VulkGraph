#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/core/surface.hh"
#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/core/window.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/scene/scene.hh"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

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
    return instance.isValid() && device.isValid() && commandPool.isValid() &&
           commandPool.queueRole == core::CommandQueueRole::Graphics &&
           profiler.isValid() && framesInFlight > 0;
  }
};

class RenderEngine {
public:
  explicit RenderEngine(
      std::optional<std::reference_wrapper<core::Window>> window = {}) noexcept;
  ~RenderEngine();

  RenderEngine(const RenderEngine &) = delete;
  auto operator=(const RenderEngine &) -> RenderEngine & = delete;

  void create(VkExtent2D extent = {});
  void update(const RenderEngineDesc &desc);
  void present(const Pass &source);
  [[nodiscard]] auto beginFrame(uint64_t frame = 0) -> bool;
  void endFrame();
  void waitIdle() const;

  [[nodiscard]] auto descriptor(const Pass &pass, uint32_t set) const
      -> VkDescriptorSet;

  [[nodiscard]] auto frameSlot() const noexcept -> uint32_t {
    return frame_slot_;
  }
  [[nodiscard]] auto framesInFlight() const noexcept -> uint32_t {
    return static_cast<uint32_t>(submitted_frames_.size());
  }

  [[nodiscard]] auto completedProfile() const noexcept
      -> const ProfileReport & {
    return completed_profile_;
  }

  [[nodiscard]] auto completedFrame() const noexcept -> uint64_t {
    return completed_frame_;
  }

  [[nodiscard]] auto pipelineCache() -> pipe::PipelineCache &;
  [[nodiscard]] auto scene() -> scene::Scene &;
  [[nodiscard]] auto resources() -> scene::ResourceTree &;
  [[nodiscard]] auto graph() -> Graph &;

  [[nodiscard]] auto pipelineCache() const -> const pipe::PipelineCache &;
  [[nodiscard]] auto instance() const -> const core::Instance &;
  [[nodiscard]] auto device() const -> const core::Device &;
  [[nodiscard]] auto swapchain() const -> const core::Swapchain &;
  [[nodiscard]] auto commandPool() const -> const core::CommandPool &;
  [[nodiscard]] auto scene() const -> const scene::Scene &;
  [[nodiscard]] auto resources() const -> const scene::ResourceTree &;
  [[nodiscard]] auto graph() const -> const Graph &;

private:
  // dependencies
  std::optional<std::reference_wrapper<core::Window>> window_{};

  // components
  std::unique_ptr<core::Instance> instance_{};
  std::unique_ptr<core::Surface> surface_{};
  std::unique_ptr<core::Device> device_{};
  std::unique_ptr<pipe::PipelineCache> pipeline_cache_{};
  std::unique_ptr<core::Swapchain> swapchain_{};
  std::unique_ptr<core::CommandPool> command_pool_{};
  std::unique_ptr<scene::ResourceTree> resources_{};
  std::unique_ptr<scene::Scene> scene_{};
  std::unique_ptr<pipe::DescriptorPool> descriptor_pool_{};
  std::unique_ptr<Graph> graph_{};
  std::vector<core::CommandBuffer> commands_{};
  std::vector<std::unique_ptr<Profiler>> profilers_{};

  // states
  std::vector<uint64_t> submitted_frames_{};
  ProfileReport completed_profile_{};
  uint32_t frame_slot_{0};
  uint64_t frame_number_{0};
  uint64_t completed_frame_{0};
  VkResult presentation_result_{VK_SUCCESS};
  bool frame_active_{false};

  // helpers
  void resize(bool force);
};

} // namespace vulkgraph::exec
