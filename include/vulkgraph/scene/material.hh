#pragma once

#include "vulkgraph/logger.hh"
#include <any>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <utility>

namespace vulkgraph::scene {

enum class MaterialAlphaMode { Opaque, Mask, Blend };

struct PbrMaterial {
  glm::vec4 baseColor{1.0f};
  glm::vec3 emissive{0.0f};
  float metallic{1.0f};
  float roughness{1.0f};
  float normalScale{1.0f};
  float occlusionStrength{1.0f};
  float alphaCutoff{0.5f};
  MaterialAlphaMode alphaMode{MaterialAlphaMode::Opaque};
  bool doubleSided{false};
  std::string baseColorTexture;
  std::string metallicRoughnessTexture;
  std::string normalTexture;
  std::string occlusionTexture;
  std::string emissiveTexture;
};

class Material {
public:
  template <typename T> explicit Material(T data) : data_(std::move(data)) {}

  template <typename T> [[nodiscard]] auto data() const -> const T & {
    const auto *data = std::any_cast<T>(&data_);
    if (!data) {
      VULKGRAPH_SCENE_ERROR("Material data has the wrong type");
    }
    return *data;
  }

private:
  std::any data_;
};

} // namespace vulkgraph::scene
