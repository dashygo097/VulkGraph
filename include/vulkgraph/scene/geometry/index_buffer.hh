#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/resource/buffer.hh"
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace vulkgraph::scene {

class IndexBuffer {
public:
  explicit IndexBuffer(const core::Device &device,
                       const core::CommandPool &commandPool);
  ~IndexBuffer() = default;

  IndexBuffer(const IndexBuffer &) = delete;
  auto operator=(const IndexBuffer &) -> IndexBuffer & = delete;

  IndexBuffer(IndexBuffer &&other) noexcept = delete;
  auto operator=(IndexBuffer &&other) noexcept -> IndexBuffer & = delete;

  void create();
  void destroy();

  template <typename Index = uint16_t> void update(std::vector<Index> indices) {
    static_assert(std::is_same_v<Index, uint16_t> ||
                  std::is_same_v<Index, uint32_t>);
    if constexpr (std::is_same_v<Index, uint16_t>) {
      std::vector<uint32_t> next(indices.begin(), indices.end());
      upload(next, VK_INDEX_TYPE_UINT16);
      indices_ = std::move(next);
    } else {
      upload(indices, VK_INDEX_TYPE_UINT32);
      indices_ = std::move(indices);
    }
  }

  [[nodiscard]] auto indices() const noexcept -> const std::vector<uint32_t> & {
    return indices_;
  }
  [[nodiscard]] auto maxIndex() const noexcept -> uint32_t {
    return max_index_;
  }
  [[nodiscard]] auto buffer() const noexcept -> VkBuffer {
    return target_ ? target_->buffer() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto bufferMemory() const noexcept -> VkDeviceMemory {
    return target_ ? target_->memory() : VK_NULL_HANDLE;
  }
  [[nodiscard]] auto indexType() const noexcept -> VkIndexType {
    return index_type_;
  }

private:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  std::vector<uint32_t> indices_{};
  uint32_t max_index_{0};
  VkIndexType index_type_{VK_INDEX_TYPE_UINT16};
  std::optional<res::Buffer> target_{};

  void upload(const std::vector<uint32_t> &indices, VkIndexType type);
};
} // namespace vulkgraph::scene
