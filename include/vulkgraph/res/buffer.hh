#pragma once

#include "vulkgraph/core/device.hh"
#include <cstddef>
#include <vulkan/vulkan.h>

namespace vulkgraph::res {

class BufferSlice;

class Buffer {
public:
  explicit Buffer(const core::Device &device);
  virtual ~Buffer();

  Buffer(const Buffer &) = delete;
  auto operator=(const Buffer &) -> Buffer & = delete;

  Buffer(Buffer &&other) noexcept;
  auto operator=(Buffer &&other) -> Buffer & = delete;

  void update(VkDeviceSize size, VkBufferUsageFlags usage,
              VkMemoryPropertyFlags properties, bool mapOnCreate = false);
  void destroy() noexcept;

  [[nodiscard]] auto map(VkDeviceSize size = VK_WHOLE_SIZE,
                         VkDeviceSize offset = 0) -> void *;
  void unmap() noexcept;

  void write(const void *data, VkDeviceSize size, VkDeviceSize offset = 0);
  void read(void *data, VkDeviceSize size, VkDeviceSize offset = 0);

  void flush(VkDeviceSize size = VK_WHOLE_SIZE, VkDeviceSize offset = 0);
  void invalidate(VkDeviceSize size = VK_WHOLE_SIZE, VkDeviceSize offset = 0);

  [[nodiscard]] auto slice(VkDeviceSize offset,
                           VkDeviceSize size) const & -> BufferSlice;
  [[nodiscard]] auto slice(VkDeviceSize,
                           VkDeviceSize) const && -> BufferSlice = delete;

  [[nodiscard]] auto buffer() const noexcept -> const VkBuffer & {
    return vk_buffer_;
  }
  [[nodiscard]] auto memory() const noexcept -> const VkDeviceMemory & {
    return vk_memory_;
  }
  [[nodiscard]] auto mapped() const noexcept -> void * { return mapped_; }
  [[nodiscard]] auto size() const noexcept -> VkDeviceSize { return size_; }
  [[nodiscard]] auto usage() const noexcept -> VkBufferUsageFlags {
    return usage_;
  }
  [[nodiscard]] auto memoryProperties() const noexcept
      -> VkMemoryPropertyFlags {
    return memory_properties_;
  }
  [[nodiscard]] auto isValid() const noexcept -> bool {
    return vk_buffer_ != VK_NULL_HANDLE && vk_memory_ != VK_NULL_HANDLE;
  }
  [[nodiscard]] auto isMapped() const noexcept -> bool {
    return mapped_ != nullptr;
  }
  [[nodiscard]] auto hostVisible() const noexcept -> bool {
    return (memory_properties_ & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  VkBuffer vk_buffer_{VK_NULL_HANDLE};
  VkDeviceMemory vk_memory_{VK_NULL_HANDLE};
  VkDeviceSize size_{0};
  VkDeviceSize allocation_size_{0};
  VkBufferUsageFlags usage_{0};
  VkMemoryPropertyFlags memory_properties_{0};
  void *mapped_{nullptr};

  void create(VkDeviceSize size, VkBufferUsageFlags usage,
              VkMemoryPropertyFlags properties);
  void swap(Buffer &other) noexcept;
  void validateRange(VkDeviceSize size, VkDeviceSize offset) const;
  [[nodiscard]] auto mappedRange(VkDeviceSize size, VkDeviceSize offset) const
      -> VkMappedMemoryRange;
};

class BufferSlice {
public:
  BufferSlice(const Buffer &source, VkDeviceSize offset, VkDeviceSize size);
  BufferSlice(const Buffer &&, VkDeviceSize, VkDeviceSize) = delete;

  [[nodiscard]] auto buffer() const noexcept -> VkBuffer {
    return source_.buffer();
  }
  [[nodiscard]] auto offset() const noexcept -> VkDeviceSize { return offset_; }
  [[nodiscard]] auto size() const noexcept -> VkDeviceSize { return size_; }
  [[nodiscard]] auto usage() const noexcept -> VkBufferUsageFlags {
    return source_.usage();
  }
  [[nodiscard]] auto hostVisible() const noexcept -> bool {
    return source_.hostVisible();
  }
  [[nodiscard]] auto valid() const noexcept -> bool {
    return source_.isValid() && size_ != 0 && offset_ < source_.size() &&
           size_ <= source_.size() - offset_;
  }
  [[nodiscard]] auto descriptorInfo() const -> VkDescriptorBufferInfo;

private:
  // dependencies
  const Buffer &source_;

  // components
  VkDeviceSize offset_;
  VkDeviceSize size_;
};

} // namespace vulkgraph::res
