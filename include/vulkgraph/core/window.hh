#pragma once

#include "vulkgraph/util/serialization/snapshot.hh"
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>

#if (defined(VULKGRAPH_WINDOW_BACKEND_GLFW) +                                  \
     defined(VULKGRAPH_WINDOW_BACKEND_SDL3) +                                  \
     defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)) != 1
#error "Select exactly one VulkGraph window backend"
#endif

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
#include <memory>
#include <unordered_map>
#include <vector>
struct SDL_Window;
union SDL_Event;

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
struct GLFWwindow;

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
struct ANativeWindow;
#endif

namespace vulkgraph::core {

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
using NativeWindow = SDL_Window;

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
using NativeWindow = GLFWwindow;

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
using NativeWindow = ANativeWindow;
#endif

struct WindowDesc {
  std::optional<std::reference_wrapper<NativeWindow>> nativeWindow{};
  std::string title{};
  uint32_t width{1200};
  uint32_t height{900};
  bool resizable{true};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    constexpr auto max = std::numeric_limits<int>::max();
    return nativeWindow || (!title.empty() && width > 0 && height > 0 &&
                            width <= max && height <= max);
  }
};

struct WindowSnapshot : util::Snapshot<WindowSnapshot> {
  uint32_t width{0};
  uint32_t height{0};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    constexpr auto max = std::numeric_limits<int>::max();
    return width > 0 && height > 0 && width <= max && height <= max;
  }
};

class Window {
public:
  explicit Window() = default;
  ~Window();

  Window(const Window &) = delete;
  auto operator=(const Window &) -> Window & = delete;

  [[nodiscard]] auto extent2D() const noexcept -> VkExtent2D {
    return {width_, height_};
  }
  [[nodiscard]] auto width() const noexcept -> uint32_t { return width_; }
  [[nodiscard]] auto height() const noexcept -> uint32_t { return height_; }
  [[nodiscard]] auto ratio() const noexcept -> float {
    if (height() == 0) {
      return 1.0f;
    }

    return static_cast<float>(width()) / static_cast<float>(height());
  }

  [[nodiscard]] auto shouldClose() const -> bool;
  void update(const WindowDesc &desc);
  auto refresh() -> bool;
  void requestClose();
  void pollEvents();
  void waitUntilDrawable();

  void restore(const WindowSnapshot &snapshot);
  [[nodiscard]] auto snapshot() const -> WindowSnapshot;

  [[nodiscard]] auto framebufferResized() const noexcept -> bool {
    return framebuffer_resized_;
  }

  [[nodiscard]] auto consumeFramebufferResized() noexcept -> bool {
    const bool resized = framebuffer_resized_;
    framebuffer_resized_ = false;
    return resized;
  }

  [[nodiscard]] auto nativeWindow() const -> NativeWindow &;

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  using EventHandler = std::function<void(const SDL_Event &)>;

  [[nodiscard]] static auto observeEvents(NativeWindow &window,
                                          EventHandler handler)
      -> std::shared_ptr<const EventHandler>;
  void setEventHandler(EventHandler handler);

#endif

private:
  // dependencies
  std::optional<std::reference_wrapper<NativeWindow>> window_{};

  // state
  uint32_t width_{0};
  uint32_t height_{0};
  bool owns_window_{false};
  bool framebuffer_resized_{false};
#if defined(VULKGRAPH_WINDOW_BACKEND_SDL3) ||                                  \
    defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
  bool close_requested_{false};
#endif

  static auto create(const WindowDesc &desc) -> NativeWindow &;
  static void destroy(NativeWindow &window) noexcept;
  static void resize(NativeWindow &window, const WindowSnapshot &size);
  static void readSize(NativeWindow &window, uint32_t &width, uint32_t &height);
  void waitEvents();
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  static std::unordered_map<NativeWindow *, Window *> windows_;
  std::shared_ptr<const EventHandler> event_handler_{};
  using EventObservers = std::vector<std::weak_ptr<const EventHandler>>;
  std::shared_ptr<const EventObservers> event_observers_{};
  void addEventObserver(const std::shared_ptr<const EventHandler> &handler);
  static void dispatchEvent(const SDL_Event &event);
#endif
};

} // namespace vulkgraph::core

VULKGRAPH_SNAPSHOT_FIELDS(vulkgraph::core::WindowSnapshot,
                          VULKGRAPH_SNAPSHOT_FIELD(width),
                          VULKGRAPH_SNAPSHOT_FIELD(height));
