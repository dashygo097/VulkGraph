#pragma once

#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/core/sync/semaphore.hh"
#include "vulkgraph/exec/executor.hh"
#include <optional>
#include <vector>

namespace vulkgraph::exec {

class Presentation {
public:
  explicit Presentation(Executor &executor, const core::Device &device,
                        const core::CommandPool &commandPool,
                        const core::Swapchain &swapchain);
  ~Presentation();

  Presentation(const Presentation &) = delete;
  auto operator=(const Presentation &) -> Presentation & = delete;

  void update();

  [[nodiscard]] auto acquire(uint64_t timeout = UINT64_MAX) -> VkResult;
  [[nodiscard]] auto present() -> VkResult;
  [[nodiscard]] auto imageIndex() const -> uint32_t;
  [[nodiscard]] auto swapchain() const noexcept -> const core::Swapchain & {
    return swapchain_;
  }

private:
  // dependencies
  Executor &executor_;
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
