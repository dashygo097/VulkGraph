#include "vulkgraph/ui/components/viewport_panel.hh"
#include <imgui.h>

namespace vulkgraph::ui {

ViewportPanel::ViewportPanel(VkViewport &viewport, bool &focused, bool &hovered)
    : UiComponent("Viewport", true, PanelRegion::Workspace),
      viewport_(viewport), focused_(focused), hovered_(hovered) {}

auto ViewportPanel::windowFlags() const noexcept -> ImGuiWindowFlags {
  return ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
         ImGuiWindowFlags_NoScrollWithMouse;
}

void ViewportPanel::renderWindow() {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  UiComponent::renderWindow();
  ImGui::PopStyleVar();
}

void ViewportPanel::render() {
  focused_ = false;
  hovered_ = false;
  input_item_id_ = 0;
  viewport_ = {};
  const ImVec2 panelSize = ImGui::GetContentRegionAvail();
  if (panelSize.x < 1.0f || panelSize.y < 1.0f) {
    return;
  }

  if (texture_ == VK_NULL_HANDLE) {
    ImGui::TextDisabled("No render output");
    return;
  }

  const ImVec2 imagePosition = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##viewport_input", panelSize);
  input_item_id_ = ImGui::GetItemID();
  const ImVec2 imageEnd{imagePosition.x + panelSize.x,
                        imagePosition.y + panelSize.y};
  const ImVec2 uv0{0.0f, flip_y_ ? 1.0f : 0.0f};
  const ImVec2 uv1{1.0f, flip_y_ ? 0.0f : 1.0f};
  ImGui::GetWindowDrawList()->AddImage(
      reinterpret_cast<ImTextureID>(texture_), imagePosition, imageEnd, uv0,
      uv1, ImGui::GetColorU32(ImVec4{1.0f, 1.0f, 1.0f, 1.0f}));

  viewport_.x = imagePosition.x;
  viewport_.y = imagePosition.y;
  viewport_.width = panelSize.x;
  viewport_.height = panelSize.y;
  viewport_.minDepth = 0.0f;
  viewport_.maxDepth = 1.0f;
  focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  hovered_ = ImGui::IsItemHovered();
}

void ViewportPanel::renderFullscreen(VkDescriptorSet texture) {
  texture_ = texture;
  render();
}

} // namespace vulkgraph::ui
