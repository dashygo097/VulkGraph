#include "vulkgraph/scene/scene_node.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/resource_tree.hh"

namespace vulkgraph::scene {

SceneNode::SceneNode(
    const ResourceTree &resources, std::string_view prefab,
    std::optional<std::reference_wrapper<const SceneNode>> &parent)
    : SceneNode(resources, resources.prefab(prefab), parent) {}

SceneNode::SceneNode(
    const ResourceTree &resources, const Prefab &prefab,
    std::optional<std::reference_wrapper<const SceneNode>> &parent)
    : parent_(parent), mesh_(resources.mesh(prefab.mesh)),
      material_(
          prefab.material.empty()
              ? std::nullopt
              : std::optional{std::cref(resources.material(prefab.material))}),
      name_(prefab.name), initial_transform_(prefab.model),
      transform_(initial_transform_) {
  if (!prefab.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid prefab '{}'", prefab.name);
  }
}

auto SceneNode::worldTransform() const -> glm::mat4 {
  auto world = transform_;
  for (auto ancestor = parent_; ancestor; ancestor = ancestor->get().parent_) {
    world = ancestor->get().transform_ * world;
  }
  return world;
}

} // namespace vulkgraph::scene
