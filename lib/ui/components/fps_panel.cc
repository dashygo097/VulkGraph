#include "vulkgraph/ui/components/fps_panel.hh"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <numeric>
#include <utility>

namespace vulkgraph::ui {
namespace {

constexpr float defaultTargetFps = 60.0f;
constexpr float maximumFrameLimit = 500.0f;
constexpr uint32_t fpsWindow = 12;

void timingStat(const char *label, float milliseconds, bool singleLine) {
  ImGui::TableNextColumn();
  ImGui::TextDisabled("%s", label);
  if (singleLine) {
    ImGui::SameLine();
  }
  ImGui::Text("%.2f ms", milliseconds);
}

} // namespace

FPSPanel::FPSPanel(util::Timer &timer)
    : UiComponent("Performance", true, PanelRegion::Diagnostics),
      timer_(timer) {
  clear();
  if (timer_.maxFPS() > 0.0f) {
    max_fps_edit_ = timer_.maxFPS();
  }
}

void FPSPanel::clear() {
  selected_sample_.reset();
  displayed_profile_ = {};
  displayed_frame_ = 0;
  next_refresh_ = {};
  frame_numbers_.fill(0);
  next_sample_ = 0;
  sample_count_ = 0;
  last_sampled_frame_ = timer_.frameCount();
}

void FPSPanel::report(uint64_t frame, exec::ProfileReport report) {
  sampleFrame();
  const auto found =
      std::find(frame_numbers_.begin(), frame_numbers_.end(), frame);
  if (frame != 0 && found != frame_numbers_.end()) {
    profiles_[found - frame_numbers_.begin()] = std::move(report);
    if (paused_) {
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now < next_refresh_) {
      return;
    }

    std::vector<exec::ProfileReport> reports;
    for (size_t i = 0; i < profiles_.size(); ++i) {
      if (frame_numbers_[i] > displayed_frame_ && frame_numbers_[i] <= frame &&
          !profiles_[i].empty()) {
        reports.push_back(profiles_[i]);
      }
    }
    const auto average = exec::ProfileReport::aggregate(reports);
    displayed_profile_ = profiles_[found - frame_numbers_.begin()];
    const auto apply = [](auto &samples, const auto &averages) {
      for (auto &sample : samples) {
        const auto match = std::find_if(
            averages.begin(), averages.end(),
            [&](const auto &value) { return value.name == sample.name; });
        if (match != averages.end()) {
          sample = *match;
        }
      }
    };
    apply(displayed_profile_.cpuSamples, average.cpuSamples);
    apply(displayed_profile_.gpuSamples, average.gpuSamples);
    displayed_frame_ = frame;
    next_refresh_ = now + std::chrono::seconds{1};
  }
}

auto FPSPanel::latest() const noexcept -> const exec::ProfileReport & {
  return displayed_profile_;
}

void FPSPanel::sampleFrame() {
  const auto frame = timer_.frameCount();
  if (frame < last_sampled_frame_) {
    clear();
  }
  if (frame == last_sampled_frame_) {
    return;
  }
  last_sampled_frame_ = frame;
  if (paused_) {
    return;
  }

  const float milliseconds = timer_.lastFrameDuration() * 1000.0f;
  if (std::isfinite(milliseconds) && milliseconds > 0.0f) {
    if (selected_sample_ == next_sample_) {
      selected_sample_.reset();
    }
    frame_numbers_[next_sample_] = frame;
    profiles_[next_sample_] = {};
    frame_times_[next_sample_] = milliseconds;
    next_sample_ = (next_sample_ + 1) % FPS_PANEL_HISTORY_SIZE;
    sample_count_ = std::min(sample_count_ + 1, FPS_PANEL_HISTORY_SIZE);
  }
}

void FPSPanel::renderFrameLimit() {
  const float limit = timer_.maxFPS();
  char limitLabel[32];
  if (std::isfinite(limit) && limit > 0.0f) {
    std::snprintf(limitLabel, sizeof(limitLabel), "%.0f FPS limit", limit);
  } else {
    std::snprintf(limitLabel, sizeof(limitLabel), "Uncapped");
  }
  ImGui::SetNextItemWidth(
      std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 9.0f));
  if (ImGui::BeginCombo("##frame_limit", limitLabel)) {
    if (ImGui::Selectable("Uncapped", limit <= 0.0f)) {
      timer_.maxFPS(0.0f);
    }
    for (const int preset : {30, 60, 90, 120, 144, 240}) {
      char label[32];
      std::snprintf(label, sizeof(label), "%d FPS", preset);
      if (ImGui::Selectable(label, limit == static_cast<float>(preset))) {
        max_fps_edit_ = static_cast<float>(preset);
        timer_.maxFPS(max_fps_edit_);
      }
    }
    ImGui::Separator();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
    ImGui::InputFloat("Custom FPS", &max_fps_edit_, 0.0f, 0.0f, "%.0f");
    if (ImGui::IsItemDeactivatedAfterEdit() && std::isfinite(max_fps_edit_)) {
      max_fps_edit_ = std::clamp(max_fps_edit_, 1.0f, maximumFrameLimit);
      timer_.maxFPS(max_fps_edit_);
    }
    ImGui::EndCombo();
  }
}

