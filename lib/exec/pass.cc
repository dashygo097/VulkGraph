#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/texture.hh"
#include <algorithm>

namespace vulkgraph::exec {
namespace {

auto overlaps(const res::BufferSlice &a, const res::BufferSlice &b) noexcept
    -> bool {
  return a.buffer() == b.buffer() && a.offset() < b.offset() + b.size() &&
         b.offset() < a.offset() + a.size();
}

} // namespace

void Pass::dependsOn(const Pass &source) {
  ensureConfigurable();
  if (&source == this) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' cannot depend on itself", name_);
  }
  const auto existing = std::find_if(dependencies_.begin(), dependencies_.end(),
                                     [&source](const auto &dependency) -> bool {
                                       return &dependency.get() == &source;
                                     });
  if (existing == dependencies_.end()) {
    dependencies_.emplace_back(source);
  }
}

auto Pass::read(const res::Buffer &buffer, VkPipelineStageFlags stages,
                VkAccessFlags access) -> Pass & {
  return read(buffer.slice(0, buffer.size()), stages, access);
}

auto Pass::read(const res::BufferSlice &slice, VkPipelineStageFlags stages,
                VkAccessFlags access) -> Pass & {
  return addAccess(slice, {.dstStageMask = stages, .dstAccessMask = access});
}

auto Pass::read(const res::Texture &texture, VkPipelineStageFlags stages,
                VkAccessFlags access) -> Pass & {
  return addAccess(texture, {.dstStageMask = stages, .dstAccessMask = access});
}

auto Pass::write(const res::Buffer &buffer, VkPipelineStageFlags stages,
                 VkAccessFlags access) -> Pass & {
  return write(buffer.slice(0, buffer.size()), stages, access);
}

auto Pass::write(const res::BufferSlice &slice, VkPipelineStageFlags stages,
                 VkAccessFlags access) -> Pass & {
  return addAccess(slice, {.srcStageMask = stages, .srcAccessMask = access});
}

auto Pass::write(const res::Texture &texture, VkPipelineStageFlags stages,
                 VkAccessFlags access) -> Pass & {
  return addAccess(texture, {.srcStageMask = stages, .srcAccessMask = access});
}

auto Pass::addAccess(const res::BufferSlice &slice, VkMemoryBarrier2 scope)
    -> Pass & {
  ensureConfigurable();
  if (!slice.valid() || (scope.srcStageMask | scope.dstStageMask) == 0 ||
      (scope.srcAccessMask | scope.dstAccessMask) == 0) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' has an invalid buffer access", name_);
  }
  buffers_.emplace_back(slice, scope);
  return *this;
}

auto Pass::addAccess(const res::Texture &texture, VkMemoryBarrier2 scope)
    -> Pass & {
  ensureConfigurable();
  if (!texture.hasImage() || texture.layout() == VK_IMAGE_LAYOUT_UNDEFINED ||
      (scope.srcStageMask | scope.dstStageMask) == 0 ||
      (scope.srcAccessMask | scope.dstAccessMask) == 0) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' has an invalid texture access", name_);
  }
  textures_.emplace_back(std::cref(texture), scope);
  return *this;
}

auto Pass::writeCount() const noexcept -> size_t {
  const auto writes = [](const auto &entry) -> bool {
    return entry.second.srcStageMask != 0;
  };
  return static_cast<size_t>(
             std::count_if(buffers_.begin(), buffers_.end(), writes)) +
         static_cast<size_t>(
             std::count_if(textures_.begin(), textures_.end(), writes));
}

auto Pass::readCount() const noexcept -> size_t {
  return buffers_.size() + textures_.size() - writeCount();
}

void Pass::validateResources() const {
  for (const auto &[slice, scope] : buffers_) {
    if (!slice.valid()) {
      VULKGRAPH_EXEC_ERROR("Pass '{}' refers to an invalid buffer range",
                           name_);
    }
  }
  for (const auto &[texture, scope] : textures_) {
    if (!texture.get().hasImage() ||
        texture.get().layout() == VK_IMAGE_LAYOUT_UNDEFINED) {
      VULKGRAPH_EXEC_ERROR("Pass '{}' refers to an invalid texture", name_);
    }
  }
}

