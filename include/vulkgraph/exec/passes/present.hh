#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include <string>

namespace vulkgraph::exec {

struct PresentPassDesc {
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
};

class PresentPass final : public Pass,
                          public DescriptorCapability,
                          public PresentCapability {
public:
  explicit PresentPass(std::string name, Executor &executor,
                       const core::Device &device,
                       pipe::PipelineCache &pipelineCache,
                       const core::Swapchain &swapchain);
  ~PresentPass() override;

  void update(const PresentPassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onCreate() override;
  void onDestroy() noexcept override;
  void record() override;
  void resize(VkExtent2D framebuffer) override;

  // components
  pipe::GraphicsPipeline pipeline_;
  PresentPassDesc desc_{};
};

} // namespace vulkgraph::exec
