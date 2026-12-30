#include "vulkgraph/core/device.hh"
#include "vulkgraph/core/instance.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <set>
#include <vector>
#include <vulkan/vulkan_core.h>

namespace vulkgraph::core {

Device::Device(const Instance &instance) : instance_(instance) {}

Device::Device(const Instance &instance, const Surface &surface)
    : instance_(instance), surface_(std::cref(surface)) {}

void Device::update(const DeviceDesc &desc) {
  if (vk_logical_device_ != VK_NULL_HANDLE) {
    VULKGRAPH_CORE_ERROR("Device is already initialized");
  }
  if (instance_.instance() == VK_NULL_HANDLE) {
    VULKGRAPH_CORE_ERROR("Device requires an initialized instance");
  }
  VULKGRAPH_CORE_DEBUG("Creating logical device...");
  try {
    pickPhysicalDevice(desc);
    createLogicalDevice();
  } catch (...) {
    if (vk_logical_device_ != VK_NULL_HANDLE) {
      vkDestroyDevice(vk_logical_device_, nullptr);
      vk_logical_device_ = VK_NULL_HANDLE;
    }
    vk_physical_device_ = VK_NULL_HANDLE;
    properties_ = {};
    memory_properties_ = {};
    features_ = {};
    api_version_ = 0;
    cmd_begin_rendering_ = nullptr;
    cmd_end_rendering_ = nullptr;
    available_extensions_.clear();
    enabled_extensions_.clear();
    queue_families_.clear();
    command_families_.clear();
    graphics_family_ = VK_QUEUE_FAMILY_IGNORED;
    present_family_ = VK_QUEUE_FAMILY_IGNORED;
    compute_family_ = VK_QUEUE_FAMILY_IGNORED;
    transfer_family_ = VK_QUEUE_FAMILY_IGNORED;
    vk_graphics_queue_ = VK_NULL_HANDLE;
    vk_present_queue_ = VK_NULL_HANDLE;
    vk_compute_queue_ = VK_NULL_HANDLE;
    vk_transfer_queue_ = VK_NULL_HANDLE;
    throw;
  }

  for (const auto &ext : enabled_extensions_) {
    VULKGRAPH_CORE_TRACE("Enabled Extension: {}", ext);
  }
  VULKGRAPH_CORE_DEBUG("Logical device created successfully.");
}

Device::~Device() {
  if (vk_logical_device_ != VK_NULL_HANDLE) {
    vkDestroyDevice(vk_logical_device_, nullptr);
  }
  vk_logical_device_ = VK_NULL_HANDLE;
}

void Device::waitIdle() const {
  if (vk_logical_device_ != VK_NULL_HANDLE) {
    vkDeviceWaitIdle(vk_logical_device_);
  }
}

void Device::pickPhysicalDevice(const DeviceDesc &desc) {
  uint32_t deviceCount = 0;
  vkEnumeratePhysicalDevices(instance_.instance(), &deviceCount, nullptr);
  VULKGRAPH_CORE_DEBUG("Found {} Vulkan physical device(s)", deviceCount);

  if (deviceCount == 0) {
    VULKGRAPH_CORE_ERROR("Failed to find Devices with Vulkan support!");
  }

  std::vector<VkPhysicalDevice> devices(deviceCount);
  vkEnumeratePhysicalDevices(instance_.instance(), &deviceCount,
                             devices.data());

  for (const auto &device : devices) {
    available_extensions_.clear();
    enabled_extensions_.clear();
    queue_families_.clear();
    graphics_family_ = VK_QUEUE_FAMILY_IGNORED;
    present_family_ = VK_QUEUE_FAMILY_IGNORED;
    compute_family_ = VK_QUEUE_FAMILY_IGNORED;
    transfer_family_ = VK_QUEUE_FAMILY_IGNORED;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device, &properties);

    VkPhysicalDeviceMemoryProperties memoryProperties{};
    vkGetPhysicalDeviceMemoryProperties(device, &memoryProperties);

    VULKGRAPH_CORE_DEBUG("Considering Vulkan device: {}",
                         properties.deviceName);
    VULKGRAPH_CORE_TRACE("  -- Supported Vulkan API version: {}.{}.{}",
                         VK_API_VERSION_MAJOR(properties.apiVersion),
                         VK_API_VERSION_MINOR(properties.apiVersion),
                         VK_API_VERSION_PATCH(properties.apiVersion));
    VULKGRAPH_CORE_TRACE("  -- Driver Version: {}.{}.{}",
                         VK_VERSION_MAJOR(properties.driverVersion),
                         VK_VERSION_MINOR(properties.driverVersion),
                         VK_VERSION_PATCH(properties.driverVersion));
    VULKGRAPH_CORE_TRACE("  -- Vendor ID: {:#06x}", properties.vendorID);
    VULKGRAPH_CORE_TRACE("  -- Device ID: {:#06x}", properties.deviceID);

    if (VK_API_VERSION_VARIANT(properties.apiVersion) != 0 ||
        properties.apiVersion < VK_API_VERSION_1_2) {
      VULKGRAPH_CORE_DEBUG("Skipping device without Vulkan 1.2 support: {}",
                           properties.deviceName);
      continue;
    }
    const auto apiVersion =
        std::min(instance_.apiVersion(), properties.apiVersion);

    queryDeviceSupport(device);
    resolveQueueFamilies(device);

    VULKGRAPH_CORE_TRACE("  -- Queue Families: {}", queue_families_.size());
    VULKGRAPH_CORE_TRACE("  -- Graphics: {}({})",
                         enableGraphics() ? "enabled" : "disabled",
                         supportGraphics() ? "supported" : "unsupported");
    VULKGRAPH_CORE_TRACE("  -- Present:  {}{}",
                         enablePresent() ? "enabled" : "disabled",
                         ignorePresent() ? "(ignored)" : "(supported)");
    VULKGRAPH_CORE_TRACE("  -- Compute:  {}({})",
                         enableCompute() ? "enabled" : "disabled",
                         supportCompute() ? "supported" : "unsupported");
    VULKGRAPH_CORE_TRACE("  -- Transfer: {}({})",
                         enableTransfer() ? "enabled" : "disabled",
                         supportTransfer() ? "supported" : "unsupported");

    if (!resolveExtensions(desc, apiVersion)) {
      continue;
    }

    // NOTE: explicitly integrate dynamic rendering support
    VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering{};
    dynamicRendering.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &dynamicRendering;
    vkGetPhysicalDeviceFeatures2(device, &features);
    if (!dynamicRendering.dynamicRendering) {
      VULKGRAPH_CORE_DEBUG(
          "Skipping device without the dynamicRendering feature: {}",
          properties.deviceName);
      continue;
    }

    vk_physical_device_ = device;
    properties_ = properties;
    memory_properties_ = memoryProperties;
    features_ = features.features;
    api_version_ = apiVersion;
    VULKGRAPH_CORE_INFO("Selected device: {}", properties_.deviceName);
    break;
  }

