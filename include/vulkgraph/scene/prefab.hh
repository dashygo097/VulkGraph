#pragma once

#include <glm/mat4x4.hpp>
#include <string>

namespace vulkgraph::scene {

struct Prefab {
  std::string name{};
  std::string mesh{};
  std::string material{};
  glm::mat4 model{1.0f};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return !name.empty() && !mesh.empty();
  }
};

} // namespace vulkgraph::scene
