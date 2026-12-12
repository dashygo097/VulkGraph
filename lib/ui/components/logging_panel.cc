#include "vulkgraph/ui/components/logging_panel.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <array>

namespace vulkgraph::ui {

LoggingPanel::LoggingPanel()
    : UiComponent("Logging", true, PanelRegion::Diagnostics),
      minimum_level_(spdlog::level::info) {}

void LoggingPanel::applyTheme(const Theme &theme, ThemeColorSpace target) {
  warning_color_ = theme.color(ThemeColor::Warning, target);
  error_color_ = theme.color(ThemeColor::Error, target);
}

void LoggingPanel::render() {
  constexpr std::array levels{"Trace and up", "Debug and up",
                              "Info and up",  "Warnings and up",
                              "Error and up", "Critical only"};
  auto &sink = vulkgraph::Logger::getUiSink();
  const float panelWidth = ImGui::GetContentRegionAvail().x;
  const float fontSize = ImGui::GetFontSize();

  ImGui::SetNextItemWidth(fontSize * 10.5f);
  const bool levelChanged =
      ImGui::Combo("##log_level", &minimum_level_, levels.data(),
                   static_cast<int>(levels.size()));
  if (panelWidth >= fontSize * 17.0f) {
    ImGui::SameLine();
  }
  const bool followChanged = ImGui::Checkbox("Follow", &auto_scroll_);
  if (panelWidth >= fontSize * 27.0f) {
    ImGui::SameLine();
  }
  const bool copyRequested = ImGui::Button("Copy visible");
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    sink->clear();
  }
  if (panelWidth >= fontSize * 43.0f) {
    ImGui::SameLine();
  }
  ImGui::SetNextItemWidth(-1.0f);
  const bool filterChanged =
      ImGui::InputTextWithHint("##log_filter", "Search messages",
                               filter_.InputBuf, sizeof(filter_.InputBuf));
  if (filterChanged) {
    filter_.Build();
  }

  auto messages = sink->getMessages();
  const bool hasMessages = !messages.empty();
  const auto hidden = std::remove_if(
      messages.begin(), messages.end(), [this](const LogMessage &message) {
        return message.level < minimum_level_ ||
               !filter_.PassFilter(message.text.c_str());
      });
  messages.erase(hidden, messages.end());

  if (copyRequested && !messages.empty()) {
    std::string text;
    for (const auto &message : messages) {
      text += message.text;
      text += '\n';
    }
    ImGui::SetClipboardText(text.c_str());
  }

  ImGui::Separator();

  if (!ImGui::BeginChild("LogScrollRegion", ImVec2(0, 0), ImGuiChildFlags_None,
                         ImGuiWindowFlags_HorizontalScrollbar)) {
    ImGui::EndChild();
    return;
  }
  const bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;

  if (messages.empty()) {
    ImGui::TextDisabled("%s", hasMessages ? "No matching messages."
                                          : "No log messages yet.");
  }

  const auto &style = ImGui::GetStyle();
  for (const auto &message : messages) {
    auto color = style.Colors[ImGuiCol_Text];
    switch (message.level) {
    case spdlog::level::trace:
    case spdlog::level::debug:
      color = style.Colors[ImGuiCol_TextDisabled];
      break;
    case spdlog::level::warn:
      color = warning_color_;
      break;
    case spdlog::level::err:
    case spdlog::level::critical:
      color = error_color_;
      break;
    default:
      break;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(message.text.c_str());
    ImGui::PopStyleColor();
  }

  if (!messages.empty() && auto_scroll_ &&
      (wasAtBottom || followChanged || levelChanged || filterChanged)) {
    ImGui::SetScrollHereY(1.0f);
  }

  ImGui::EndChild();
}

} // namespace vulkgraph::ui
