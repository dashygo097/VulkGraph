#include "vulkgraph/ui/components/scene_panel.hh"
#include "../icons.hh"
#include "panel_text.hh"
#include <algorithm>
#include <string>

namespace vulkgraph::ui {

ScenePanel::ScenePanel(const scene::Scene &scene, Selection &selection)
    : UiComponent("Scene"), scene_(scene), selection_(selection) {}

void ScenePanel::render() {
  if (selection_.type == SelectionType::Instance &&
      !scene_.contains(selection_.instance)) {
    selection_ = {};
  }
  ImGui::SetNextItemWidth(-1.0f);
  if (ImGui::InputTextWithHint("##instance_filter", "Filter instances...",
                               filter_.InputBuf, sizeof(filter_.InputBuf))) {
    filter_.Build();
  }
  if (ImGui::BeginChild("##instance_list")) {
    std::set<scene::InstanceId> visible;
    if (filter_.IsActive()) {
      for (const auto id : scene_.instances()) {
        const auto &name = scene_.name(id);
        if (filter_.PassFilter(name.c_str())) {
          for (auto node = id; node != 0 && visible.insert(node).second;
               node = scene_.parent(node)) {
          }
        }
      }
    }
    const auto roots = scene_.children();
    if (roots.empty()) {
      panelMessage("No scene instances.");
    } else if (filter_.IsActive() && visible.empty()) {
      panelMessage("No matching instances.");
    } else {
      tree(roots, visible);
    }
  }
  ImGui::EndChild();
}

void ScenePanel::tree(const std::vector<scene::InstanceId> &nodes,
                      const std::set<scene::InstanceId> &visible) {
  const auto &style = ImGui::GetStyle();
  const float em = ImGui::GetFontSize();
  const float gap = style.ItemInnerSpacing.x * 0.5f;
  const float indent =
      std::clamp(ImGui::GetContentRegionAvail().x - em * 5.0f, 0.0f,
                 std::min(style.IndentSpacing, em * 0.8f));
  ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, indent);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(gap, style.FramePadding.y));
  for (const auto id : nodes) {
    if (filter_.IsActive() && visible.find(id) == visible.end()) {
      continue;
    }
    const auto &name = scene_.name(id);
    const auto key = std::to_string(id);
    const bool selected =
        selection_.type == SelectionType::Instance && selection_.instance == id;
    const auto children = scene_.children(id);
    const bool branch = !children.empty();
    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_FramePadding |
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DrawLinesNone |
        ImGuiTreeNodeFlags_NavLeftJumpsToParent;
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
    const auto origin = ImGui::GetCursorScreenPos();
    const bool expanded =
        ImGui::TreeNodeEx(key.c_str(), flags, "%s", " ") && branch;
    if (ImGui::IsItemClicked() || ImGui::IsItemActivated()) {
      selection_ = {SelectionType::Instance, name, id};
    }
    treeLabel(name, icons::instance, ImGui::GetColorU32(instance_color_),
              origin, branch);
    if (expanded) {
      tree(children, visible);
      ImGui::TreePop();
    }
  }
  ImGui::PopStyleVar(2);
}

void ScenePanel::applyTheme(const Theme &theme, ThemeColorSpace target) {
  instance_color_ = theme.color(ThemeColor::Instance, target);
}

} // namespace vulkgraph::ui
