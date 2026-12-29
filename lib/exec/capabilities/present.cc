#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

PresentCapability::PresentCapability(Executor &executor,
                                     const core::Device &device,
                                     const core::Swapchain &swapchain)
    : executor_(executor), target_(device, swapchain), device_(device),
      swapchain_(swapchain) {}

PresentCapability::~PresentCapability() { destroyTarget(); }

void PresentCapability::updateTarget(const pipe::SwapchainTargetDesc &desc) {
  if (image_index_ || !device_.enablePresent() ||
      swapchain_.imageCount() == 0) {
    VULKGRAPH_EXEC_ERROR("Present target requires a drawable swapchain "
                         "with no acquired image and presentation enabled");
  }

  std::vector<core::Semaphore> available;
  available.reserve(executor_.framesInFlight());
  for (uint32_t i = 0; i < executor_.framesInFlight(); ++i) {
    available.emplace_back(device_);
  }
  std::vector<core::Semaphore> finished;
  finished.reserve(swapchain_.imageCount());
  for (size_t i = 0; i < swapchain_.imageCount(); ++i) {
    finished.emplace_back(device_);
  }
  if (presentation_pending_) {
    executor_.waitForPendingSubmissions();
    vkQueueWaitIdle(device_.presentQueue());
  }
  target_.update(desc);
  image_available_ = std::move(available);
  render_finished_ = std::move(finished);
  presentation_pending_ = false;
}

void PresentCapability::destroyTarget() noexcept {
  if (presentation_pending_) {
    executor_.waitForPendingSubmissions();
    vkQueueWaitIdle(device_.presentQueue());
  }
  image_index_.reset();
  image_available_.clear();
  render_finished_.clear();
  presentation_pending_ = false;
  target_.destroy();
}

auto PresentCapability::acquire(uint64_t timeout) -> VkResult {
  if (image_available_.empty()) {
    VULKGRAPH_EXEC_ERROR("Create the present target before acquiring an image");
  }
  if (image_index_) {
    VULKGRAPH_EXEC_ERROR(
        "Present the acquired image before acquiring another one");
  }
  executor_.waitForFrame();
  uint32_t index = 0;
  const auto result = vkAcquireNextImageKHR(
      device_.device(), swapchain_.swapchain(), timeout,
      image_available_.at(executor_.frameSlot()).semaphore(), VK_NULL_HANDLE,
      &index);
  if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
    image_index_ = index;
  }
  return result;
}

auto PresentCapability::present() -> VkResult {
  const auto index = imageIndex();
  const auto available = image_available_.at(executor_.frameSlot()).semaphore();
  const auto finished = render_finished_.at(index).semaphore();
  const VkPipelineStageFlags waitStages =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo synchronization{};
  synchronization.waitSemaphoreCount = 1;
  synchronization.pWaitSemaphores = &available;
  synchronization.pWaitDstStageMask = &waitStages;
  synchronization.signalSemaphoreCount = 1;
  synchronization.pSignalSemaphores = &finished;
  executor_.submit(synchronization);
  image_index_.reset();

  const auto swapchain = swapchain_.swapchain();
  VkPresentInfoKHR info{};
  info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  info.waitSemaphoreCount = 1;
  info.pWaitSemaphores = &finished;
  info.swapchainCount = 1;
  info.pSwapchains = &swapchain;
  info.pImageIndices = &index;
  presentation_pending_ = true;
  return vkQueuePresentKHR(device_.presentQueue(), &info);
}

auto PresentCapability::imageIndex() const -> uint32_t {
  if (!image_index_) {
    VULKGRAPH_EXEC_ERROR("Present target has no acquired image");
  }
  return *image_index_;
}

} // namespace vulkgraph::exec
