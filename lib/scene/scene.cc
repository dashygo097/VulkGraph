#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include <utility>

namespace vulkgraph::scene {

Scene::Scene(const ResourceTree &resources) noexcept : resources_(resources) {}

Scene::~Scene() = default;

auto Scene::add(std::string_view prefab, NodeId parent) -> NodeId {
  if (parent != 0 && !contains(parent)) {
    VULKGRAPH_SCENE_ERROR("Cannot add a scene instance to parent {}", parent);
  }
  if (next_id_ == 0) {
    VULKGRAPH_SCENE_ERROR("Scene instance IDs exhausted");
  }

  const auto &source = resources_.prefab(prefab);
  if (!source.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid prefab '{}'", prefab);
  }
  const auto &mesh = resources_.mesh(source.mesh);
  std::optional<std::reference_wrapper<const Material>> material;
  if (!source.material.empty()) {
    material = resources_.material(source.material);
  }

  const auto id = next_id_;
  const auto slot = slots_.emplace(id, instances_.size()).first;
  try {
    children_.emplace(parent, id);
    instances_.push_back(
        {id, parent, source.name, mesh, material, source.model, source.model});
  } catch (...) {
    children_.erase({parent, id});
    slots_.erase(slot);
    throw;
  }
  ++next_id_;
  return id;
}

void Scene::reparent(NodeId instance, NodeId parent) {
  auto &child = instances_[slot(instance)];
  for (auto ancestor = parent; ancestor != 0;
       ancestor = this->parent(ancestor)) {
    if (ancestor == instance) {
      VULKGRAPH_SCENE_ERROR("Reparenting scene instance {} creates a cycle",
                            instance);
    }
  }
  const auto previous = child.parent;
  if (previous != parent) {
    children_.emplace(parent, instance);
    children_.erase({previous, instance});
    child.parent = parent;
  }
}

void Scene::remove(NodeId id) {
  if (!contains(id)) {
    return;
  }
  std::vector<NodeId> removed{id};
  for (size_t index = 0; index < removed.size(); ++index) {
    const auto parent = removed[index];
    for (auto child = children_.lower_bound({parent, 0});
         child != children_.end() && child->first == parent; ++child) {
      removed.push_back(child->second);
    }
  }
  for (auto instance : removed) {
    const auto entry = slots_.find(instance);
    const auto index = entry->second;
    children_.erase({instances_[index].parent, instance});
    if (index + 1 != instances_.size()) {
      auto &last = instances_.back();
      slots_.find(last.id)->second = index;
      instances_[index] = std::move(last);
    }
    instances_.pop_back();
    slots_.erase(entry);
  }
}

void Scene::reset(NodeId id) {
  auto &instance = instances_[slot(id)];
  instance.model = instance.initialModel;
}

auto Scene::contains(NodeId id) const -> bool {
  return slots_.find(id) != slots_.end();
}

auto Scene::instances() const -> std::vector<NodeId> {
  std::vector<NodeId> result;
  result.reserve(instances_.size());
  for (const auto &entry : slots_) {
    result.push_back(entry.first);
  }
  return result;
}

auto Scene::children(NodeId parent) const -> std::vector<NodeId> {
  std::vector<NodeId> result;
  for (auto child = children_.lower_bound({parent, 0});
       child != children_.end() && child->first == parent; ++child) {
    result.push_back(child->second);
  }
  return result;
}

auto Scene::parent(NodeId id) const -> NodeId {
  return instances_[slot(id)].parent;
}

auto Scene::name(NodeId id) const -> const std::string & {
  return instances_[slot(id)].name;
}

auto Scene::mesh(NodeId id) const -> const Mesh & {
  return instances_[slot(id)].mesh.get();
}

auto Scene::material(NodeId id) const
    -> std::optional<std::reference_wrapper<const Material>> {
  return instances_[slot(id)].material;
}

void Scene::localModel(NodeId id, const glm::mat4 &value) {
  instances_[slot(id)].model = value;
}

auto Scene::localModel(NodeId id) const -> const glm::mat4 & {
  return instances_[slot(id)].model;
}

auto Scene::model(NodeId id) const -> glm::mat4 {
  glm::mat4 world{1.0f};
  while (id != 0) {
    const auto &instance = instances_[slot(id)];
    world = instance.model * world;
    id = instance.parent;
  }
  return world;
}

auto Scene::slot(NodeId id) const -> size_t {
  const auto found = slots_.find(id);
  if (found == slots_.end()) {
    VULKGRAPH_SCENE_ERROR("Unknown scene instance {}", id);
  }
  return found->second;
}

} // namespace vulkgraph::scene
