#include "vulkgraph/scene/geometry/vertex_import.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <glm/gtc/packing.hpp>
#include <limits>
#include <string_view>
#include <utility>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::scene {
namespace {

template <typename T> void store(std::byte *destination, T value) {
  std::memcpy(destination, &value, sizeof(T));
}

template <typename T> auto integer(float value) -> T {
  if (static_cast<double>(value) < std::numeric_limits<T>::lowest() ||
      static_cast<double>(value) > std::numeric_limits<T>::max()) {
    VULKGRAPH_SCENE_ERROR(
        "Imported vertex value {} exceeds the integer format range", value);
  }
  return static_cast<T>(value);
}

} // namespace

void VertexImporter::update(const VertexImportDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid vertex import descriptor");
  }

  const auto binding = std::find_if(
      desc.input.bindings.begin(), desc.input.bindings.end(),
      [](const auto &input) -> bool { return input.binding == 0; });

  auto next = desc;

  desc_ = std::move(next);
  stride_ = binding->stride;
}

void VertexImporter::pack(const std::vector<util::VertexData> &source,
                          std::byte *destination, size_t stride) const {
  if (stride != stride_) {
    VULKGRAPH_SCENE_ERROR(
        "Vertex import stride {} does not match vertex size {}", stride_,
        stride);
  }
  enum class Encoding { Float, UNorm, SNorm, UInt, SInt };
  for (const auto &attribute : desc_.input.attributes) {
    const auto semantic = desc_.attributes.find(attribute.location);
    if (semantic == desc_.attributes.end()) {
      continue;
    }

    const auto format = static_cast<vk::Format>(attribute.format);
    const auto components = vk::componentCount(format);
    const auto bits = vk::componentBits(format, 0);
    const std::string_view numeric = vk::componentNumericFormat(format, 0);

    auto encoding = Encoding::Float;
    if (numeric == "UNORM") {
      encoding = Encoding::UNorm;
    } else if (numeric == "SNORM") {
      encoding = Encoding::SNorm;
    } else if (numeric == "UINT") {
      encoding = Encoding::UInt;
    } else if (numeric == "SINT") {
      encoding = Encoding::SInt;
    }

    const size_t componentBytes = bits / 8;
    std::array<uint8_t, 4> channels{};
    for (uint32_t index = 0; index < components; ++index) {
      channels[index] = static_cast<uint8_t>(
          std::string_view("RGBA").find(vk::componentName(format, index)));
    }

    for (size_t index = 0; index < source.size(); ++index) {
      const auto &vertex = source[index];
      glm::vec4 value{};
      switch (semantic->second) {
      case VertexSemantic::Position:
        value = glm::vec4(vertex.pos, 1.0f);
        break;
      case VertexSemantic::Color:
        value = glm::vec4(vertex.color, 1.0f);
        break;
      case VertexSemantic::Normal:
        value = glm::vec4(vertex.normal, 0.0f);
        break;
      case VertexSemantic::TexCoord:
        value = glm::vec4(vertex.texCoord, 0.0f, 0.0f);
        break;
      }

      auto *output = destination + index * stride + attribute.offset;
      for (size_t component = 0; component < components; ++component) {
        const auto scalar = value[channels[component]];
        if (!std::isfinite(scalar)) {
          VULKGRAPH_SCENE_ERROR("Imported vertex contains a non-finite value");
        }
        switch (encoding) {
        case Encoding::Float:
          if (componentBytes == 2) {
            if (std::abs(scalar) > 65504.0f) {
              VULKGRAPH_SCENE_ERROR(
                  "Imported vertex value exceeds the float16 range");
            }
            store(output, glm::packHalf1x16(scalar));
          } else if (componentBytes == 4) {
            store(output, scalar);
          } else {
            store(output, static_cast<double>(scalar));
          }
          break;
        case Encoding::UNorm: {
          const auto maximum = componentBytes == 1 ? 255.0 : 65535.0;
          const auto encoded = std::round(
              std::clamp(static_cast<double>(scalar), 0.0, 1.0) * maximum);
          if (componentBytes == 1) {
            store(output, static_cast<uint8_t>(encoded));
          } else {
            store(output, static_cast<uint16_t>(encoded));
          }
          break;
        }
        case Encoding::SNorm: {
          const auto maximum = componentBytes == 1 ? 127.0 : 32767.0;
          const auto encoded = std::round(
              std::clamp(static_cast<double>(scalar), -1.0, 1.0) * maximum);
          if (componentBytes == 1) {
            store(output, static_cast<int8_t>(encoded));
          } else {
            store(output, static_cast<int16_t>(encoded));
          }
          break;
        }
        case Encoding::UInt:
          if (componentBytes == 1) {
            store(output, integer<uint8_t>(scalar));
          } else if (componentBytes == 2) {
            store(output, integer<uint16_t>(scalar));
          } else {
            store(output, integer<uint32_t>(scalar));
          }
          break;
        case Encoding::SInt:
          if (componentBytes == 1) {
            store(output, integer<int8_t>(scalar));
          } else if (componentBytes == 2) {
            store(output, integer<int16_t>(scalar));
          } else {
            store(output, integer<int32_t>(scalar));
          }
          break;
        }
        output += componentBytes;
      }
    }
  }
}

} // namespace vulkgraph::scene
