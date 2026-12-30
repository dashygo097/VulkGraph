#include "vulkgraph/ui/components/scene_panel.hh"
#include "vulkgraph/ui/components/viewport_panel.hh"
#include "panel_text.hh"
#include "vulkgraph/ui/icons.hh"
#include <string>

namespace vulkgraph::ui {

ScenePanel::ScenePanel(const scene::Scene &scene, Selection &selection,
                       ViewportPanel &viewport)
    : UiComponent("Scene"), scene_(scene), selection_(selection),
      viewport_(viewport) {}

void ScenePanel::render() {
  if (selection_.type == SelectionType::Node &&
      !scene_.contains(selection_.instance)) {
    selection_ = {};
  }
  ImGui::SetNextItemWidth(-1.0f);
  if (ImGui::InputTextWithHint("##node_filter", "Filter nodes...",
                               filter_.InputBuf, sizeof(filter_.InputBuf))) {
    filter_.Build();
  }
  if (ImGui::BeginChild("##node_list")) {
    std::set<scene::NodeId> visible;
    if (filter_.IsActive()) {
      for (const auto id : scene_.instances()) {
        const auto &name = scene_.node(id).name();
        if (filter_.PassFilter(name.c_str())) {
          for (auto node = id; node != 0 && visible.insert(node).second;
               node = scene_.parent(node)) {
          }
        }
      }
    }
    const auto roots = scene_.children();
    if (roots.empty()) {
      panelMessage("No scene nodes.");
    } else if (filter_.IsActive() && visible.empty()) {
      panelMessage("No matching nodes.");
    } else {
      ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,
                          ImGui::GetFontSize() * treeIndentScale);
      tree(roots, visible);
      ImGui::PopStyleVar();
    }
  }
  ImGui::EndChild();
}

void ScenePanel::tree(const std::vector<scene::NodeId> &nodes,
                      const std::set<scene::NodeId> &visible) {
  for (const auto id : nodes) {
    if (filter_.IsActive() && visible.find(id) == visible.end()) {
      continue;
    }
    const auto &name = scene_.node(id).name();
    const auto key = std::to_string(id);
    const bool selected =
        selection_.type == SelectionType::Node && selection_.instance == id;
    const auto children = scene_.children(id);
    const bool branch = !children.empty();
    ImGuiTreeNodeFlags flags = 0;
    if (branch) {
      flags |= ImGuiTreeNodeFlags_DefaultOpen;
    } else {
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (selected) {
      flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (branch && filter_.IsActive()) {
      ImGui::SetNextItemOpen(true);
    }
    const bool expanded = treeRow(key.c_str(), name, icons::node,
                                  ImGui::GetColorU32(node_color_), flags);
    if (ImGui::IsItemClicked() || ImGui::IsItemActivated()) {
      selection_ = {SelectionType::Node, name, id};
      if (ImGui::IsItemClicked() &&
          ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        viewport_.focusSelection();
      }
    }
    if (ImGui::BeginPopupContextItem()) {
      if (ImGui::MenuItem("Focus in Viewport")) {
        selection_ = {SelectionType::Node, name, id};
        viewport_.focusSelection();
      }
      ImGui::EndPopup();
    }
    if (expanded && branch) {
      tree(children, visible);
      ImGui::TreePop();
    }
  }
}

void ScenePanel::applyTheme(const Theme &theme, ThemeColorSpace target) {
  node_color_ = theme.color(ThemeColor::Node, target);
}

} // namespace vulkgraph::ui
