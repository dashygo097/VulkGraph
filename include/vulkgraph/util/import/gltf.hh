#pragma once

#include "vulkgraph/util/import/data.hh"
#include <cstdint>
#include <filesystem>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vulkgraph::util {

struct GltfPrimitive {
  std::vector<VertexData> vertices;
  std::vector<uint32_t> indices;
  int32_t material{-1};
};

enum class GltfWrap { Repeat, MirroredRepeat, ClampToEdge };

struct GltfTexture {
  uint32_t image{};
  bool linearMin{true};
  bool linearMag{true};
  GltfWrap wrapU{GltfWrap::Repeat};
  GltfWrap wrapV{GltfWrap::Repeat};
};

struct GltfMaterial {
  std::string name;
  glm::vec4 baseColor{1.0f};
  glm::vec3 emissive{0.0f};
  float metallic{1.0f};
  float roughness{1.0f};
  float normalScale{1.0f};
  float occlusionStrength{1.0f};
  float alphaCutoff{0.5f};
  std::string alphaMode{"OPAQUE"};
  bool doubleSided{false};
  int32_t baseColorTexture{-1};
  int32_t metallicRoughnessTexture{-1};
  int32_t normalTexture{-1};
  int32_t occlusionTexture{-1};
  int32_t emissiveTexture{-1};
};

struct GltfNode {
  std::string name;
  glm::mat4 transform{1.0f};
  int32_t mesh{-1};
  std::vector<uint32_t> children;
  std::string extrasJson;
};

struct GltfAsset {
  std::string name;
  std::vector<std::vector<GltfPrimitive>> meshes;
  std::vector<ImageData> images;
  std::vector<GltfTexture> textures;
  std::vector<GltfMaterial> materials;
  std::vector<GltfNode> nodes;
  std::vector<uint32_t> roots;
};

class GltfLoader {
public:
  GltfLoader() = delete;

  [[nodiscard]] static auto load(const std::filesystem::path &path)
      -> GltfAsset;
  [[nodiscard]] static auto
  extraBool(std::string_view json, std::string_view key, std::string_view node)
      -> std::optional<bool>;
};

} // namespace vulkgraph::util
