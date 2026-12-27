#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace vulkgraph::util {

static constexpr size_t FRAME_TIME_HISTORY_SIZE = 60;

class Timer {
public:
  explicit Timer();
  ~Timer() = default;

  void start();
  void reset();
  void sample();

  void beginFrame();
  void endFrame();

  void maxFPS(float maxFPS) noexcept { max_fps_ = maxFPS; }
  [[nodiscard]] auto maxFPS() const noexcept -> float { return max_fps_; }

  [[nodiscard]] auto deltaTime() const noexcept -> float {
    return static_cast<float>(Seconds{delta_time_}.count());
  }
  [[nodiscard]] auto lastFrameDuration() const noexcept -> float {
    return static_cast<float>(Seconds{last_frame_duration_}.count());
  }

  [[nodiscard]] auto fps() const noexcept -> float {
    const auto seconds = Seconds{delta_time_}.count();
    return seconds > 0.0 ? static_cast<float>(1.0 / seconds) : 0.0f;
  }
  [[nodiscard]] auto rawFPS() const noexcept -> float {
    const auto seconds = Seconds{last_frame_duration_}.count();
    return seconds > 0.0 ? static_cast<float>(1.0 / seconds) : 0.0f;
  }

  [[nodiscard]] auto elapsedTime() const noexcept -> float {
    return static_cast<float>(Seconds{elapsed_time_}.count());
  }
  [[nodiscard]] auto elapsedMilliseconds() const noexcept -> double {
    return Milliseconds{elapsed_time_}.count();
  }

  [[nodiscard]] auto frameCount() const noexcept -> uint64_t {
    return frame_count_;
  }

private:
  using Clock = std::chrono::steady_clock;
  using TimePoint = Clock::time_point;
  using Duration = Clock::duration;
  using Seconds = std::chrono::duration<double>;
  using Milliseconds = std::chrono::duration<double, std::milli>;

  TimePoint start_time_{};
  TimePoint frame_start_time_{};

  Duration last_frame_duration_{};
  Duration delta_time_{};
  Duration elapsed_time_{};
  float max_fps_{0.0f};

  std::array<Duration, FRAME_TIME_HISTORY_SIZE> frame_time_history_{};
  uint64_t frame_count_{0};
  size_t frame_time_index_{0};
  size_t frame_time_count_{0};
};

} // namespace vulkgraph::util
