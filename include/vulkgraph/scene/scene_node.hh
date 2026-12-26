#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/mat4x4.hpp>
#include <optional>
#include <string>

namespace vulkgraph::scene {

using NodeId = uint64_t;

class Material;
class Mesh;

struct SceneNode {
  NodeId id;
  NodeId parent;
  std::string name;
  std::reference_wrapper<const Mesh> mesh;
  std::optional<std::reference_wrapper<const Material>> material;
  glm::mat4 initialModel;
  glm::mat4 model;
};

} // namespace vulkgraph::scene