void FPSPanel::renderHistory(float budget, float ceiling) {
  const auto available = ImGui::GetContentRegionAvail();
  const auto &style = ImGui::GetStyle();
  const float fontSize = ImGui::GetFontSize();
  char ceilingLabel[32];
  char budgetLabel[32];
  std::snprintf(ceilingLabel, sizeof(ceilingLabel), "%.1f ms", ceiling);
  std::snprintf(budgetLabel, sizeof(budgetLabel), "%.2f ms", budget);
  const float axisWidth = std::max(ImGui::CalcTextSize(ceilingLabel).x,
                                   ImGui::CalcTextSize(budgetLabel).x);
  const float plotWidth = available.x - 2.0f * style.FramePadding.x -
                          style.ItemInnerSpacing.x - axisWidth;
  if (plotWidth < 2.0f) {
    return;
  }

  const float height =
      std::clamp(available.y * 0.58f, fontSize * 4.5f, fontSize * 8.5f);
  ImGui::InvisibleButton("##frame_times", ImVec2(available.x, height));
  if (!ImGui::IsItemVisible()) {
    return;
  }

  const auto min = ImGui::GetItemRectMin();
  const auto max = ImGui::GetItemRectMax();
  const ImVec2 plotMin{min.x + style.FramePadding.x,
                       min.y + style.FramePadding.y + fontSize * 0.5f};
  const ImVec2 plotMax{plotMin.x + plotWidth, max.y - style.FramePadding.y -
                                                  fontSize -
                                                  style.ItemInnerSpacing.y};
  const float plotHeight = plotMax.y - plotMin.y;
  if (plotHeight < 1.0f) {
    return;
  }

  auto *draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg),
                      style.FrameRounding);
  const auto grid = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.30f);
  const auto axis = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const auto frameColor = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.58f);
  const auto slowColor = ImGui::GetColorU32(ImGuiCol_PlotLines);
  const float budgetY = plotMax.y - plotHeight * (budget / ceiling);
  draw->AddLine(plotMin, {plotMax.x, plotMin.y}, grid);
  draw->AddLine({plotMin.x, plotMax.y}, plotMax, grid);

  const auto slots = static_cast<uint32_t>(
      std::min(static_cast<float>(FPS_PANEL_HISTORY_SIZE), plotWidth / 2.0f));
  const auto visible = std::min(slots, sample_count_);
  const float spacing = plotWidth / static_cast<float>(slots);
  float hoveredTime = 0.0f;
  const bool clicked = ImGui::IsItemClicked();
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const bool hovering =
      ImGui::IsItemHovered() && mouse.y >= plotMin.y && mouse.y <= plotMax.y;
  for (uint32_t offset = visible; offset > 0; --offset) {
    const auto sample = (next_sample_ + FPS_PANEL_HISTORY_SIZE - offset) %
                        FPS_PANEL_HISTORY_SIZE;
    const float duration = frame_times_[sample];
    const float left = std::floor(plotMax.x - offset * spacing);
    const float right = std::floor(plotMax.x - (offset - 1) * spacing);
    const float barRight = right - 1.0f;
    const float barHeight =
        std::max(1.0f, plotHeight * std::min(duration / ceiling, 1.0f));
    const bool slow = duration > budget;
    if (hovering && mouse.x >= left && mouse.x < right) {
      hoveredTime = duration;
      draw->AddRectFilled({left, plotMin.y}, {right, plotMax.y}, grid);
    }
    const float top = plotMax.y - barHeight;
    if (hovering && mouse.x >= left && mouse.x < right && clicked) {
      selected_sample_ = sample;
    }
    if (selected_sample_ == sample) {
      draw->AddRectFilled({left, plotMin.y}, {right, plotMax.y},
                          ImGui::GetColorU32(ImGuiCol_Header));
    }
    draw->AddRectFilled({left, top}, {barRight, plotMax.y}, frameColor);
    if (slow && top < budgetY) {
      draw->AddRectFilled({left, top}, {barRight, budgetY}, slowColor);
    }
    if (duration > ceiling) {
      draw->AddRectFilled({left, plotMin.y - 2.0f}, {barRight, plotMin.y},
                          slowColor);
    }
  }

  draw->AddLine({plotMin.x, budgetY}, {plotMax.x, budgetY}, axis);
  const float labelX = plotMax.x + style.ItemInnerSpacing.x;
  draw->AddText({labelX, plotMin.y - fontSize * 0.5f}, axis, ceilingLabel);
  draw->AddText({labelX, budgetY - fontSize * 0.5f}, axis, budgetLabel);
  if (plotMax.y - budgetY >= fontSize) {
    draw->AddText({labelX, plotMax.y - fontSize * 0.5f}, axis, "0");
  }
  char historyLabel[32];
  std::snprintf(historyLabel, sizeof(historyLabel), "Last %u frames", visible);
  const float captionY = plotMax.y + style.ItemInnerSpacing.y;
  draw->AddText({plotMin.x, captionY}, axis, historyLabel);
  const char *latest = paused_ ? "Paused" : "Now";
  if (plotWidth >= ImGui::CalcTextSize(historyLabel).x +
                       ImGui::CalcTextSize(latest).x + style.ItemSpacing.x) {
    draw->AddText({plotMax.x - ImGui::CalcTextSize(latest).x, captionY}, axis,
                  latest);
  }

  if (hoveredTime > 0.0f && ImGui::BeginTooltip()) {
    ImGui::Text("%.2f ms", hoveredTime);
    if (hoveredTime > budget) {
      ImGui::TextDisabled("%.2f ms over budget", hoveredTime - budget);
    }
    ImGui::EndTooltip();
  }
}

