#pragma once

#include "vulkgraph/scene/geometry/vertex_import.hh"
#include <utility>

namespace vulkgraph::scene {

class Geometry {
public:
  Geometry() = delete;

  // cube
  [[nodiscard]] static auto cube(float size)
      -> std::pair<std::vector<util::VertexData>, std::vector<uint16_t>>;

  template <typename VBO>
  [[nodiscard]] static auto
  cube(float size, const VertexImportDesc &layout = VBO::vertexImportDesc())
      -> std::pair<std::vector<VBO>, std::vector<uint16_t>> {
    auto [vertices, indices] = cube(size);
    VertexImporter importer;
    importer.update(layout);
    return {importer.pack<VBO>(vertices), std::move(indices)};
  }

  // sphere
  [[nodiscard]] static auto uvSphere(float radius, uint32_t segments,
                                     uint32_t rings)
      -> std::pair<std::vector<util::VertexData>, std::vector<uint16_t>>;

  template <typename VBO>
  [[nodiscard]] static auto
  uvSphere(float radius, uint32_t segments, uint32_t rings,
           const VertexImportDesc &layout = VBO::vertexImportDesc())
      -> std::pair<std::vector<VBO>, std::vector<uint16_t>> {
    auto [vertices, indices] = uvSphere(radius, segments, rings);
    VertexImporter importer;
    importer.update(layout);
    return {importer.pack<VBO>(vertices), std::move(indices)};
  }
};

} // namespace vulkgraph::scene
