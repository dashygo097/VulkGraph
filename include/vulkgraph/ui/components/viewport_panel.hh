#pragma once

#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include <functional>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <vulkan/vulkan.h>

namespace vulkgraph::exec {
class Graph;
class OverlayPass;
class Pass;
} // namespace vulkgraph::exec

namespace vulkgraph::scene {
class Camera;
class Scene;
} // namespace vulkgraph::scene

namespace vulkgraph::ui {

class SceneEditor;
class TexturePreview;

class ViewportPanel final : public UiComponent {
public:
  ViewportPanel(VkViewport &viewport, bool &focused, bool &hovered,
                scene::Scene &scene, scene::Camera &camera,
                const Selection &selection, SceneEditor &editor);
  void bindGraph(exec::Graph &graph, const exec::Pass &output);
  void unbindGraph() noexcept;
  void show(std::string_view pass, VkImageAspectFlagBits aspect);
  void focusSelection();
  void prepare(VkDescriptorSet texture, TexturePreview &preview,
               bool inputBlocked);
  void clearPreview() noexcept { preview_.reset(); }
  [[nodiscard]] auto fullscreenRequested() noexcept -> bool {
    return std::exchange(fullscreen_requested_, false);
  }

  void flipY(bool flip) noexcept { flip_y_ = flip; }
  void aspect(float ratio) noexcept { canvas_aspect_ = ratio; }
  [[nodiscard]] auto flipY() const noexcept -> bool { return flip_y_; }
  void renderFullscreen();

  [[nodiscard]] auto inputItemId() const noexcept -> ImGuiID {
    return input_item_id_;
  }
  [[nodiscard]] auto capturesInput() const noexcept -> bool {
    return transform_node_ != 0 || blocked_until_release_ ||
           transform_controls_hovered_;
  }

private:
  void render() override;
  void drawOutput();
  void drawTransform(ImDrawList &draw, ImVec2 position, ImVec2 size);
  void cancelTransform() noexcept;
  [[nodiscard]] auto windowFlags() const noexcept -> ImGuiWindowFlags override;

  VkViewport &viewport_;
  bool &focused_;
  bool &hovered_;
  scene::Scene &scene_;
  scene::Camera &camera_;
  const Selection &selection_;
  SceneEditor &editor_;
  ImGuiID input_item_id_{0};
  int transform_operation_;
  bool local_axes_{false};
  bool snapping_{false};
  glm::vec3 snap_steps_{0.25f, 15.0f, 0.10f};
  uint64_t transform_node_{0};
  glm::vec4 translation_plane_{};
  bool input_blocked_{false};
  bool blocked_until_release_{false};
  bool transform_controls_hovered_{false};
  VkDescriptorSet texture_{VK_NULL_HANDLE};
  bool flip_y_{false};
  bool fullscreen_requested_{false};
  std::optional<std::reference_wrapper<TexturePreview>> preview_{};
  std::vector<std::pair<std::reference_wrapper<const exec::Pass>,
                        VkImageAspectFlagBits>>
      outputs_{};
  std::vector<std::reference_wrapper<exec::OverlayPass>> overlays_{};
  std::unordered_map<std::string, bool> overlay_visibility_{};
  ImVec2 depth_range_{0.0f, 1.0f};
  std::string output_{};
  VkImageAspectFlagBits aspect_{VK_IMAGE_ASPECT_COLOR_BIT};
  float canvas_aspect_{0.0f};
};

} // namespace vulkgraph::ui
