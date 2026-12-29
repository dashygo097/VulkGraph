#pragma once

#include "vulkgraph/util/import/data.hh"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace vulkgraph::util {

struct MeshSection {
  std::string name;
  std::string material;
  uint32_t firstIndex{0};
  uint32_t indexCount{0};
};

struct ObjMesh {
  std::vector<VertexData> vertices{};
  std::vector<uint32_t> indices{};
  std::vector<MeshSection> sections{};
};

class ObjLoader {
public:
  ObjLoader() = delete;

  [[nodiscard]] static auto load(const std::filesystem::path &path) -> ObjMesh;
};

} // namespace vulkgraph::util
