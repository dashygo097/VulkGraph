#pragma once

#include <functional>
#include <glm/mat4x4.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vulkgraph::scene {

class Material;
class Mesh;
struct Prefab;
class ResourceTree;

struct ScenePrimitive {
  const Mesh &mesh;
  std::optional<std::reference_wrapper<const Material>> material;
};

class SceneNode {
public:
  explicit SceneNode(
      const ResourceTree &resources, const Prefab &prefab,
      const std::optional<std::reference_wrapper<const SceneNode>> &parent,
      std::string_view name = {});

  SceneNode(const SceneNode &) = delete;
  auto operator=(const SceneNode &) -> SceneNode & = delete;

  [[nodiscard]] auto name() const noexcept -> const std::string & {
    return name_;
  }
  [[nodiscard]] auto primitives() const noexcept
      -> const std::vector<ScenePrimitive> & {
    return primitives_;
  }
  [[nodiscard]] auto extraBool(std::string_view key) const
      -> std::optional<bool>;

  [[nodiscard]] auto transform() const noexcept -> const glm::mat4 & {
    return transform_;
  }
  void transform(const glm::mat4 &value) noexcept { transform_ = value; }
  void reset() noexcept { transform_ = initial_transform_; }
  [[nodiscard]] auto worldTransform() const -> glm::mat4;

private:
  // dependencies
  const std::optional<std::reference_wrapper<const SceneNode>> &parent_;

  // components
  std::vector<ScenePrimitive> primitives_{};

  // state
  const std::string name_;
  const std::string extras_json_;
  const glm::mat4 initial_transform_;
  glm::mat4 transform_;
};

} // namespace vulkgraph::scene
