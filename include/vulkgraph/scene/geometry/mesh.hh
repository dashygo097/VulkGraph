#pragma once

#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/vertex_buffer.hh"
#include "vulkgraph/scene/geometry/vertex_import.hh"
#include "vulkgraph/util/import/obj_loader.hh"
#include <limits>
#include <memory>
#include <utility>

namespace vulkgraph::scene {

class Mesh {
public:
  explicit Mesh(const core::Device &device,
                const core::CommandPool &commandPool);
  ~Mesh() = default;

  Mesh(const Mesh &) = delete;
  auto operator=(const Mesh &) -> Mesh & = delete;

  template <typename VBO, typename Index = uint16_t>
  void update(const std::vector<VBO> &vertices,
              const std::vector<Index> &indices) {
    auto vertexBuffer = std::make_unique<VertexBuffer>(device_, command_pool_);
    vertexBuffer->update(vertices);

    auto indexBuffer = std::make_unique<IndexBuffer>(device_, command_pool_);
    indexBuffer->update(indices);

    if (vertex_buffer_->buffer() != VK_NULL_HANDLE) {
      device_.waitIdle();
    }

    vertex_buffer_ = std::move(vertexBuffer);
    index_buffer_ = std::move(indexBuffer);
    sections_.clear();

    ++revision_;
  }

  template <typename VBO>
  void load(const std::filesystem::path &path,
            const VertexImportDesc &desc = VBO::vertexImportDesc()) {
    VertexImporter importer;
    importer.update(desc);

    auto source = util::ObjLoader::load(path);

    const auto vertices = importer.pack<VBO>(source.vertices);
    if (source.vertices.size() <=
        size_t{std::numeric_limits<uint16_t>::max()} + 1) {
      const std::vector<uint16_t> indices(source.indices.begin(),
                                          source.indices.end());
      update(vertices, indices);
    } else {
      update(vertices, source.indices);
    }
    sections_ = std::move(source.sections);
  }

  [[nodiscard]] auto vertexBuffer() const noexcept -> const VertexBuffer & {
    return *vertex_buffer_;
  }

  [[nodiscard]] auto indexBuffer() const noexcept -> const IndexBuffer & {
    return *index_buffer_;
  }

  [[nodiscard]] auto revision() const noexcept -> uint64_t { return revision_; }
  [[nodiscard]] auto sections() const noexcept
      -> const std::vector<util::MeshSection> & {
    return sections_;
  }

private:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  std::unique_ptr<VertexBuffer> vertex_buffer_;
  std::unique_ptr<IndexBuffer> index_buffer_;
  std::vector<util::MeshSection> sections_;
  uint64_t revision_{0};
};

} // namespace vulkgraph::scene
