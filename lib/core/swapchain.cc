#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/time/timer.hh"
#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace vulkgraph::core {
namespace {

auto presentModeString(VkPresentModeKHR mode) -> const char * {
  switch (mode) {
  case VK_PRESENT_MODE_IMMEDIATE_KHR:
    return "immediate";
  case VK_PRESENT_MODE_MAILBOX_KHR:
    return "mailbox";
  case VK_PRESENT_MODE_FIFO_KHR:
    return "fifo";
  case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
    return "fifo-relaxed";
  default:
    return "unknown";
  }
}

auto chooseSwapSurfaceFormat(
    const std::vector<VkSurfaceFormatKHR> &availableFormats)
    -> VkSurfaceFormatKHR {
  if (availableFormats.empty()) {
    VULKGRAPH_CORE_ERROR("no available swapchain surface formats");
  }

  for (const auto &availableFormat : availableFormats) {
    if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB &&
        availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      return availableFormat;
    }
  }
  return availableFormats.front();
}

auto chooseSwapPresentMode(
    const std::vector<VkPresentModeKHR> &availablePresentModes,
    VkPresentModeKHR requestedMode) -> VkPresentModeKHR {
  if (std::find(availablePresentModes.begin(), availablePresentModes.end(),
                requestedMode) != availablePresentModes.end()) {
    return requestedMode;
  }

  VULKGRAPH_CORE_WARN("requested present mode not found, falling back to FIFO");
  return VK_PRESENT_MODE_FIFO_KHR;
}

auto chooseSwapExtent(VkExtent2D requestedExtent,
                      const VkSurfaceCapabilitiesKHR &capabilities)
    -> VkExtent2D {
  if (capabilities.currentExtent.width !=
      std::numeric_limits<uint32_t>::max()) {
    return capabilities.currentExtent;
  }

  return {
      std::clamp(requestedExtent.width, capabilities.minImageExtent.width,
                 capabilities.maxImageExtent.width),
      std::clamp(requestedExtent.height, capabilities.minImageExtent.height,
                 capabilities.maxImageExtent.height),
  };
}

auto chooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported)
    -> VkCompositeAlphaFlagBitsKHR {
  for (const auto mode :
       {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR}) {
    if (supported & mode) {
      return mode;
    }
  }
  VULKGRAPH_CORE_ERROR("No supported swapchain composite alpha mode");
}

} // namespace

Swapchain::Swapchain(const Surface &surface, const Device &device)
    : surface_(surface), device_(device) {}

Swapchain::~Swapchain() { destroy(); }

void Swapchain::update(const SwapchainDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_CORE_ERROR("Invalid swapchain descriptor");
  }
  desc_ = desc;
  create(desc.extent, true);
}

void Swapchain::resize(VkExtent2D extent, bool force) { create(extent, force); }

