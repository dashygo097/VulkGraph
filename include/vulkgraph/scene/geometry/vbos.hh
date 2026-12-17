#pragma once

#include "vulkgraph/pipeline/vertex_input.hh"
#include "vulkgraph/scene/geometry/vertex_import.hh"
#include <cstddef>
#include <glm/glm.hpp>

namespace vulkgraph::scene {

struct GeometryVBO {
  glm::vec3 pos{};

  [[nodiscard]] static auto vertexInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<GeometryVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(GeometryVBO, pos),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    return {vertexInputDesc(), {{0, VertexSemantic::Position}}};
  }
};

struct Shaped2DVBO {
  glm::vec2 pos{};
  glm::vec3 color{};

  [[nodiscard]] static auto positionInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<Shaped2DVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Shaped2DVBO, pos),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<Shaped2DVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32_SFLOAT, offsetof(Shaped2DVBO, pos),
                   binding);
    desc.attribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Shaped2DVBO, color),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    return {vertexInputDesc(),
            {{0, VertexSemantic::Position}, {1, VertexSemantic::Color}}};
  }
};

struct Shaped3DVBO {
  glm::vec3 pos{};
  glm::vec3 color{};

  [[nodiscard]] static auto positionInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<Shaped3DVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Shaped3DVBO, pos),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<Shaped3DVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Shaped3DVBO, pos),
                   binding);
    desc.attribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Shaped3DVBO, color),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    return {vertexInputDesc(),
            {{0, VertexSemantic::Position}, {1, VertexSemantic::Color}}};
  }
};

struct SurfaceVBO {
  glm::vec3 pos{};
  glm::vec3 normal{};

  [[nodiscard]] static auto positionInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<SurfaceVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SurfaceVBO, pos),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    auto desc = positionInputDesc(binding);
    desc.attribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SurfaceVBO, normal),
                   binding);
    return desc;
  }

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    return {vertexInputDesc(),
            {{0, VertexSemantic::Position}, {1, VertexSemantic::Normal}}};
  }
};

struct TexturedSurfaceVBO {
  glm::vec3 pos{};
  glm::vec3 normal{};
  glm::vec2 texCoord{};

  [[nodiscard]] static auto positionInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<TexturedSurfaceVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT,
                   offsetof(TexturedSurfaceVBO, pos), binding);
    return desc;
  }

  [[nodiscard]] static auto vertexInputDesc(uint32_t binding = 0)
      -> pipe::VertexInputDesc {
    pipe::VertexInputDesc desc{};
    desc.binding<TexturedSurfaceVBO>(binding);
    desc.attribute(0, VK_FORMAT_R32G32B32_SFLOAT,
                   offsetof(TexturedSurfaceVBO, pos), binding);
    desc.attribute(1, VK_FORMAT_R32G32B32_SFLOAT,
                   offsetof(TexturedSurfaceVBO, normal), binding);
    desc.attribute(2, VK_FORMAT_R32G32_SFLOAT,
                   offsetof(TexturedSurfaceVBO, texCoord), binding);
    return desc;
  }

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    return {vertexInputDesc(),
            {{0, VertexSemantic::Position},
             {1, VertexSemantic::Normal},
             {2, VertexSemantic::TexCoord}}};
  }
};

} // namespace vulkgraph::scene
