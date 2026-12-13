#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <numeric>
#include <unordered_map>

namespace vulkgraph::exec {

struct ProfileScope {
  std::string name{};
  uint32_t beginQuery{0};
  uint32_t endQuery{0};
};

auto ProfileReport::aggregate(const std::vector<ProfileReport> &reports)
    -> ProfileReport {
  ProfileReport result{};
  auto aggregateSamples =
      [&reports](auto samples) -> std::vector<ProfileSample> {
    std::unordered_map<std::string, std::vector<double>> timings{};
    for (const auto &report : reports) {
      for (const auto &sample : report.*samples) {
        timings[sample.name].push_back(sample.milliseconds);
      }
    }

    std::vector<ProfileSample> aggregated{};
    aggregated.reserve(timings.size());
    for (auto &[name, values] : timings) {
      std::sort(values.begin(), values.end());
      const double sum = std::accumulate(values.begin(), values.end(), 0.0);
      double median = values[values.size() / 2];
      if (values.size() % 2 == 0) {
        median = (values[(values.size() / 2) - 1] + median) * 0.5;
      }
      aggregated.push_back(ProfileSample{
          .name = name,
          .milliseconds = sum / static_cast<double>(values.size()),
          .minMilliseconds = values.front(),
          .medianMilliseconds = median,
          .maxMilliseconds = values.back(),
          .captureCount = static_cast<uint32_t>(values.size()),
      });
    }
    std::sort(
        aggregated.begin(), aggregated.end(),
        [](const ProfileSample &first, const ProfileSample &second) -> bool {
          return first.name < second.name;
        });
    return aggregated;
  };

  for (const auto &report : reports) {
    result.gpuTimestampsEnabled |= report.gpuTimestampsEnabled;
  }
  result.cpuSamples = aggregateSamples(&ProfileReport::cpuSamples);
  result.gpuSamples = aggregateSamples(&ProfileReport::gpuSamples);
  return result;
}

void ProfileReport::log() const {
  if (empty()) {
    VULKGRAPH_EXEC_INFO("profile report: no samples");
    return;
  }

  auto logSamples = [](std::string_view label,
                       const std::vector<ProfileSample> &samples) -> void {
    if (samples.empty()) {
      return;
    }
    VULKGRAPH_EXEC_INFO("{} profile report:", label);
    for (const auto &sample : samples) {
      VULKGRAPH_EXEC_INFO("  {}: captures={}, min={:.6f} ms, mean={:.6f} ms, "
                          "median={:.6f} ms, max={:.6f} ms",
                          sample.name, sample.captureCount,
                          sample.minMilliseconds, sample.milliseconds,
                          sample.medianMilliseconds, sample.maxMilliseconds);
    }
  };
  logSamples("CPU", cpuSamples);
  logSamples("Device", gpuSamples);
}

Profiler::Profiler(const core::Device &device,
                   const core::CommandPool &commandPool,
                   const ProfilerDesc &desc)
    : device_(device), command_pool_(commandPool), desc_(desc) {
  create();
}

Profiler::~Profiler() { destroy(); }

void Profiler::create() {
  if (!desc_.isValid()) {
    VULKGRAPH_EXEC_ERROR("ProfilerDesc is invalid");
  }

  if (!desc_.enableGpuTimestamps) {
    VULKGRAPH_EXEC_DEBUG("Device profiler disabled by config");
    return;
  }

  const auto &families = device_.queueFamilies();
  if (command_pool_.queueFamily() >= families.size()) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler disabled: command pool queue family {} is out "
        "of range",
        command_pool_.queueFamily());
    return;
  }

  timestamp_valid_bits_ =
      families[command_pool_.queueFamily()].timestampValidBits;
  if (timestamp_valid_bits_ == 0) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler disabled: queue family {} does not support "
        "timestamps",
        command_pool_.queueFamily());
    return;
  }

  timestamp_period_ = device_.properties().limits.timestampPeriod;
  if (timestamp_period_ <= 0.0F) {
    VULKGRAPH_EXEC_WARN("Device profiler disabled: invalid timestamp period");
    return;
  }

  VkQueryPoolCreateInfo queryPoolInfo{};
  queryPoolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
  queryPoolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
  queryPoolInfo.queryCount = queryCount();

  if (vkCreateQueryPool(device_.device(), &queryPoolInfo, nullptr,
                        &query_pool_) != VK_SUCCESS) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler disabled: failed to create timestamp query "
        "pool");
    query_pool_ = VK_NULL_HANDLE;
    return;
  }

  enabled_ = true;
  VULKGRAPH_EXEC_DEBUG(
      "Device profiler enabled: maxScopes={}, timestampPeriod={} ns",
      desc_.maxScopes, timestamp_period_);
}