void Swapchain::create(VkExtent2D requestedExtent, bool force) {
  if (!desc_.isValid()) {
    VULKGRAPH_CORE_ERROR("Invalid swapchain descriptor");
  }

  if (acquired()) {
    VULKGRAPH_CORE_ERROR(
        "Present the acquired image before recreating the swapchain");
  }

  VkSurfaceCapabilitiesKHR capabilities{};
  if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.physicalDevice(),
                                                surface_.surface(),
                                                &capabilities) != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to query surface capabilities");
  }

  VkResult result{};
  uint32_t formatCount = 0;
  std::vector<VkSurfaceFormatKHR> formats{};
  do {
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(device_.physicalDevice(),
                                             surface_.surface(), &formatCount,
                                             nullptr) != VK_SUCCESS) {
      VULKGRAPH_CORE_ERROR("Failed to query surface format count");
    }
    if (formatCount == 0) {
      VULKGRAPH_CORE_ERROR("Surface has no swapchain formats");
    }
    formats.resize(formatCount);
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(device_.physicalDevice(),
                                                  surface_.surface(),
                                                  &formatCount, formats.data());
  } while (result == VK_INCOMPLETE);
  if (result != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to query surface formats");
  }
  formats.resize(formatCount);

  uint32_t presentModeCount = 0;
  std::vector<VkPresentModeKHR> presentModes{};
  do {
    if (vkGetPhysicalDeviceSurfacePresentModesKHR(
            device_.physicalDevice(), surface_.surface(), &presentModeCount,
            nullptr) != VK_SUCCESS) {
      VULKGRAPH_CORE_ERROR("Failed to query surface present mode count");
    }
    if (presentModeCount == 0) {
      VULKGRAPH_CORE_ERROR("Surface has no swapchain present modes");
    }
    presentModes.resize(presentModeCount);
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        device_.physicalDevice(), surface_.surface(), &presentModeCount,
        presentModes.data());
  } while (result == VK_INCOMPLETE);
  if (result != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to query surface present modes");
  }
  presentModes.resize(presentModeCount);

  const auto surfaceFormat = chooseSwapSurfaceFormat(formats);
  const auto presentMode =
      chooseSwapPresentMode(presentModes, desc_.presentMode);
  const auto extent = chooseSwapExtent(requestedExtent, capabilities);
  if (extent.width == 0 || extent.height == 0) {
    VULKGRAPH_CORE_ERROR(
        "Cannot create a swapchain for a zero-sized framebuffer");
  }

  uint32_t imageCount =
      std::max(desc_.minImageCount, capabilities.minImageCount);
  if (desc_.minImageCount == 0 &&
      imageCount < std::numeric_limits<uint32_t>::max()) {
    ++imageCount;
  }
  if (capabilities.maxImageCount != 0 &&
      imageCount > capabilities.maxImageCount) {
    if (desc_.minImageCount != 0) {
      VULKGRAPH_CORE_ERROR(
          "Requested minimum image count {} exceeds surface maximum {}",
          desc_.minImageCount, capabilities.maxImageCount);
    }
    imageCount = capabilities.maxImageCount;
  }

  const bool replacing = vk_swapchain_ != VK_NULL_HANDLE;
  if (replacing && !force && extent.width == extent_.width &&
      extent.height == extent_.height &&
      surfaceFormat.format == surface_format_.format &&
      surfaceFormat.colorSpace == surface_format_.colorSpace &&
      presentMode == present_mode_ &&
      capabilities.currentTransform == transform_ &&
      images_.size() >= imageCount &&
      (capabilities.maxImageCount == 0 ||
       images_.size() <= capabilities.maxImageCount)) {
    return;
  }

  VkSwapchainCreateInfoKHR createInfo{};
  createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
  createInfo.surface = surface_.surface();
  createInfo.minImageCount = imageCount;
  createInfo.imageFormat = surfaceFormat.format;
  createInfo.imageColorSpace = surfaceFormat.colorSpace;
  createInfo.imageExtent = extent;
  createInfo.imageArrayLayers = 1;
  createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

  std::array<uint32_t, 2> queueFamilyIndices = {device_.graphicsFamily(),
                                                device_.presentFamily()};
  if (device_.graphicsFamily() != device_.presentFamily()) {
    createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
    createInfo.queueFamilyIndexCount = queueFamilyIndices.size();
    createInfo.pQueueFamilyIndices = queueFamilyIndices.data();
  } else {
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  }

  createInfo.preTransform = capabilities.currentTransform;
  createInfo.compositeAlpha =
      chooseCompositeAlpha(capabilities.supportedCompositeAlpha);
  createInfo.presentMode = presentMode;
  createInfo.clipped = VK_TRUE;
  createInfo.oldSwapchain = vk_swapchain_;

  util::Timer timer;
  if (replacing) {
    const auto graphics = device_.graphicsQueue();
    const auto presentation = device_.presentQueue();
    if (vkQueueWaitIdle(graphics) != VK_SUCCESS ||
        (presentation != graphics &&
         vkQueueWaitIdle(presentation) != VK_SUCCESS)) {
      VULKGRAPH_CORE_ERROR("Failed to wait for graphics and presentation "
                           "before recreating the swapchain");
    }
  }
  timer.sample();
  const auto waitMilliseconds = timer.elapsedMilliseconds();
  timer.reset();

  VkSwapchainKHR swapchain{VK_NULL_HANDLE};
  if (const auto status = vkCreateSwapchainKHR(device_.device(), &createInfo,
                                               nullptr, &swapchain);
      status != VK_SUCCESS) {
    destroy();
    VULKGRAPH_CORE_ERROR("Failed to create swapchain: {}",
                         static_cast<int>(status));
  }

  std::vector<VkImage> images;
  std::vector<VkImageView> views;
  std::vector<Semaphore> finished;
  try {
    uint32_t count = 0;
    VkResult result;
    do {
      if (vkGetSwapchainImagesKHR(device_.device(), swapchain, &count,
                                  nullptr) != VK_SUCCESS ||
          count == 0) {
        VULKGRAPH_CORE_ERROR("Failed to query swapchain image count");
      }
      images.resize(count);
      result = vkGetSwapchainImagesKHR(device_.device(), swapchain, &count,
                                       images.data());
    } while (result == VK_INCOMPLETE);
    if (result != VK_SUCCESS || count == 0) {
      VULKGRAPH_CORE_ERROR("Failed to query swapchain images");
    }
    images.resize(count);

    views.reserve(images.size());
    finished.reserve(images.size());
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = surfaceFormat.format;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    for (const auto image : images) {
      viewInfo.image = image;
      VkImageView view{VK_NULL_HANDLE};
      if (vkCreateImageView(device_.device(), &viewInfo, nullptr, &view) !=
          VK_SUCCESS) {
        VULKGRAPH_CORE_ERROR("Failed to create swapchain image view");
      }
      views.push_back(view);
      finished.emplace_back(device_);
    }
  } catch (...) {
    for (const auto view : views) {
      vkDestroyImageView(device_.device(), view, nullptr);
    }
    vkDestroySwapchainKHR(device_.device(), swapchain, nullptr);
    destroy();
    throw;
  }

  destroy();
  vk_swapchain_ = swapchain;
  surface_format_ = surfaceFormat;
  transform_ = capabilities.currentTransform;
  extent_ = extent;
  images_ = std::move(images);
  views_ = std::move(views);
  render_finished_ = std::move(finished);
  present_mode_ = presentMode;
  timer.sample();

  if (replacing) {
    VULKGRAPH_CORE_DEBUG(
        "Swapchain recreation waited {:.2f} ms for queues and took {:.2f} ms",
        waitMilliseconds, timer.elapsedMilliseconds());
  }

  VULKGRAPH_CORE_INFO(
      "Swapchain created: extent={}x{}, images={}, format={}, presentMode={}",
      extent_.width, extent_.height, images_.size(),
      static_cast<int>(surface_format_.format),
      presentModeString(present_mode_));
}

