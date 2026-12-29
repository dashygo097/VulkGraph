#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include <utility>

namespace vulkgraph::scene {

Scene::Scene(const ResourceTree &resources) noexcept : resources_(resources) {}

Scene::~Scene() = default;

auto Scene::add(std::string_view prefab, NodeId parent, std::string_view name)
    -> NodeId {
  const auto &source = resources_.prefab(prefab);
  const auto first = next_id_;
  try {
    return add(source, parent, name);
  } catch (...) {
    while (next_id_ != first) {
      erase(--next_id_);
    }
    throw;
  }
}

auto Scene::add(const Prefab &prefab, NodeId parent, std::string_view name)
    -> NodeId {
  const auto ancestor = nodes_.find(parent);
  if (parent != 0 && ancestor == nodes_.end()) {
    VULKGRAPH_SCENE_ERROR("Cannot add a scene node to parent {}", parent);
  }
  if (next_id_ == 0) {
    VULKGRAPH_SCENE_ERROR("Scene node IDs exhausted");
  }

  const auto id = next_id_;
  const auto parentNode = ancestor == nodes_.end()
                              ? std::nullopt
                              : std::optional{std::cref(ancestor->second)};
  auto named = names_.end();
  if (!name.empty()) {
    const auto [entry, inserted] = names_.try_emplace(std::string(name), id);
    if (!inserted) {
      VULKGRAPH_SCENE_ERROR("Duplicate scene node name '{}'", name);
    }
    named = entry;
  }

  try {
    if (named != names_.end()) {
      node_names_.try_emplace(id, named->first);
    }
    const auto entry = parents_.try_emplace(id, parent, parentNode).first;
    children_.emplace(parent, id);
    nodes_.try_emplace(id, resources_, prefab, entry->second.second, name);
  } catch (...) {
    children_.erase({parent, id});
    parents_.erase(id);
    if (named != names_.end()) {
      node_names_.erase(id);
      names_.erase(named);
    }
    throw;
  }
  ++next_id_;
  for (const auto &child : prefab.children) {
    add(child, id, {});
  }
  return id;
}

auto Scene::add(std::string_view prefab, std::string_view parent,
                std::string_view name) -> NodeId {
  return add(prefab, id(parent), name);
}

void Scene::reparent(NodeId id, NodeId parent) {
  const auto previous = this->parent(id);
  if (previous == parent) {
    return;
  }
  for (auto ancestor = parent; ancestor != 0;
       ancestor = this->parent(ancestor)) {
    if (ancestor == id) {
      VULKGRAPH_SCENE_ERROR("Reparenting scene node {} creates a cycle", id);
    }
  }
  const auto parentNode =
      parent == 0 ? std::nullopt : std::optional{std::cref(node(parent))};
  children_.emplace(parent, id);
  children_.erase({previous, id});
  parents_.find(id)->second = {parent, parentNode};
}

void Scene::reparent(NodeId nodeId, std::string_view parent) {
  reparent(nodeId, id(parent));
}

void Scene::reparent(std::string_view name, NodeId parent) {
  reparent(id(name), parent);
}

void Scene::reparent(std::string_view name, std::string_view parent) {
  reparent(id(name), id(parent));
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
  for (auto entry = removed.rbegin(); entry != removed.rend(); ++entry) {
    erase(*entry);
  }
}

void Scene::erase(NodeId id) noexcept {
  const auto parent = parents_.find(id);
  children_.erase({parent->second.first, id});
  nodes_.erase(id);
  parents_.erase(parent);
  const auto name = node_names_.find(id);
  if (name != node_names_.end()) {
    const auto named = names_.find(name->second);
    node_names_.erase(name);
    names_.erase(named);
  }
}

void Scene::remove(std::string_view name) {
  const auto found = names_.find(name);
  if (found != names_.end()) {
    remove(found->second);
  }
}

auto Scene::contains(NodeId id) const -> bool {
  return nodes_.find(id) != nodes_.end();
}

auto Scene::contains(std::string_view name) const -> bool {
  return names_.find(name) != names_.end();
}

auto Scene::node(NodeId id) -> SceneNode & {
  return const_cast<SceneNode &>(std::as_const(*this).node(id));
}

auto Scene::node(NodeId id) const -> const SceneNode & {
  const auto found = nodes_.find(id);
  if (found == nodes_.end()) {
    VULKGRAPH_SCENE_ERROR("Unknown scene node {}", id);
  }
  return found->second;
}

auto Scene::node(std::string_view name) -> SceneNode & {
  return node(id(name));
}

auto Scene::node(std::string_view name) const -> const SceneNode & {
  return node(id(name));
}

auto Scene::instances() const -> std::vector<NodeId> {
  std::vector<NodeId> result;
  result.reserve(nodes_.size());
  for (const auto &entry : nodes_) {
    if (!entry.second.primitives().empty()) {
      result.push_back(entry.first);
    }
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

auto Scene::children(std::string_view parent) const -> std::vector<NodeId> {
  return children(id(parent));
}

auto Scene::parent(NodeId id) const -> NodeId {
  const auto found = parents_.find(id);
  if (found == parents_.end()) {
    VULKGRAPH_SCENE_ERROR("Unknown scene node {}", id);
  }
  return found->second.first;
}

auto Scene::parent(std::string_view name) const -> NodeId {
  return parent(id(name));
}

auto Scene::id(std::string_view name) const -> NodeId {
  const auto found = names_.find(name);
  if (found == names_.end()) {
    VULKGRAPH_SCENE_ERROR("Unknown scene node name '{}'", name);
  }
  return found->second;
}

} // namespace vulkgraph::scene
