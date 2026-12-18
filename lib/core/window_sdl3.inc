#include <SDL3/SDL.h>
#include <utility>

namespace vulkgraph::core {

std::unordered_map<NativeWindow *, Window *> Window::windows_{};

auto Window::create(const WindowDesc &desc) -> NativeWindow & {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    VULKGRAPH_CORE_ERROR("Failed to initialize SDL video: {}", SDL_GetError());
  }

  SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (desc.resizable) {
    flags |= SDL_WINDOW_RESIZABLE;
  }
  auto *window = SDL_CreateWindow(desc.title.c_str(),
                                  static_cast<int>(desc.width),
                                  static_cast<int>(desc.height), flags);
  if (!window) {
    try {
      VULKGRAPH_CORE_ERROR("Failed to create SDL window: {}", SDL_GetError());
    } catch (...) {
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
      throw;
    }
  }
  return *window;
}

void Window::destroy(NativeWindow &window) noexcept {
  SDL_DestroyWindow(&window);
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void Window::resize(NativeWindow &window, const WindowSnapshot &size) {
  if (!SDL_SetWindowSize(&window, static_cast<int>(size.width),
                        static_cast<int>(size.height))) {
    VULKGRAPH_CORE_WARN("Failed to restore SDL window size: {}", SDL_GetError());
  }
}

void Window::readSize(NativeWindow &window, uint32_t &width, uint32_t &height) {
  int w = 0;
  int h = 0;
  if ((SDL_GetWindowFlags(&window) & SDL_WINDOW_MINIMIZED) == 0 &&
      !SDL_GetWindowSizeInPixels(&window, &w, &h)) {
    VULKGRAPH_CORE_ERROR("Failed to query SDL framebuffer size: {}", SDL_GetError());
  }
  width = static_cast<uint32_t>(std::max(w, 0));
  height = static_cast<uint32_t>(std::max(h, 0));
}

auto Window::snapshot() const -> WindowSnapshot {
  if (!window_) {
    return {};
  }
  int width = 0;
  int height = 0;
  if (!SDL_GetWindowSize(&nativeWindow(), &width, &height)) {
    VULKGRAPH_CORE_ERROR("Failed to query SDL window size: {}", SDL_GetError());
  }
  return {.width = static_cast<uint32_t>(std::max(width, 0)),
          .height = static_cast<uint32_t>(std::max(height, 0))};
}

auto Window::shouldClose() const -> bool {
  return !window_ || close_requested_;
}

void Window::requestClose() { close_requested_ = true; }

void Window::pollEvents() {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    dispatchEvent(event);
  }
}

void Window::waitEvents() {
  SDL_Event event;
  if (!SDL_WaitEvent(&event)) {
    VULKGRAPH_CORE_ERROR("Failed while waiting for SDL events: {}", SDL_GetError());
  }
  dispatchEvent(event);
}

auto Window::observeEvents(NativeWindow &window, EventHandler handler)
    -> std::shared_ptr<const EventHandler> {
  const auto registered = windows_.find(&window);
  if (registered == windows_.end() || !handler) {
    return {};
  }

  auto connection = std::make_shared<const EventHandler>(std::move(handler));
  registered->second->addEventObserver(connection);
  return connection;
}

void Window::setEventHandler(EventHandler handler) {
  if (!handler) {
    event_handler_.reset();
    return;
  }
  auto connection = std::make_shared<const EventHandler>(std::move(handler));
  addEventObserver(connection);
  event_handler_ = std::move(connection);
}

void Window::addEventObserver(
    const std::shared_ptr<const EventHandler> &handler) {
  auto observers = std::make_shared<EventObservers>();
  if (event_observers_) {
    observers->reserve(event_observers_->size() + 1);
    for (const auto &observer : *event_observers_) {
      if (!observer.expired()) {
        observers->push_back(observer);
      }
    }
  }
  observers->emplace_back(handler);
  event_observers_ = std::move(observers);
}

void Window::dispatchEvent(const SDL_Event &event) {
  const auto notify = [&event](Window &window) -> void {
    const auto observers = window.event_observers_;
    if (!observers) {
      return;
    }
    for (const auto &observer : *observers) {
      if (const auto handler = observer.lock()) {
        (*handler)(event);
      }
    }
  };
  auto *nativeWindow = SDL_GetWindowFromEvent(&event);
  const auto it = windows_.find(nativeWindow);
  if (it == windows_.end()) {
    if (nativeWindow) {
      return;
    }
    for (auto &entry : windows_) {
      auto &window = *entry.second;
      if (event.type == SDL_EVENT_QUIT) {
        window.requestClose();
      }
      notify(window);
    }
    return;
  }

  auto &window = *it->second;
  if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
    window.requestClose();
  } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
             event.type == SDL_EVENT_WINDOW_MINIMIZED ||
             event.type == SDL_EVENT_WINDOW_RESTORED) {
    (void)window.refresh();
  }
  notify(window);
}

} // namespace vulkgraph::core
