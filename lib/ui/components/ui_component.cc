#include "vulkgraph/ui/components/ui_component.hh"
#include <imgui_internal.h>

namespace vulkgraph::ui {

UiComponent::UiComponent(std::string name, bool defaultOpen, PanelRegion region)
    : name_(std::move(name)), region_(region), open_(defaultOpen),
      default_open_(defaultOpen) {}

void UiComponent::renderWindow() {
  const auto *window = ImGui::FindWindowByName(name_.c_str());
  const auto *node = window ? window->DockNode : nullptr;
  const auto &next = ImGui::GetCurrentContext()->NextWindowData;
  auto windowClass = (next.HasFlags & ImGuiNextWindowDataFlags_HasWindowClass)
                         ? next.WindowClass
                         : ImGuiWindowClass{};
  if (node && node->TabBar) {
    const auto &tabs = *node->TabBar;
    const auto active =
        tabs.NextSelectedTabId ? tabs.NextSelectedTabId : tabs.SelectedTabId;
    if (active && active != window->TabId) {
      windowClass.TabItemFlagsOverrideSet |= ImGuiTabItemFlags_NoCloseButton;
    }
  }
  ImGui::SetNextWindowClass(&windowClass);
  ImGui::SetNextWindowSize(
      ImVec2(ImGui::GetFontSize() * 32.0f, ImGui::GetFontSize() * 24.0f),
      ImGuiCond_FirstUseEver);
  if (ImGui::Begin(name_.c_str(), &open_,
                   windowFlags() | ImGuiWindowFlags_NoCollapse)) {
    render();
  }

  ImGui::End();
}

} // namespace vulkgraph::ui
