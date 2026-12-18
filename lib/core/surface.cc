#include "vulkgraph/core/surface.hh"
#include "vulkgraph/core/window.hh"
#include "vulkgraph/logger.hh"

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
#include <SDL3/SDL_vulkan.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
#include <GLFW/glfw3.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
#include <vulkan/vulkan_android.h>

#endif

namespace vulkgraph::core {

Surface::Surface(const Instance &instance, const Window &window)
    : instance_(instance) {
  if (!instance_.hasExtension(VK_KHR_SURFACE_EXTENSION_NAME)) {
    VULKGRAPH_CORE_ERROR("Surface requires a presentation instance");
  }
  auto &nativeWindow = window.nativeWindow();
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  if (!SDL_Vulkan_CreateSurface(&nativeWindow, instance_.instance(), nullptr,
                                &surface_)) {
    VULKGRAPH_CORE_ERROR("Failed to create SDL Vulkan surface: {}",
                         SDL_GetError());
  }

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
  if (glfwCreateWindowSurface(instance_.instance(), &nativeWindow, nullptr,
                              &surface_) != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to create window surface!");
  }

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
  const auto create = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
      vkGetInstanceProcAddr(instance_.instance(), "vkCreateAndroidSurfaceKHR"));
  if (!create) {
    VULKGRAPH_CORE_ERROR("Vulkan Android surface entry point is unavailable");
  }
  VkAndroidSurfaceCreateInfoKHR info{};
  info.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
  info.window = &nativeWindow;
  const auto result = create(instance_.instance(), &info, nullptr, &surface_);
  if (result != VK_SUCCESS) {
    VULKGRAPH_CORE_ERROR("Failed to create Android Vulkan surface: {}",
                         static_cast<int>(result));
  }
#endif
}

Surface::~Surface() {
  if (surface_ == VK_NULL_HANDLE) {
    return;
  }
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  SDL_Vulkan_DestroySurface(instance_.instance(), surface_, nullptr);
#else
  vkDestroySurfaceKHR(instance_.instance(), surface_, nullptr);
#endif
}

} // namespace vulkgraph::core
