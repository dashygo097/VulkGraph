#pragma once

#include <functional>
#include <glm/mat4x4.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace vulkgraph::scene {

class Material;
class Mesh;
struct Prefab;
class ResourceTree;

class SceneNode {
public:
  explicit SceneNode(
      const ResourceTree &resources, std::string_view prefab,
      std::optional<std::reference_wrapper<const SceneNode>> &parent);

  SceneNode(const SceneNode &) = delete;
  auto operator=(const SceneNode &) -> SceneNode & = delete;

  [[nodiscard]] auto name() const noexcept -> const std::string & {
    return name_;
  }
  [[nodiscard]] auto mesh() const noexcept -> const Mesh & { return mesh_; }
  [[nodiscard]] auto material() const noexcept
      -> std::optional<std::reference_wrapper<const Material>> {
    return material_;
  }

  [[nodiscard]] auto transform() const noexcept -> const glm::mat4 & {
    return transform_;
  }
  void transform(const glm::mat4 &value) noexcept { transform_ = value; }
  void reset() noexcept { transform_ = initial_transform_; }
  [[nodiscard]] auto worldTransform() const -> glm::mat4;

private:
  SceneNode(const ResourceTree &resources, const Prefab &prefab,
            std::optional<std::reference_wrapper<const SceneNode>> &parent);

  // dependencies
  const std::optional<std::reference_wrapper<const SceneNode>> &parent_;
  const Mesh &mesh_;
  const std::optional<std::reference_wrapper<const Material>> material_;

  // state
  const std::string name_;
  const glm::mat4 initial_transform_;
  glm::mat4 transform_;
};

} // namespace vulkgraph::scene
