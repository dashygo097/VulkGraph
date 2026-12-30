#pragma once

#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include <imgui.h>
#include <set>

namespace vulkgraph::ui {

class ViewportPanel;

class ScenePanel final : public UiComponent {
public:
  ScenePanel(const scene::Scene &scene, Selection &selection, ViewportPanel &viewport);

private:
  void render() override;
  void tree(const std::vector<scene::NodeId> &nodes,
            const std::set<scene::NodeId> &visible);
  void applyTheme(const Theme &theme, ThemeColorSpace target) override;

  // dependencies
  const scene::Scene &scene_;
  Selection &selection_;
  ViewportPanel &viewport_;

  // components
  ImGuiTextFilter filter_{};
  ImVec4 node_color_{};
};

} // namespace vulkgraph::ui
