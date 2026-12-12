#pragma once

#include "vulkgraph/ui/components/ui_component.hh"
#include <imgui.h>

namespace vulkgraph::ui {

class LoggingPanel final : public UiComponent {
public:
  LoggingPanel();
  ~LoggingPanel() override = default;

private:
  void render() override;
  void applyTheme(const Theme &theme, ThemeColorSpace target) override;

  ImVec4 warning_color_{};
  ImVec4 error_color_{};

  bool auto_scroll_{true};
  int minimum_level_;
  ImGuiTextFilter filter_{};
};

} // namespace vulkgraph::ui
