#include "vulkgraph/util/time/timer.hh"
#include <algorithm>
#include <numeric>
#include <thread>

namespace vulkgraph::util {

Timer::Timer() { start(); }

void Timer::start() {
  const auto now = Clock::now();
  start_time_ = now;
  frame_start_time_ = now;

  last_frame_duration_ = {};
  delta_time_ = {};
  elapsed_time_ = {};
  frame_count_ = 0;

  frame_time_history_.fill(Duration::zero());
  frame_time_index_ = 0;
  frame_time_count_ = 0;
}

void Timer::reset() { start(); }

void Timer::sample() { elapsed_time_ = Clock::now() - start_time_; }

void Timer::beginFrame() { frame_start_time_ = Clock::now(); }

void Timer::endFrame() {
  constexpr auto sleepMargin = std::chrono::milliseconds{1};
  constexpr auto yieldWindow = std::chrono::milliseconds{2};

  if (max_fps_ > 0.0f) {
    const Seconds target{1.0 / max_fps_};
    if (target < Seconds{Duration::max()}) {
      const auto budget = std::chrono::duration_cast<Duration>(target);

      while (true) {
        const auto elapsed = Clock::now() - frame_start_time_;
        if (elapsed >= budget) {
          break;
        }

        const auto remaining = budget - elapsed;
        if (remaining > yieldWindow) {
          std::this_thread::sleep_for(remaining - sleepMargin);
        } else {
          std::this_thread::yield();
        }
      }
    }
  }

  const auto now = Clock::now();
  last_frame_duration_ = now - frame_start_time_;

  if (last_frame_duration_ > Duration::zero()) {
    frame_time_history_[frame_time_index_] = last_frame_duration_;
    frame_time_index_ = (frame_time_index_ + 1) % frame_time_history_.size();
    frame_time_count_ =
        std::min(frame_time_count_ + 1, frame_time_history_.size());

    const auto total = std::accumulate(
        frame_time_history_.begin(),
        frame_time_history_.begin() + frame_time_count_, Duration::zero());
    delta_time_ = total / static_cast<Duration::rep>(frame_time_count_);
  }

  elapsed_time_ = now - start_time_;
  ++frame_count_;
}

} // namespace vulkgraph::util
