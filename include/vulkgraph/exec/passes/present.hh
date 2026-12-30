#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include <string>

namespace vulkgraph::exec {

struct PresentPassDesc {
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
};

class PresentPass final : public Pass,
                          public GraphicsPipelineCapability,
                          public PresentCapability {
public:
  explicit PresentPass(std::string name, const core::Device &device,
                       pipe::PipelineCache &pipelineCache,
                       const core::Swapchain &swapchain, const Pass &source);
  ~PresentPass() override;

  void update(const PresentPassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onRecord(VkCommandBuffer commands) override;
  void resizing(VkExtent2D) override;

  // dependencies
  const Pass &source_;

  // components
  pipe::GraphicsPipelineDesc pipeline_desc_{};
  VkClearColorValue clear_{{0.0f, 0.0f, 0.0f, 1.0f}};
};

} // namespace vulkgraph::exec
