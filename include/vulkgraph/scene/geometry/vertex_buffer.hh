#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/buffer.hh"
#include <limits>
#include <type_traits>
#include <vector>
#include <vulkan/vulkan.h>

namespace vulkgraph::scene {

class IVertexBuffer {
public:
  virtual ~IVertexBuffer() = default;

  [[nodiscard]] virtual auto buffer() const -> const VkBuffer & = 0;
  [[nodiscard]] virtual auto memory() const -> const VkDeviceMemory & = 0;

  [[nodiscard]] virtual auto vertexCount() const noexcept -> size_t = 0;

  [[nodiscard]] virtual auto stride() const noexcept -> uint32_t = 0;
};

template <typename VBOType> class VertexBuffer : public IVertexBuffer {
  static_assert(std::is_standard_layout_v<VBOType>,
                "Vertex data must have a standard layout");
  static_assert(std::is_trivially_copyable_v<VBOType>,
                "Vertex data must be trivially copyable");
  static_assert(sizeof(VBOType) <= std::numeric_limits<uint32_t>::max(),
                "Vertex stride exceeds the Vulkan representation");

public:
  explicit VertexBuffer(const core::Device &device,
                        const core::CommandPool &commandPool)
      : device_(device), command_pool_(commandPool), target_(device) {}

  ~VertexBuffer() override = default;

  VertexBuffer(const VertexBuffer &) = delete;
  auto operator=(const VertexBuffer &) -> VertexBuffer & = delete;

  void update(const std::vector<VBOType> &vertices) {
    if (vertices.empty()) {
      VULKGRAPH_SCENE_ERROR("Cannot update vertex buffer with no vertices!");
    }
    if (vertices.size() >
        std::numeric_limits<VkDeviceSize>::max() / sizeof(VBOType)) {
      VULKGRAPH_SCENE_ERROR(
          "Vertex buffer size exceeds the Vulkan representation");
    }

    const auto newBufferSize =
        static_cast<VkDeviceSize>(sizeof(VBOType) * vertices.size());
    const auto oldBufferSize =
        static_cast<VkDeviceSize>(sizeof(VBOType) * vertices_.size());

    vertices_ = vertices;

    if (newBufferSize != oldBufferSize || !target_.isValid()) {
      destroy();
      create();
      return;
    }

    upload(vertices_.data(), newBufferSize);
  }

  [[nodiscard]] auto buffer() const -> const VkBuffer & override {
    return target_.buffer();
  }

  [[nodiscard]] auto memory() const -> const VkDeviceMemory & override {
    return target_.memory();
  }

  [[nodiscard]] auto vertexCount() const noexcept -> size_t override {
    return vertices_.size();
  }

  [[nodiscard]] auto stride() const noexcept -> uint32_t override {
    return static_cast<uint32_t>(sizeof(VBOType));
  }

  [[nodiscard]] auto vertices() const noexcept -> const std::vector<VBOType> & {
    return vertices_;
  }

protected:
  void create() {
    if (vertices_.empty()) {
      return;
    }

    const auto bufferSize =
        static_cast<VkDeviceSize>(sizeof(VBOType) * vertices_.size());

    target_.update(bufferSize,
                   VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                   VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    upload(vertices_.data(), bufferSize);
  }

  void destroy() { target_.destroy(); }

  void upload(const VBOType *vertices, VkDeviceSize bufferSize) {
    if (vertices == nullptr || bufferSize == 0) {
      VULKGRAPH_SCENE_ERROR("Cannot upload empty vertex buffer data!");
    }

    res::Buffer staging(device_);
    staging.update(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    staging.write(vertices, bufferSize);

    auto commands = command_pool_.allocate();
    commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    const auto commandBuffer = commands.buffer();

    VkBufferCopy copyRegion{};
    copyRegion.size = bufferSize;
    vkCmdCopyBuffer(commandBuffer, staging.buffer(), target_.buffer(), 1,
                    &copyRegion);

    commands.end();

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    if (vkQueueSubmit(command_pool_.queue(), 1, &submitInfo, VK_NULL_HANDLE) !=
        VK_SUCCESS) {
      VULKGRAPH_SCENE_ERROR("Failed to submit vertex upload command buffer");
    }

    if (vkQueueWaitIdle(command_pool_.queue()) != VK_SUCCESS) {
      VULKGRAPH_SCENE_ERROR("Failed to wait for vertex upload");
    }
  }

protected:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  std::vector<VBOType> vertices_{};
  res::Buffer target_;
};

} // namespace vulkgraph::scene
