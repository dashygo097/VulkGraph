#pragma once

#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include <functional>
#include <optional>

namespace vulkgraph::exec {

class GraphicsPipelineCapability : public DescriptorCapability {
public:
  ~GraphicsPipelineCapability() override = default;

  [[nodiscard]] auto editor() noexcept -> pipe::GraphicsPipeline & {
    return pipeline_;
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
                                      pipe::PipelineCache &pipelineCache,
                                      const pipe::GraphicsPipelineDesc &desc,
                                      const std::string &name = "unnamed")
      : DescriptorCapability(device, name), desc_(desc),
        pipeline_(device, layout(), pipelineCache) {}

  [[nodiscard]] auto graphicsPipeline() const noexcept
      -> const pipe::GraphicsPipeline & {
    return pipeline_;
  }

private:
  void onUpdate() override;
  void onCreate() override;
  void onDestroy() noexcept override;
  void onResize(VkExtent2D) override;
  void onBegin(VkCommandBuffer commands) override;

  // dependencies
  const pipe::GraphicsPipelineDesc &desc_;

  // components
  pipe::GraphicsPipeline pipeline_;
};

} // namespace vulkgraph::exec
