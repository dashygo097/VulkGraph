#include "vulkgraph/ui/components/resources_panel.hh"
#include "../icons.hh"
#include "panel_text.hh"
#include "vulkgraph/resource/buffers/uniform_buffer.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/material.hh"
#include <algorithm>

namespace vulkgraph::ui {

ResourcesPanel::ResourcesPanel(const scene::ResourceTree &resources,
                               Selection &selection)
    : UiComponent("Resources"), resources_(resources), selection_(selection) {}

void ResourcesPanel::render() {
  ImGui::SetNextItemWidth(-1.0f);
  if (ImGui::InputTextWithHint("##resource_filter", "Filter resources...",
                               filter_.InputBuf, sizeof(filter_.InputBuf))) {
    filter_.Build();
  }
  if (ImGui::BeginChild("ResourceTreeScrollRegion")) {
    auto paths = resources_.paths();
    const bool hasResources = !paths.empty();
    paths.erase(std::remove_if(paths.begin(), paths.end(),
                               [this](const auto &path) {
                                 return !filter_.PassFilter(path.c_str());
                               }),
                paths.end());
    if (paths.empty()) {
      panelMessage(hasResources ? "No matching resources." : "No resources.");
    }
    auto current = paths.cbegin();
    ImGui::PushID("virtual_resources");
    renderDirectory(current, paths.cend(), "/");
    ImGui::PopID();
  }
  ImGui::EndChild();
}

void ResourcesPanel::renderDirectory(
    std::vector<std::string>::const_iterator &current,
    std::vector<std::string>::const_iterator end, std::string_view directory) {
  const auto flags = ImGuiTreeNodeFlags_SpanAvailWidth |
                     ImGuiTreeNodeFlags_DefaultOpen |
                     ImGuiTreeNodeFlags_OpenOnArrow;
  while (current != end &&
         std::string_view(*current).substr(0, directory.size()) == directory) {
    const auto &path = *current;
    const auto relative = std::string_view(path).substr(directory.size());
    const auto separator = relative.find('/');
    if (separator != std::string_view::npos) {
      const auto child =
          std::string_view(path).substr(0, directory.size() + separator + 1);
      const std::string name(relative.substr(0, separator));
      if (ImGui::TreeNodeEx(name.c_str(), flags, "%s  %s", icons::folder,
                            name.c_str())) {
        renderDirectory(current, end, child);
        ImGui::TreePop();
      } else {
        do {
          ++current;
        } while (current != end &&
                 std::string_view(*current).substr(0, child.size()) == child);
      }
      continue;
    }
    auto type = SelectionType::Resource;
    std::string_view icon = icons::file;
    ImU32 color = 0;
    if (resources_.find<scene::Mesh>(path)) {
      type = SelectionType::Mesh;
      icon = icons::mesh;
      color = ImGui::GetColorU32(mesh_color_);
    } else if (resources_.find<scene::Prefab>(path)) {
      icon = icons::prefab;
      color = ImGui::GetColorU32(prefab_color_);
    } else if (resources_.find<scene::Material>(path)) {
      type = SelectionType::Material;
      icon = icons::material;
      color = ImGui::GetColorU32(material_color_);
    } else if (resources_.find<res::UniformBuffer>(path) ||
               resources_.find<std::vector<res::UniformBuffer>>(path)) {
      type = SelectionType::UniformBuffer;
      icon = icons::buffer;
      color = ImGui::GetColorU32(buffer_color_);
    } else if (resources_.find<res::Texture2D>(path)) {
      type = SelectionType::Texture;
      icon = icons::texture;
      color = ImGui::GetColorU32(texture_color_);
    } else if (resources_.find<res::Cubemap>(path)) {
      type = SelectionType::Cubemap;
      icon = icons::cubemap;
      color = ImGui::GetColorU32(texture_color_);
    }
    ImGui::PushID(path.c_str());
    if (resourceRow(relative,
                    selection_.type == type && selection_.name == path, icon,
                    color)) {
      selection_ = {type, path};
    }
    ImGui::PopID();
    ++current;
  }
}

void ResourcesPanel::applyTheme(const Theme &theme, ThemeColorSpace target) {
  mesh_color_ = theme.color(ThemeColor::Mesh, target);
  prefab_color_ = theme.color(ThemeColor::Prefab, target);
  material_color_ = theme.color(ThemeColor::Material, target);
  texture_color_ = theme.color(ThemeColor::Texture, target);
  buffer_color_ = theme.color(ThemeColor::Buffer, target);
}

} // namespace vulkgraph::ui