void Profiler::destroy() noexcept {
  if (query_pool_ != VK_NULL_HANDLE) {
    vkDestroyQueryPool(device_.device(), query_pool_, nullptr);
    query_pool_ = VK_NULL_HANDLE;
  }

  enabled_ = false;
  frame_active_ = false;
}

void Profiler::beginFrame(VkCommandBuffer commandBuffer) {
  if (!enabled_) {
    return;
  }

  if (commandBuffer == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginFrame received null command buffer");
  }

  scopes_.clear();
  scope_stack_.clear();
  next_query_ = 0;
  frame_active_ = true;

  vkCmdResetQueryPool(commandBuffer, query_pool_, 0, queryCount());
}

void Profiler::endFrame(VkCommandBuffer) {
  if (!enabled_) {
    return;
  }

  if (!frame_active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::endFrame called without active frame");
  }

  if (!scope_stack_.empty()) {
    VULKGRAPH_EXEC_ERROR("Profiler frame ended with {} active scope(s)",
                         scope_stack_.size());
  }

  frame_active_ = false;
}

void Profiler::beginScope(VkCommandBuffer commandBuffer, std::string_view name,
                          VkPipelineStageFlagBits stage) {
  if (!enabled_) {
    return;
  }

  if (!frame_active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginScope called without active frame");
  }

  if (commandBuffer == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginScope received null command buffer");
  }

  if (next_query_ + 1 >= queryCount()) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler scope limit reached, skipping scope '{}'",
        std::string(name));
    scope_stack_.push_back(scopes_.size());
    return;
  }

  ProfileScope scope{};
  scope.name = name.empty() ? "unnamed" : std::string(name);
  scope.beginQuery = next_query_++;
  scope.endQuery = next_query_++;

  const size_t scopeIndex = scopes_.size();
  scopes_.push_back(std::move(scope));
  scope_stack_.push_back(scopeIndex);

  vkCmdWriteTimestamp(commandBuffer, stage, query_pool_,
                      scopes_.back().beginQuery);
}

void Profiler::endScope(VkCommandBuffer commandBuffer,
                        VkPipelineStageFlagBits stage) {
  if (!enabled_) {
    return;
  }

  if (!frame_active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::endScope called without active frame");
  }

  if (commandBuffer == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Profiler::endScope received null command buffer");
  }

  if (scope_stack_.empty()) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler endScope called without an active scope");
    return;
  }

  const size_t scopeIndex = scope_stack_.back();
  scope_stack_.pop_back();
  if (scopeIndex == scopes_.size()) {
    return;
  }

  vkCmdWriteTimestamp(commandBuffer, stage, query_pool_,
                      scopes_[scopeIndex].endQuery);
}

auto Profiler::collect() -> ProfileReport {
  ProfileReport report{};
  report.gpuTimestampsEnabled = enabled_;

  if (!enabled_ || scopes_.empty()) {
    return report;
  }

  std::vector<uint64_t> timestamps(next_query_, 0);
  const VkResult result = vkGetQueryPoolResults(
      device_.device(), query_pool_, 0, next_query_,
      sizeof(uint64_t) * timestamps.size(), timestamps.data(), sizeof(uint64_t),
      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);

  if (result != VK_SUCCESS) {
    VULKGRAPH_EXEC_WARN("Failed to collect device profiler timestamp results");
    return report;
  }

  report.gpuSamples.reserve(scopes_.size());
  for (const auto &scope : scopes_) {
    const uint64_t delta = timestampDelta(timestamps[scope.beginQuery],
                                          timestamps[scope.endQuery]);
    const double nanoseconds = static_cast<double>(delta) * timestamp_period_;
    const double milliseconds = nanoseconds / 1'000'000.0;
    report.gpuSamples.push_back(ProfileSample{
        .name = scope.name,
        .milliseconds = milliseconds,
        .minMilliseconds = milliseconds,
        .medianMilliseconds = milliseconds,
        .maxMilliseconds = milliseconds,
        .captureCount = 1,
    });
  }

  return report;
}

auto Profiler::queryCount() const noexcept -> uint32_t {
  return desc_.maxScopes * 2;
}

auto Profiler::timestampDelta(uint64_t begin, uint64_t end) const -> uint64_t {
  if (timestamp_valid_bits_ >= 64) {
    return end >= begin ? end - begin : 0;
  }

  const uint64_t mask = (uint64_t{1} << timestamp_valid_bits_) - 1U;
  begin &= mask;
  end &= mask;

  if (end >= begin) {
    return end - begin;
  }

  return (mask - begin) + end + 1U;
}

} // namespace vulkgraph::exec
