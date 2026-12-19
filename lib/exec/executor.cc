#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipeline/compute_pipeline.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include "vulkgraph/pipeline/targets/swapchain.hh"
#include "vulkgraph/resource/buffer.hh"
#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/geometry/vertex_buffer.hh"
#include <algorithm>
#include <limits>

namespace vulkgraph::exec {

Executor::Executor(const core::Device &device,
                   const core::CommandPool &commandPool,
                   uint32_t framesInFlight)
    : device_(device), command_pool_(commandPool) {
  if (framesInFlight == 0 || command_pool_.queue() == VK_NULL_HANDLE) {
    VULKGRAPH_EXEC_ERROR(
        "Executor requires a command pool and at least one frame");
  }

  command_buffers_ = commandPool.allocate(framesInFlight);
  pipelines_.resize(framesInFlight);
  rendering_end_barriers_.reserve(2);
}

Executor::~Executor() = default;

void Executor::waitForPendingSubmissions() noexcept {
  for (auto &commands : command_buffers_) {
    (void)commands.wait();
  }
}

void Executor::waitForFrame() {
  if (recording_) {
    VULKGRAPH_EXEC_ERROR("Cannot reuse an executor frame while recording");
  }
  const auto result = command_buffers_[frame_slot_].wait();
  if (result != VK_SUCCESS) {
    VULKGRAPH_EXEC_ERROR("Failed to wait for executor frame. VkResult: {}",
                         static_cast<int>(result));
  }
}

void Executor::beginRecording() {
  if (recording_) {
    VULKGRAPH_EXEC_ERROR("Executor is already recording");
  }
  auto &commands = command_buffers_[frame_slot_];
  commands.reset();
  pipelines_[frame_slot_].clear();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  recording_ = true;
  if (profiler_) {
    profiler_->get().beginFrame(commandBuffer());
  }
}

void Executor::submit(const VkSubmitInfo &synchronization) {
  ensureRecording("submit");
  if (rendering_active_) {
    VULKGRAPH_EXEC_ERROR("End dynamic rendering before submitting commands");
  }
  if (profiler_) {
    profiler_->get().endFrame(commandBuffer());
  }

  auto &commands = command_buffers_[frame_slot_];
  commands.end();
  recording_ = false;
  graphics_pipeline_.reset();
  commands.submit(synchronization);
  frame_slot_ = (frame_slot_ + 1) % framesInFlight();
}

void Executor::submitAndWait(const VkSubmitInfo &synchronization) {
  const auto index = frame_slot_;
  submit(synchronization);
  command_buffers_[index].reset();
  pipelines_[index].clear();
}

void Executor::wait() {
  if (recording_) {
    VULKGRAPH_EXEC_ERROR("Cannot wait on the executor while recording");
  }
  for (size_t index = 0; index < command_buffers_.size(); ++index) {
    command_buffers_[index].reset();
    pipelines_[index].clear();
  }
}

void Executor::setProfiler(Profiler &profiler) noexcept {
  profiler_ = profiler;
}

void Executor::clearProfiler() noexcept { profiler_.reset(); }

auto Executor::commandBuffer() const -> VkCommandBuffer {
  ensureRecording("commandBuffer");
  return command_buffers_[frame_slot_].buffer();
}

auto Executor::framesInFlight() const noexcept -> uint32_t {
  return static_cast<uint32_t>(command_buffers_.size());
}

auto Executor::queueFlags() const noexcept -> VkQueueFlags {
  return device_.queueFamilies()[command_pool_.queueFamily()].queueFlags;
}

void Executor::transitionImage(VkImage image, VkImageSubresourceRange range,
                               VkImageLayout oldLayout,
                               VkImageLayout newLayout) {
  VkImageMemoryBarrier barrier{};
  barrier.image = image;
  barrier.subresourceRange = range;
  barrier.oldLayout = oldLayout;
  barrier.newLayout = newLayout;
  transitionImage(barrier, oldLayout);
}

void Executor::transitionImage(VkImageMemoryBarrier barrier,
                               VkImageLayout previousLayout) {
  ensureRecording("transitionImage");
  if (rendering_active_) {
    VULKGRAPH_EXEC_ERROR("Image layout transitions require ending rendering");
  }
  const auto imageAccess = [this](VkImageLayout layout)
      -> std::pair<VkPipelineStageFlags, VkAccessFlags> {
    const VkPipelineStageFlags depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkPipelineStageFlags shaders = 0;
    if (queueFlags() & VK_QUEUE_GRAPHICS_BIT) {
      shaders |= VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
    }
    if (queueFlags() & VK_QUEUE_COMPUTE_BIT) {
      shaders |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }
    switch (layout) {
    case VK_IMAGE_LAYOUT_UNDEFINED:
      return {VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0};
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
      return {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
      return {depthStages, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
      return {shaders | depthStages,
              VK_ACCESS_SHADER_READ_BIT |
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT};
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
      return {shaders, VK_ACCESS_SHADER_READ_BIT};
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
      return {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT};
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
      return {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
      return {VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0};
    default:
      return {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
              VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    }
  };
  auto [sourceStages, sourceAccess] = imageAccess(previousLayout);
  const auto [destinationStages, destinationAccess] =
      imageAccess(barrier.newLayout);
  if (previousLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) {
    sourceStages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    sourceAccess = 0;
  } else if (previousLayout != VK_IMAGE_LAYOUT_UNDEFINED &&
             (barrier.newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
              barrier.newLayout ==
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)) {
    sourceStages |= destinationStages;
    sourceAccess |= destinationAccess;
  }
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = sourceAccess;
  barrier.dstAccessMask = destinationAccess;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  vkCmdPipelineBarrier(commandBuffer(), sourceStages, destinationStages, 0, 0,
                       nullptr, 0, nullptr, 1, &barrier);
}

void Executor::beginRendering(const VkRenderingInfo &info) {
  ensureRecording("beginRendering");
  if (!(queueFlags() & VK_QUEUE_GRAPHICS_BIT) || rendering_active_ ||
      info.renderArea.extent.width == 0 || info.renderArea.extent.height == 0) {
    VULKGRAPH_EXEC_ERROR(
        "Cannot begin rendering inside a rendering scope or with an "
        "empty render area");
  }
  device_.cmdBeginRendering()(commandBuffer(), &info);
  rendering_active_ = true;
}

void Executor::beginRendering(const pipe::OffscreenTarget &target,
                              VkAttachmentLoadOp loadOp,
                              VkImageAspectFlags aspects) {
  VkRenderingAttachmentInfo color{};
  color.loadOp = loadOp;
  VkImage image = VK_NULL_HANDLE;
  auto outputLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (target.hasColor() && (aspects & VK_IMAGE_ASPECT_COLOR_BIT) != 0) {
    const auto &attachment = target.color();
    color = attachment.renderingInfo(loadOp, {.color = target.colorClear()});
    image = attachment.image();
    outputLayout = attachment.outputLayout();
  }
  std::optional<std::reference_wrapper<const pipe::Attachment>> depthStencil;
  if (target.hasDepthStencil() &&
      (target.depthStencil().aspects() & aspects) != 0) {
    depthStencil = std::cref(target.depthStencil());
  }
  beginTargetRendering(target.extent(), image, outputLayout, color,
                       depthStencil, target.depthClear(), aspects);
}

void Executor::beginRendering(pipe::SwapchainTarget &target,
                              uint32_t swapchainImageIndex) {
  const auto image = target.image(swapchainImageIndex);
  std::optional<std::reference_wrapper<const pipe::Attachment>> depthStencil;
  if (target.hasDepthStencil()) {
    target.resize();
    depthStencil = std::cref(target.depthStencil());
  }
  beginTargetRendering(target.extent(), image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                       target.colorInfo(swapchainImageIndex), depthStencil,
                       target.depthClear());
}

void Executor::beginTargetRendering(
    VkExtent2D extent, VkImage colorImage, VkImageLayout colorOutputLayout,
    const VkRenderingAttachmentInfo &color,
    const std::optional<std::reference_wrapper<const pipe::Attachment>> &depth,
    VkClearDepthStencilValue depthClear, VkImageAspectFlags requestedAspects) {
  ensureRecording("beginRendering");
  if (!(queueFlags() & VK_QUEUE_GRAPHICS_BIT) || rendering_active_ ||
      extent.width == 0 || extent.height == 0 ||
      (colorImage == VK_NULL_HANDLE && !depth)) {
    VULKGRAPH_EXEC_ERROR(
        "Cannot begin rendering without a drawable target or inside "
        "a rendering scope");
  }

  const bool discard = color.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ||
                       color.loadOp == VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  const auto prepare = [&](VkImage image, VkImageAspectFlags aspects,
                           VkImageLayout attachmentLayout,
                           VkImageLayout outputLayout) -> void {
    VkImageMemoryBarrier barrier{};
    barrier.image = image;
    barrier.subresourceRange = {aspects, 0, 1, 0, 1};
    barrier.oldLayout = discard ? VK_IMAGE_LAYOUT_UNDEFINED : outputLayout;
    barrier.newLayout = attachmentLayout;
    transitionImage(barrier, outputLayout);
    if (outputLayout != attachmentLayout) {
      barrier.oldLayout = attachmentLayout;
      barrier.newLayout = outputLayout;
      rendering_end_barriers_.push_back(barrier);
    }
  };

  VkRenderingInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
  info.renderArea.extent = extent;
  info.layerCount = 1;
  if (colorImage != VK_NULL_HANDLE) {
    prepare(colorImage, VK_IMAGE_ASPECT_COLOR_BIT, color.imageLayout,
            colorOutputLayout);
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
  }
  VkRenderingAttachmentInfo depthStencil{};
  if (depth) {
    const auto &attachment = depth->get();
    const auto aspects = attachment.aspects();
    depthStencil =
        attachment.renderingInfo(color.loadOp, {.depthStencil = depthClear});
    prepare(attachment.image(), aspects, depthStencil.imageLayout,
            attachment.outputLayout());
    if ((aspects & requestedAspects & VK_IMAGE_ASPECT_DEPTH_BIT) != 0) {
      info.pDepthAttachment = &depthStencil;
    }
    if ((aspects & requestedAspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0) {
      info.pStencilAttachment = &depthStencil;
    }
  }
  beginRendering(info);
  setViewportAndScissor(extent);
}

void Executor::endRendering() {
  ensureRecording("endRendering");
  if (!rendering_active_) {
    VULKGRAPH_EXEC_ERROR(
        "Executor::endRendering called outside a rendering scope");
  }
  device_.cmdEndRendering()(commandBuffer());
  rendering_active_ = false;
  for (const auto &barrier : rendering_end_barriers_) {
    transitionImage(barrier, barrier.oldLayout);
  }
  rendering_end_barriers_.clear();
}

void Executor::barrier(VkPipelineStageFlags sourceStage,
                       VkAccessFlags sourceAccess,
                       VkPipelineStageFlags destinationStage,
                       VkAccessFlags destinationAccess) {
  ensureRecording("barrier");
  if (rendering_active_) {
    VULKGRAPH_EXEC_ERROR("Executor::barrier requires ending rendering");
  }
  if (sourceStage == 0 || destinationStage == 0) {
    VULKGRAPH_EXEC_ERROR("Barrier requires nonzero pipeline stages");
  }
  VkMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
  barrier.srcAccessMask = sourceAccess;
  barrier.dstAccessMask = destinationAccess;
  vkCmdPipelineBarrier(commandBuffer(), sourceStage, destinationStage, 0, 1,
                       &barrier, 0, nullptr, 0, nullptr);
}

void Executor::barrier(const res::BufferSlice &slice,
                       VkPipelineStageFlags sourceStage,
                       VkAccessFlags sourceAccess,
                       VkPipelineStageFlags destinationStage,
                       VkAccessFlags destinationAccess) {
  ensureRecording("barrier");
  if (rendering_active_) {
    VULKGRAPH_EXEC_ERROR("Executor::barrier requires ending rendering");
  }
  if (!slice.valid() || sourceStage == 0 || destinationStage == 0) {
    VULKGRAPH_EXEC_ERROR(
        "Buffer barrier requires a valid range and nonzero stages");
  }
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = sourceAccess;
  barrier.dstAccessMask = destinationAccess;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = slice.buffer();
  barrier.offset = slice.offset();
  barrier.size = slice.size();
  vkCmdPipelineBarrier(commandBuffer(), sourceStage, destinationStage, 0, 0,
                       nullptr, 1, &barrier, 0, nullptr);
}

void Executor::bindPipeline(VkPipelineBindPoint point, VkPipeline pipeline,
                            VkPipelineLayout layout,
                            std::shared_ptr<const void> version) {
  const auto commands = commandBuffer();
  const bool compute = point == VK_PIPELINE_BIND_POINT_COMPUTE;
  if ((queueFlags() &
       (compute ? VK_QUEUE_COMPUTE_BIT : VK_QUEUE_GRAPHICS_BIT)) == 0) {
    VULKGRAPH_EXEC_ERROR(
        "Pipeline bind point is unsupported by the executor queue");
  }
  if (pipeline == VK_NULL_HANDLE || layout == VK_NULL_HANDLE || !version) {
    VULKGRAPH_EXEC_ERROR("Cannot bind an invalid pipeline");
  }

  auto &pipelines = pipelines_[frame_slot_];
  if (std::find(pipelines.begin(), pipelines.end(), version) ==
      pipelines.end()) {
    pipelines.push_back(std::move(version));
  }
  vkCmdBindPipeline(commands, point, pipeline);
}

void Executor::bindPipeline(const pipe::GraphicsPipeline &pipeline) {
  auto version = pipeline.version();
  bindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.pipeline(),
               pipeline.layout(), version);
  graphics_pipeline_ = std::move(version);
}

void Executor::bindPipeline(const pipe::ComputePipeline &pipeline) {
  bindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.pipeline(),
               pipeline.layout(), pipeline.version());
}

void Executor::dispatch(uint32_t groupCountX, uint32_t groupCountY,
                        uint32_t groupCountZ) {
  if ((queueFlags() & VK_QUEUE_COMPUTE_BIT) == 0 || rendering_active_) {
    VULKGRAPH_EXEC_ERROR(
        "Dispatch requires compute support outside dynamic rendering");
  }
  const auto &limits = device_.properties().limits;
  if (groupCountX == 0 || groupCountX > limits.maxComputeWorkGroupCount[0] ||
      groupCountY == 0 || groupCountY > limits.maxComputeWorkGroupCount[1] ||
      groupCountZ == 0 || groupCountZ > limits.maxComputeWorkGroupCount[2]) {
    VULKGRAPH_EXEC_ERROR("Invalid dispatch size: {}x{}x{}", groupCountX,
                         groupCountY, groupCountZ);
  }
  vkCmdDispatch(commandBuffer(), groupCountX, groupCountY, groupCountZ);
}

void Executor::setViewportAndScissor(VkExtent2D extent) {
  ensureRecording("setViewportAndScissor");

  VkViewport viewport{};
  viewport.x = 0.0f;
  viewport.y = 0.0f;
  viewport.width = static_cast<float>(extent.width);
  viewport.height = static_cast<float>(extent.height);
  viewport.minDepth = 0.0f;
  viewport.maxDepth = 1.0f;

  vkCmdSetViewport(commandBuffer(), 0, 1, &viewport);

  VkRect2D scissor{};
  scissor.offset = {0, 0};
  scissor.extent = extent;

  vkCmdSetScissor(commandBuffer(), 0, 1, &scissor);
}

void Executor::bindVertices(const scene::Mesh &mesh) {
  ensureRecording("bindVertices");
  if (!graphics_pipeline_) {
    VULKGRAPH_EXEC_ERROR(
        "Bind a graphics pipeline before binding mesh vertices");
  }

  const auto &bindings = graphics_pipeline_->vertexBindings();
  if (bindings.empty()) {
    return;
  }
  if (bindings.size() != 1 ||
      bindings.front().inputRate != VK_VERTEX_INPUT_RATE_VERTEX) {
    VULKGRAPH_EXEC_ERROR(
        "Bind separate vertex and instance streams explicitly");
  }

  const auto &binding = bindings.front();
  const auto &vertices = mesh.vertexBuffer();
  if (vertices.stride() != binding.stride) {
    VULKGRAPH_EXEC_ERROR("Mesh vertex stride does not match the pipeline");
  }

  bindVertexBuffer(binding.binding, vertices);
}

void Executor::bindVertexBuffer(uint32_t vertexBinding,
                                const scene::VertexBuffer &buffer,
                                VkDeviceSize offset) {
  ensureRecording("bindVertexBuffer");
  if (vertexBinding >= device_.properties().limits.maxVertexInputBindings ||
      buffer.buffer() == VK_NULL_HANDLE || buffer.vertexCount() == 0 ||
      buffer.stride() == 0 ||
      offset / buffer.stride() >= buffer.vertexCount()) {
    VULKGRAPH_EXEC_ERROR("Invalid vertex buffer binding {} or offset {}",
                         vertexBinding, offset);
  }
  const auto handle = buffer.buffer();
  vkCmdBindVertexBuffers(commandBuffer(), vertexBinding, 1, &handle, &offset);
}

void Executor::draw(uint32_t vertexCount, uint32_t instanceCount,
                    uint32_t firstVertex, uint32_t firstInstance) {
  ensureRecording("draw");
  if (!rendering_active_) {
    VULKGRAPH_EXEC_ERROR("Executor::draw requires an active rendering scope");
  }
  vkCmdDraw(commandBuffer(), vertexCount, instanceCount, firstVertex,
            firstInstance);
}

void Executor::drawIndexed(const scene::IndexBuffer &indexBuffer,
                           uint32_t instanceCount, uint32_t firstInstance) {
  drawIndexed(indexBuffer, 0,
              static_cast<uint32_t>(indexBuffer.indices().size()),
              instanceCount, firstInstance);
}

void Executor::drawIndexed(const scene::IndexBuffer &indexBuffer,
                           uint32_t firstIndex, uint32_t indexCount,
                           uint32_t instanceCount, uint32_t firstInstance) {
  ensureRecording("drawIndexed");
  if (!rendering_active_) {
    VULKGRAPH_EXEC_ERROR(
        "Executor::drawIndexed requires an active rendering scope");
  }

  if (instanceCount == 0 || indexCount == 0) {
    return;
  }

  const auto count = indexBuffer.indices().size();
  if (indexBuffer.buffer() == VK_NULL_HANDLE || firstIndex > count ||
      indexCount > count - firstIndex) {
    VULKGRAPH_EXEC_ERROR("Invalid index buffer or index count");
  }
  vkCmdBindIndexBuffer(commandBuffer(), indexBuffer.buffer(), 0,
                       indexBuffer.indexType());
  vkCmdDrawIndexed(commandBuffer(), indexCount, instanceCount, firstIndex, 0,
                   firstInstance);
}

void Executor::drawIndices(const scene::Mesh &mesh, uint32_t instanceCount,
                           uint32_t firstInstance) {
  const auto &indices = mesh.indexBuffer();
  if (!indices.indices().empty() &&
      indices.maxIndex() >= mesh.vertexBuffer().vertexCount()) {
    VULKGRAPH_EXEC_ERROR("Mesh index exceeds its vertex count");
  }

  bindVertices(mesh);
  drawIndexed(indices, instanceCount, firstInstance);
}

void Executor::ensureRecording(std::string_view op) const {
  if (!recording_) {
    VULKGRAPH_EXEC_ERROR("Executor::{} requires an active command buffer", op);
  }
}

} // namespace vulkgraph::exec
