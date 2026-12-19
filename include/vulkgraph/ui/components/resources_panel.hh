#pragma once

#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include <imgui.h>

namespace vulkgraph::ui {

class ResourcesPanel final : public UiComponent {
public:
  ResourcesPanel(const scene::ResourceTree &resources, Selection &selection);

private:
  void render() override;
  void applyTheme(const Theme &theme, ThemeColorSpace target) override;
  void renderDirectory(std::vector<std::string>::const_iterator &current,
                       std::vector<std::string>::const_iterator end,
                       std::string_view directory);

  // dependencies
  const scene::ResourceTree &resources_;
  Selection &selection_;

  // components
  ImGuiTextFilter filter_{};
  ImVec4 mesh_color_{};
  ImVec4 prefab_color_{};
  ImVec4 material_color_{};
  ImVec4 texture_color_{};
  ImVec4 buffer_color_{};
};

} // namespace vulkgraph::ui