  if (vk_physical_device_ == VK_NULL_HANDLE) {
    VULKGRAPH_CORE_ERROR(
        "No suitable device enable Vulkan 1.2 or later, dynamic "
        "rendering, and the required extensions");
  }
}

void Device::createLogicalDevice() {
  std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
  std::set<uint32_t> uniqueQueueFamilies{};

  if (enableGraphics()) {
    uniqueQueueFamilies.insert(graphics_family_);
  }
  if (enableCompute()) {
    uniqueQueueFamilies.insert(compute_family_);
  }
  if (enableTransfer()) {
    uniqueQueueFamilies.insert(transfer_family_);
  }

  command_families_.assign(uniqueQueueFamilies.begin(),
                           uniqueQueueFamilies.end());
  if (enablePresent()) {
    uniqueQueueFamilies.insert(present_family_);
  }

  const bool separateComputeQueue =
      enableGraphics() && enableCompute() &&
      graphics_family_ == compute_family_ &&
      queue_families_[compute_family_].queueCount > 1;
  const float queuePriorities[] = {1.0f, 1.0f};
  for (uint32_t queueFamily : uniqueQueueFamilies) {
    VkDeviceQueueCreateInfo queueCreateInfo{};
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = queueFamily;
    queueCreateInfo.queueCount =
        separateComputeQueue && queueFamily == compute_family_ ? 2 : 1;
    queueCreateInfo.pQueuePriorities = queuePriorities;
    queueCreateInfos.push_back(queueCreateInfo);
  }

  VkPhysicalDeviceFeatures deviceFeatures{};
  deviceFeatures.samplerAnisotropy = features_.samplerAnisotropy;

  VkDeviceCreateInfo createInfo{};
  createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
  VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering{};
  dynamicRendering.sType =
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
  dynamicRendering.dynamicRendering = VK_TRUE;
  createInfo.pNext = &dynamicRendering;

  createInfo.queueCreateInfoCount =
      static_cast<uint32_t>(queueCreateInfos.size());
  createInfo.pQueueCreateInfos = queueCreateInfos.data();

  createInfo.pEnabledFeatures = &deviceFeatures;

  std::vector<const char *> enabledExtensionNames{};
  enabledExtensionNames.reserve(enabled_extensions_.size());
  for (const auto &extension : enabled_extensions_) {
    enabledExtensionNames.push_back(extension.c_str());
  }

  createInfo.enabledExtensionCount =
      static_cast<uint32_t>(enabledExtensionNames.size());
  createInfo.ppEnabledExtensionNames = enabledExtensionNames.data();

  createInfo.enabledLayerCount = 0;
  createInfo.ppEnabledLayerNames = nullptr;

  VkDevice logicalDevice{VK_NULL_HANDLE};
  const auto result =
      vkCreateDevice(vk_physical_device_, &createInfo, nullptr, &logicalDevice);
  if (result != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to create logical device. VkResult: {}",
                         static_cast<int>(result));
  }

  const bool coreRendering = api_version_ >= VK_API_VERSION_1_3;
  const auto beginRendering =
      reinterpret_cast<PFN_vkCmdBeginRendering>(vkGetDeviceProcAddr(
          logicalDevice,
          coreRendering ? "vkCmdBeginRendering" : "vkCmdBeginRenderingKHR"));
  const auto endRendering =
      reinterpret_cast<PFN_vkCmdEndRendering>(vkGetDeviceProcAddr(
          logicalDevice,
          coreRendering ? "vkCmdEndRendering" : "vkCmdEndRenderingKHR"));
  if (!beginRendering || !endRendering) {
    vkDestroyDevice(logicalDevice, nullptr);
    VULKGRAPH_CORE_ERROR(
        "Dynamic rendering entry points are unavailable for the {} "
        "API path",
        coreRendering ? "Vulkan 1.3+ core" : "KHR extension");
  }
  vk_logical_device_ = logicalDevice;
  cmd_begin_rendering_ = beginRendering;
  cmd_end_rendering_ = endRendering;
  VULKGRAPH_CORE_DEBUG("Dynamic rendering enabled via {}",
                       coreRendering ? "Vulkan 1.3+ core"
                                     : "VK_KHR_dynamic_rendering");

  if (enableGraphics()) {
    vkGetDeviceQueue(vk_logical_device_, graphics_family_, 0,
                     &vk_graphics_queue_);
  }
  if (enablePresent()) {
    vkGetDeviceQueue(vk_logical_device_, present_family_, 0,
                     &vk_present_queue_);
  }

  if (enableCompute()) {
    vkGetDeviceQueue(vk_logical_device_, compute_family_,
                     separateComputeQueue ? 1 : 0, &vk_compute_queue_);
  }

  if (enableTransfer()) {
    vkGetDeviceQueue(vk_logical_device_, transfer_family_, 0,
                     &vk_transfer_queue_);
  }
}

