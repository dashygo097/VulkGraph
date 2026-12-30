#pragma once

#include "vulkgraph/scene/scene.hh"
#include <cstddef>
#include <optional>
#include <vector>

namespace vulkgraph::ui {

struct TransformEdit {
  scene::NodeId node;
  scene::NodeId parent;
  glm::mat4 before;
  glm::mat4 after;
};

class SceneEditor {
public:
  explicit SceneEditor(scene::Scene &scene) noexcept : scene_(scene) {}
  ~SceneEditor() = default;

  SceneEditor(const SceneEditor &) = delete;
  auto operator=(const SceneEditor &) -> SceneEditor & = delete;

  void begin(scene::NodeId node);
  void setDraft(const glm::mat4 &transform);
  void preview(const glm::mat4 &transform);
  void commit();
  void cancel() noexcept;
  void reset(scene::NodeId node);
  void clear() noexcept;

  [[nodiscard]] auto draft(scene::NodeId node) const -> const glm::mat4 &;
  [[nodiscard]] auto editing() const noexcept -> scene::NodeId {
    return active_ ? active_->node : 0;
  }
  [[nodiscard]] auto previewing() const noexcept -> bool { return previewing_; }
  [[nodiscard]] auto canUndo() const noexcept -> bool { return cursor_ > 0; }
  [[nodiscard]] auto canRedo() const noexcept -> bool {
    return cursor_ < history_.size();
  }
  void undo();
  void redo();

private:
  [[nodiscard]] auto matches(const TransformEdit &edit,
                             const glm::mat4 &expected) const -> bool;

  // dependencies
  scene::Scene &scene_;

  // state
  std::optional<TransformEdit> active_{};
  std::vector<TransformEdit> history_{};
  size_t cursor_{0};
  bool previewing_{false};
};

} // namespace vulkgraph::ui
