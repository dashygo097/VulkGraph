#pragma once

#include "vulkgraph/scene/scene_node.hh"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vulkgraph::scene {

using NodeId = uint64_t;

class ResourceTree;

class Scene {
public:
  explicit Scene(const ResourceTree &resources) noexcept;
  ~Scene();

  Scene(const ResourceTree &&) = delete;

  Scene(const Scene &) = delete;
  auto operator=(const Scene &) -> Scene & = delete;

  auto add(std::string_view prefab, NodeId parent = 0,
           std::string_view name = {}) -> NodeId;
  auto add(std::string_view prefab, std::string_view parent,
           std::string_view name = {}) -> NodeId;
  void reparent(NodeId id, NodeId parent);
  void reparent(NodeId id, std::string_view parent);
  void reparent(std::string_view name, NodeId parent);
  void reparent(std::string_view name, std::string_view parent);
  void remove(NodeId id);
  void remove(std::string_view name);

  [[nodiscard]] auto id(std::string_view name) const -> NodeId;
  [[nodiscard]] auto contains(NodeId id) const -> bool;
  [[nodiscard]] auto contains(std::string_view name) const -> bool;
  [[nodiscard]] auto node(NodeId id) -> SceneNode &;
  [[nodiscard]] auto node(NodeId id) const -> const SceneNode &;
  [[nodiscard]] auto node(std::string_view name) -> SceneNode &;
  [[nodiscard]] auto node(std::string_view name) const -> const SceneNode &;
  [[nodiscard]] auto instances() const -> std::vector<NodeId>;
  [[nodiscard]] auto children(NodeId parent = 0) const -> std::vector<NodeId>;
  [[nodiscard]] auto children(std::string_view parent) const
      -> std::vector<NodeId>;
  [[nodiscard]] auto parent(NodeId id) const -> NodeId;
  [[nodiscard]] auto parent(std::string_view name) const -> NodeId;

private:
  // dependencies
  const ResourceTree &resources_;

  // components
  std::map<
      NodeId,
      std::pair<NodeId, std::optional<std::reference_wrapper<const SceneNode>>>>
      parents_{};
  std::map<NodeId, SceneNode> nodes_{};
  std::set<std::pair<NodeId, NodeId>> children_{};
  std::map<std::string, NodeId, std::less<>> names_{};
  std::map<NodeId, std::string_view> node_names_{};
  NodeId next_id_{1};

  // helpers
  auto add(const Prefab &prefab, NodeId parent, std::string_view name)
      -> NodeId;
  void erase(NodeId id) noexcept;
};

} // namespace vulkgraph::scene
