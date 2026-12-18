#include <android/native_window.h>

namespace vulkgraph::core {

auto Window::create(const WindowDesc &) -> NativeWindow & {
  VULKGRAPH_CORE_ERROR("The Android window backend requires a host window");
}

void Window::destroy(NativeWindow &) noexcept {}

void Window::resize(NativeWindow &, const WindowSnapshot &) {}

void Window::readSize(NativeWindow &window, uint32_t &width, uint32_t &height) {
  width = static_cast<uint32_t>(std::max(ANativeWindow_getWidth(&window), 0));
  height = static_cast<uint32_t>(std::max(ANativeWindow_getHeight(&window), 0));
}

auto Window::snapshot() const -> WindowSnapshot {
  return {.width = width_, .height = height_};
}

auto Window::shouldClose() const -> bool {
  return !window_ || close_requested_;
}

void Window::requestClose() { close_requested_ = true; }

void Window::pollEvents() { (void)refresh(); }

void Window::waitEvents() {
  VULKGRAPH_CORE_ERROR("The Android native window has no drawable surface");
}

} // namespace vulkgraph::core
