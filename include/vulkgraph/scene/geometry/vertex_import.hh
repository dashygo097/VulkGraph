#pragma once

#include "vulkgraph/scene/geometry/vertex_input.hh"
#include "vulkgraph/util/import/data.hh"
#include <cstddef>
#include <map>
#include <type_traits>
#include <vector>

namespace vulkgraph::scene {

enum class VertexSemantic {
  Position,
  Color,
  Normal,
  TexCoord,
};

struct VertexImportDesc {
  VertexInputDesc input{};
  std::map<uint32_t, VertexSemantic> attributes{};

  auto attribute(VertexSemantic semantic, uint32_t location)
      -> VertexImportDesc & {
    attributes.insert_or_assign(location, semantic);
    return *this;
  }
};

class VertexImporter {
public:
  void update(const VertexImportDesc &desc);

  template <typename VBOType>
  [[nodiscard]] auto pack(const std::vector<util::VertexData> &source) const
      -> std::vector<VBOType> {
    static_assert(std::is_standard_layout_v<VBOType>,
                  "Imported vertex data must have a standard layout");
    static_assert(std::is_trivially_copyable_v<VBOType>,
                  "Imported vertex data must be trivially copyable");
    static_assert(std::is_default_constructible_v<VBOType>,
                  "Imported vertices must support value initialization");

    std::vector<VBOType> vertices(source.size());

    pack(source, reinterpret_cast<std::byte *>(vertices.data()),
         sizeof(VBOType));

    return vertices;
  }

private:
  // components
  VertexImportDesc desc_{};
  size_t stride_{0};

  // helpers
  void pack(const std::vector<util::VertexData> &source, std::byte *destination,
            size_t stride) const;
};

} // namespace vulkgraph::scene
