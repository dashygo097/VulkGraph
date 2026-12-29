#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include <algorithm>
#include <queue>
#include <unordered_map>

namespace vulkgraph::exec {

Graph::Graph(Executor &executor, const core::Device &device,
             const core::CommandPool &commandPool,
             pipe::PipelineCache &pipelineCache)
    : executor_(executor), device_(device), command_pool_(commandPool),
      pipeline_cache_(pipelineCache) {}

Graph::~Graph() { destroy(); }

void Graph::ensureBuilding() const {
  if (state_ != State::Building) {
    VULKGRAPH_EXEC_ERROR(
        "Graph configuration is frozen; destroy it before changing it");
  }
}

template <typename PassT, typename Desc, typename... Args>
auto Graph::addConfiguredPass(std::string name, const Desc &desc,
                              Args &&...args) -> PassT & {
  ensureBuilding();
  auto pass =
      std::make_unique<PassT>(std::move(name), std::forward<Args>(args)...);
  pass->update(desc);
  auto &result = *pass;
  passes_.push_back(std::move(pass));
  return result;
}

auto Graph::compute(std::string name, const ComputePassDesc &desc)
    -> ComputePass & {
  return addConfiguredPass<ComputePass>(std::move(name), desc, executor_,
                                        device_, pipeline_cache_);
}

auto Graph::raster(std::string name, const RasterPassDesc &desc)
    -> RasterPass & {
  auto resolved = desc;
  resolved.target = desc.target.resolve(framebuffer_);
  return addConfiguredPass<RasterPass>(std::move(name), resolved, executor_,
                                       device_, pipeline_cache_);
}

auto Graph::overlay(std::string name, const Pass &source,
                    const OverlayPassDesc &desc) -> OverlayPass & {
  const auto producer = getPass<Pass>(source.name());
  if (!producer || &producer->get() != &source ||
      !source.capability<RenderTargetCapability>()) {
    VULKGRAPH_EXEC_ERROR(
        "Overlay source '{}' must be a render target in the graph",
        source.name());
  }
  return addConfiguredPass<OverlayPass>(std::move(name), desc, executor_,
                                        device_, pipeline_cache_, command_pool_,
                                        source);
}

auto Graph::fullscreen(std::string name, const FullscreenPassDesc &desc)
    -> FullscreenPass & {
  auto resolved = desc;
  resolved.target = desc.target.resolve(framebuffer_);
  return addConfiguredPass<FullscreenPass>(std::move(name), resolved, executor_,
                                           device_, pipeline_cache_);
}

auto Graph::present(std::string name, const PresentPassDesc &desc,
                    const Presentation &presentation) -> PresentPass & {
  return addConfiguredPass<PresentPass>(std::move(name), desc, executor_,
                                        device_, pipeline_cache_, presentation);
}

auto Graph::ui(std::string name, const UiPassDesc &desc,
               const Presentation &presentation, vulkgraph::ui::UI &ui)
    -> UiPass & {
  return addConfiguredPass<UiPass>(std::move(name), desc, executor_, device_,
                                   presentation, ui);
}

auto Graph::sample(Pass &consumer, const Pass &source, uint32_t set,
                   uint32_t binding, VkImageAspectFlagBits aspect) -> Graph & {
  ensureBuilding();
  if (&consumer == &source || !source.capability<RenderTargetCapability>() ||
      (aspect != VK_IMAGE_ASPECT_COLOR_BIT &&
       aspect != VK_IMAGE_ASPECT_DEPTH_BIT)) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' requires another color or depth target for sampling",
        consumer.name());
  }
  size_t consumerIndex = passes_.size();
  size_t sourceIndex = passes_.size();
  for (size_t index = 0; index < passes_.size(); ++index) {
    if (passes_[index].get() == &consumer) {
      consumerIndex = index;
    }
    if (passes_[index].get() == &source) {
      sourceIndex = index;
    }
  }
  if (consumerIndex == passes_.size() || sourceIndex == passes_.size()) {
    VULKGRAPH_EXEC_ERROR(
        "Both passes must belong to the graph before connecting them");
  }

  const auto descriptors = consumer.capability<DescriptorCapability>();
  if (!descriptors || set >= descriptors->get().descriptorSets(0).size()) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' does not declare descriptor set {}",
                         consumer.name(), set);
  }

  const auto &descriptorsForSet = descriptors->get().descriptorSets().at(set);
  if (!descriptorsForSet.has(binding) ||
      descriptorsForSet.type(binding) !=
          VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' has no sampled attachment at set {}, binding {}",
        consumer.name(), set, binding);
  }

  const auto location = std::tuple{consumerIndex, set, binding};

  if (sampled_targets_.count(location)) {
    VULKGRAPH_EXEC_ERROR("Pass '{}' already samples at set {}, binding {}",
                         consumer.name(), set, binding);
  }

  consumer.dependsOn(source);
  sampled_targets_.emplace(location, std::pair{sourceIndex, aspect});

  return *this;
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