void FPSPanel::render() {
  sampleFrame();
  const float contentWidth = ImGui::GetContentRegionAvail().x;
  const float fontSize = ImGui::GetFontSize();
  if (contentWidth < fontSize * 7.0f) {
    return;
  }

  ImGui::PushFont(nullptr,
                  ImGui::GetStyle().FontSizeBase * Theme::headingScale);
  if (sample_count_ == 0) {
    ImGui::TextDisabled("-- ms / frame");
  } else {
    const uint32_t count = std::min(sample_count_, fpsWindow);
    float total = 0.0f;
    for (uint32_t offset = 0; offset < count; ++offset) {
      const auto index =
          (next_sample_ + FPS_PANEL_HISTORY_SIZE - count + offset) %
          FPS_PANEL_HISTORY_SIZE;
      total += frame_times_[index];
    }
    ImGui::Text("%.2f ms / frame", total / static_cast<float>(count));
    ImGui::SetItemTooltip("Average pace over the last %u sampled frames.",
                          count);
  }
  ImGui::PopFont();

  const auto &style = ImGui::GetStyle();
  if (contentWidth >=
      ImGui::GetItemRectSize().x + fontSize * 9.0f + style.ItemSpacing.x) {
    ImGui::SameLine();
  }
  renderFrameLimit();

  ImGui::TextUnformatted("Frame history");
  ImGui::SetItemTooltip("Bars show individual frame times. Marks above the "
                        "chart indicate frames beyond the scale. The budget "
                        "line uses a 60 FPS reference when uncapped.");
  const auto actionLabel = paused_ ? "Resume" : "Pause";
  const float controlsWidth =
      ImGui::GetItemRectSize().x + ImGui::CalcTextSize(actionLabel).x +
      ImGui::CalcTextSize("Clear").x + 4.0f * style.FramePadding.x +
      2.0f * style.ItemSpacing.x;
  if (contentWidth >= controlsWidth) {
    ImGui::SameLine();
  }
  if (ImGui::SmallButton(actionLabel)) {
    paused_ = !paused_;
    displayed_frame_ = timer_.frameCount();
    next_refresh_ = {};
  }
  ImGui::SetItemTooltip("Hold the history while you inspect slow frames.");
  ImGui::SameLine();
  if (ImGui::SmallButton("Clear")) {
    clear();
  }

  if (sample_count_ == 0) {
    ImGui::TextDisabled(paused_ ? "History paused."
                                : "Waiting for frame timings.");
    return;
  }

  const float limit = timer_.maxFPS();
  const float targetFps =
      std::isfinite(limit) && limit > 0.0f ? limit : defaultTargetFps;
  const float budget = 1000.0f / targetFps;
  auto samples = frame_times_;
  const auto end = samples.begin() + sample_count_;
  const auto percentile = samples.begin() + (sample_count_ * 95 - 1) / 100;
  std::nth_element(samples.begin(), percentile, end);
  const float p95 = *percentile;
  const float ceiling = std::max(2.0f, std::ceil(p95 / budget)) * budget;
  ImGui::TextDisabled(limit > 0.0f ? "Budget %.2f ms at %.0f FPS"
                                   : "Reference %.2f ms at %.0f FPS",
                      budget, targetFps);
  renderHistory(budget, ceiling);

  if (selected_sample_) {
    ImGui::SeparatorText("Selected frame");
    ImGui::Text("%.2f ms", frame_times_[*selected_sample_]);
  }
  if (selected_sample_ || ImGui::CollapsingHeader("GPU pass times")) {
    const auto &profile =
        selected_sample_ ? profiles_[*selected_sample_] : latest();
    if (profile.gpuSamples.empty()) {
      ImGui::TextDisabled(profile.empty() || profile.gpuTimestampsEnabled
                              ? "Waiting for GPU timings"
                              : "GPU timestamps are disabled or unavailable");
    } else if (ImGui::BeginTable("##pass_times", 2, ImGuiTableFlags_RowBg)) {
      ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(selected_sample_ ? "GPU ms" : "Avg GPU ms",
                              ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableHeadersRow();
      for (size_t i = 1; i < profile.gpuSamples.size(); ++i) {
        const auto &pass = profile.gpuSamples[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(pass.name.c_str());
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%.2f", pass.milliseconds);
      }
      ImGui::EndTable();
    }
  }
  if (!ImGui::CollapsingHeader("Frame statistics")) {
    return;
  }
  const float average = std::accumulate(samples.begin(), end, 0.0f) /
                        static_cast<float>(sample_count_);
  const float peak = *std::max_element(samples.begin(), end);
  const auto slowFrames = std::count_if(
      frame_times_.begin(), frame_times_.begin() + sample_count_,
      [budget](float duration) -> bool { return duration > budget; });

  const bool wideStats = contentWidth >= fontSize * 40.0f;
  const bool inlineStats = contentWidth >= fontSize * 18.0f;
  const int columns = wideStats ? 4 : contentWidth >= fontSize * 13.0f ? 2 : 1;
  if (ImGui::BeginTable("##frame_timing", columns,
                        ImGuiTableFlags_SizingStretchSame)) {
    timingStat("Average", average, inlineStats);
    timingStat("P95", p95, inlineStats);
    ImGui::SetItemTooltip("95%% of recent frames finished within this time.");
    timingStat("Peak", peak, inlineStats);
    ImGui::TableNextColumn();
    ImGui::TextDisabled("Over budget");
    if (wideStats) {
      ImGui::SameLine();
    }
    ImGui::Text("%td / %u", slowFrames, sample_count_);
    ImGui::SetItemTooltip("Frames taking longer than %.2f ms.", budget);
    ImGui::EndTable();
  }
}

} // namespace vulkgraph::ui
