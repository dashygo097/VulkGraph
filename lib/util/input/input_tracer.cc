#include "vulkgraph/util/input/input_tracer.hh"
#include <algorithm>

namespace vulkgraph::util {

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
std::unordered_map<core::NativeWindow *, InputTracer *> InputTracer::tracers_{};
#endif

InputTracer::InputTracer(core::NativeWindow *window) : window_(window) {
#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  if (window_) {
    glfwGetCursorPos(window_, &cursor_position_.x, &cursor_position_.y);
    previous_cursor_position_ = cursor_position_;
  }

#elif defined(VULKGRAPH_WINDOW_BACKEND_SDL3)
  update();
  previous_cursor_position_ = cursor_position_;
  cursor_delta_ = {};

#endif
}

InputTracer::~InputTracer() { restoreCallbacks(); }

void InputTracer::installCallbacks() {
  if (!window_ || callbacks_installed_) {
    return;
  }

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  tracers_[window_] = this;
  previous_key_callback_ = glfwSetKeyCallback(window_, keyCallback);
  previous_char_callback_ = glfwSetCharCallback(window_, charCallback);
  previous_cursor_position_callback_ =
      glfwSetCursorPosCallback(window_, cursorPositionCallback);
  previous_mouse_button_callback_ =
      glfwSetMouseButtonCallback(window_, mouseButtonCallback);
  previous_scroll_callback_ = glfwSetScrollCallback(window_, scrollCallback);
#elif defined(VULKGRAPH_WINDOW_BACKEND_SDL3)
  event_handler_ = core::Window::observeEvents(
      *window_,
      [this](const SDL_Event &event) -> void { processEvent(event); });
  if (!event_handler_) {
    return;
  }

  if (SDL_GetKeyboardFocus() == window_) {
    int count = 0;
    const bool *state = SDL_GetKeyboardState(&count);
    std::copy_n(state, std::min(static_cast<size_t>(count), KeyCount),
                keys_.begin());
    previous_keys_ = keys_;
  }
#endif
  callbacks_installed_ = true;
}

void InputTracer::beginFrame() {
  previous_keys_ = keys_;
  previous_mouse_buttons_ = mouse_buttons_;
  previous_cursor_position_ = cursor_position_;

  cursor_delta_ = {};
  scroll_offset_ = {};
  characters_.clear();
}

void InputTracer::update() {
  if (!window_) {
    return;
  }

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  if (!callbacks_installed_ && SDL_GetMouseFocus() == window_) {
    float x = 0;
    float y = 0;
    SDL_GetMouseState(&x, &y);
    handleCursorPosition(x, y);
  }
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
  glfwGetCursorPos(window_, &cursor_position_.x, &cursor_position_.y);
#endif
  cursor_delta_.x = cursor_position_.x - previous_cursor_position_.x;
  cursor_delta_.y = cursor_position_.y - previous_cursor_position_.y;
}

auto InputTracer::isKeyDown(int key) const noexcept -> bool {
  if (!validKey(key)) {
    return false;
  }

  if (window_) {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
    if (callbacks_installed_) {
      return keys_[static_cast<size_t>(key)];
    }
    int count = 0;
    const bool *state = SDL_GetKeyboardState(&count);
    return SDL_GetKeyboardFocus() == window_ && state && key < count &&
           state[key];
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
    return glfwGetKey(window_, key) == GLFW_PRESS;
#endif
  }

  return keys_[static_cast<size_t>(key)];
}

auto InputTracer::wasKeyPressed(int key) const noexcept -> bool {
  if (!validKey(key)) {
    return false;
  }

  const auto index = static_cast<size_t>(key);
  return keys_[index] && !previous_keys_[index];
}

auto InputTracer::wasKeyReleased(int key) const noexcept -> bool {
  if (!validKey(key)) {
    return false;
  }

  const auto index = static_cast<size_t>(key);
  return !keys_[index] && previous_keys_[index];
}