auto Pass::readsFrom(const Pass &producer) const noexcept -> bool {
  for (const auto &[slice, read] : buffers_) {
    for (const auto &[output, write] : producer.buffers_) {
      if (read.dstStageMask && write.srcStageMask && overlaps(slice, output)) {
        return true;
      }
    }
  }
  for (const auto &[texture, read] : textures_) {
    for (const auto &[output, write] : producer.textures_) {
      if (read.dstStageMask && write.srcStageMask &&
          texture.get().image() == output.get().image()) {
        return true;
      }
    }
  }
  return false;
}

void Pass::validateWriteOrder(const Pass &other) const {
  for (const auto &[slice, write] : buffers_) {
    for (const auto &[output, otherWrite] : other.buffers_) {
      if (write.srcStageMask && otherWrite.srcStageMask &&
          overlaps(slice, output)) {
        VULKGRAPH_EXEC_ERROR(
            "Passes '{}' and '{}' both write buffer {} at overlapping ranges "
            "[{}, {}) and [{}, {}); declare their order with dependsOn()",
            name_, other.name_, reinterpret_cast<const void *>(slice.buffer()),
            slice.offset(), slice.offset() + slice.size(), output.offset(),
            output.offset() + output.size());
      }
    }
  }
  for (const auto &[texture, write] : textures_) {
    for (const auto &[output, otherWrite] : other.textures_) {
      if (write.srcStageMask && otherWrite.srcStageMask &&
          texture.get().image() == output.get().image()) {
        VULKGRAPH_EXEC_ERROR(
            "Passes '{}' and '{}' both write image {}; declare their order "
            "with dependsOn()",
            name_, other.name_,
            reinterpret_cast<const void *>(texture.get().image()));
      }
    }
  }
}

void Pass::mergeDependency(VkMemoryBarrier2 &barrier,
                           const VkMemoryBarrier2 &source,
                           const VkMemoryBarrier2 &destination) noexcept {
  if ((source.srcStageMask | destination.srcStageMask) == 0) {
    return;
  }
  barrier.srcStageMask |= source.srcStageMask | source.dstStageMask;
  barrier.srcAccessMask |= source.srcAccessMask | source.dstAccessMask;
  barrier.dstStageMask |= destination.srcStageMask | destination.dstStageMask;
  barrier.dstAccessMask |=
      destination.srcAccessMask | destination.dstAccessMask;
}

auto Pass::bufferDependency(const res::BufferSlice &slice,
                            const VkMemoryBarrier2 &scope) const noexcept
    -> VkMemoryBarrier2 {
  VkMemoryBarrier2 barrier{};
  for (const auto &[previous, access] : buffers_) {
    if (overlaps(previous, slice)) {
      mergeDependency(barrier, access, scope);
    }
  }
  return barrier;
}

auto Pass::memoryDependency(const Pass &source) const noexcept
    -> VkMemoryBarrier2 {
  VkMemoryBarrier2 barrier{};
  for (const auto &[slice, scope] : buffers_) {
    const auto dependency = source.bufferDependency(slice, scope);
    barrier.srcStageMask |= dependency.srcStageMask;
    barrier.srcAccessMask |= dependency.srcAccessMask;
    barrier.dstStageMask |= dependency.dstStageMask;
    barrier.dstAccessMask |= dependency.dstAccessMask;
  }
  for (const auto &[texture, scope] : textures_) {
    for (const auto &[previous, access] : source.textures_) {
      if (previous.get().image() == texture.get().image()) {
        mergeDependency(barrier, access, scope);
      }
    }
  }
  return barrier;
}

auto Pass::memoryDependency(const res::BufferSlice &readback) const noexcept
    -> VkMemoryBarrier2 {
  return bufferDependency(readback, {.dstStageMask = VK_PIPELINE_STAGE_HOST_BIT,
                                     .dstAccessMask = VK_ACCESS_HOST_READ_BIT});
}

void Pass::ensureConfigurable() const {
  if (configuration_locked_) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' configuration is frozen; destroy the graph "
                         "before changing it",
                         name_);
  }
}

} // namespace vulkgraph::exec
