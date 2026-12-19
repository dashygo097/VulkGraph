#include "vulkgraph/ui/theme.hh"
#include "vulkgraph/logger.hh"
#include <cmath>
#include <imgui.h>

namespace vulkgraph::ui {

namespace {

auto srgbToLinear(float value) -> float {
  return value <= 0.04045f ? value / 12.92f
                           : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

auto linearToSrgb(float value) -> float {
  return value <= 0.0031308f ? value * 12.92f
                             : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

constexpr auto rgb(uint32_t rgb, float alpha = 1.0f) -> ImVec4 {
  return {((rgb >> 16) & 0xff) / 255.0f, ((rgb >> 8) & 0xff) / 255.0f,
          (rgb & 0xff) / 255.0f, alpha};
}

auto accentColor(ThemeAccent accent, bool dark) noexcept -> ImVec4 {
  switch (accent) {
  case ThemeAccent::Red:
    return dark ? ImVec4{0.95f, 0.25f, 0.25f, 1.00f} : rgb(0x550a13);
  case ThemeAccent::Blue:
    return dark ? ImVec4{0.32f, 0.60f, 0.94f, 1.00f} : rgb(0x071d59);
  case ThemeAccent::Green:
    return dark ? ImVec4{0.25f, 0.80f, 0.45f, 1.00f} : rgb(0x07361b);
  case ThemeAccent::Purple:
    return dark ? ImVec4{0.65f, 0.40f, 1.00f, 1.00f} : rgb(0x371067);
  case ThemeAccent::Amber:
    return dark ? ImVec4{1.00f, 0.62f, 0.20f, 1.00f} : rgb(0x4b2404);
  }
  return dark ? ImVec4{0.32f, 0.60f, 0.94f, 1.00f} : rgb(0x071d59);
}

struct Palette {
  ImVec4 text;
  ImVec4 mutedText;
  ImVec4 panel;
  ImVec4 inset;
  ImVec4 chrome;
  ImVec4 popup;
  ImVec4 control;
  ImVec4 hover;
  ImVec4 pressed;
  ImVec4 border;
};

constexpr Palette darkPalette{
    /*text=*/rgb(0xe7edf6),
    /*mutedText=*/rgb(0xa2afc1),
    /*panel=*/rgb(0x212731),
    /*inset=*/rgb(0x171c24),
    /*chrome=*/rgb(0x191f28),
    /*popup=*/rgb(0x27303c),
    /*control=*/rgb(0x2e3846),
    /*hover=*/rgb(0x3d4a5c),
    /*pressed=*/rgb(0x46586e),
    /*border=*/rgb(0x364251),
};

constexpr Palette lightPalette{
    /*text=*/rgb(0x070c16),
    /*mutedText=*/rgb(0x172132),
    /*panel=*/rgb(0xbec7d3),
    /*inset=*/rgb(0xafbbca),
    /*chrome=*/rgb(0x9eacbe),
    /*popup=*/rgb(0xc9d3df),
    /*control=*/rgb(0xa0afc1),
    /*hover=*/rgb(0x91a2b8),
    /*pressed=*/rgb(0x8296af),
    /*border=*/rgb(0x63748a),
};

void applyPalette(ImGuiStyle &style, const Palette &palette, bool dark) {
  auto &colors = style.Colors;
  colors[ImGuiCol_Text] = palette.text;
  colors[ImGuiCol_TextDisabled] = palette.mutedText;

  colors[ImGuiCol_WindowBg] = palette.panel;
  colors[ImGuiCol_ChildBg] = palette.inset;
  colors[ImGuiCol_PopupBg] = palette.popup;
  colors[ImGuiCol_MenuBarBg] = palette.chrome;
  colors[ImGuiCol_TitleBg] = palette.chrome;
  colors[ImGuiCol_TitleBgActive] = palette.control;
  colors[ImGuiCol_TitleBgCollapsed] = palette.chrome;
  colors[ImGuiCol_DockingEmptyBg] = palette.inset;

  colors[ImGuiCol_FrameBg] = palette.inset;
  colors[ImGuiCol_FrameBgHovered] = palette.hover;
  colors[ImGuiCol_FrameBgActive] = palette.pressed;
  colors[ImGuiCol_Button] = palette.control;
  colors[ImGuiCol_ButtonHovered] = palette.hover;
  colors[ImGuiCol_ButtonActive] = palette.pressed;
  colors[ImGuiCol_ScrollbarBg] = palette.inset;
  colors[ImGuiCol_ScrollbarGrab] = palette.border;
  colors[ImGuiCol_ScrollbarGrabHovered] = palette.hover;
  colors[ImGuiCol_ScrollbarGrabActive] = palette.pressed;
  colors[ImGuiCol_NavWindowingDimBg] = rgb(0x0a1018, 0.35f);

  colors[ImGuiCol_Tab] = palette.chrome;
  colors[ImGuiCol_TabDimmed] = palette.chrome;
  colors[ImGuiCol_TabDimmedSelected] = palette.panel;
  colors[ImGuiCol_TabSelected] = palette.panel;
  colors[ImGuiCol_TabHovered] = palette.hover;
  colors[ImGuiCol_Border] = palette.border;
  colors[ImGuiCol_BorderShadow] = rgb(0x000000, 0.0f);
  colors[ImGuiCol_Separator] = palette.border;
  colors[ImGuiCol_TableHeaderBg] = palette.control;
  colors[ImGuiCol_TableBorderStrong] = palette.border;
  colors[ImGuiCol_TableBorderLight] = palette.border;
  colors[ImGuiCol_TableRowBg] = rgb(0x000000, 0.0f);
  colors[ImGuiCol_TableRowBgAlt] =
      ImVec4(palette.control.x, palette.control.y, palette.control.z,
             dark ? 0.20f : 0.28f);
  colors[ImGuiCol_TreeLines] = palette.border;
  colors[ImGuiCol_ModalWindowDimBg] = rgb(0x0a1018, 0.48f);
}

} // namespace

auto ThemeDesc::isValid() const noexcept -> bool {
  return accent <= ThemeAccent::Amber &&
         (density == ThemeDensity::Compact ||
          density == ThemeDensity::Comfortable) &&
         std::isfinite(rounding) && rounding >= 0.0f && rounding <= 10.0f &&
         std::isfinite(alpha) && alpha >= 0.35f && alpha <= 1.0f &&
         std::isfinite(scale) && scale >= 0.75f && scale <= 2.0f &&
         std::isfinite(textScale) && textScale >= Theme::minTextScale &&
         textScale <= Theme::maxTextScale;
}

auto ThemeSnapshot::isValid() const noexcept -> bool {
  return accent <= ThemeAccent::Amber &&
         (density == ThemeDensity::Compact ||
          density == ThemeDensity::Comfortable) &&
         std::isfinite(rounding) && rounding >= 0.0f && rounding <= 10.0f &&
         std::isfinite(alpha) && alpha >= 0.35f && alpha <= 1.0f &&
         std::isfinite(scale) && scale >= 0.75f && scale <= 2.0f &&
         std::isfinite(textScale) && textScale >= Theme::minTextScale &&
         textScale <= Theme::maxTextScale;
}

void Theme::update(const ThemeDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_UI_ERROR("Invalid theme descriptor");
  }
  accent_ = desc.accent;
  density_ = desc.density;
  rounding_ = desc.rounding;
  alpha_ = desc.alpha;
  dark_ = desc.dark;
  scale_ = desc.scale;
  text_scale_ = desc.textScale;
  control_borders_ = desc.controlBorders;
}

void Theme::restore(const ThemeSnapshot &snapshot) {
  if (!snapshot.isValid()) {
    VULKGRAPH_UI_ERROR("Invalid theme snapshot");
  }
  accent_ = snapshot.accent;
  density_ = snapshot.density;
  rounding_ = snapshot.rounding;
  alpha_ = snapshot.alpha;
  dark_ = snapshot.dark;
  scale_ = snapshot.scale;
  text_scale_ = snapshot.textScale;
  control_borders_ = snapshot.controlBorders;
}

auto Theme::snapshot() const noexcept -> ThemeSnapshot {
  return {.accent = accent_,
          .rounding = rounding_,
          .alpha = alpha_,
          .dark = dark_,
          .density = density_,
          .scale = scale_,
          .textScale = text_scale_,
          .controlBorders = control_borders_};
}

auto Theme::color(ThemeColor role, ThemeColorSpace target) const -> ImVec4 {
  ImVec4 ink{};
  switch (role) {
  case ThemeColor::Warning:
    ink = rgb(dark_ ? 0xffcb6b : 0x623a08);
    break;
  case ThemeColor::Error:
    ink = rgb(dark_ ? 0xff8588 : 0x861e32);
    break;
  case ThemeColor::Keyword:
    ink = rgb(dark_ ? 0xc792ea : 0x64289e);
    break;
  case ThemeColor::Number:
    ink = rgb(dark_ ? 0xf78c6c : 0x873900);
    break;
  case ThemeColor::String:
    ink = rgb(dark_ ? 0xc3e88d : 0x2e632e);
    break;
  case ThemeColor::Constant:
    ink = rgb(dark_ ? 0xffcb6b : 0x725000);
    break;
  case ThemeColor::Instance:
    ink = rgb(dark_ ? 0x9bc0f4 : 0x173e76);
    break;
  case ThemeColor::Mesh:
    ink = rgb(dark_ ? 0x82cfd7 : 0x0c4d56);
    break;
  case ThemeColor::Prefab:
    ink = rgb(dark_ ? 0xc6a9f0 : 0x4b2b78);
    break;
  case ThemeColor::Material:
    ink = rgb(dark_ ? 0xecca8d : 0x603c09);
    break;
  case ThemeColor::Texture:
    ink = rgb(dark_ ? 0xa2d1ad : 0x204c32);
    break;
  case ThemeColor::Buffer:
    ink = rgb(dark_ ? 0xb5c3dc : 0x304564);
    break;
  }
  if (target == ThemeColorSpace::Linear) {
    ink = {srgbToLinear(ink.x), srgbToLinear(ink.y), srgbToLinear(ink.z),
           ink.w};
  }
  return ink;
}

void Theme::apply(ImGuiStyle &style, float dpiScale,
                  ThemeColorSpace targetColorSpace) const {
  if (!std::isfinite(dpiScale) || dpiScale <= 0.0f) {
    VULKGRAPH_UI_ERROR("Invalid theme DPI scale");
  }

  style = ImGuiStyle{};
  if (dark_) {
    ImGui::StyleColorsDark(&style);
  } else {
    ImGui::StyleColorsLight(&style);
  }
  applyPalette(style, dark_ ? darkPalette : lightPalette, dark_);

  const auto accent = accentColor(accent_, dark_);
  auto accentHover = accent;
  auto accentActive = style.Colors[ImGuiCol_Text];
  if (dark_) {
    accentHover = {accent.x + (1.0f - accent.x) * 0.15f,
                   accent.y + (1.0f - accent.y) * 0.15f,
                   accent.z + (1.0f - accent.z) * 0.15f, 1.0f};
    accentActive = {accent.x * 0.80f, accent.y * 0.80f, accent.z * 0.80f, 1.0f};
  }
  const float headerAlpha = dark_ ? 0.18f : 0.14f;
  const float headerActiveAlpha = 0.32f;
  const float selectionAlpha = dark_ ? 0.30f : 0.22f;

  auto &colors = style.Colors;

  colors[ImGuiCol_CheckMark] = accent;
  colors[ImGuiCol_SliderGrab] = accent;
  colors[ImGuiCol_SliderGrabActive] = accentActive;
  colors[ImGuiCol_InputTextCursor] = colors[ImGuiCol_Text];
  colors[ImGuiCol_PlotHistogram] = accent;
  colors[ImGuiCol_PlotHistogramHovered] = accentHover;
  colors[ImGuiCol_UnsavedMarker] = accent;
  colors[ImGuiCol_DragDropTargetBg] = {accent.x, accent.y, accent.z, 0.14f};
  colors[ImGuiCol_PlotLines] = accent;
  colors[ImGuiCol_PlotLinesHovered] = dark_ ? accentHover : accentActive;

  colors[ImGuiCol_SeparatorHovered] = accentHover;
  colors[ImGuiCol_SeparatorActive] = accentActive;

  colors[ImGuiCol_ResizeGrip] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
  colors[ImGuiCol_ResizeGripHovered] =
      ImVec4(accentHover.x, accentHover.y, accentHover.z, 0.60f);
  colors[ImGuiCol_ResizeGripActive] =
      ImVec4(accentActive.x, accentActive.y, accentActive.z, 0.90f);

  colors[ImGuiCol_Header] = ImVec4(accent.x, accent.y, accent.z, headerAlpha);
  colors[ImGuiCol_HeaderHovered] = colors[ImGuiCol_FrameBgHovered];
  colors[ImGuiCol_HeaderActive] =
      ImVec4(accent.x, accent.y, accent.z, headerActiveAlpha);

  colors[ImGuiCol_TabSelectedOverline] =
      ImVec4(accent.x, accent.y, accent.z, dark_ ? 0.80f : 0.90f);
  colors[ImGuiCol_TabDimmedSelectedOverline] =
      ImVec4(accent.x, accent.y, accent.z, dark_ ? 0.45f : 0.65f);
  colors[ImGuiCol_TextLink] = accent;
  colors[ImGuiCol_DragDropTarget] = accent;
  colors[ImGuiCol_NavWindowingHighlight] =
      ImVec4(accent.x, accent.y, accent.z, 0.70f);

  colors[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.45f);
  colors[ImGuiCol_TextSelectedBg] =
      ImVec4(accent.x, accent.y, accent.z, selectionAlpha);
  colors[ImGuiCol_NavCursor] = accent;

  const float rounding = rounding_;
  style.Alpha = alpha_;
  style.WindowRounding = rounding;
  style.ChildRounding = rounding;
  style.FrameRounding = rounding;
  style.PopupRounding = rounding;
  style.ScrollbarRounding = rounding;
  style.GrabRounding = rounding;
  style.TabRounding = rounding;

  const bool compact = density_ == ThemeDensity::Compact;
  const float unit = compact ? 3.0f : 4.0f;
  style.WindowPadding = {3 * unit, 3 * unit};
  style.FramePadding = {2 * unit, unit};
  style.CellPadding = {2 * unit, unit};
  style.ItemSpacing = {2 * unit, 2 * unit};
  style.ItemInnerSpacing = {unit, unit};
  style.TouchExtraPadding = ImVec2(0.0f, 0.0f);
  style.IndentSpacing = 5 * unit;
  style.ScrollbarSize = compact ? 11.0f : 13.0f;
  style.GrabMinSize = compact ? 10.0f : 12.0f;
  style.TabBarBorderSize = 0.0f;
  style.TabBarOverlineSize = 2.0f;
  style.DockingSeparatorSize = unit;
  style.TabMinWidthBase = 8 * unit;
  style.TreeLinesFlags = ImGuiTreeNodeFlags_DrawLinesToNodes;
  style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
  style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
  style.SelectableTextAlign = ImVec2(0.0f, 0.5f);
  style.SeparatorTextBorderSize = 1.0f;
  style.SeparatorTextPadding = ImVec2(0.0f, unit);
  style.WindowMinSize = ImVec2(140.0f, 100.0f);

  style.WindowBorderSize = 0.0f;
  style.ChildBorderSize = 0.0f;
  style.FrameBorderSize = control_borders_ ? 1.0f : 0.0f;
  style.PopupBorderSize = 1.0f;
  style.TabBorderSize = 0.0f;
  style.SeparatorTextAlign = ImVec2(0.0f, 0.5f);

  style.FontSizeBase = 15.0f * text_scale_;
  style.FontScaleMain = scale_;
  style.FontScaleDpi = dpiScale;
  style.ScaleAllSizes(scale_ * dpiScale);

  const auto paletteColorSpace =
      dark_ ? ThemeColorSpace::Srgb : ThemeColorSpace::Linear;
  if (paletteColorSpace == targetColorSpace) {
    return;
  }

  const auto convert =
      targetColorSpace == ThemeColorSpace::Linear ? srgbToLinear : linearToSrgb;
  for (auto &color : colors) {
    color.x = convert(color.x);
    color.y = convert(color.y);
    color.z = convert(color.z);
  }
}

} // namespace vulkgraph::ui
