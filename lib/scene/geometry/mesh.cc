#include "vulkgraph/scene/geometry/mesh.hh"

namespace vulkgraph::scene {

Mesh::Mesh(const core::Device &device, const core::CommandPool &commandPool)
    : device_(device), command_pool_(commandPool),
      vertex_buffer_(std::make_unique<VertexBuffer>(device_, command_pool_)),
      index_buffer_(std::make_unique<IndexBuffer>(device_, command_pool_)) {}

} // namespace vulkgraph::scene