void Swapchain::destroy() {
  acquired_commands_ = VK_NULL_HANDLE;
  available_.clear();
  render_finished_.clear();
  for (const auto view : views_) {
    vkDestroyImageView(device_.device(), view, nullptr);
  }
  views_.clear();
  if (vk_swapchain_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device_.device(), vk_swapchain_, nullptr);
    vk_swapchain_ = VK_NULL_HANDLE;
  }
  surface_format_ = {};
  transform_ = {};
  extent_ = {};
  images_.clear();
  present_mode_ = VK_PRESENT_MODE_MAX_ENUM_KHR;
}

auto Swapchain::acquire(CommandBuffer &commands, uint64_t timeout) -> VkResult {
  if (acquired() || !commands.valid()) {
    VULKGRAPH_CORE_ERROR(
        "Swapchain acquire requires an available command buffer");
  }
  if (const auto result = commands.wait(); result != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Wait for swapchain commands failed: {}",
                         static_cast<int>(result));
  }

  const auto handle = commands.buffer();
  const auto &available = available_.try_emplace(handle, device_).first->second;
  const auto result = vkAcquireNextImageKHR(device_.device(), vk_swapchain_,
                                            timeout, available.semaphore(),
                                            VK_NULL_HANDLE, &acquired_image_);
  if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
    acquired_commands_ = handle;
    suboptimal_ = result == VK_SUBOPTIMAL_KHR;
  } else if (result != VK_NOT_READY && result != VK_TIMEOUT &&
             result != VK_ERROR_OUT_OF_DATE_KHR) {
    VULKGRAPH_CORE_ERROR("Swapchain acquire failed: {}",
                         static_cast<int>(result));
  }
  return result;
}

auto Swapchain::imageIndex() const -> uint32_t {
  if (!acquired()) {
    VULKGRAPH_CORE_ERROR("Swapchain has no acquired image");
  }
  return acquired_image_;
}

auto Swapchain::present(CommandBuffer &commands) -> VkResult {
  const auto image = imageIndex();
  if (commands.buffer() != acquired_commands_) {
    VULKGRAPH_CORE_ERROR(
        "Present requires the command buffer used to acquire the image");
  }

  const auto available = available_.at(acquired_commands_).semaphore();
  const auto finished = render_finished_[image].semaphore();
  constexpr VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  commands.submit({.waitSemaphoreCount = 1,
                   .pWaitSemaphores = &available,
                   .pWaitDstStageMask = &stage,
                   .signalSemaphoreCount = 1,
                   .pSignalSemaphores = &finished});

  VkPresentInfoKHR info{};
  info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  info.waitSemaphoreCount = 1;
  info.pWaitSemaphores = &finished;
  info.swapchainCount = 1;
  info.pSwapchains = &vk_swapchain_;
  info.pImageIndices = &image;
  const auto result = vkQueuePresentKHR(device_.presentQueue(), &info);
  acquired_commands_ = VK_NULL_HANDLE;
  if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR &&
      result != VK_ERROR_OUT_OF_DATE_KHR && result != VK_NOT_READY &&
      result != VK_TIMEOUT) {
    VULKGRAPH_CORE_ERROR("Swapchain presentation failed: {}",
                         static_cast<int>(result));
  }
  return result == VK_SUCCESS && suboptimal_ ? VK_SUBOPTIMAL_KHR : result;
}

} // namespace vulkgraph::core
