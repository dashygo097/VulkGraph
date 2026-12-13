#pragma once

#include "vulkgraph/util/input_tracer.hh"
#include "vulkgraph/util/timer.hh"
#include "vulkgraph/util/toml.hh"
#include <cmath>
#include <glm/common.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <optional>

namespace vulkgraph::scene {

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

struct CameraSnapshot {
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

  [[nodiscard]] auto toToml() const -> toml::table;
  [[nodiscard]] auto fromToml(const toml::table &data) -> bool;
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
  [[nodiscard]] auto proj() const -> glm::mat4;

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

inline auto CameraSnapshot::toToml() const -> toml::table {
  return toml::table{
      {"locked", locked},
      {"movementSpeed", movementSpeed},
      {"mouseSensitivity", mouseSensitivity},
      {"fov", fov},
      {"aspectRatio", aspectRatio},
      {"nearPlane", nearPlane},
      {"farPlane", farPlane},
      {"pos", toml::array{pos.x, pos.y, pos.z}},
      {"worldUp", toml::array{worldUp.x, worldUp.y, worldUp.z}},
      {"yaw", yaw},
      {"pitch", pitch},
      {"projection", static_cast<int64_t>(projection)},
      {"orthographicHeight", orthographicHeight},
  };
}

inline auto CameraSnapshot::fromToml(const toml::table &data) -> bool {
  const auto readVector = [](toml::node_view<const toml::node> node,
                             glm::vec3 &field) -> bool {
    if (!node) {
      return true;
    }
    const auto *array = node.as_array();
    if (!array || array->size() != 3) {
      return false;
    }
    const auto x = (*array)[0].value<float>();
    const auto y = (*array)[1].value<float>();
    const auto z = (*array)[2].value<float>();
    if (!x || !y || !z) {
      return false;
    }
    field = glm::vec3{*x, *y, *z};
    return true;
  };
  auto pose = *this;
  auto projection = static_cast<int64_t>(pose.projection);
  if (!util::readToml(data["locked"], pose.locked) ||
      !util::readToml(data["movementSpeed"], pose.movementSpeed) ||
      !util::readToml(data["mouseSensitivity"], pose.mouseSensitivity) ||
      !util::readToml(data["fov"], pose.fov) ||
      !util::readToml(data["aspectRatio"], pose.aspectRatio) ||
      !util::readToml(data["nearPlane"], pose.nearPlane) ||
      !util::readToml(data["farPlane"], pose.farPlane) ||
      !readVector(data["pos"], pose.pos) ||
      !readVector(data["worldUp"], pose.worldUp) ||
      !util::readToml(data["yaw"], pose.yaw) ||
      !util::readToml(data["pitch"], pose.pitch) ||
      !util::readToml(data["projection"], projection) || projection < 0 ||
      projection > static_cast<int64_t>(CameraProjection::Orthographic) ||
      !util::readToml(data["orthographicHeight"], pose.orthographicHeight)) {
    return false;
  }
  pose.projection = static_cast<CameraProjection>(projection);

  if (!pose.isValid()) {
    return false;
  }
  *this = pose;
  return true;
}

} // namespace vulkgraph::scene
