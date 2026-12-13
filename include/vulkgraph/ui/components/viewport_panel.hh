#pragma once

#include "vulkgraph/ui/components/ui_component.hh"
#include <functional>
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

namespace vulkgraph::ui {

class TexturePreview;

class ViewportPanel final : public UiComponent {
public:
  ViewportPanel(VkViewport &viewport, bool &focused, bool &hovered);
  void bindGraph(exec::Graph &graph, const exec::Pass &output);
  void unbindGraph() noexcept;
  void show(std::string_view pass, VkImageAspectFlagBits aspect);
  void prepare(uint32_t frame, VkDescriptorSet texture,
               TexturePreview &preview);
  void clearPreview() noexcept { preview_.reset(); }
  [[nodiscard]] auto fullscreenRequested() noexcept -> bool {
    return std::exchange(fullscreen_requested_, false);
  }

  void flipY(bool flip) noexcept { flip_y_ = flip; }
  void aspect(float ratio) noexcept { canvas_aspect_ = ratio; }
  [[nodiscard]] auto displayAspect() const noexcept -> float {
    return canvas_aspect_ > 0.0f ? canvas_aspect_ : displayed_aspect_;
  }
  [[nodiscard]] auto flipY() const noexcept -> bool { return flip_y_; }
  void renderFullscreen();

  [[nodiscard]] auto inputItemId() const noexcept -> ImGuiID {
    return input_item_id_;
  }

private:
  void render() override;
  void drawOutput();
  [[nodiscard]] auto windowFlags() const noexcept -> ImGuiWindowFlags override;

  VkViewport &viewport_;
  bool &focused_;
  bool &hovered_;
  ImGuiID input_item_id_{0};
  VkDescriptorSet texture_{VK_NULL_HANDLE};
  bool flip_y_{false};
  bool fullscreen_requested_{false};
  uint32_t frame_index_{0};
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
  float displayed_aspect_{0.0f};
  bool select_tab_{false};
};

} // namespace vulkgraph::ui