void Device::queryDeviceSupport(VkPhysicalDevice device) {
  uint32_t extensionCount = 0;
  vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount,
                                       nullptr);
  available_extensions_.resize(extensionCount);
  vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount,
                                       available_extensions_.data());

  uint32_t queueFamilyCount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
  if (!queueFamilyCount) {
    VULKGRAPH_CORE_ERROR("No queue families found on the physical device.");
  }

  queue_families_.resize(queueFamilyCount);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount,
                                           queue_families_.data());
}

auto Device::resolveExtensions(const DeviceDesc &desc, uint32_t apiVersion)
    -> bool {
  enabled_extensions_.clear();

  if (apiVersion < VK_API_VERSION_1_3) {
    if (!hasExtension(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME)) {
      VULKGRAPH_CORE_DEBUG("Vulkan 1.2 requires the {} extension",
                           VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
      return false;
    }
    enabled_extensions_.emplace_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
  }

  const std::string portabilityExtension{"VK_KHR_portability_subset"};
  if (hasExtension(portabilityExtension)) {
    enabled_extensions_.push_back(portabilityExtension);
  }

  if (enablePresent()) {
    const std::string extension{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (!hasExtension(extension)) {
      VULKGRAPH_CORE_DEBUG("Required device extension is not available: {}",
                           extension);
      return false;
    }

    if (std::find(enabled_extensions_.begin(), enabled_extensions_.end(),
                  extension) == enabled_extensions_.end()) {
      enabled_extensions_.push_back(extension);
    }
  }

  for (const auto &extension : desc.requiredExtensions) {
    if (!hasExtension(extension)) {
      VULKGRAPH_CORE_DEBUG("Required device extension is not available: {}",
                           extension);
      return false;
    }

    if (std::find(enabled_extensions_.begin(), enabled_extensions_.end(),
                  extension) == enabled_extensions_.end()) {
      enabled_extensions_.push_back(extension);
    }
  }

  for (const auto &extension : desc.optionalExtensions) {
    if (!hasExtension(extension)) {
      VULKGRAPH_CORE_WARN("Optional device extension is not available: {}",
                          extension);
      continue;
    }

    if (std::find(enabled_extensions_.begin(), enabled_extensions_.end(),
                  extension) == enabled_extensions_.end()) {
      enabled_extensions_.push_back(extension);
    }
  }

  return true;
}

void Device::resolveQueueFamilies(VkPhysicalDevice device) {
  for (uint32_t i = 0; i < queue_families_.size(); i++) {
    const auto &queueFamily = queue_families_[i];
    if (queueFamily.queueCount == 0) {
      continue;
    }

    // graphics
    if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
      support_graphics_ = true;
    }

    if ((queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
        (!enableGraphics() ||
         ((queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT) &&
          !(queue_families_[graphics_family_].queueFlags &
            VK_QUEUE_COMPUTE_BIT)))) {
      graphics_family_ = i;
    }

    // present
    if (surface_.has_value()) {
      VkBool32 presentSupport = false;
      vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface_->get().surface(),
                                           &presentSupport);
      ignore_present_ = !presentSupport;
      if (presentSupport && !enablePresent()) {
        present_family_ = i;
      }
    }

    // compute
    if (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT) {
      support_compute_ = true;
    }

    if (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT) {
      const bool dedicatedCompute =
          (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0;
      if (!enableCompute() || dedicatedCompute) {
        compute_family_ = i;
      }
    }

    // transfer
    if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) {
      support_transfer_ = true;
    }

    if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) {
      const bool dedicatedTransfer =
          (queueFamily.queueFlags &
           (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) == 0;
      if (!enableTransfer() || dedicatedTransfer) {
        transfer_family_ = i;
      }
    }
  }
}

auto Device::hasExtension(const std::string &extension) const noexcept -> bool {
  for (const auto &available : available_extensions_) {
    if (extension == available.extensionName) {
      return true;
    }
  }

  return false;
}

} // namespace vulkgraph::core
