#pragma once

#include "vulkgraph/scene/scene_node.hh"
#include <cstddef>
#include <functional>
#include <glm/mat4x4.hpp>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vulkgraph::scene {

class ResourceTree;

class Scene {
public:
  explicit Scene(const ResourceTree &resources) noexcept;
  ~Scene();

  Scene(const ResourceTree &&) = delete;

  Scene(const Scene &) = delete;
  auto operator=(const Scene &) -> Scene & = delete;

  auto add(std::string_view prefab, NodeId parent = 0) -> NodeId;
  void reparent(NodeId instance, NodeId parent);
  void remove(NodeId id);
  void reset(NodeId id);

  [[nodiscard]] auto contains(NodeId id) const -> bool;
  [[nodiscard]] auto instances() const -> std::vector<NodeId>;
  [[nodiscard]] auto children(NodeId parent = 0) const -> std::vector<NodeId>;
  [[nodiscard]] auto parent(NodeId id) const -> NodeId;
  [[nodiscard]] auto name(NodeId id) const -> const std::string &;
  [[nodiscard]] auto mesh(NodeId id) const -> const Mesh &;
  [[nodiscard]] auto material(NodeId id) const
      -> std::optional<std::reference_wrapper<const Material>>;
  void localModel(NodeId id, const glm::mat4 &value);
  [[nodiscard]] auto localModel(NodeId id) const -> const glm::mat4 &;
  [[nodiscard]] auto model(NodeId id) const -> glm::mat4;

private:
  // dependencies
  const ResourceTree &resources_;

  // components
  std::vector<SceneNode> instances_;
  std::map<NodeId, size_t> slots_{};
  std::set<std::pair<NodeId, NodeId>> children_{};
  NodeId next_id_{1};

  [[nodiscard]] auto slot(NodeId id) const -> size_t;
};

} // namespace vulkgraph::scene
