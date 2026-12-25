#include "vulkgraph/scene/geometry/geometry.hh"
#include "vulkgraph/logger.hh"
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>

namespace vulkgraph::scene {

auto Geometry::cube(float size)
    -> std::pair<std::vector<util::VertexData>, std::vector<uint16_t>> {

  if (!std::isfinite(size) || size <= 0.0f) {
    VULKGRAPH_SCENE_ERROR("Invalid cube size");
  }

  std::vector<util::VertexData> vertices;
  std::vector<uint16_t> indices;

  vertices.reserve(24);
  indices.reserve(36);

  const float h = size * 0.5f;

  const auto addFace = [&](const glm::vec3 &normal, const glm::vec3 &a,
                           const glm::vec3 &b, const glm::vec3 &c,
                           const glm::vec3 &d) -> void {
    const auto base = static_cast<uint16_t>(vertices.size());

    const std::array<glm::vec3, 4> positions = {a, b, c, d};
    const std::array<glm::vec2, 4> texCoords = {
        glm::vec2{0.0f, 0.0f},
        glm::vec2{1.0f, 0.0f},
        glm::vec2{1.0f, 1.0f},
        glm::vec2{0.0f, 1.0f},
    };

    for (uint32_t i = 0; i < 4; ++i) {
      util::VertexData vertex;
      vertex.pos = positions[i];
      vertex.normal = normal;
      vertex.texCoord = texCoords[i];
      vertices.push_back(vertex);
    }

    indices.insert(indices.end(), {
                                      base,
                                      static_cast<uint16_t>(base + 1),
                                      static_cast<uint16_t>(base + 2),
                                      base,
                                      static_cast<uint16_t>(base + 2),
                                      static_cast<uint16_t>(base + 3),
                                  });
  };

  // +X
  addFace({1, 0, 0}, {h, h, h}, {h, h, -h}, {h, -h, -h}, {h, -h, h});

  // -X
  addFace({-1, 0, 0}, {-h, h, -h}, {-h, h, h}, {-h, -h, h}, {-h, -h, -h});

  // +Y
  addFace({0, 1, 0}, {-h, h, -h}, {h, h, -h}, {h, h, h}, {-h, h, h});

  // -Y
  addFace({0, -1, 0}, {-h, -h, h}, {h, -h, h}, {h, -h, -h}, {-h, -h, -h});

  // +Z
  addFace({0, 0, 1}, {-h, h, h}, {h, h, h}, {h, -h, h}, {-h, -h, h});

  // -Z
  addFace({0, 0, -1}, {h, h, -h}, {-h, h, -h}, {-h, -h, -h}, {h, -h, -h});

  return {std::move(vertices), std::move(indices)};
}

auto Geometry::uvSphere(float radius, uint32_t segments, uint32_t rings)
    -> std::pair<std::vector<util::VertexData>, std::vector<uint16_t>> {
  constexpr auto vertexLimit =
      uint32_t{std::numeric_limits<uint16_t>::max()} + 1;

  if (!std::isfinite(radius) || radius <= 0.0f || segments < 3 || rings < 2 ||
      segments >= vertexLimit || rings >= vertexLimit ||
      uint64_t{segments + 1} * (rings + 1) > vertexLimit) {
    VULKGRAPH_SCENE_ERROR("Invalid UV sphere radius or 16-bit tessellation");
  }

  std::vector<util::VertexData> vertices;
  std::vector<uint16_t> indices;

  vertices.reserve((rings + 1) * (segments + 1));
  indices.reserve(6 * segments * (rings - 1));

  for (uint32_t ring = 0; ring <= rings; ++ring) {
    const float v = static_cast<float>(ring) / rings;
    const float latitude = glm::pi<float>() * v;
    const float width = ring == 0 || ring == rings ? 0.0f : std::sin(latitude);
    const float height = std::cos(latitude);
    for (uint32_t segment = 0; segment <= segments; ++segment) {
      const float u = static_cast<float>(segment) / segments;
      const float longitude = glm::two_pi<float>() * u;
      const glm::vec3 normal{width * std::cos(longitude), height,
                             width * std::sin(longitude)};
      util::VertexData vertex;
      vertex.pos = radius * normal;
      vertex.normal = normal;
      vertex.texCoord = {u, v};
      vertices.push_back(vertex);

      if (ring < rings && segment < segments) {
        const auto a = static_cast<uint16_t>(ring * (segments + 1) + segment);
        const auto b = static_cast<uint16_t>(a + segments + 1);
        const auto c = static_cast<uint16_t>(b + 1);
        const auto d = static_cast<uint16_t>(a + 1);
        if (ring != 0) {
          indices.insert(indices.end(), {a, b, d});
        }
        if (ring + 1 != rings) {
          indices.insert(indices.end(), {d, b, c});
        }
      }
    }
  }

  return {std::move(vertices), std::move(indices)};
}

} // namespace vulkgraph::scene
