#pragma once

#include "vulkgraph/core/window.hh"
#include "vulkgraph/util/input/key.hh"
#include <array>
#include <vector>

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
#include <SDL3/SDL.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
#include <GLFW/glfw3.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
#include <android/input.h>
#include <android/keycodes.h>

#endif

namespace vulkgraph::util {

namespace mouseButton {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
inline constexpr int left = SDL_BUTTON_LEFT;

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
inline constexpr int left = GLFW_MOUSE_BUTTON_LEFT;

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
inline constexpr int left = AMOTION_EVENT_BUTTON_PRIMARY;
#endif
} // namespace mouseButton

struct InputPoint {
  double x{0.0};
  double y{0.0};
};

class InputTracer {
public:
  explicit InputTracer(core::NativeWindow *window);
  ~InputTracer();

  InputTracer(const InputTracer &) = delete;
  auto operator=(const InputTracer &) -> InputTracer & = delete;

  void installCallbacks();
#ifdef VULKGRAPH_WINDOW_BACKEND_ANDROID
  void processEvent(const AInputEvent &event);
#endif
  void beginFrame();
  void update();

  [[nodiscard]] auto isKeyDown(int key) const noexcept -> bool;
  [[nodiscard]] auto wasKeyPressed(int key) const noexcept -> bool;
  [[nodiscard]] auto wasKeyReleased(int key) const noexcept -> bool;

  [[nodiscard]] auto isMouseButtonDown(int button) const noexcept -> bool;
  [[nodiscard]] auto wasMouseButtonPressed(int button) const noexcept -> bool;
  [[nodiscard]] auto wasMouseButtonReleased(int button) const noexcept -> bool;

  [[nodiscard]] auto cursorPosition() const noexcept -> InputPoint {
    return cursor_position_;
  }

  [[nodiscard]] auto cursorDelta() const noexcept -> InputPoint {
    return cursor_delta_;
  }

  [[nodiscard]] auto scrollOffset() const noexcept -> InputPoint {
    return scroll_offset_;
  }

  [[nodiscard]] auto characters() const noexcept
      -> const std::vector<unsigned int> & {
    return characters_;
  }

private:
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  void processEvent(const SDL_Event &event);
  static constexpr size_t KeyCount = SDL_SCANCODE_COUNT;
  static constexpr size_t MouseButtonCount = SDL_BUTTON_X2 + 1;

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
  static constexpr size_t KeyCount = GLFW_KEY_LAST + 1;
  static constexpr size_t MouseButtonCount = GLFW_MOUSE_BUTTON_LAST + 1;

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
  static constexpr size_t KeyCount = AKEYCODE_SCREENSHOT + 1;
  static constexpr size_t MouseButtonCount = AMOTION_EVENT_BUTTON_PRIMARY + 1;
#endif

  core::NativeWindow *window_{nullptr};

  std::array<bool, KeyCount> keys_{};
  std::array<bool, KeyCount> previous_keys_{};
  std::array<bool, MouseButtonCount> mouse_buttons_{};
  std::array<bool, MouseButtonCount> previous_mouse_buttons_{};
  std::vector<unsigned int> characters_{};

  InputPoint cursor_position_{};
  InputPoint previous_cursor_position_{};
  InputPoint cursor_delta_{};
  InputPoint scroll_offset_{};

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  GLFWkeyfun previous_key_callback_{nullptr};
  GLFWcharfun previous_char_callback_{nullptr};
  GLFWcursorposfun previous_cursor_position_callback_{nullptr};
  GLFWmousebuttonfun previous_mouse_button_callback_{nullptr};
  GLFWscrollfun previous_scroll_callback_{nullptr};

#elif defined(VULKGRAPH_WINDOW_BACKEND_SDL3)
  std::shared_ptr<const core::Window::EventHandler> event_handler_{};

#endif
  bool callbacks_installed_{false};

  void handleKey(int key, bool pressed);
  void handleCharacter(unsigned int codepoint);
  void handleCursorPosition(double x, double y);
  void handleMouseButton(int button, bool pressed);
  void handleScroll(double xOffset, double yOffset);
  void restoreCallbacks();

  [[nodiscard]] static auto validKey(int key) noexcept -> bool;
  [[nodiscard]] static auto validMouseButton(int button) noexcept -> bool;

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  static auto tracer(core::NativeWindow *window) noexcept -> InputTracer *;
  static void keyCallback(GLFWwindow *window, int key, int scancode, int action,
                          int mods);
  static void charCallback(GLFWwindow *window, unsigned int codepoint);
  static void cursorPositionCallback(GLFWwindow *window, double x, double y);
  static void mouseButtonCallback(GLFWwindow *window, int button, int action,
                                  int mods);
  static void scrollCallback(GLFWwindow *window, double xOffset,
                             double yOffset);
  static std::unordered_map<core::NativeWindow *, InputTracer *> tracers_;
#endif
};

} // namespace vulkgraph::util