auto InputTracer::isMouseButtonDown(int button) const noexcept -> bool {
  if (!validMouseButton(button)) {
    return false;
  }

  if (window_) {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
    if (callbacks_installed_) {
      return mouse_buttons_[static_cast<size_t>(button)];
    }
    return SDL_GetMouseFocus() == window_ &&
           (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(button));
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
    return glfwGetMouseButton(window_, button) == GLFW_PRESS;
#endif
  }

  return mouse_buttons_[static_cast<size_t>(button)];
}

auto InputTracer::wasMouseButtonPressed(int button) const noexcept -> bool {
  if (!validMouseButton(button)) {
    return false;
  }

  const auto index = static_cast<size_t>(button);
  return mouse_buttons_[index] && !previous_mouse_buttons_[index];
}

auto InputTracer::wasMouseButtonReleased(int button) const noexcept -> bool {
  if (!validMouseButton(button)) {
    return false;
  }

  const auto index = static_cast<size_t>(button);
  return !mouse_buttons_[index] && previous_mouse_buttons_[index];
}

void InputTracer::handleKey(int key, bool pressed) {
  if (validKey(key)) {
    keys_[static_cast<size_t>(key)] = pressed;
  }
}

void InputTracer::handleCharacter(unsigned int codepoint) {
  characters_.push_back(codepoint);
}

void InputTracer::handleCursorPosition(double x, double y) {
  cursor_position_ = {.x = x, .y = y};
}

void InputTracer::handleMouseButton(int button, bool pressed) {
  if (validMouseButton(button)) {
    mouse_buttons_[static_cast<size_t>(button)] = pressed;
  }
}

void InputTracer::handleScroll(double xOffset, double yOffset) {
  scroll_offset_.x += xOffset;
  scroll_offset_.y += yOffset;
}

void InputTracer::restoreCallbacks() {
  if (!window_ || !callbacks_installed_) {
    return;
  }

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  glfwSetKeyCallback(window_, previous_key_callback_);
  glfwSetCharCallback(window_, previous_char_callback_);
  glfwSetCursorPosCallback(window_, previous_cursor_position_callback_);
  glfwSetMouseButtonCallback(window_, previous_mouse_button_callback_);
  glfwSetScrollCallback(window_, previous_scroll_callback_);
  tracers_.erase(window_);
#elif defined(VULKGRAPH_WINDOW_BACKEND_SDL3)
  event_handler_.reset();
#endif
  callbacks_installed_ = false;
}

auto InputTracer::validKey(int key) noexcept -> bool {
  return key >= 0 && static_cast<size_t>(key) < KeyCount;
}

auto InputTracer::validMouseButton(int button) noexcept -> bool {
#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
  return button >= 0 && static_cast<size_t>(button) < MouseButtonCount;
#else
  return button > 0 && static_cast<size_t>(button) < MouseButtonCount;
#endif
}

