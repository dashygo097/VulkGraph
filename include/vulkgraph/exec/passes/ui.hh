#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include <string>

namespace vulkgraph::ui {
class UI;
} // namespace vulkgraph::ui

namespace vulkgraph::exec {

class UiPass final : public Pass,
                     public DescriptorCapability,
                     public PresentCapability {
public:
  explicit UiPass(std::string name, const core::Device &device,
                  const core::Swapchain &swapchain, ui::UI &ui,
                  Executor &executor);
  ~UiPass() override;

  void update();

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onCreate() override;
  void onDestroy() noexcept override;
  void record() override;
  void resize(VkExtent2D framebuffer) override;

  // dependencies
  ui::UI &ui_;
};

} // namespace vulkgraph::exec
