#pragma once

#include <glm/mat4x4.hpp>
#include <string>
#include <vector>

namespace vulkgraph::scene {

struct PrefabPrimitive {
  std::string mesh;
  std::string material{};
};

struct Prefab {
  std::string name{};
  glm::mat4 model{1.0f};
  std::vector<PrefabPrimitive> primitives{};
  std::vector<Prefab> children{};
  std::string extrasJson{};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    if (name.empty()) {
      return false;
    }
    for (const auto &primitive : primitives) {
      if (primitive.mesh.empty()) {
        return false;
      }
    }
    for (const auto &child : children) {
      if (!child.isValid()) {
        return false;
      }
    }
    return true;
  }
};

} // namespace vulkgraph::scene
