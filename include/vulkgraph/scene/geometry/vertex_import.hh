#pragma once

#include "vulkgraph/scene/geometry/vertex_input.hh"
#include "vulkgraph/util/import/data.hh"
#include <algorithm>
#include <cstddef>
#include <map>
#include <string_view>
#include <type_traits>
#include <vector>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::scene {

enum class VertexSemantic {
  Position,
  Color,
  Normal,
  TexCoord,
};

struct VertexImportDesc {
  VertexInputDesc input{};
  std::map<uint32_t, VertexSemantic> attributes{};

  auto attribute(VertexSemantic semantic, uint32_t location)
      -> VertexImportDesc & {
    attributes.insert_or_assign(location, semantic);
    return *this;
  }

  [[nodiscard]] auto isValid() const noexcept -> bool {
    if (!input.isValid() || attributes.empty()) {
      return false;
    }
    const auto binding = std::find_if(
        input.bindings.begin(), input.bindings.end(),
        [](const auto &value) -> bool { return value.binding == 0; });
    if (binding == input.bindings.end() ||
        binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX) {
      return false;
    }

    for (const auto &mapping : attributes) {
      switch (mapping.second) {
      case VertexSemantic::Position:
      case VertexSemantic::Color:
      case VertexSemantic::Normal:
      case VertexSemantic::TexCoord:
        break;
      default:
        return false;
      }
      const auto location = mapping.first;
      const auto attribute = std::find_if(
          input.attributes.begin(), input.attributes.end(),
          [location](const auto &value) -> bool {
            return value.location == location && value.binding == 0;
          });
      if (attribute == input.attributes.end() ||
          attribute->format < VK_FORMAT_R8_UNORM ||
          attribute->format > VK_FORMAT_R64G64B64A64_SFLOAT) {
        return false;
      }

      const auto format = static_cast<vk::Format>(attribute->format);
      const auto components = vk::componentCount(format);
      const auto bits = vk::componentBits(format, 0);
      const std::string_view numeric = vk::componentNumericFormat(format, 0);
      if (vk::packed(format) != 0 || components == 0 || components > 4 ||
          (bits != 8 && bits != 16 && bits != 32 && bits != 64)) {
        return false;
      }
      const bool supported =
          (numeric == "SFLOAT" && bits >= 16) ||
          ((numeric == "UNORM" || numeric == "SNORM") && bits <= 16) ||
          ((numeric == "UINT" || numeric == "SINT") && bits <= 32);
      if (!supported) {
        return false;
      }

      for (uint32_t index = 0; index < components; ++index) {
        const std::string_view channel = vk::componentName(format, index);
        if (vk::componentBits(format, index) != bits ||
            vk::componentNumericFormat(format, index) != numeric ||
            channel.size() != 1 ||
            std::string_view("RGBA").find(channel) == std::string_view::npos) {
          return false;
        }
      }

      const auto bytes = vk::blockSize(format);
      if (bytes > binding->stride - attribute->offset) {
        return false;
      }
      for (const auto &other : input.attributes) {
        if (other.location >= location ||
            attributes.count(other.location) == 0) {
          continue;
        }
        const auto otherBytes =
            vk::blockSize(static_cast<vk::Format>(other.format));
        if (attribute->offset < other.offset + otherBytes &&
            other.offset < attribute->offset + bytes) {
          return false;
        }
      }
    }
    return true;
  }
};

class VertexImporter {
public:
  void update(const VertexImportDesc &desc);

  template <typename VBOType>
  [[nodiscard]] auto pack(const std::vector<util::VertexData> &source) const
      -> std::vector<VBOType> {
    static_assert(std::is_standard_layout_v<VBOType>,
                  "Imported vertex data must have a standard layout");
    static_assert(std::is_trivially_copyable_v<VBOType>,
                  "Imported vertex data must be trivially copyable");
    static_assert(std::is_default_constructible_v<VBOType>,
                  "Imported vertices must support value initialization");

    std::vector<VBOType> vertices(source.size());

    pack(source, reinterpret_cast<std::byte *>(vertices.data()),
         sizeof(VBOType));

    return vertices;
  }

private:
  // components
  VertexImportDesc desc_{};
  size_t stride_{0};

  // helpers
  void pack(const std::vector<util::VertexData> &source, std::byte *destination,
            size_t stride) const;
};

} // namespace vulkgraph::scene
