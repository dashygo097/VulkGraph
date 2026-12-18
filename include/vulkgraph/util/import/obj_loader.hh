#pragma once

#include <cstdint>
#include <filesystem>
#include <glm/glm.hpp>
#include <vector>

namespace vulkgraph::util {

struct ObjVBO {
  glm::vec3 pos{};
  glm::vec3 color{1.0f};
  glm::vec3 normal{};
  glm::vec2 texCoord{};
};

struct ObjMesh {
  std::vector<ObjVBO> vertices{};
  std::vector<uint16_t> indices{};
};

[[nodiscard]] auto loadObj(const std::filesystem::path &path) -> ObjMesh;

} // namespace vulkgraph::util
