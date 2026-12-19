#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/swapchain.hh"
#include <string>
#include <vector>

namespace vulkgraph::exec {

struct PresentPassDesc {
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
};

class PresentPass final : public Pass, public DescriptorSetsCapability {
public:
  explicit PresentPass(std::string name, Executor &executor,
                       const core::Device &device,
                       const Presentation &presentation);
  ~PresentPass() override = default;

  void update(const PresentPassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void create() override;
  void destroy() noexcept override;
  void record() override;
  void resize(VkExtent2D framebuffer) override;

  // dependencies
  Executor &executor_;
  const Presentation &presentation_;

  // components
  pipe::SwapchainTarget target_;
  pipe::DescriptorPool descriptor_pool_;
  pipe::GraphicsPipeline pipeline_;
  PresentPassDesc desc_{};
};

} // namespace vulkgraph::exec
