#pragma once

#include <cstddef>
#include <cstdint>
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

class Material;
class Mesh;
class ResourceTree;
struct SceneInstance;

using InstanceId = uint64_t;

class Scene {
public:
  explicit Scene(const ResourceTree &resources) noexcept;
  ~Scene();

  Scene(const ResourceTree &&) = delete;

  Scene(const Scene &) = delete;
  auto operator=(const Scene &) -> Scene & = delete;

  auto add(std::string_view prefab, InstanceId parent = 0) -> InstanceId;
  void reparent(InstanceId instance, InstanceId parent);
  void remove(InstanceId id);
  void reset(InstanceId id);

  [[nodiscard]] auto contains(InstanceId id) const -> bool;
  [[nodiscard]] auto instances() const -> std::vector<InstanceId>;
  [[nodiscard]] auto children(InstanceId parent = 0) const
      -> std::vector<InstanceId>;
  [[nodiscard]] auto parent(InstanceId id) const -> InstanceId;
  [[nodiscard]] auto name(InstanceId id) const -> const std::string &;
  [[nodiscard]] auto mesh(InstanceId id) const -> const Mesh &;
  [[nodiscard]] auto material(InstanceId id) const
      -> std::optional<std::reference_wrapper<const Material>>;
  void localModel(InstanceId id, const glm::mat4 &value);
  [[nodiscard]] auto localModel(InstanceId id) const -> const glm::mat4 &;
  [[nodiscard]] auto model(InstanceId id) const -> glm::mat4;

private:
  // dependencies
  const ResourceTree &resources_;

  // components
  std::vector<SceneInstance> instances_;
  std::map<InstanceId, size_t> slots_{};
  std::set<std::pair<InstanceId, InstanceId>> children_{};
  InstanceId next_id_{1};

  [[nodiscard]] auto slot(InstanceId id) const -> size_t;
};

} // namespace vulkgraph::scene
