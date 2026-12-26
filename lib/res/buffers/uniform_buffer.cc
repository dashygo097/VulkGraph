#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::res {

UniformBuffer::UniformBuffer(const core::Device &device, VkDeviceSize size)
    : Buffer(device) {
  if (size == 0 || size > device.properties().limits.maxUniformBufferRange) {
    VULKGRAPH_RES_ERROR("Uniform buffer size exceeds device limits or is zero");
  }
  Buffer::update(size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 true);
}

void UniformBuffer::update(const void *data, VkDeviceSize size) {
  if (size != this->size()) {
    VULKGRAPH_RES_ERROR("Uniform data size {} does not match buffer size {}",
                        size, this->size());
  }
  Buffer::write(data, size);
}

} // namespace vulkgraph::res
