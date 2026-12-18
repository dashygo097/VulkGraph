#pragma once

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
#include <SDL3/SDL_scancode.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
#include <GLFW/glfw3.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
#include <android/keycodes.h>

#endif

namespace vulkgraph::util {

namespace key {

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
inline constexpr int w = SDL_SCANCODE_W;
inline constexpr int a = SDL_SCANCODE_A;
inline constexpr int s = SDL_SCANCODE_S;
inline constexpr int d = SDL_SCANCODE_D;
inline constexpr int up = SDL_SCANCODE_UP;
inline constexpr int left = SDL_SCANCODE_LEFT;
inline constexpr int down = SDL_SCANCODE_DOWN;
inline constexpr int right = SDL_SCANCODE_RIGHT;
inline constexpr int space = SDL_SCANCODE_SPACE;
inline constexpr int leftShift = SDL_SCANCODE_LSHIFT;
inline constexpr int escape = SDL_SCANCODE_ESCAPE;

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
inline constexpr int w = GLFW_KEY_W;
inline constexpr int a = GLFW_KEY_A;
inline constexpr int s = GLFW_KEY_S;
inline constexpr int d = GLFW_KEY_D;
inline constexpr int up = GLFW_KEY_UP;
inline constexpr int left = GLFW_KEY_LEFT;
inline constexpr int down = GLFW_KEY_DOWN;
inline constexpr int right = GLFW_KEY_RIGHT;
inline constexpr int space = GLFW_KEY_SPACE;
inline constexpr int leftShift = GLFW_KEY_LEFT_SHIFT;
inline constexpr int escape = GLFW_KEY_ESCAPE;

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
inline constexpr int w = AKEYCODE_W;
inline constexpr int a = AKEYCODE_A;
inline constexpr int s = AKEYCODE_S;
inline constexpr int d = AKEYCODE_D;
inline constexpr int up = AKEYCODE_DPAD_UP;
inline constexpr int left = AKEYCODE_DPAD_LEFT;
inline constexpr int down = AKEYCODE_DPAD_DOWN;
inline constexpr int right = AKEYCODE_DPAD_RIGHT;
inline constexpr int space = AKEYCODE_SPACE;
inline constexpr int leftShift = AKEYCODE_SHIFT_LEFT;
inline constexpr int escape = AKEYCODE_ESCAPE;
#endif

}; // namespace key

} // namespace vulkgraph::util
