#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <limits>
#include <utility>

namespace vulkgraph::scene {

IndexBuffer::IndexBuffer(const core::Device &device,
                         const core::CommandPool &commandPool)
    : device_(device), command_pool_(commandPool) {}

void IndexBuffer::create() { upload(indices_, index_type_); }

void IndexBuffer::upload(const std::vector<uint32_t> &indices,
                         VkIndexType type) {
  if (indices.empty() ||
      indices.size() > std::numeric_limits<uint32_t>::max()) {
    VULKGRAPH_SCENE_ERROR("Invalid index buffer size {}", indices.size());
  }
  const auto maxIndex = *std::max_element(indices.begin(), indices.end());
  const bool wide = type == VK_INDEX_TYPE_UINT32;
  const VkDeviceSize bufferSize = (wide ? sizeof(uint32_t) : sizeof(uint16_t)) *
                                  VkDeviceSize{indices.size()};

  res::Buffer staging(device_);
  staging.update(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  if (wide) {
    staging.write(indices.data(), bufferSize);
  } else {
    const std::vector<uint16_t> compact(indices.begin(), indices.end());
    staging.write(compact.data(), bufferSize);
  }

  res::Buffer target(device_);
  target.update(bufferSize,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  const auto commandBuffer = commands.buffer();

  VkBufferCopy copyRegion{};
  copyRegion.size = bufferSize;
  vkCmdCopyBuffer(commandBuffer, staging.buffer(), target.buffer(), 1,
                  &copyRegion);

  VkBufferMemoryBarrier uploadBarrier{};
  uploadBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  uploadBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  uploadBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
  uploadBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  uploadBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  uploadBarrier.buffer = target.buffer();
  uploadBarrier.size = bufferSize;
  vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 1,
                       &uploadBarrier, 0, nullptr);

  commands.end();

  VkSubmitInfo submitInfo{};
  submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  submitInfo.commandBufferCount = 1;
  submitInfo.pCommandBuffers = &commandBuffer;

  if (vkQueueSubmit(command_pool_.queue(), 1, &submitInfo, VK_NULL_HANDLE) !=
      VK_SUCCESS) {
    VULKGRAPH_SCENE_ERROR("Failed to submit index upload command buffer");
  }

  if (vkQueueWaitIdle(command_pool_.queue()) != VK_SUCCESS) {
    VULKGRAPH_SCENE_ERROR("Failed to wait for index upload");
  }
  if (target_) {
    device_.waitIdle();
  }
  target_.emplace(std::move(target));
  max_index_ = maxIndex;
  index_type_ = type;
}

void IndexBuffer::destroy() {
  target_.reset();
  indices_.clear();
  max_index_ = 0;
  index_type_ = VK_INDEX_TYPE_UINT16;
}

} // namespace vulkgraph::scene
