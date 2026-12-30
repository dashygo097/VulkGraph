#pragma once

#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/exec/capabilities/capacity.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"

namespace vulkgraph::exec {

class PresentCapability : public Capacity {
  static constexpr VkClearColorValue black_{{0.0f, 0.0f, 0.0f, 1.0f}};

public:
  ~PresentCapability() override = default;

  PresentCapability(const PresentCapability &) = delete;
  auto operator=(const PresentCapability &) -> PresentCapability & = delete;

protected:
  explicit PresentCapability(const core::Device &device,
                             const core::Swapchain &swapchain,
                             const VkClearColorValue &color = black_);

  [[nodiscard]] auto format() const noexcept -> VkFormat {
    return target_.format();
  }

private:
  void onCreate() override;
  void onDestroy() noexcept override;
  void onResize(VkExtent2D extent) override;
  void onBegin(VkCommandBuffer commands) override;
  void onEnd(VkCommandBuffer commands) const override;

  // dependencies
  const core::Swapchain &swapchain_;
  const VkClearColorValue &clear_;

  // components
  pipe::SwapchainTarget target_;
};

} // namespace vulkgraph::exec
