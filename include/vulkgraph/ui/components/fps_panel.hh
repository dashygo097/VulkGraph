#pragma once

#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include "vulkgraph/util/time/timer.hh"
#include <array>
#include <cstdint>
#include <optional>

namespace vulkgraph::ui {
static constexpr uint32_t FPS_PANEL_HISTORY_SIZE = 256;

class FPSPanel final : public UiComponent {
public:
  explicit FPSPanel(util::Timer &timer, Selection &selection);
  ~FPSPanel() override = default;

  FPSPanel(const FPSPanel &) = delete;
  auto operator=(const FPSPanel &) -> FPSPanel & = delete;

  void clear();
  void sampleFrame();
  void report(uint64_t frame, exec::ProfileReport report);
  [[nodiscard]] auto latest() const noexcept -> const exec::ProfileReport &;

private:
  void render() override;
  void renderFrameLimit();
  void renderHistory(float budget, float ceiling);
  void renderGpuPasses();

  // dependencies
  util::Timer &timer_;
  Selection &selection_;

  // components
  std::array<float, FPS_PANEL_HISTORY_SIZE> frame_times_{};
  std::array<exec::ProfileReport, FPS_PANEL_HISTORY_SIZE> profiles_{};
  std::array<uint64_t, FPS_PANEL_HISTORY_SIZE> frame_numbers_{};
  exec::ProfileReport displayed_profile_{};
  uint64_t displayed_frame_{0};
  std::optional<util::Timer> refresh_timer_{};
  std::optional<uint32_t> selected_sample_{};
  uint32_t next_sample_{0};
  uint32_t sample_count_{0};
  uint64_t last_sampled_frame_{0};
  float max_fps_edit_{60.0f};
  bool paused_{false};
};
} // namespace vulkgraph::ui
