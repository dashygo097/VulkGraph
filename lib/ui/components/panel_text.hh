#pragma once

#include "vulkgraph/ui/theme.hh"
#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <string_view>

namespace vulkgraph::ui {

inline void panelText(std::string_view text, ImGuiCol color = ImGuiCol_Text) {
  const auto *window = ImGui::GetCurrentWindowRead();
  if (window->SkipItems) {
    return;
  }
  const char *begin = text.empty() ? "" : text.data();
  const char *end = begin + text.size();
  const auto line = text.substr(0, text.find('\n'));
  const char *lineEnd = begin + line.size();
  const float width = (window->Flags & ImGuiWindowFlags_AlwaysAutoResize)
                          ? ImGui::GetFontSize() * 36.0f
                          : std::max(1.0f, ImGui::GetContentRegionAvail().x);
  const auto size = ImGui::CalcTextSize(begin, lineEnd);

  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(color));
  if (size.x <= width) {
    ImGui::PushTextWrapPos(-1.0f);
    ImGui::TextUnformatted(begin, lineEnd);
    ImGui::PopTextWrapPos();
  } else {
    auto origin = ImGui::GetCursorScreenPos();
    origin.y += window->DC.CurrLineTextBaseOffset;
    const ImVec2 extent{width, size.y};
    const ImVec2 limit{origin.x + width, origin.y + size.y};
    ImGui::ItemSize(extent, 0.0f);
    if (ImGui::ItemAdd(ImRect(origin, limit), 0)) {
      ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), origin, limit,
                                limit.x, begin, lineEnd, &size);
    }
  }
  ImGui::PopStyleColor();

  if ((size.x > width || line.size() != text.size()) &&
      ImGui::BeginItemTooltip()) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                           ImGui::GetFontSize() * 36.0f);
    ImGui::TextUnformatted(begin, end);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  }
}

inline void panelMessage(std::string_view message,
                         ImGuiCol color = ImGuiCol_TextDisabled) {
  const float width =
      (ImGui::GetCurrentWindowRead()->Flags & ImGuiWindowFlags_AlwaysAutoResize)
          ? ImGui::GetFontSize() * 36.0f
          : ImGui::GetContentRegionAvail().x;
  if (width < ImGui::GetFontSize() * 8.0f) {
    panelText(message, color);
    return;
  }
  const char *begin = message.empty() ? "" : message.data();
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(color));
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
  ImGui::TextUnformatted(begin, begin + message.size());
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

inline void panelHeading(std::string_view title,
                         std::string_view context = {}) {
  if (!context.empty()) {
    panelText(context, ImGuiCol_TextDisabled);
  }
  ImGui::PushFont(nullptr,
                  ImGui::GetStyle().FontSizeBase * Theme::headingScale);
  panelText(title);
  ImGui::PopFont();
}

inline void treeLabel(std::string_view name, const char *icon, ImU32 color,
                      ImVec2 origin, bool branch, float trailingWidth = 0.0f) {
  if (!ImGui::IsItemVisible()) {
    return;
  }
  const auto &style = ImGui::GetStyle();
  const auto end = ImGui::GetItemRectMax();
  const float arrowWidth = branch ? ImGui::GetFontSize() * 0.8f : 0.0f;
  const ImVec2 glyph{origin.x + arrowWidth + style.FramePadding.x,
                     origin.y + style.FramePadding.y};
  const ImVec2 label{glyph.x + ImGui::CalcTextSize(icon).x +
                         style.ItemInnerSpacing.x * 0.5f,
                     glyph.y};
  auto *draw = ImGui::GetWindowDrawList();
  draw->AddText(glyph, color, icon);

  const auto line = name.substr(0, name.find('\n'));
  const auto size = ImGui::CalcTextSize(line.data(), line.data() + line.size());
  const float right = end.x - style.FramePadding.x - trailingWidth;
  if (label.x < right) {
    ImGui::RenderTextEllipsis(draw, label, {right, end.y}, right, line.data(),
                              line.data() + line.size(), &size);
  }
  if (label.x + size.x > right || line.size() != name.size()) {
    ImGui::SetItemTooltip("%.*s", static_cast<int>(name.size()), name.data());
  }
}

inline auto resourceRow(std::string_view name, bool selected,
                        std::string_view icon, ImU32 iconColor = 0) -> bool {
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
    const auto glyph =
        ImGui::CalcTextSize(icon.data(), icon.data() + icon.size());
    const float iconWidth = std::max(ImGui::GetFontSize(), glyph.x);
    const ImVec2 label{position.x + iconWidth +
                           ImGui::GetStyle().ItemInnerSpacing.x,
                       position.y};
    auto *draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(position, end, true);
    draw->AddText({position.x + (iconWidth - glyph.x) * 0.5f, position.y},
                  iconColor ? iconColor
                            : ImGui::GetColorU32(ImGuiCol_TextDisabled),
                  icon.data(), icon.data() + icon.size());
    if (label.x < end.x) {
      ImGui::RenderTextEllipsis(draw, label, end, end.x, name.data(),
                                name.data() + name.size(), &size);
    }
    draw->PopClipRect();
    if (label.x + size.x > end.x) {
      ImGui::SetItemTooltip("%.*s", static_cast<int>(name.size()), name.data());
    }
  }
  ImGui::PopID();
  return activated;
}

} // namespace vulkgraph::ui
