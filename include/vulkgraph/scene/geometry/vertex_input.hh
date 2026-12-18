#pragma once

#include "vulkgraph/logger.hh"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>
#include <vulkan/vulkan.h>

namespace vulkgraph::scene {

struct VertexInputDesc {
  std::vector<VkVertexInputBindingDescription> bindings{};
  std::vector<VkVertexInputAttributeDescription> attributes{};

  auto binding(uint32_t index, uint32_t stride,
               VkVertexInputRate rate = VK_VERTEX_INPUT_RATE_VERTEX)
      -> VertexInputDesc & {
    bindings.push_back({index, stride, rate});
    return *this;
  }

  template <typename VBOType>
  auto binding(uint32_t index,
               VkVertexInputRate rate = VK_VERTEX_INPUT_RATE_VERTEX)
      -> VertexInputDesc & {
    static_assert(std::is_standard_layout_v<VBOType>,
                  "Vertex data must have a standard layout");
    static_assert(std::is_trivially_copyable_v<VBOType>,
                  "Vertex data must be trivially copyable");
    static_assert(sizeof(VBOType) <= std::numeric_limits<uint32_t>::max(),
                  "Vertex stride exceeds the Vulkan representation");
    return binding(index, static_cast<uint32_t>(sizeof(VBOType)), rate);
  }

  auto attribute(uint32_t location, VkFormat format, size_t offset,
                 uint32_t binding = 0) -> VertexInputDesc & {
    if (offset > std::numeric_limits<uint32_t>::max()) {
      VULKGRAPH_SCENE_ERROR(
          "Vertex attribute offset exceeds the Vulkan representation");
    }
    attributes.push_back(
        {location, binding, format, static_cast<uint32_t>(offset)});
    return *this;
  }

  [[nodiscard]] static auto none() -> VertexInputDesc { return {}; }
  [[nodiscard]] auto isEmpty() const noexcept -> bool {
    return bindings.empty() && attributes.empty();
  }
  [[nodiscard]] auto isValid() const noexcept -> bool {
    for (size_t index = 0; index < bindings.size(); ++index) {
      const auto &binding = bindings[index];
      if (binding.stride == 0 ||
          (binding.inputRate != VK_VERTEX_INPUT_RATE_VERTEX &&
           binding.inputRate != VK_VERTEX_INPUT_RATE_INSTANCE)) {
        return false;
      }
      for (size_t previous = 0; previous < index; ++previous) {
        if (bindings[previous].binding == binding.binding) {
          return false;
        }
      }
    }
    for (size_t index = 0; index < attributes.size(); ++index) {
      const auto &attribute = attributes[index];
      const auto binding =
          std::find_if(bindings.begin(), bindings.end(),
                       [&attribute](const auto &value) -> bool {
                         return value.binding == attribute.binding;
                       });
      if (binding == bindings.end() ||
          attribute.format == VK_FORMAT_UNDEFINED ||
          attribute.offset >= binding->stride) {
        return false;
      }
      for (size_t previous = 0; previous < index; ++previous) {
        if (attributes[previous].location == attribute.location) {
          return false;
        }
      }
    }
    return true;
  }
};

} // namespace vulkgraph::scene
