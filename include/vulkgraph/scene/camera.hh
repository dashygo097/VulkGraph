#pragma once

#include "vulkgraph/util/input/input_tracer.hh"
#include "vulkgraph/util/serialization/snapshot.hh"
#include "vulkgraph/util/time/timer.hh"
#include <cmath>
#include <glm/common.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <optional>

namespace vulkgraph::scene {

static constexpr float MAX_MOVEMENT_DELTA = 0.1f;

enum class CameraAspect { Viewport, Output };
enum class CameraProjection { Perspective, Orthographic };

struct CameraDesc {
  // config
  bool locked{false};
  float movementSpeed{0.0f};
  float mouseSensitivity{0.0f};
  float fov{45.0f};
  float aspectRatio{0.0f};
  float nearPlane{0.1f};
  float farPlane{1000.0f};

  // Initial pose
  glm::vec3 pos{0.0f, 0.0f, 0.0f};
  glm::vec3 worldUp{0.0f, 1.0f, 0.0f};
  float yaw{-90.0f};
  float pitch{0.0f};
  CameraProjection projection{CameraProjection::Perspective};
  float orthographicHeight{5.0f};
  CameraAspect aspect{CameraAspect::Viewport};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    const auto upLengthSquared = glm::dot(worldUp, worldUp);
    return std::isfinite(nearPlane) && std::isfinite(farPlane) &&
           nearPlane > 0.0f && farPlane > nearPlane && std::isfinite(fov) &&
           fov > 0.0f && fov < 180.0f && std::isfinite(aspectRatio) &&
           aspectRatio >= 0.0f && std::isfinite(movementSpeed) &&
           std::isfinite(mouseSensitivity) && std::isfinite(pos.x) &&
           std::isfinite(pos.y) && std::isfinite(pos.z) && std::isfinite(yaw) &&
           std::isfinite(pitch) && std::isfinite(upLengthSquared) &&
           upLengthSquared > 0.0f &&
           (aspect == CameraAspect::Viewport ||
            aspect == CameraAspect::Output) &&
           (projection == CameraProjection::Perspective ||
            projection == CameraProjection::Orthographic) &&
           std::isfinite(orthographicHeight) && orthographicHeight > 0.0f;
  }
};

struct CameraSnapshot : util::Snapshot<CameraSnapshot> {
  bool locked{false};
  float movementSpeed{0.0f};
  float mouseSensitivity{0.0f};
  float fov{45.0f};
  float aspectRatio{0.0f};
  float nearPlane{0.1f};
  float farPlane{1000.0f};
  glm::vec3 pos{0.0f, 0.0f, 0.0f};
  glm::vec3 worldUp{0.0f, 1.0f, 0.0f};
  float yaw{-90.0f};
  float pitch{0.0f};
  CameraProjection projection{CameraProjection::Perspective};
  float orthographicHeight{5.0f};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    const auto upLengthSquared = glm::dot(worldUp, worldUp);
    return std::isfinite(nearPlane) && std::isfinite(farPlane) &&
           nearPlane > 0.0f && farPlane > nearPlane && std::isfinite(fov) &&
           fov > 0.0f && fov < 180.0f && std::isfinite(aspectRatio) &&
           aspectRatio >= 0.0f && std::isfinite(movementSpeed) &&
           std::isfinite(mouseSensitivity) && std::isfinite(pos.x) &&
           std::isfinite(pos.y) && std::isfinite(pos.z) && std::isfinite(yaw) &&
           std::isfinite(pitch) && std::isfinite(upLengthSquared) &&
           upLengthSquared > 0.0f &&
           (projection == CameraProjection::Perspective ||
            projection == CameraProjection::Orthographic) &&
           std::isfinite(orthographicHeight) && orthographicHeight > 0.0f;
  }
};

class Camera {
public:
  explicit Camera(const util::Timer &timer, const util::InputTracer &input);
  ~Camera();

  Camera(const Camera &) = delete;
  auto operator=(const Camera &) -> Camera & = delete;

  void create();
  void destroy() noexcept;
  void update(const CameraDesc &desc);
  void reset();
  void track();

  void aspect(float ratio);
  [[nodiscard]] auto constrainedAspect(float outputRatio) const noexcept
      -> std::optional<float>;

  void zoom(float scrollOffset);

  [[nodiscard]] auto valid() const noexcept -> bool { return created_; }

  void restore(const CameraSnapshot &snapshot);
  [[nodiscard]] auto snapshot() const noexcept -> CameraSnapshot {
    return state_;
  }

  [[nodiscard]] auto pos() const noexcept -> glm::vec3 { return state_.pos; }
  [[nodiscard]] auto front() const noexcept -> glm::vec3 { return front_; }
  [[nodiscard]] auto up() const noexcept -> glm::vec3 { return up_; }

  [[nodiscard]] auto view() const -> glm::mat4 {
    return glm::lookAt(state_.pos, state_.pos + front_, up_);
  }
  [[nodiscard]] auto proj() const -> glm::mat4 {
    const float aspect = state_.aspectRatio > 0.0f ? state_.aspectRatio : 1.0f;
    glm::mat4 projection;
    if (state_.projection == CameraProjection::Orthographic) {
      const float halfHeight = state_.orthographicHeight * 0.5f;
      const float halfWidth = halfHeight * aspect;
      projection =
          glm::orthoRH_ZO(-halfWidth, halfWidth, -halfHeight, halfHeight,
                          state_.nearPlane, state_.farPlane);
    } else {
      projection = glm::perspectiveRH_ZO(glm::radians(state_.fov), aspect,
                                         state_.nearPlane, state_.farPlane);
    }
    projection[1][1] *= -1.0f;
    return projection;
  }

  [[nodiscard]] auto isLocked() const noexcept -> bool { return state_.locked; }

private:
  // dependencies
  const util::Timer &timer_;
  const util::InputTracer &input_;

  // state
  CameraDesc desc_{};
  CameraSnapshot state_{};
  glm::vec3 front_{0.0f, 0.0f, -1.0f};
  glm::vec3 up_{0.0f, 1.0f, 0.0f};
  glm::vec3 right_{1.0f, 0.0f, 0.0f};
  bool created_{false};

  // helpers
  void updateVectors();
};

} // namespace vulkgraph::scene

VULKGRAPH_SNAPSHOT_FIELDS(
    vulkgraph::scene::CameraSnapshot, VULKGRAPH_SNAPSHOT_FIELD(locked),
    VULKGRAPH_SNAPSHOT_FIELD(movementSpeed),
    VULKGRAPH_SNAPSHOT_FIELD(mouseSensitivity), VULKGRAPH_SNAPSHOT_FIELD(fov),
    VULKGRAPH_SNAPSHOT_FIELD(aspectRatio), VULKGRAPH_SNAPSHOT_FIELD(nearPlane),
    VULKGRAPH_SNAPSHOT_FIELD(farPlane), VULKGRAPH_SNAPSHOT_FIELD(pos),
    VULKGRAPH_SNAPSHOT_FIELD(worldUp), VULKGRAPH_SNAPSHOT_FIELD(yaw),
    VULKGRAPH_SNAPSHOT_FIELD(pitch), VULKGRAPH_SNAPSHOT_FIELD(projection),
    VULKGRAPH_SNAPSHOT_FIELD(orthographicHeight));
