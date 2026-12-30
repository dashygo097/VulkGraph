#pragma once

#include "vulkgraph/core/instance.hh"
#include "vulkgraph/core/surface.hh"
#include "vulkgraph/logger.hh"
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vulkgraph::core {

struct DeviceDesc {
  std::vector<std::string> requiredExtensions{};
  std::vector<std::string> optionalExtensions{};

  [[nodiscard]] auto isValid() const noexcept -> bool { return true; }
};

class Device {
public:
  explicit Device(const Instance &instance);
  explicit Device(const Instance &instance, const Surface &surface);
  ~Device();

  Device(const Device &) = delete;
  auto operator=(const Device &) -> Device & = delete;

  void update(const DeviceDesc &desc);
  void waitIdle() const;

  [[nodiscard]] auto device() const noexcept -> VkDevice {
    return vk_logical_device_;
  }
  [[nodiscard]] auto physicalDevice() const noexcept -> VkPhysicalDevice {
    return vk_physical_device_;
  }
  [[nodiscard]] auto apiVersion() const noexcept -> uint32_t {
    return api_version_;
  }
  [[nodiscard]] auto cmdBeginRendering() const noexcept
      -> PFN_vkCmdBeginRendering {
    return cmd_begin_rendering_;
  }
  [[nodiscard]] auto cmdEndRendering() const noexcept -> PFN_vkCmdEndRendering {
    return cmd_end_rendering_;
  }
  [[nodiscard]] auto features() const noexcept
      -> const VkPhysicalDeviceFeatures & {
    return features_;
  }
  [[nodiscard]] auto properties() const noexcept
      -> const VkPhysicalDeviceProperties & {
    return properties_;
  }
  [[nodiscard]] auto memoryProperties() const noexcept
      -> const VkPhysicalDeviceMemoryProperties & {
    return memory_properties_;
  }
  [[nodiscard]] auto formatProperties(VkFormat format) const
      -> VkFormatProperties {
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(vk_physical_device_, format,
                                        &properties);
    return properties;
  }
  [[nodiscard]] auto availableExtensions() const noexcept
      -> const std::vector<VkExtensionProperties> & {
    return available_extensions_;
  }
  [[nodiscard]] auto enabledExtensions() const noexcept
      -> const std::vector<std::string> & {
    return enabled_extensions_;
  }
  [[nodiscard]] auto commandFamilies() const noexcept
      -> const std::vector<uint32_t> & {
    return command_families_;
  }
  [[nodiscard]] auto queueFamilies() const noexcept
      -> const std::vector<VkQueueFamilyProperties> & {
    return queue_families_;
  }
  [[nodiscard]] auto graphicsFamily() const -> uint32_t {
    return graphics_family_;
  }
  [[nodiscard]] auto presentFamily() const -> uint32_t {
    return present_family_;
  }
  [[nodiscard]] auto computeFamily() const -> uint32_t {
    return compute_family_;
  }
  [[nodiscard]] auto transferFamily() const -> uint32_t {
    return transfer_family_;
  }
  [[nodiscard]] auto enableGraphics() const noexcept -> bool {
    return graphics_family_ != VK_QUEUE_FAMILY_IGNORED;
  }
  [[nodiscard]] auto enablePresent() const noexcept -> bool {
    return present_family_ != VK_QUEUE_FAMILY_IGNORED;
  }
  [[nodiscard]] auto enableCompute() const noexcept -> bool {
    return compute_family_ != VK_QUEUE_FAMILY_IGNORED;
  }
  [[nodiscard]] auto enableTransfer() const noexcept -> bool {
    return transfer_family_ != VK_QUEUE_FAMILY_IGNORED;
  }
  [[nodiscard]] auto supportGraphics() const noexcept -> bool {
    return support_graphics_;
  }
  [[nodiscard]] auto ignorePresent() const noexcept -> bool {
    return ignore_present_;
  }
  [[nodiscard]] auto supportCompute() const noexcept -> bool {
    return support_compute_;
  }
  [[nodiscard]] auto supportTransfer() const noexcept -> bool {
    return support_transfer_;
  }
  [[nodiscard]] auto graphicsQueue() const noexcept -> VkQueue {
    return vk_graphics_queue_;
  }
  [[nodiscard]] auto presentQueue() const noexcept -> VkQueue {
    return vk_present_queue_;
  }
  [[nodiscard]] auto computeQueue() const noexcept -> VkQueue {
    return vk_compute_queue_;
  }
  [[nodiscard]] auto transferQueue() const noexcept -> VkQueue {
    return vk_transfer_queue_;
  }

  [[nodiscard]] auto hasExtension(const std::string &extension) const noexcept
      -> bool;

  [[nodiscard]] auto findMemoryType(VkMemoryPropertyFlags flag,
                                    uint32_t typeFilter) const -> uint32_t {
    for (uint32_t i = 0; i < memory_properties_.memoryTypeCount; i++) {
      if ((typeFilter & (1U << i)) &&
          (memory_properties_.memoryTypes[i].propertyFlags & flag) == flag) {
        return i;
      }
    }

    VULKGRAPH_CORE_ERROR("Failed to find suitable memory type");
  }

private:
  // dependencies
  const Instance &instance_;
  std::optional<std::reference_wrapper<const Surface>> surface_{};

  // components
  VkPhysicalDevice vk_physical_device_{VK_NULL_HANDLE};
  VkDevice vk_logical_device_{VK_NULL_HANDLE};
  VkPhysicalDeviceProperties properties_{};
  VkPhysicalDeviceMemoryProperties memory_properties_{};
  VkPhysicalDeviceFeatures features_{};
  uint32_t api_version_{0};

  PFN_vkCmdBeginRendering cmd_begin_rendering_{nullptr};
  PFN_vkCmdEndRendering cmd_end_rendering_{nullptr};

  std::vector<VkExtensionProperties> available_extensions_{};
  std::vector<std::string> enabled_extensions_{};

  std::vector<VkQueueFamilyProperties> queue_families_{};
  std::vector<uint32_t> command_families_{};
  uint32_t graphics_family_{VK_QUEUE_FAMILY_IGNORED};
  uint32_t present_family_{VK_QUEUE_FAMILY_IGNORED};
  uint32_t compute_family_{VK_QUEUE_FAMILY_IGNORED};
  uint32_t transfer_family_{VK_QUEUE_FAMILY_IGNORED};

  bool support_graphics_{false};
  bool ignore_present_{true};
  bool support_compute_{false};
  bool support_transfer_{false};

  VkQueue vk_graphics_queue_{VK_NULL_HANDLE};
  VkQueue vk_present_queue_{VK_NULL_HANDLE};
  VkQueue vk_compute_queue_{VK_NULL_HANDLE};
  VkQueue vk_transfer_queue_{VK_NULL_HANDLE};

  // helpers
  void pickPhysicalDevice(const DeviceDesc &desc);
  void createLogicalDevice();
  void queryDeviceSupport(VkPhysicalDevice device);
  [[nodiscard]] auto resolveExtensions(const DeviceDesc &desc,
                                       uint32_t apiVersion) -> bool;
  void resolveQueueFamilies(VkPhysicalDevice device);
};
} // namespace vulkgraph::core
