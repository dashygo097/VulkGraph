#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/resource/buffer.hh"
#include <limits>
#include <optional>
#include <type_traits>
#include <vector>

namespace vulkgraph::scene {

class VertexBuffer {
public:
  explicit VertexBuffer(const core::Device &device,
                        const core::CommandPool &commandPool)
      : device_(device), command_pool_(commandPool) {}
  ~VertexBuffer() = default;

  VertexBuffer(const VertexBuffer &) = delete;
  auto operator=(const VertexBuffer &) -> VertexBuffer & = delete;

  template <typename VBO> void update(const std::vector<VBO> &vertices) {
    static_assert(std::is_standard_layout_v<VBO>);
    static_assert(std::is_trivially_copyable_v<VBO>);
    static_assert(sizeof(VBO) <= std::numeric_limits<uint32_t>::max());
    update(vertices.data(), vertices.size(), sizeof(VBO));
  }

  [[nodiscard]] auto buffer() const noexcept -> VkBuffer {
    return buffer_ ? buffer_->buffer() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto vertexCount() const noexcept -> size_t { return count_; }
  [[nodiscard]] auto stride() const noexcept -> uint32_t { return stride_; }

private:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  std::optional<res::Buffer> buffer_;
  size_t count_{0};
  uint32_t stride_{0};

  void update(const void *data, size_t count, uint32_t stride);
};

} // namespace vulkgraph::scene
