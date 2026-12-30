#include "vulkgraph/ui/scene_editor.hh"
#include <cmath>

namespace vulkgraph::ui {

void SceneEditor::begin(scene::NodeId id) {
  if (editing() == id) {
    return;
  }
  cancel();
  if (scene_.contains(id)) {
    const auto &transform = scene_.node(id).transform();
    active_ = TransformEdit{id, scene_.parent(id), transform, transform};
  }
}

auto SceneEditor::draft(scene::NodeId id) const -> const glm::mat4 & {
  return editing() == id && active_ ? active_->after
                                    : scene_.node(id).transform();
}

void SceneEditor::setDraft(const glm::mat4 &transform) {
  if (!active_) {
    return;
  }
  for (glm::length_t column = 0; column < transform.length(); ++column) {
    for (glm::length_t row = 0; row < transform[column].length(); ++row) {
      if (!std::isfinite(transform[column][row])) {
        return;
      }
    }
  }
  active_->after = transform;
}

void SceneEditor::preview(const glm::mat4 &transform) {
  if (active_ && matches(*active_, active_->after)) {
    setDraft(transform);
    scene_.node(active_->node).transform(active_->after);
    previewing_ = true;
  }
}

void SceneEditor::commit() {
  if (active_ && active_->before != active_->after &&
      (matches(*active_, active_->before) ||
       matches(*active_, active_->after))) {
    if (cursor_ == history_.size()) {
      history_.push_back(*active_);
    } else {
      history_[cursor_] = *active_;
      history_.erase(history_.begin() + cursor_ + 1, history_.end());
    }
    ++cursor_;
    scene_.node(active_->node).transform(active_->after);
  }
  active_.reset();
  previewing_ = false;
}

void SceneEditor::cancel() noexcept {
  if (active_ && matches(*active_, active_->after)) {
    scene_.node(active_->node).transform(active_->before);
  }
  active_.reset();
  previewing_ = false;
}

void SceneEditor::reset(scene::NodeId id) {
  begin(id);
  if (active_) {
    auto &node = scene_.node(id);
    node.reset();
    const auto initial = node.transform();
    node.transform(active_->before);
    setDraft(initial);
    commit();
  }
}

void SceneEditor::clear() noexcept {
  cancel();
  history_.clear();
  cursor_ = 0;
}

void SceneEditor::undo() {
  cancel();
  while (cursor_ > 0) {
    const auto &edit = history_[--cursor_];
    if (matches(edit, edit.after)) {
      scene_.node(edit.node).transform(edit.before);
      return;
    }
  }
}

void SceneEditor::redo() {
  cancel();
  while (cursor_ < history_.size()) {
    const auto &edit = history_[cursor_++];
    if (matches(edit, edit.before)) {
      scene_.node(edit.node).transform(edit.after);
      return;
    }
  }
}

auto SceneEditor::matches(const TransformEdit &edit,
                          const glm::mat4 &expected) const -> bool {
  return scene_.contains(edit.node) &&
         scene_.parent(edit.node) == edit.parent &&
         scene_.node(edit.node).transform() == expected;
}

} // namespace vulkgraph::ui
