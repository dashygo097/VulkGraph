#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <vulkan/vulkan.h>

namespace vulkgraph::exec {

struct ProfilerDesc {
  bool enableGpuTimestamps{false};
  uint32_t maxScopes{64};
  bool logReport{true};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return maxScopes > 0 &&
           maxScopes <= std::numeric_limits<uint32_t>::max() / 2;
  }
};

struct ProfileSample {
  std::string name{};
  double milliseconds{0.0};
  double minMilliseconds{0.0};
  double medianMilliseconds{0.0};
  double maxMilliseconds{0.0};
  uint32_t captureCount{1};
};

struct ProfileReport {
  bool gpuTimestampsEnabled{false};
  std::optional<double> gpuBatchMilliseconds{};
  std::vector<ProfileSample> gpuSamples{};
  std::vector<ProfileSample> cpuSamples{};

  [[nodiscard]] auto empty() const noexcept -> bool {
    return !gpuBatchMilliseconds && gpuSamples.empty() && cpuSamples.empty();
  }

  [[nodiscard]] static auto aggregate(
      const std::vector<std::reference_wrapper<const ProfileReport>> &reports)
      -> ProfileReport;
  void log() const;
};

struct ProfileScope;

class Profiler {
public:
  explicit Profiler(const core::Device &device,
                    const core::CommandPool &commandPool) noexcept;
  ~Profiler();

  Profiler(const Profiler &) = delete;
  auto operator=(const Profiler &) -> Profiler & = delete;

  void update(const ProfilerDesc &desc);

  void beginCapture(VkCommandBuffer commandBuffer);
  void endCapture();

  void
  beginScope(VkCommandBuffer commandBuffer,
             std::optional<std::string_view> name,
             VkPipelineStageFlagBits stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
  void endScope(
      VkCommandBuffer commandBuffer,
      VkPipelineStageFlagBits stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);

  [[nodiscard]] auto collect() -> ProfileReport;
  [[nodiscard]] auto enabled() const noexcept -> bool {
    return query_pool_ != VK_NULL_HANDLE;
  }
  [[nodiscard]] auto logReport() const noexcept -> bool {
    return desc_.logReport;
  }

private:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  ProfilerDesc desc_{};
  VkQueryPool query_pool_{VK_NULL_HANDLE};
  util::Timer timer_{};

  // states
  std::vector<ProfileScope> scopes_;
  std::vector<size_t> scope_stack_{};
  uint32_t next_query_{0};
  uint32_t timestamp_valid_bits_{0};
  float timestamp_period_{0.0F};
  bool active_{false};
  std::optional<double> record_ms_{};

  // helpers
  [[nodiscard]] auto queryCount() const noexcept -> uint32_t;
  [[nodiscard]] auto timestampDelta(uint64_t begin, uint64_t end) const
      -> uint64_t;
};

} // namespace vulkgraph::exec
