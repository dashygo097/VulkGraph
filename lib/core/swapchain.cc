#include "vulkgraph/core/swapchain.hh"
#include "vulkgraph/logger.hh"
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
  if (vk_swapchain_ == VK_NULL_HANDLE) {
    create(desc.extent);
  } else {
    recreate(desc.extent);
  }
}

void Swapchain::recreate(VkExtent2D extent) {
  VULKGRAPH_CORE_DEBUG("Recreating swapchain...");
  destroy();
  create(extent);
}

void Swapchain::create(VkExtent2D requestedExtent) {
  if (!desc_.isValid()) {
    VULKGRAPH_CORE_ERROR("Invalid swapchain descriptor");
  }
  VULKGRAPH_CORE_DEBUG("Creating swapchain...");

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

  VkSwapchainKHR swapchain{VK_NULL_HANDLE};
  if (vkCreateSwapchainKHR(device_.device(), &createInfo, nullptr,
                           &swapchain) != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to create swapchain");
  }

  std::vector<VkImage> images;
  std::vector<VkImageView> views;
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
    }
  } catch (...) {
    for (const auto view : views) {
      vkDestroyImageView(device_.device(), view, nullptr);
    }
    vkDestroySwapchainKHR(device_.device(), swapchain, nullptr);
    throw;
  }

  vk_swapchain_ = swapchain;
  surface_format_ = surfaceFormat;
  extent_ = extent;
  images_ = std::move(images);
  views_ = std::move(views);
  present_mode_ = presentMode;

  VULKGRAPH_CORE_INFO(
      "Swapchain created: extent={}x{}, images={}, format={}, presentMode={}",
      extent_.width, extent_.height, images_.size(),
      static_cast<int>(surface_format_.format),
      presentModeString(present_mode_));
}

void Swapchain::destroy() {
  for (const auto view : views_) {
    vkDestroyImageView(device_.device(), view, nullptr);
  }
  views_.clear();
  if (vk_swapchain_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device_.device(), vk_swapchain_, nullptr);
    vk_swapchain_ = VK_NULL_HANDLE;
  }
  surface_format_ = {};
  extent_ = {};
  images_.clear();
  present_mode_ = VK_PRESENT_MODE_MAX_ENUM_KHR;
}

} // namespace vulkgraph::core
