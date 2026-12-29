#include "vulkgraph/scene/scene_node.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/util/import/gltf.hh"

namespace vulkgraph::scene {

SceneNode::SceneNode(
    const ResourceTree &resources, const Prefab &prefab,
    const std::optional<std::reference_wrapper<const SceneNode>> &parent,
    std::string_view name)
    : parent_(parent),
      name_(name.empty() ? std::string_view{prefab.name} : name),
      extras_json_(prefab.extrasJson), initial_transform_(prefab.model),
      transform_(initial_transform_) {

  primitives_.reserve(prefab.primitives.size());

  for (const auto &primitive : prefab.primitives) {
    const auto material =
        primitive.material.empty()
            ? std::nullopt
            : std::optional{std::cref(resources.material(primitive.material))};
    primitives_.push_back({resources.mesh(primitive.mesh), material});
  }
}

auto SceneNode::extraBool(std::string_view key) const -> std::optional<bool> {
  return util::GltfLoader::extraBool(extras_json_, key, name_);
}

auto SceneNode::worldTransform() const -> glm::mat4 {
  auto world = transform_;
  for (auto ancestor = parent_; ancestor; ancestor = ancestor->get().parent_) {
    world = ancestor->get().transform_ * world;
  }
  return world;
}

} // namespace vulkgraph::scene
