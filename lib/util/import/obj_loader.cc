#include "vulkgraph/util/import/obj_loader.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"
#include <array>
#include <functional>
#include <limits>
#include <map>
#include <sstream>
#include <tiny_obj_loader.h>
#include <unordered_map>
#include <utility>

namespace vulkgraph::util {
namespace {

struct IndexHash {
  auto operator()(const std::array<int, 3> &indices) const noexcept -> size_t {
    size_t result = 0;
    for (const auto index : indices) {
      result ^= std::hash<int>{}(index) + size_t{0x9e3779b9} + (result << 6) +
                (result >> 2);
    }
    return result;
  }
};

class ObjMaterialReader final : public tinyobj::MaterialReader {
public:
  explicit ObjMaterialReader(std::filesystem::path directory)
      : directory_(std::move(directory)) {}

  auto operator()(const std::string &name,
                  std::vector<tinyobj::material_t> *materials,
                  std::map<std::string, int> *indices, std::string *warning,
                  std::string *error) -> bool override {
    const auto path = directory_ / name;
    std::error_code readError;
    std::istringstream text(File::readText(path, readError));
    if (readError) {
      *warning += "Could not read '" + path.string() +
                  "': " + readError.message() + '\n';
      return false;
    }
    tinyobj::LoadMtl(indices, materials, &text, warning, error);
    return true;
  }

private:
  std::filesystem::path directory_;
};

} // namespace

auto ObjLoader::load(const std::filesystem::path &path) -> ObjMesh {
  std::error_code readError;
  std::istringstream text(File::readText(path, readError));
  if (readError) {
    VULKGRAPH_UTIL_ERROR("Failed to read OBJ '{}': {}", path.string(),
                         readError.message());
  }
  tinyobj::attrib_t attrib;
  std::vector<tinyobj::shape_t> shapes;
  std::vector<tinyobj::material_t> materials;
  std::string warning, error;
  ObjMaterialReader materialReader(path.parent_path());
  if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warning, &error, &text,
                        &materialReader)) {
    VULKGRAPH_UTIL_ERROR("Failed to load OBJ '{}': {}", path.string(), error);
  }
  if (!warning.empty()) {
    VULKGRAPH_UTIL_WARN("OBJ '{}': {}", path.string(), warning);
  }

  ObjMesh result;
  std::unordered_map<std::array<int, 3>, uint32_t, IndexHash> uniqueVertices;
  for (const auto &shape : shapes) {
    const auto &mesh = shape.mesh;
    const auto firstIndex = result.indices.size();
    if (mesh.indices.size() >
        std::numeric_limits<uint32_t>::max() - firstIndex) {
      VULKGRAPH_UTIL_ERROR("OBJ '{}' exceeds the 32-bit index count",
                           path.string());
    }
    auto first = static_cast<uint32_t>(firstIndex);
    size_t face = 0;
    while (face < mesh.material_ids.size()) {
      const int material = mesh.material_ids[face];
      uint32_t count = mesh.num_face_vertices[face++];
      while (face < mesh.material_ids.size() &&
             mesh.material_ids[face] == material) {
        count += mesh.num_face_vertices[face++];
      }
      result.sections.push_back(
          {shape.name,
           material < 0 ? std::string{} : materials.at(material).name, first,
           count});
      first += count;
    }
    for (const auto &index : shape.mesh.indices) {
      const std::array<int, 3> key{index.vertex_index, index.normal_index,
                                   index.texcoord_index};
      const auto existing = uniqueVertices.find(key);
      if (existing != uniqueVertices.end()) {
        result.indices.push_back(existing->second);
        continue;
      }
      if (index.vertex_index < 0 || static_cast<size_t>(index.vertex_index) >=
                                        attrib.vertices.size() / 3) {
        VULKGRAPH_UTIL_ERROR("OBJ '{}' contains an invalid position index",
                             path.string());
      }

      VertexData vertex;
      const auto position = static_cast<size_t>(index.vertex_index) * 3;
      vertex.pos = {attrib.vertices[position], attrib.vertices[position + 1],
                    attrib.vertices[position + 2]};
      if (position + 2 < attrib.colors.size()) {
        vertex.color = {attrib.colors[position], attrib.colors[position + 1],
                        attrib.colors[position + 2]};
      }
      if (index.normal_index >= 0) {
        const auto normal = static_cast<size_t>(index.normal_index);
        if (normal >= attrib.normals.size() / 3) {
          VULKGRAPH_UTIL_ERROR("OBJ '{}' contains an invalid normal index",
                               path.string());
        }
        vertex.normal = {attrib.normals[normal * 3],
                         attrib.normals[normal * 3 + 1],
                         attrib.normals[normal * 3 + 2]};
      }
      if (index.texcoord_index >= 0) {
        const auto uv = static_cast<size_t>(index.texcoord_index);
        if (uv >= attrib.texcoords.size() / 2) {
          VULKGRAPH_UTIL_ERROR("OBJ '{}' contains an invalid UV index",
                               path.string());
        }
        vertex.texCoord = {attrib.texcoords[uv * 2],
                           attrib.texcoords[uv * 2 + 1]};
      }
      const auto vertexIndex = static_cast<uint32_t>(result.vertices.size());
      uniqueVertices.emplace(key, vertexIndex);
      result.vertices.push_back(vertex);
      result.indices.push_back(vertexIndex);
    }
  }
  if (result.vertices.empty() || result.indices.empty()) {
    VULKGRAPH_UTIL_ERROR("OBJ '{}' contains no triangles", path.string());
  }
  VULKGRAPH_UTIL_DEBUG("Loaded OBJ '{}': {} vertices, {} indices",
                       path.string(), result.vertices.size(),
                       result.indices.size());
  return result;
}

} // namespace vulkgraph::util
