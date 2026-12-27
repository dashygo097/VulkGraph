#pragma once

#include "vulkgraph/ui/theme.hh"
#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <imgui_internal.h>
#include <initializer_list>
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

inline constexpr float treeIndentScale = 0.5f;

inline auto rowTextY(float center) -> float {
  const auto &cap = *ImGui::GetFontBaked()->FindGlyph('H');
  return std::round(center - (cap.Y0 + cap.Y1) * 0.5f);
}

inline auto panelSelectable(const char *label, bool selected) -> bool {
  const float x = ImGui::GetCursorScreenPos().x;
  const char *end = ImGui::FindRenderedTextEnd(label);
  const auto size = ImGui::CalcTextSize(label, end);
  ImGui::PushID(label);
  const bool pressed =
      ImGui::Selectable("##option", selected,
                        ImGuiSelectableFlags_SpanAvailWidth, {size.x, size.y});
  ImGui::PopID();
  if (ImGui::IsItemVisible()) {
    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    const float right = max.x - ImGui::GetStyle().ItemSpacing.x * 0.5f;
    if (x < right) {
      ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(),
                                {x, rowTextY((min.y + max.y) * 0.5f)},
                                {right, max.y}, right, label, end, &size);
    }
  }
  return pressed;
}

inline auto panelCombo(const char *label, int &current,
                       std::initializer_list<const char *> items) -> bool {
  const char *preview = current >= 0 && current < static_cast<int>(items.size())
                            ? items.begin()[current]
                            : nullptr;
  if (!ImGui::BeginCombo(label, preview)) {
    return false;
  }

  bool changed = false;
  int index = 0;
  for (const auto *item : items) {
    const bool selected = index == current;
    if (panelSelectable(item, selected)) {
      changed = !selected;
      current = index;
    }
    if (selected) {
      ImGui::SetItemDefaultFocus();
    }
    ++index;
  }
  ImGui::EndCombo();
  return changed;
}

inline auto treeRow(const char *id, std::string_view name, const char *icon,
                    ImU32 iconColor, ImGuiTreeNodeFlags flags,
                    std::string_view detail = {}) -> bool {
  const auto &style = ImGui::GetStyle();
  const float em = ImGui::GetFontSize();
  const float gap = style.ItemInnerSpacing.x;
  const ImVec2 padding{gap * 0.5f, style.FramePadding.y * 0.5f};
  const float start = ImGui::GetCursorScreenPos().x;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                      {style.ItemSpacing.x, style.ItemInnerSpacing.y});
  const bool open = ImGui::TreeNodeEx(
      id,
      flags | ImGuiTreeNodeFlags_SpanFullWidth |
          ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_OpenOnArrow |
          ImGuiTreeNodeFlags_DrawLinesNone |
          ImGuiTreeNodeFlags_NavLeftJumpsToParent,
      "%s", " ");
  ImGui::PopStyleVar(2);
  if (!ImGui::IsItemVisible()) {
    return open;
  }

  const auto min = ImGui::GetItemRectMin();
  const auto max = ImGui::GetItemRectMax();
  const float center = (min.y + max.y) * 0.5f;
  const float y = rowTextY(center);
  const float column = start + em + padding.x * 2.0f;
  unsigned int codepoint = 0;
  ImTextCharFromUtf8(&codepoint, icon, nullptr);
  const auto &glyph =
      *ImGui::GetFontBaked()->FindGlyph(static_cast<ImWchar>(codepoint));
  const ImVec2 iconPosition{
      std::round(column + (em - glyph.X0 - glyph.X1) * 0.5f),
      std::round(center - (glyph.Y0 + glyph.Y1) * 0.5f)};
  const ImVec2 label{column + em + gap, y};
  float right = max.x - padding.x;
  auto *draw = ImGui::GetWindowDrawList();
  draw->PushClipRect(min, max, true);
  draw->AddText(iconPosition, iconColor, icon);
  if (!detail.empty()) {
    const float width =
        ImGui::CalcTextSize(detail.data(), detail.data() + detail.size()).x;
    if (right - label.x >= width + gap + em * 5.0f) {
      draw->AddText({right - width, y},
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), detail.data(),
                    detail.data() + detail.size());
      right -= width + gap * 2.0f;
    }
  }

  const auto line = name.substr(0, name.find('\n'));
  const char *begin = line.empty() ? "" : line.data();
  const auto size = ImGui::CalcTextSize(begin, begin + line.size());
  if (label.x < right && !line.empty()) {
    ImGui::RenderTextEllipsis(draw, label, {right, max.y}, right, begin,
                              begin + line.size(), &size);
  }
  draw->PopClipRect();
  if (!name.empty() &&
      (label.x + size.x > right || line.size() != name.size())) {
    ImGui::SetItemTooltip("%.*s", static_cast<int>(name.size()), name.data());
  }
  return open;
}

} // namespace vulkgraph::ui
