#pragma once

#include "vulkgraph/exec/capabilities/capacity.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <optional>

namespace vulkgraph::exec {

class RenderTargetCapability : public Capacity {
public:
  ~RenderTargetCapability() override = default;

  [[nodiscard]] virtual auto target() const -> const pipe::OffscreenTarget & {
    if (!target_) {
      VULKGRAPH_EXEC_ERROR("Render target requested before initialization");
    }

    return *target_;
  }

protected:
  explicit RenderTargetCapability(const VkImageAspectFlags &aspects);
  explicit RenderTargetCapability(const core::Device &device,
                                  const pipe::OffscreenTargetDesc &desc);

private:
  void onUpdate() override;
  void onCreate() override;
  void onDestroy() noexcept override;
  void onResize(VkExtent2D extent) override;
  void onBegin(VkCommandBuffer commands) override;
  void onEnd(VkCommandBuffer commands) const override;

  // dependencies
  const pipe::OffscreenTargetDesc &desc_;
  const VkImageAspectFlags &aspects_;

  // components
  std::optional<pipe::OffscreenTarget> target_{};
  VkAttachmentLoadOp load_op_{VK_ATTACHMENT_LOAD_OP_CLEAR};
};

} // namespace vulkgraph::exec
