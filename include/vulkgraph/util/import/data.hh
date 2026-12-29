#pragma once

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace vulkgraph::util {

struct VertexData {
  glm::vec3 pos{};
  glm::vec3 color{1.0f};
  glm::vec3 normal{};
  glm::vec2 texCoord{};
};

struct ImageData {
  uint32_t width{};
  uint32_t height{};
  uint32_t channels{};
  std::vector<uint8_t> pixels{};
};

} // namespace vulkgraph::util
