#pragma once

#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include <functional>
#include <optional>

namespace vulkgraph::exec {

class GraphicsPipelineCapability : public DescriptorCapability {
public:
  ~GraphicsPipelineCapability() override = default;

  [[nodiscard]] auto pipeline() noexcept
      -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
    if (pipeline_.valid()) {
      return pipeline_;
    }

    return std::nullopt;
  }
  [[nodiscard]] auto pipeline() const noexcept
      -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>> {
    if (pipeline_.valid()) {
      return pipeline_;
    }

    return std::nullopt;
  }

protected:
  explicit GraphicsPipelineCapability(const core::Device &device,
                                      pipe::PipelineCache &pipelineCache)
      : DescriptorCapability(device),
        pipeline_(device, layout_, pipelineCache) {}

  // components
  pipe::GraphicsPipeline pipeline_;
};

} // namespace vulkgraph::exec
