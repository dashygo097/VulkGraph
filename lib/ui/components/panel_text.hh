#pragma once

#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <string_view>

namespace vulkgraph::ui {

inline void panelText(std::string_view text, ImGuiCol color = ImGuiCol_Text) {
  const char *begin = text.empty() ? "" : text.data();
  const char *end = begin + text.size();
  const float availableWidth = ImGui::GetContentRegionAvail().x;
  const bool wrap = availableWidth >= ImGui::GetFontSize() * 8.0f;

  ImGui::PushTextWrapPos(wrap ? 0.0f : -1.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(color));
  ImGui::TextUnformatted(begin, end);
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();

  if (!wrap && ImGui::CalcTextSize(begin, end).x > availableWidth) {
    ImGui::SetItemTooltip("%.*s", static_cast<int>(text.size()), begin);
  }
}

inline auto resourceRow(const std::string &name, bool selected) -> bool {
  const auto position = ImGui::GetCursorScreenPos();
  const auto width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  const auto size = ImGui::CalcTextSize(name.data(), name.data() + name.size());
  ImGui::PushID(name.data(), name.data() + name.size());
  if (selected) {
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,
                          ImGui::GetStyleColorVec4(ImGuiCol_Header));
  }
  const bool activated =
      ImGui::Selectable("##resource", selected, 0, {width, size.y});
  if (selected) {
    ImGui::PopStyleColor();
  }
  if (ImGui::IsItemVisible()) {
    const ImVec2 end{position.x + width, position.y + size.y};
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), position, end, end.x,
                              name.data(), name.data() + name.size(), &size);
    if (size.x > width) {
      ImGui::SetItemTooltip("%s", name.c_str());
    }
  }
  ImGui::PopID();
  return activated;
}

} // namespace vulkgraph::ui
