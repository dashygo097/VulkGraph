#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/render_target.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/res/texture.hh"
#include <algorithm>

namespace vulkgraph::exec {

void Pass::add(Capacity &capacity) {
  ensureConfigurable();
  capacities_.emplace_back(capacity);
}

void Pass::update() {
  ensureConfigurable();
  for (const auto capacity : capacities_) {
    capacity.get().onUpdate();
  }
}

void Pass::create() {
  ensureConfigurable();
  size_t created = 0;

  try {
    while (created < capacities_.size()) {
      auto &capacity = capacities_[created++].get();
      capacity.onCreate();
    }
  } catch (...) {
    while (created > 0) {
      capacities_[--created].get().onDestroy();
    }
    throw;
  }
  created_ = true;
}

void Pass::destroy() noexcept {
  if (!created_) {
    return;
  }
  for (auto capacity = capacities_.rbegin(); capacity != capacities_.rend();
       ++capacity) {
    capacity->get().onDestroy();
  }
  created_ = false;
}

void Pass::resize(VkExtent2D extent) {
  resizing(extent);
  for (const auto capacity : capacities_) {
    capacity.get().onResize(extent);
  }
}

void Pass::record(VkCommandBuffer commands) {
  if (!created_ || commands == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' must be created before recording", name_);
  }
  if (!onPrepare(commands)) {
    return;
  }
  for (const auto capacity : capacities_) {
    capacity.get().onBegin(commands);
  }
  onRecord(commands);
  for (auto capacity = capacities_.rbegin(); capacity != capacities_.rend();
       ++capacity) {
    std::as_const(capacity->get()).onEnd(commands);
  }
}

template <>
auto Pass::resource<const std::vector<pipe::DescriptorSetLayout>>() const
    -> std::optional<
        std::reference_wrapper<const std::vector<pipe::DescriptorSetLayout>>> {
  if (const auto descriptors = find<const DescriptorCapability>()) {
    return descriptors->get().layouts();
  }
  return std::nullopt;
}

template <>
auto Pass::resource<pipe::DescriptorSets>()
    -> std::optional<std::reference_wrapper<pipe::DescriptorSets>> {
  if (const auto descriptors = find<DescriptorCapability>();
      descriptors && !descriptors->get().layouts().empty()) {
    return descriptors->get().sets();
  }
  return std::nullopt;
}

template <>
auto Pass::resource<const pipe::DescriptorSets>() const
    -> std::optional<std::reference_wrapper<const pipe::DescriptorSets>> {
  if (const auto descriptors = find<const DescriptorCapability>();
      descriptors && !descriptors->get().layouts().empty()) {
    return descriptors->get().sets();
  }
  return std::nullopt;
}

template <>
auto Pass::resource<const pipe::OffscreenTarget>() const
    -> std::optional<std::reference_wrapper<const pipe::OffscreenTarget>> {
  if (const auto target = find<const RenderTargetCapability>()) {
    return target->get().target();
  }
  return std::nullopt;
}

template <>
auto Pass::resource<const pipe::GraphicsPipeline>() const
    -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>> {
  if (const auto pipeline = find<const GraphicsPipelineCapability>()) {
    return pipeline->get().pipeline();
  }
  return std::nullopt;
}

template <>
auto Pass::resource<pipe::GraphicsPipeline>() const
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
  if (const auto capability = find<GraphicsPipelineCapability>();
      capability && capability->get().pipeline()) {
    return capability->get().editor();
  }
  return std::nullopt;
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

auto Pass::writeCount() const -> size_t {
  const auto accesses = buffers();
  const auto writes = [](const auto &entry) -> bool {
    return entry.second.srcStageMask != 0;
  };
  return static_cast<size_t>(
             std::count_if(accesses.begin(), accesses.end(), writes)) +
         static_cast<size_t>(
             std::count_if(textures_.begin(), textures_.end(), writes));
}

auto Pass::readCount() const -> size_t {
  const auto accesses = buffers();
  const auto reads = [](const auto &entry) -> bool {
    return entry.second.dstStageMask != 0;
  };
  return static_cast<size_t>(
             std::count_if(accesses.begin(), accesses.end(), reads)) +
         static_cast<size_t>(
             std::count_if(textures_.begin(), textures_.end(), reads));
}

void Pass::ensureConfigurable() const {
  if (created_) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' configuration is frozen; destroy the graph "
                         "before changing it",
                         name_);
  }
}

} // namespace vulkgraph::exec
