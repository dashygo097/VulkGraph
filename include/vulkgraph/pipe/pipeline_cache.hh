#pragma once

#include "vulkgraph/core/device.hh"
#include <cstddef>
#include <string>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace vulkgraph::pipe {

struct PipelineCacheSnapshot {
  std::vector<std::byte> bytes{};
};

class PipelineCache {
public:
  explicit PipelineCache(const core::Device &device) noexcept;
  ~PipelineCache();

  PipelineCache(const PipelineCache &) = delete;
  auto operator=(const PipelineCache &) -> PipelineCache & = delete;

  void create();
  void destroy() noexcept;
  void restore(const PipelineCacheSnapshot &snapshot);

  [[nodiscard]] auto snapshot() const -> PipelineCacheSnapshot;
  [[nodiscard]] auto key() const -> std::string;

  [[nodiscard]] auto cache() const noexcept -> VkPipelineCache {
    return static_cast<VkPipelineCache>(cache_.get());
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  vk::UniquePipelineCache cache_{};
};

} // namespace vulkgraph::pipe