void Graph::compile() {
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

  const auto queueFlags =
      device_.queueFamilies().at(command_pool_.queueFamily()).queueFlags;
  for (const auto &pass : passes_) {
    const auto flags = pass->requiredQueueFlags();
    if ((queueFlags & flags) != flags) {
      VULKGRAPH_EXEC_ERROR(
          "Pass '{}' requires queue flags {:#x}, queue provides {:#x}",
          pass->name(), flags, queueFlags);
    }
    for (const auto &[slice, scope] : pass->buffers()) {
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
    barrier.srcAccessMask |= source.srcAccessMask | source.dstAccessMask;
    barrier.dstStageMask |= destination.srcStageMask | destination.dstStageMask;
    barrier.dstAccessMask |=
        destination.srcAccessMask | destination.dstAccessMask;
  };

  std::vector<VkMemoryBarrier2> barriers(passCount + 1);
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
      for (const auto &[input, access] : destination.buffers()) {
        for (const auto &[output, previous] : source.buffers()) {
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
          mergeAccess(barriers[to], previous, access);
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
          mergeAccess(barriers[to], previous, access);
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

  for (const auto &slice : readbacks_) {
    if (!slice.valid() || !slice.hostVisible()) {
      VULKGRAPH_EXEC_ERROR(
          "Graph readback requires a valid host-visible buffer range");
    }
    VkMemoryBarrier2 readback{};
    for (const auto &pass : passes_) {
      for (const auto &[output, access] : pass->buffers()) {
        if (overlaps(slice, output)) {
          mergeAccess(readback, access,
                      {.dstStageMask = VK_PIPELINE_STAGE_HOST_BIT,
                       .dstAccessMask = VK_ACCESS_HOST_READ_BIT});
        }
      }
    }
    if (readback.srcStageMask == 0) {
      VULKGRAPH_EXEC_ERROR("Graph readback needs a matching buffer write");
    }
    auto &barrier = barriers.back();
    barrier.srcStageMask |= readback.srcStageMask;
    barrier.srcAccessMask |= readback.srcAccessMask;
    barrier.dstStageMask |= readback.dstStageMask;
    barrier.dstAccessMask |= readback.dstAccessMask;
  }

  barriers_ = std::move(barriers);
  VULKGRAPH_EXEC_INFO("Graph compiled: passes={}", passCount);
  ordered_passes_ = std::move(ordered);
  dependent_passes_ = std::move(dependencies);
}

void Graph::create() {
  ensureBuilding();
  compile();
  state_ = State::Creating;

  size_t created = 0;
  try {
    for (const size_t index : ordered_passes_) {
      passes_[index]->create();
      ++created;
      bindAttachments(index);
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

void Graph::bindAttachments(size_t consumerIndex) {
  for (auto input = sampled_targets_.lower_bound({consumerIndex, 0, 0});
       input != sampled_targets_.end() &&
       std::get<0>(input->first) == consumerIndex;
       ++input) {
    const auto &[consumer, set, binding] = input->first;
    auto &pass = *passes_[consumer];
    const auto &[producer, aspect] = input->second;
    const auto &source = *passes_[producer];
    const auto target = source.capability<RenderTargetCapability>();
    const auto descriptors = pass.capability<DescriptorCapability>();
    if (!target || !descriptors) {
      VULKGRAPH_EXEC_ERROR("Sampled target '{}' is unavailable for pass '{}'",
                           source.name(), pass.name());
    }
    for (uint32_t frame = 0; frame < executor_.framesInFlight(); ++frame) {
      const auto &output = target->get().target(frame);
      const auto &attachment = aspect == VK_IMAGE_ASPECT_COLOR_BIT
                                   ? output.color()
                                   : output.depthStencil();
      if ((attachment.aspects() & aspect) == 0) {
        VULKGRAPH_EXEC_ERROR("Pass '{}' lacks the sampled image aspect",
                             source.name());
      }
      if ((attachment.usage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
        VULKGRAPH_EXEC_ERROR("Pass '{}' attachment is not sampleable",
                             source.name());
      }
      descriptors->get().bind(set, binding, frame, attachment);
    }
  }
}

void Graph::refresh() {
  for (const auto index : ordered_passes_) {
    bindAttachments(index);
  }
}

void Graph::resize(VkExtent2D framebuffer) {
  if (framebuffer.width == 0 || framebuffer.height == 0) {
    VULKGRAPH_EXEC_ERROR("Graph resize requires a drawable framebuffer");
  }

  if (state_ == State::Building && passes_.empty()) {
    framebuffer_ = framebuffer;
    return;
  }

  if (state_ != State::Created) {
    VULKGRAPH_EXEC_ERROR(
        "Graph resize requires an empty graph or a created graph");
  }

  executor_.waitForPendingSubmissions();

  try {
    for (const auto index : ordered_passes_) {
      passes_[index]->resize(framebuffer);
    }
  } catch (...) {
    refresh();
    throw;
  }
  framebuffer_ = framebuffer;
  refresh();
}

void Graph::destroy() noexcept {
  if (state_ == State::Created) {
    executor_.waitForPendingSubmissions();
    for (auto it = ordered_passes_.rbegin(); it != ordered_passes_.rend();
         ++it) {
      passes_[*it]->destroy();
    }
  }

  ordered_passes_.clear();
  dependent_passes_.clear();
  barriers_.clear();
  state_ = State::Building;
}

void Graph::record() {
  if (state_ != State::Created) {
    VULKGRAPH_EXEC_ERROR("Graph executed before create");
  }
  const auto commands = executor_.commandBuffer();

  const auto recordBarrier = [this](const VkMemoryBarrier2 &barrier) -> void {
    if (barrier.srcStageMask != 0) {
      executor_.barrier(static_cast<VkPipelineStageFlags>(barrier.srcStageMask),
                        static_cast<VkAccessFlags>(barrier.srcAccessMask),
                        static_cast<VkPipelineStageFlags>(barrier.dstStageMask),
                        static_cast<VkAccessFlags>(barrier.dstAccessMask));
    }
  };
  const auto profiler = executor_.profiler();
  for (const size_t index : ordered_passes_) {
    recordBarrier(barriers_[index]);
    auto &pass = *passes_[index];
    if (profiler) {
      profiler->get().beginScope(commands, pass.name());
    }
    pass.record();
    if (profiler) {
      profiler->get().endScope(commands);
    }
  }
  recordBarrier(barriers_.back());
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
