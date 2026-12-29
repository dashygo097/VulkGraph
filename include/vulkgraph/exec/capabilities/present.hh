#pragma once

#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/core/sync/semaphore.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"
#include <cstdint>
#include <optional>
#include <vector>

namespace vulkgraph::exec {

class PresentCapability {
public:
  virtual ~PresentCapability();

  PresentCapability(const PresentCapability &) = delete;
  auto operator=(const PresentCapability &) -> PresentCapability & = delete;

  [[nodiscard]] auto acquire(uint64_t timeout = UINT64_MAX) -> VkResult;
  [[nodiscard]] auto present() -> VkResult;

protected:
  explicit PresentCapability(Executor &executor, const core::Device &device,
                             const core::Swapchain &swapchain);

  void updateTarget(const pipe::SwapchainTargetDesc &desc);
  void destroyTarget() noexcept;
  [[nodiscard]] auto imageIndex() const -> uint32_t;

  // dependencies
  Executor &executor_;

  // components
  pipe::SwapchainTarget target_;

private:
  // dependencies
  const core::Device &device_;
  const core::Swapchain &swapchain_;

  // components
  std::vector<core::Semaphore> image_available_{};
  std::vector<core::Semaphore> render_finished_{};

  // states
  std::optional<uint32_t> image_index_{};
  bool presentation_pending_{false};
};

} // namespace vulkgraph::exec
