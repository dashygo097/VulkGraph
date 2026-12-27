#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/res/texture.hh"
#include <algorithm>

namespace vulkgraph::exec {

void Pass::create() {
  ensureConfigurable();
  created_ = true;
  try {
    onCreate();
  } catch (...) {
    destroy();
    throw;
  }
}

void Pass::destroy() noexcept {
  if (created_) {
    onDestroy();
    created_ = false;
  }
}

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

void Pass::ensureConfigurable() const {
  if (created_) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' configuration is frozen; destroy the graph "
                         "before changing it",
                         name_);
  }
}

} // namespace vulkgraph::exec
