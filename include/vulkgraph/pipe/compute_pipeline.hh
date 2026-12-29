#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/pipe/pipeline_layout.hh"
#include "vulkgraph/res/shader/module.hh"
#include <cstdint>
#include <memory>
#include <string>

namespace vulkgraph::pipe {

struct ComputePipelineDesc {
  std::string name{};
  res::ShaderModuleDesc shader{};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return !name.empty() && shader.isValid();
  }
};

class ComputePipeline {
public:
  explicit ComputePipeline(const core::Device &device,
                           const PipelineLayout &layout, PipelineCache &cache);
  ~ComputePipeline();

  ComputePipeline(const ComputePipeline &) = delete;
  auto operator=(const ComputePipeline &) -> ComputePipeline & = delete;

  void create();
  void destroy();
  void update(const ComputePipelineDesc &desc);

  [[nodiscard]] auto shaderModule() const noexcept
      -> const std::unique_ptr<res::ShaderModule> & {
    return shader_module_;
  }

  [[nodiscard]] auto pipeline() const noexcept -> VkPipeline {
    return static_cast<VkPipeline>(pipeline_.get());
  }

  [[nodiscard]] auto valid() const noexcept -> bool {
    return pipeline() != VK_NULL_HANDLE;
  }

  [[nodiscard]] auto revision() const noexcept -> uint64_t { return revision_; }

private:
  // dependencies
  const core::Device &device_;
  const PipelineLayout &layout_;
  PipelineCache &cache_;

  // components
  ComputePipelineDesc desc_{};
  std::unique_ptr<res::ShaderModule> shader_module_{};
  vk::UniquePipeline pipeline_{};

  // states
  uint64_t revision_{0};
};

} // namespace vulkgraph::pipe
