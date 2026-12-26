#pragma once

#include <string>
#include <string_view>
#include <vulkan/vulkan.h>

namespace vulkgraph::pipe {

struct DescriptorBinding {
  VkDescriptorSetLayoutBinding layout{};

  [[nodiscard]] static constexpr auto typeName(VkDescriptorType type) noexcept
      -> std::string_view {
    switch (type) {
    case VK_DESCRIPTOR_TYPE_SAMPLER:
      return "sampler";
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
      return "combined image sampler";
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
      return "sampled image";
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
      return "storage image";
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
      return "uniform texel buffer";
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
      return "storage texel buffer";
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
      return "uniform buffer";
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
      return "storage buffer";
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC:
      return "uniform buffer dynamic";
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC:
      return "storage buffer dynamic";
    case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
      return "input attachment";
    default:
      return "unknown descriptor type";
    }
  }

  [[nodiscard]] auto toString() const -> std::string {
    return "layout(binding=" + std::to_string(layout.binding) +
           ", type=" + std::string(typeName(layout.descriptorType)) +
           ", count=" + std::to_string(layout.descriptorCount) +
           ", stageFlags=" + std::to_string(layout.stageFlags) + ")";
  }
};

} // namespace vulkgraph::pipe
