#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/input/key.hh"
#include <algorithm>
#include <cmath>

namespace vulkgraph::scene {

Camera::Camera(const util::Timer &timer, const util::InputTracer &input)
    : timer_(timer), input_(input) {}

Camera::~Camera() { destroy(); }

void Camera::create() {
  destroy();
  state_.pitch = glm::clamp(state_.pitch, -89.0f, 89.0f);
  updateVectors();
  created_ = true;
}

void Camera::destroy() noexcept { created_ = false; }

void Camera::update(const CameraDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid camera descriptor");
  }
  desc_ = desc;
  state_.aspectRatio = desc.aspectRatio;
  reset();
}

void Camera::reset() {
  const float aspect = state_.aspectRatio;
  state_.locked = desc_.locked;
  state_.movementSpeed = desc_.movementSpeed;
  state_.mouseSensitivity = desc_.mouseSensitivity;
  state_.fov = desc_.fov;
  state_.aspectRatio = desc_.aspectRatio;
  state_.nearPlane = desc_.nearPlane;
  state_.farPlane = desc_.farPlane;
  state_.pos = desc_.pos;
  state_.worldUp = desc_.worldUp;
  state_.yaw = desc_.yaw;
  state_.pitch = desc_.pitch;
  state_.projection = desc_.projection;
  state_.orthographicHeight = desc_.orthographicHeight;
  if (desc_.aspectRatio == 0.0f && aspect > 0.0f) {
    state_.aspectRatio = aspect;
  }
  create();
}

void Camera::restore(const CameraSnapshot &snapshot) {
  if (!snapshot.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid camera snapshot");
  }
  state_ = snapshot;
  create();
}

void Camera::aspect(float ratio) {
  if (!std::isfinite(ratio) || ratio <= 0.0f) {
    VULKGRAPH_SCENE_ERROR("Camera aspect ratio must be finite and positive");
  }
  state_.aspectRatio = ratio;
}

auto Camera::constrainedAspect(float outputRatio) const noexcept
    -> std::optional<float> {
  if (desc_.aspectRatio > 0.0f) {
    return desc_.aspectRatio;
  }
  if (desc_.aspect == CameraAspect::Output) {
    return outputRatio;
  }
  return std::nullopt;
}

auto Camera::proj() const -> glm::mat4 {
  const float aspect = state_.aspectRatio > 0.0f ? state_.aspectRatio : 1.0f;
  glm::mat4 projection;
  if (state_.projection == CameraProjection::Orthographic) {
    const float halfHeight = state_.orthographicHeight * 0.5f;
    const float halfWidth = halfHeight * aspect;
    projection = glm::orthoRH_ZO(-halfWidth, halfWidth, -halfHeight, halfHeight,
                                 state_.nearPlane, state_.farPlane);
  } else {
    projection = glm::perspectiveRH_ZO(glm::radians(state_.fov), aspect,
                                       state_.nearPlane, state_.farPlane);
  }
  projection[1][1] *= -1.0f;
  return projection;
}

void Camera::track() {
  if (!created_) {
    VULKGRAPH_SCENE_ERROR("Camera tracked before create");
  }
  if (state_.locked) {
    return;
  }

  const float distance =
      state_.movementSpeed * std::min(timer_.deltaTime(), MAX_MOVEMENT_DELTA);
  const bool forward =
      input_.isKeyDown(util::key::w) || input_.isKeyDown(util::key::up);
  const bool backward =
      input_.isKeyDown(util::key::s) || input_.isKeyDown(util::key::down);
  const float step =
      (static_cast<int>(forward) - static_cast<int>(backward)) * distance;
  state_.pos += front_ * step;
  if (input_.isKeyDown(util::key::a) || input_.isKeyDown(util::key::left)) {
    state_.pos -= right_ * distance;
  }
  if (input_.isKeyDown(util::key::d) || input_.isKeyDown(util::key::right)) {
    state_.pos += right_ * distance;
  }
  if (input_.isKeyDown(util::key::space)) {
    state_.pos += state_.worldUp * distance;
  }
  if (input_.isKeyDown(util::key::leftShift)) {
    state_.pos -= state_.worldUp * distance;
  }

  zoom(static_cast<float>(input_.scrollOffset().y));

  const auto delta = input_.cursorDelta();
  if (input_.isMouseButtonDown(util::mouseButton::left) &&
      !input_.wasMouseButtonPressed(util::mouseButton::left) &&
      (delta.x != 0.0 || delta.y != 0.0)) {
    state_.yaw += static_cast<float>(delta.x) * state_.mouseSensitivity;
    state_.pitch = glm::clamp(state_.pitch - static_cast<float>(delta.y) *
                                                 state_.mouseSensitivity,
                              -89.0f, 89.0f);
    updateVectors();
  }
}

void Camera::zoom(float scrollOffset) {
  if (!std::isfinite(scrollOffset) || scrollOffset == 0.0f) {
    return;
  }

  if (state_.projection == CameraProjection::Orthographic) {
    state_.orthographicHeight =
        std::clamp(state_.orthographicHeight * std::exp(-scrollOffset * 0.12f),
                   0.01f, 10000.0f);
    return;
  }
  constexpr float kMinFov = 1.0f;
  constexpr float kMaxFov = 120.0f;
  constexpr float kZoomSpeed = 2.0f;

  state_.fov -= scrollOffset * kZoomSpeed;
  state_.fov = glm::clamp(state_.fov, kMinFov, kMaxFov);
}

void Camera::updateVectors() {
  const auto azimuth = glm::radians(state_.yaw);
  const auto elevation = glm::radians(state_.pitch);
  const auto horizontal = std::cos(elevation);
  front_ = glm::normalize(glm::vec3{std::cos(azimuth) * horizontal,
                                    std::sin(elevation),
                                    std::sin(azimuth) * horizontal});
  right_ = glm::normalize(glm::cross(front_, state_.worldUp));
  up_ = glm::normalize(glm::cross(right_, front_));
}

} // namespace vulkgraph::scene