#ifdef VULKGRAPH_WINDOW_BACKEND_ANDROID
void InputTracer::processEvent(const AInputEvent &event) {
  switch (AInputEvent_getType(&event)) {
  case AINPUT_EVENT_TYPE_KEY: {
    const auto action = AKeyEvent_getAction(&event);
    if (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) {
      handleKey(AKeyEvent_getKeyCode(&event), action == AKEY_EVENT_ACTION_DOWN);
    }
    break;
  }
  case AINPUT_EVENT_TYPE_MOTION: {
    if (AMotionEvent_getPointerCount(&event) == 0) {
      break;
    }
    handleCursorPosition(AMotionEvent_getX(&event, 0),
                         AMotionEvent_getY(&event, 0));
    const auto action =
        AMotionEvent_getAction(&event) & AMOTION_EVENT_ACTION_MASK;
    if (action == AMOTION_EVENT_ACTION_SCROLL) {
      handleScroll(
          AMotionEvent_getAxisValue(&event, AMOTION_EVENT_AXIS_HSCROLL, 0),
          AMotionEvent_getAxisValue(&event, AMOTION_EVENT_AXIS_VSCROLL, 0));
    }
    const auto tool = AMotionEvent_getToolType(&event, 0);
    if (tool == AMOTION_EVENT_TOOL_TYPE_MOUSE) {
      handleMouseButton(mouseButton::left,
                        action != AMOTION_EVENT_ACTION_CANCEL &&
                            (AMotionEvent_getButtonState(&event) &
                             AMOTION_EVENT_BUTTON_PRIMARY) != 0);
    } else if (action == AMOTION_EVENT_ACTION_DOWN) {
      handleMouseButton(mouseButton::left, true);
    } else if (action == AMOTION_EVENT_ACTION_UP ||
               action == AMOTION_EVENT_ACTION_CANCEL) {
      handleMouseButton(mouseButton::left, false);
    }
    break;
  }
  }
}
#elif defined(VULKGRAPH_WINDOW_BACKEND_SDL3)
void InputTracer::processEvent(const SDL_Event &event) {
  switch (event.type) {
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP:
    handleKey(event.key.scancode, event.key.down);
    break;
  case SDL_EVENT_TEXT_INPUT: {
    const char *text = event.text.text;
    while (const auto codepoint = SDL_StepUTF8(&text, nullptr)) {
      handleCharacter(codepoint);
    }
    break;
  }
  case SDL_EVENT_MOUSE_MOTION:
    handleCursorPosition(event.motion.x, event.motion.y);
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    handleCursorPosition(event.button.x, event.button.y);
    handleMouseButton(event.button.button, event.button.down);
    break;
  case SDL_EVENT_MOUSE_WHEEL: {
    const double direction =
        event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0 : 1.0;
    handleScroll(direction * event.wheel.x, direction * event.wheel.y);
    break;
  }
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    keys_.fill(false);
    mouse_buttons_.fill(false);
    break;
  }
}
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
auto InputTracer::tracer(core::NativeWindow *window) noexcept -> InputTracer * {
  const auto it = tracers_.find(window);
  if (it == tracers_.end()) {
    return nullptr;
  }

  return it->second;
}

void InputTracer::keyCallback(GLFWwindow *window, int key, int scancode,
                              int action, int mods) {
  auto *input = tracer(window);
  if (!input) {
    return;
  }

  input->handleKey(key, action != GLFW_RELEASE);

  if (input->previous_key_callback_) {
    input->previous_key_callback_(window, key, scancode, action, mods);
  }
}

void InputTracer::charCallback(GLFWwindow *window, unsigned int codepoint) {
  auto *input = tracer(window);
  if (!input) {
    return;
  }

  input->handleCharacter(codepoint);

  if (input->previous_char_callback_) {
    input->previous_char_callback_(window, codepoint);
  }
}

void InputTracer::cursorPositionCallback(GLFWwindow *window, double x,
                                         double y) {
  auto *input = tracer(window);
  if (!input) {
    return;
  }

  input->handleCursorPosition(x, y);

  if (input->previous_cursor_position_callback_) {
    input->previous_cursor_position_callback_(window, x, y);
  }
}

void InputTracer::mouseButtonCallback(GLFWwindow *window, int button,
                                      int action, int mods) {
  auto *input = tracer(window);
  if (!input) {
    return;
  }

  input->handleMouseButton(button, action == GLFW_PRESS);

  if (input->previous_mouse_button_callback_) {
    input->previous_mouse_button_callback_(window, button, action, mods);
  }
}

void InputTracer::scrollCallback(GLFWwindow *window, double xOffset,
                                 double yOffset) {
  auto *input = tracer(window);
  if (!input) {
    return;
  }

  input->handleScroll(xOffset, yOffset);

  if (input->previous_scroll_callback_) {
    input->previous_scroll_callback_(window, xOffset, yOffset);
  }
}
#endif

} // namespace vulkgraph::util
