#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/exec/capabilities/present.hh"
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
                  const core::Swapchain &swapchain, const Pass &source,
                  ui::UI &ui);
  ~UiPass() override;

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  [[nodiscard]] auto onPrepare(VkCommandBuffer commands) -> bool override;
  void onRecord(VkCommandBuffer commands) override;

  // dependencies
  ui::UI &ui_;
};

} // namespace vulkgraph::exec
