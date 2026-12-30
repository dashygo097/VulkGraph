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
  bool batch{false};
};

auto ProfileReport::aggregate(
    const std::vector<std::reference_wrapper<const ProfileReport>> &reports)
    -> ProfileReport {
  ProfileReport result{};
  auto aggregateSamples =
      [&reports](auto samples) -> std::vector<ProfileSample> {
    std::unordered_map<std::string, std::vector<double>> timings{};
    for (const ProfileReport &report : reports) {
      for (const auto &sample : report.*samples) {
        timings[sample.name].push_back(sample.milliseconds);
      }
    }

    std::vector<ProfileSample> aggregated{};
    aggregated.reserve(timings.size());
    for (auto &[name, values] : timings) {
      const double sum = std::accumulate(values.begin(), values.end(), 0.0);
      const auto middle = values.begin() + values.size() / 2;
      std::nth_element(values.begin(), middle, values.end());
      double median = *middle;
      if (values.size() % 2 == 0) {
        median = (*std::max_element(values.begin(), middle) + median) * 0.5;
      }
      const auto [minimum, maximum] =
          std::minmax_element(values.begin(), values.end());
      aggregated.push_back(ProfileSample{
          .name = name,
          .milliseconds = sum / static_cast<double>(values.size()),
          .minMilliseconds = *minimum,
          .medianMilliseconds = median,
          .maxMilliseconds = *maximum,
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

  double gpuBatchTotal = 0.0;
  size_t measuredFrames = 0;
  for (const ProfileReport &report : reports) {
    result.gpuTimestampsEnabled |= report.gpuTimestampsEnabled;
    if (report.gpuBatchMilliseconds) {
      gpuBatchTotal += *report.gpuBatchMilliseconds;
      ++measuredFrames;
    }
  }
  if (measuredFrames != 0) {
    result.gpuBatchMilliseconds =
        gpuBatchTotal / static_cast<double>(measuredFrames);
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
  if (gpuBatchMilliseconds) {
    VULKGRAPH_EXEC_INFO("GPU batches: {:.6f} ms", *gpuBatchMilliseconds);
  }
}

Profiler::Profiler(const core::Device &device,
                   const core::CommandPool &commandPool) noexcept
    : device_(device), command_pool_(commandPool) {}

Profiler::~Profiler() {
  if (enabled()) {
    vkDestroyQueryPool(device_.device(), query_pool_, nullptr);
  }
}

void Profiler::update(const ProfilerDesc &desc) {
  if (enabled()) {
    VULKGRAPH_EXEC_ERROR("Profiler is already initialized");
  }
  if (!desc.isValid()) {
    VULKGRAPH_EXEC_ERROR("Invalid profiler descriptor");
  }
  desc_ = desc;
  record_ms_.reset();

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

  VULKGRAPH_EXEC_DEBUG(
      "Device profiler enabled: maxScopes={}, timestampPeriod={} ns",
      desc_.maxScopes, timestamp_period_);
}

void Profiler::beginCapture(VkCommandBuffer commandBuffer) {
  if (commandBuffer == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginCapture received null command buffer");
  }

  active_ = true;
  record_ms_.reset();
  timer_.reset();
  scopes_.clear();
  scope_stack_.clear();
  next_query_ = 0;
  if (enabled()) {
    vkCmdResetQueryPool(commandBuffer, query_pool_, 0, queryCount());
  }
}

void Profiler::endCapture() {
  if (!active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::endCapture called without active capture");
  }
  if (!scope_stack_.empty()) {
    VULKGRAPH_EXEC_ERROR("Profiler capture ended with {} active scope(s)",
                         scope_stack_.size());
  }

  timer_.sample();
  record_ms_ = timer_.elapsedMilliseconds();
  active_ = false;
}

void Profiler::beginScope(VkCommandBuffer commandBuffer,
                          std::optional<std::string_view> name,
                          VkPipelineStageFlagBits stage) {
  if (!enabled()) {
    return;
  }

  if (!active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginScope called without active capture");
  }

  if (commandBuffer == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Profiler::beginScope received null command buffer");
  }

  if (next_query_ + 1 >= queryCount()) {
    VULKGRAPH_EXEC_WARN(
        "Device profiler scope limit reached, skipping scope '{}'",
        name.value_or("queue batch"));
    scope_stack_.push_back(scopes_.size());
    return;
  }

  ProfileScope scope{};
  scope.name = name.value_or("queue batch");
  scope.batch = !name;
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
  if (!enabled()) {
    return;
  }

  if (!active_) {
    VULKGRAPH_EXEC_ERROR("Profiler::endScope called without active capture");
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
  report.gpuTimestampsEnabled = enabled();
  if (record_ms_) {
    report.cpuSamples.push_back({.name = "Record",
                                 .milliseconds = *record_ms_,
                                 .minMilliseconds = *record_ms_,
                                 .medianMilliseconds = *record_ms_,
                                 .maxMilliseconds = *record_ms_});
  }

  if (!enabled() || scopes_.empty()) {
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
    if (scope.batch) {
      report.gpuBatchMilliseconds =
          report.gpuBatchMilliseconds.value_or(0.0) + milliseconds;
      continue;
    }
    if (logReport()) {
      VULKGRAPH_EXEC_TRACE("GPU {}: {:.6f} ms", scope.name, milliseconds);
    }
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
