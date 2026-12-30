#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <queue>
#include <unordered_map>

namespace vulkgraph::exec {

Graph::~Graph() { destroy(); }

void Graph::ensureBuilding() const {
  if (state_ != State::Building) {
    VULKGRAPH_EXEC_ERROR(
        "Graph configuration is frozen; destroy it before changing it");
  }
}

auto Graph::readback(const res::Buffer &buffer) -> Graph & {
  return readback(buffer.slice(0, buffer.size()));
}

auto Graph::readback(const res::BufferSlice &slice) -> Graph & {
  ensureBuilding();
  if (!slice.valid() || !slice.hostVisible()) {
    VULKGRAPH_EXEC_ERROR(
        "Graph readback requires a valid host-visible buffer range");
  }
  readbacks_.push_back(slice);
  return *this;
}

void Graph::compile(VkQueueFlags queueFlags) {
  const size_t passCount = passes_.size();
  std::unordered_map<std::string, size_t> indices{};
  indices.reserve(passCount);

  for (size_t index = 0; index < passCount; ++index) {
    const auto &name = passes_[index]->name();
    if (name.empty()) {
      VULKGRAPH_EXEC_ERROR("Graph pass at index {} has an empty name", index);
    }
    if (!indices.emplace(name, index).second) {
      VULKGRAPH_EXEC_ERROR("Graph pass '{}' is duplicated", name);
    }
  }

  std::vector<std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>>>
      bufferAccesses;
  bufferAccesses.reserve(passCount);
  for (const auto &pass : passes_) {
    if (pass->requiredQueueFlags() & ~queueFlags) {
      VULKGRAPH_EXEC_ERROR("The command queue cannot execute pass '{}'",
                           pass->name());
    }
    const auto &accesses = bufferAccesses.emplace_back(pass->buffers());
    for (const auto &[slice, scope] : accesses) {
      if (!slice.valid()) {
        VULKGRAPH_EXEC_ERROR("Pass '{}' refers to an invalid buffer range",
                             pass->name());
      }
    }
    for (const auto &[texture, scope] : pass->textures()) {
      if (!texture.get().hasImage() ||
          texture.get().layout() == VK_IMAGE_LAYOUT_UNDEFINED) {
        VULKGRAPH_EXEC_ERROR("Pass '{}' refers to an invalid texture",
                             pass->name());
      }
    }
  }

  std::vector<std::vector<size_t>> dependencies(passCount);
  auto addDependency = [&dependencies](size_t producer,
                                       size_t consumer) -> void {
    if (producer == consumer) {
      return;
    }
    auto &consumers = dependencies[producer];
    if (std::find(consumers.begin(), consumers.end(), consumer) ==
        consumers.end()) {
      consumers.push_back(consumer);
    }
  };

  for (size_t consumer = 0; consumer < passCount; ++consumer) {
    for (const auto &dependency : passes_[consumer]->dependencies()) {
      const auto &source = dependency.get();
      const auto producer = indices.find(source.name());
      if (producer == indices.end() ||
          std::addressof(*passes_[producer->second]) !=
              std::addressof(source)) {
        VULKGRAPH_EXEC_ERROR(
            "Pass '{}' input '{}' does not belong to the graph",
            passes_[consumer]->name(), source.name());
      }
      if (producer->second == consumer) {
        VULKGRAPH_EXEC_ERROR("Graph pass '{}' cannot depend on itself",
                             source.name());
      }
      addDependency(producer->second, consumer);
    }
  }

  std::vector<std::vector<bool>> explicitOrder(passCount,
                                               std::vector<bool>(passCount));
  for (size_t producer = 0; producer < passCount; ++producer) {
    for (const auto consumer : dependencies[producer]) {
      explicitOrder[producer][consumer] = true;
    }
  }

  for (size_t via = 0; via < passCount; ++via) {
    for (size_t producer = 0; producer < passCount; ++producer) {
      if (explicitOrder[producer][via]) {
        for (size_t consumer = 0; consumer < passCount; ++consumer) {
          explicitOrder[producer][consumer] =
              explicitOrder[producer][consumer] || explicitOrder[via][consumer];
        }
      }
    }
  }

  const auto overlaps = [](const res::BufferSlice &a,
                           const res::BufferSlice &b) noexcept -> bool {
    return a.buffer() == b.buffer() && a.offset() < b.offset() + b.size() &&
           b.offset() < a.offset() + a.size();
  };

  const auto mergeAccess =
      [](VkMemoryBarrier2 &barrier, const VkMemoryBarrier2 &source,
         const VkMemoryBarrier2 &destination) noexcept -> void {
    if ((source.srcStageMask | destination.srcStageMask) == 0) {
      return;
    }
    barrier.srcStageMask |= source.srcStageMask | source.dstStageMask;
    barrier.srcAccessMask |= source.srcAccessMask;
    barrier.dstStageMask |= destination.srcStageMask | destination.dstStageMask;
    barrier.dstAccessMask |=
        destination.srcAccessMask | destination.dstAccessMask;
  };

  decltype(buffer_barriers_) bufferBarriers(passCount);
  decltype(image_barriers_) imageBarriers(passCount);
  for (size_t from = 0; from < passCount; ++from) {
    const auto &source = *passes_[from];
    if (explicitOrder[from][from]) {
      VULKGRAPH_EXEC_ERROR(
          "Graph contains an explicit dependency cycle at '{}'", source.name());
    }
    for (size_t to = 0; to < passCount; ++to) {
      const auto &destination = *passes_[to];
      const bool unordered =
          from != to && !explicitOrder[from][to] && !explicitOrder[to][from];
      bool reads = false;
      for (const auto &[input, access] : bufferAccesses[to]) {
        for (const auto &[output, previous] : bufferAccesses[from]) {
          if (!overlaps(input, output)) {
            continue;
          }
          if (unordered && from < to && access.srcStageMask &&
              previous.srcStageMask) {
            VULKGRAPH_EXEC_ERROR(
                "Passes '{}' and '{}' both write buffer {} at overlapping "
                "ranges [{}, {}) and [{}, {}); declare their order with "
                "dependsOn()",
                source.name(), destination.name(),
                reinterpret_cast<const void *>(output.buffer()),
                output.offset(), output.offset() + output.size(),
                input.offset(), input.offset() + input.size());
          }
          reads |= access.dstStageMask && previous.srcStageMask;
        }
      }
      for (const auto &[input, access] : destination.textures()) {
        for (const auto &[output, previous] : source.textures()) {
          if (input.get().image() != output.get().image()) {
            continue;
          }
          if (unordered && from < to && access.srcStageMask &&
              previous.srcStageMask) {
            VULKGRAPH_EXEC_ERROR(
                "Passes '{}' and '{}' both write image {}; declare their "
                "order with dependsOn()",
                source.name(), destination.name(),
                reinterpret_cast<const void *>(output.get().image()));
          }
          reads |= access.dstStageMask && previous.srcStageMask;
        }
      }
      if (unordered && reads) {
        addDependency(from, to);
      }
    }
  }

  std::vector<size_t> indegree(passCount, 0);
  for (const auto &consumers : dependencies) {
    for (const size_t consumer : consumers) {
      indegree[consumer]++;
    }
  }

  std::priority_queue<size_t, std::vector<size_t>, std::greater<>> ready;
  for (size_t index = 0; index < passCount; ++index) {
    if (indegree[index] == 0) {
      ready.push(index);
    }
  }

  std::vector<size_t> ordered{};
  ordered.reserve(passCount);
  while (!ready.empty()) {
    const size_t index = ready.top();
    ready.pop();
    ordered.push_back(index);
    for (const size_t consumer : dependencies[index]) {
      if (--indegree[consumer] == 0) {
        ready.push(consumer);
      }
    }
  }

  if (ordered.size() != passCount) {
    VULKGRAPH_EXEC_ERROR("Graph contains a dependency cycle");
  }

  for (const auto to : ordered) {
    for (const auto &[slice, access] : bufferAccesses[to]) {
      VkMemoryBarrier2 scope{};
      for (const auto &previous : bufferAccesses) {
        for (const auto &[source, use] : previous) {
          if (overlaps(slice, source)) {
            mergeAccess(scope, use, access);
          }
        }
      }
      if (scope.srcStageMask) {
        bufferBarriers[to].emplace_back(slice, scope);
      }
    }

    for (const auto &[texture, access] : passes_[to]->textures()) {
      VkMemoryBarrier2 scope{};
      const auto image = texture.get().image();
      for (const auto &pass : passes_) {
        for (const auto &[source, use] : pass->textures()) {
          if (source.get().image() == image) {
            mergeAccess(scope, use, access);
          }
        }
      }
      if (scope.srcStageMask) {
        auto &barriers = imageBarriers[to];
        const auto existing =
            std::find_if(barriers.begin(), barriers.end(),
                         [image](const auto &entry) -> bool {
                           return entry.first.get().image() == image;
                         });
        if (existing == barriers.end()) {
          barriers.emplace_back(texture, scope);
        } else {
          auto &merged = existing->second;
          merged.srcStageMask |= scope.srcStageMask;
          merged.srcAccessMask |= scope.srcAccessMask;
          merged.dstStageMask |= scope.dstStageMask;
          merged.dstAccessMask |= scope.dstAccessMask;
        }
      }
    }
  }

  decltype(readback_barriers_) readbackBarriers(passCount);
  for (const auto &slice : readbacks_) {
    if (!slice.valid() || !slice.hostVisible()) {
      VULKGRAPH_EXEC_ERROR(
          "Graph readback requires a valid host-visible buffer range");
    }
    const VkMemoryBarrier2 host{.dstStageMask = VK_PIPELINE_STAGE_HOST_BIT,
                                .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    VkMemoryBarrier2 scope{};
    size_t lastWriter = passCount;
    for (const auto index : ordered) {
      for (const auto &[output, access] : bufferAccesses[index]) {
        if (access.srcStageMask != 0 && overlaps(slice, output)) {
          mergeAccess(scope, access, host);
          lastWriter = index;
        }
      }
    }
    if (lastWriter == passCount) {
      VULKGRAPH_EXEC_ERROR("Graph readback needs a matching buffer write");
    }
    readbackBarriers[lastWriter].emplace_back(slice, scope);
  }

  buffer_barriers_ = std::move(bufferBarriers);
  image_barriers_ = std::move(imageBarriers);
  readback_barriers_ = std::move(readbackBarriers);
  indices_ = std::move(indices);
  ordered_passes_ = std::move(ordered);
  dependent_passes_ = std::move(dependencies);
  VULKGRAPH_EXEC_INFO("Graph compiled: passes={}", passCount);
}

void Graph::create(VkQueueFlags queueFlags) {
  ensureBuilding();
  compile(queueFlags);
  state_ = State::Creating;

  size_t created = 0;
  try {
    for (const size_t index : ordered_passes_) {
      passes_[index]->create();
      ++created;
    }
  } catch (...) {
    while (created > 0) {
      passes_[ordered_passes_[--created]]->destroy();
    }
    destroy();
    throw;
  }

  state_ = State::Created;
}

void Graph::resize(VkExtent2D framebuffer) {
  if (framebuffer.width == 0 || framebuffer.height == 0) {
    VULKGRAPH_EXEC_ERROR("Graph resize requires a drawable framebuffer");
  }

  if (state_ != State::Created) {
    VULKGRAPH_EXEC_ERROR("Graph resize requires a created graph");
  }

  for (const auto index : ordered_passes_) {
    passes_[index]->resize(framebuffer);
  }
}

void Graph::destroy() noexcept {
  if (state_ == State::Created) {
    for (auto it = ordered_passes_.rbegin(); it != ordered_passes_.rend();
         ++it) {
      passes_[*it]->destroy();
    }
  }
  indices_.clear();
  ordered_passes_.clear();
  dependent_passes_.clear();
  buffer_barriers_.clear();
  image_barriers_.clear();
  readback_barriers_.clear();
  state_ = State::Building;
}

void Graph::record(VkCommandBuffer commands, const Pass &pass) {
  if (state_ != State::Created || commands == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR("Record a pass on a created graph and command buffer");
  }
  const auto entry = indices_.find(pass.name());
  if (entry == indices_.end() || passes_[entry->second].get() != &pass) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' is not in the graph", pass.name());
  }
  const auto index = entry->second;
  VkPipelineStageFlags sourceStages = 0;
  VkPipelineStageFlags destinationStages = 0;
  std::vector<VkBufferMemoryBarrier> buffers;
  buffers.reserve(buffer_barriers_[index].size());
  for (const auto &[slice, scope] : buffer_barriers_[index]) {
    sourceStages |= static_cast<VkPipelineStageFlags>(scope.srcStageMask);
    destinationStages |= static_cast<VkPipelineStageFlags>(scope.dstStageMask);
    buffers.push_back({VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr,
                       static_cast<VkAccessFlags>(scope.srcAccessMask),
                       static_cast<VkAccessFlags>(scope.dstAccessMask),
                       VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                       slice.buffer(), slice.offset(), slice.size()});
  }
  std::vector<VkImageMemoryBarrier> images;
  images.reserve(image_barriers_[index].size());
  for (const auto &[texture, scope] : image_barriers_[index]) {
    const auto &image = texture.get().imageResource();
    const auto layout = texture.get().layout();
    sourceStages |= static_cast<VkPipelineStageFlags>(scope.srcStageMask);
    destinationStages |= static_cast<VkPipelineStageFlags>(scope.dstStageMask);
    images.push_back(
        {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
         nullptr,
         static_cast<VkAccessFlags>(scope.srcAccessMask),
         static_cast<VkAccessFlags>(scope.dstAccessMask),
         layout,
         layout,
         VK_QUEUE_FAMILY_IGNORED,
         VK_QUEUE_FAMILY_IGNORED,
         texture.get().image(),
         {image.aspects(), 0, image.mipLevels(), 0, image.arrayLayers()}});
  }
  if (sourceStages != 0) {
    vkCmdPipelineBarrier(commands, sourceStages, destinationStages, 0, 0,
                         nullptr, static_cast<uint32_t>(buffers.size()),
                         buffers.data(), static_cast<uint32_t>(images.size()),
                         images.data());
  }
  passes_[index]->record(commands);
  for (const auto &[slice, scope] : readback_barriers_[index]) {
    const VkBufferMemoryBarrier access{
        VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        nullptr,
        static_cast<VkAccessFlags>(scope.srcAccessMask),
        VK_ACCESS_HOST_READ_BIT,
        VK_QUEUE_FAMILY_IGNORED,
        VK_QUEUE_FAMILY_IGNORED,
        slice.buffer(),
        slice.offset(),
        slice.size()};
    vkCmdPipelineBarrier(
        commands, static_cast<VkPipelineStageFlags>(scope.srcStageMask),
        VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &access, 0, nullptr);
  }
}

auto Graph::passes() -> std::vector<std::reference_wrapper<Pass>> {
  std::vector<std::reference_wrapper<Pass>> result{};
  result.reserve(passes_.size());

  for (const auto &pass : passes_) {
    result.emplace_back(*pass);
  }

  return result;
}

auto Graph::passes() const -> std::vector<std::reference_wrapper<const Pass>> {
  std::vector<std::reference_wrapper<const Pass>> result{};
  result.reserve(passes_.size());

  for (const auto &pass : passes_) {
    result.emplace_back(*pass);
  }

  return result;
}

auto Graph::executionOrder() -> std::vector<std::reference_wrapper<Pass>> {
  if (state_ == State::Building) {
    VULKGRAPH_EXEC_ERROR(
        "Create the graph before inspecting its execution order");
  }
  std::vector<std::reference_wrapper<Pass>> result;
  result.reserve(ordered_passes_.size());
  for (const auto index : ordered_passes_) {
    result.emplace_back(*passes_[index]);
  }
  return result;
}

auto Graph::executionOrder() const
    -> std::vector<std::reference_wrapper<const Pass>> {
  if (state_ == State::Building) {
    VULKGRAPH_EXEC_ERROR(
        "Create the graph before inspecting its execution order");
  }

  std::vector<std::reference_wrapper<const Pass>> result{};
  result.reserve(ordered_passes_.size());
  for (const size_t index : ordered_passes_) {
    result.emplace_back(*passes_[index]);
  }
  return result;
}

auto Graph::dependencies(const Pass &pass) const
    -> std::vector<std::reference_wrapper<const Pass>> {
  if (state_ == State::Building) {
    VULKGRAPH_EXEC_ERROR("Create the graph before inspecting its dependencies");
  }

  const auto consumer = std::find_if(
      passes_.begin(), passes_.end(), [&pass](const auto &entry) -> bool {
        return std::addressof(*entry) == std::addressof(pass);
      });
  if (consumer == passes_.end()) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' does not belong to the graph", pass.name());
  }
  const size_t consumerIndex = static_cast<size_t>(consumer - passes_.begin());

  std::vector<std::reference_wrapper<const Pass>> result{};
  for (const size_t producer : ordered_passes_) {
    const auto &consumers = dependent_passes_[producer];
    if (std::find(consumers.begin(), consumers.end(), consumerIndex) !=
        consumers.end()) {
      result.emplace_back(*passes_[producer]);
    }
  }
  return result;
}

} // namespace vulkgraph::exec
