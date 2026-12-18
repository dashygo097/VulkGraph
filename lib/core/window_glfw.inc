#include <GLFW/glfw3.h>
#include <cstddef>

namespace vulkgraph::core {
namespace {

std::size_t glfw_owned_windows = 0;
bool glfw_initialized_by_vulkgraph = false;

} // namespace

auto Window::create(const WindowDesc &desc) -> NativeWindow & {
  if (glfw_owned_windows == 0) {
    // Detect an existing session before glfwInit, which is idempotent.
    const auto callback = glfwSetErrorCallback(nullptr);
    (void)glfwGetError(nullptr);
    int monitorCount = 0;
    (void)glfwGetMonitors(&monitorCount);
    const bool needsInit = glfwGetError(nullptr) == GLFW_NOT_INITIALIZED;
    glfwSetErrorCallback(callback);
    if (needsInit && !glfwInit()) {
      VULKGRAPH_CORE_ERROR("Failed to initialize GLFW");
    }
    glfw_initialized_by_vulkgraph = needsInit;
  }

  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);
  auto *window = glfwCreateWindow(static_cast<int>(desc.width),
                                  static_cast<int>(desc.height),
                                  desc.title.c_str(), nullptr, nullptr);
  if (!window) {
    if (glfw_owned_windows == 0 && glfw_initialized_by_vulkgraph) {
      glfwTerminate();
      glfw_initialized_by_vulkgraph = false;
    }
    VULKGRAPH_CORE_ERROR("Failed to create GLFW window");
  }

  ++glfw_owned_windows;
  return *window;
}

void Window::destroy(NativeWindow &window) noexcept {
  glfwDestroyWindow(&window);
  if (--glfw_owned_windows == 0 && glfw_initialized_by_vulkgraph) {
    glfwTerminate();
    glfw_initialized_by_vulkgraph = false;
  }
}

void Window::resize(NativeWindow &window, const WindowSnapshot &size) {
  glfwSetWindowSize(&window, static_cast<int>(size.width),
                    static_cast<int>(size.height));
}

void Window::readSize(NativeWindow &window, uint32_t &width, uint32_t &height) {
  int w = 0;
  int h = 0;
  glfwGetFramebufferSize(&window, &w, &h);
  width = static_cast<uint32_t>(std::max(w, 0));
  height = static_cast<uint32_t>(std::max(h, 0));
}

auto Window::snapshot() const -> WindowSnapshot {
  if (!window_) {
    return {};
  }
  int width = 0;
  int height = 0;
  glfwGetWindowSize(&nativeWindow(), &width, &height);
  return {.width = static_cast<uint32_t>(std::max(width, 0)),
          .height = static_cast<uint32_t>(std::max(height, 0))};
}

auto Window::shouldClose() const -> bool {
  return !window_ || glfwWindowShouldClose(&nativeWindow());
}

void Window::requestClose() {
  glfwSetWindowShouldClose(&nativeWindow(), GLFW_TRUE);
}

void Window::pollEvents() {
  glfwPollEvents();
  (void)refresh();
}

void Window::waitEvents() { glfwWaitEvents(); }

} // namespace vulkgraph::core
