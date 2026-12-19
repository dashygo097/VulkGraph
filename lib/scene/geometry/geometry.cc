#include "vulkgraph/scene/geometry/geometry.hh"
#include "vulkgraph/logger.hh"
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>

namespace vulkgraph::scene {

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
