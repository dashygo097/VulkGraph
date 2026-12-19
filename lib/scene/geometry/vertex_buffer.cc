#include "vulkgraph/scene/geometry/vertex_buffer.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::scene {

void VertexBuffer::update(const void *data, size_t count, uint32_t stride) {
  if (count == 0 || count > std::numeric_limits<VkDeviceSize>::max() / stride) {
    VULKGRAPH_SCENE_ERROR("Invalid vertex buffer size");
  }
  const auto bytes = static_cast<VkDeviceSize>(count) * stride;
  res::Buffer staging(device_);
  staging.update(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  staging.write(data, bytes);

  res::Buffer target(device_);
  target.update(bytes,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  const VkBufferCopy copy{0, 0, bytes};
  vkCmdCopyBuffer(commands.buffer(), staging.buffer(), target.buffer(), 1,
                  &copy);
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = target.buffer();
  barrier.size = bytes;
  vkCmdPipelineBarrier(commands.buffer(), VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 1,
                       &barrier, 0, nullptr);
  commands.end();
  commands.submitAndWait();
  if (buffer_) {
    device_.waitIdle();
  }
  buffer_.emplace(std::move(target));
  count_ = count;
  stride_ = stride;
}

} // namespace vulkgraph::scene
