#pragma once

#include "vulkgraph/util/serialization/snapshot.hh"
#include <cstdint>

struct ImGuiStyle;
struct ImVec4;

namespace vulkgraph::ui {

enum class ThemeAccent : uint8_t {
  Red = 0,
  Blue = 1,
  Green = 2,
  Purple = 3,
  Amber = 4,
};

enum class ThemeDensity : uint8_t {
  Comfortable = 1,
  Compact = 0,
};

enum class ThemeColorSpace : uint8_t {
  Srgb,
  Linear,
};

enum class ThemeColor : uint8_t {
  Warning,
  Error,
  Keyword,
  Number,
  String,
  Constant,
  Node,
  Mesh,
  Prefab,
  Material,
  Texture,
  Buffer,
};

struct ThemeDesc {
  ThemeAccent accent{ThemeAccent::Red};
  float rounding{3.0f};
  bool dark{true};
  ThemeDensity density{ThemeDensity::Comfortable};
  float scale{1.0f};
  float textScale{1.0f};
  bool controlBorders{false};

  [[nodiscard]] auto isValid() const noexcept -> bool;
};

struct ThemeSnapshot : util::Snapshot<ThemeSnapshot> {
  ThemeAccent accent{ThemeAccent::Red};
  float rounding{3.0f};
  bool dark{true};
  ThemeDensity density{ThemeDensity::Comfortable};
  float scale{1.0f};
  float textScale{1.0f};
  bool controlBorders{false};

  [[nodiscard]] auto isValid() const noexcept -> bool;
};

class Theme {
public:
  static constexpr float headingScale = 1.25f;
  static constexpr float minTextScale = 0.85f;
  static constexpr float maxTextScale = 1.40f;

  void update(const ThemeDesc &desc);
  void restore(const ThemeSnapshot &snapshot);
  [[nodiscard]] auto snapshot() const noexcept -> ThemeSnapshot;

  [[nodiscard]] auto color(ThemeColor role, ThemeColorSpace target) const
      -> ImVec4;

  void apply(ImGuiStyle &style, float dpiScale,
             ThemeColorSpace targetColorSpace) const;

private:
  // state
  ThemeAccent accent_{ThemeAccent::Red};
  ThemeDensity density_{ThemeDensity::Comfortable};
  float rounding_{3.0f};
  bool dark_{true};
  float scale_{1.0f};
  float text_scale_{1.0f};
  bool control_borders_{false};
};

} // namespace vulkgraph::ui

VULKGRAPH_SNAPSHOT_FIELDS(vulkgraph::ui::ThemeSnapshot,
                          VULKGRAPH_SNAPSHOT_FIELD(accent),
                          VULKGRAPH_SNAPSHOT_FIELD(rounding),
                          VULKGRAPH_SNAPSHOT_FIELD(dark),
                          VULKGRAPH_SNAPSHOT_FIELD(density),
                          VULKGRAPH_SNAPSHOT_FIELD(scale),
                          VULKGRAPH_SNAPSHOT_FIELD(textScale),
                          VULKGRAPH_SNAPSHOT_FIELD(controlBorders));
