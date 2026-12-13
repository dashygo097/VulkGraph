#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/targets/swapchain.hh"
#include <string>
#include <vector>

namespace vulkgraph::ui {
class UI;
} // namespace vulkgraph::ui

namespace vulkgraph::exec {

struct UiPassDesc {
  VkClearColorValue colorClear{{0.0f, 0.0f, 0.0f, 1.0f}};
};

class UiPass final : public Pass, public DescriptorSetsCapability {
public:
  explicit UiPass(std::string name, Executor &executor,
                  const core::Device &device, const Presentation &presentation,
                  ui::UI &ui);
  ~UiPass() override;

  void update(const UiPassDesc &desc);
  void prepare();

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
  ui::UI &ui_;

  // components
  pipe::SwapchainTarget target_;
  pipe::DescriptorPool descriptor_pool_;
  UiPassDesc desc_{};
  bool created_{false};
};

} // namespace vulkgraph::exec
