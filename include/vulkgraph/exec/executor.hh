#pragma once

#include "vulkgraph/core/command/buffer.hh"
#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/attachment.hh"
#include "vulkgraph/pipe/compute_pipeline.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/vertex_buffer.hh"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace vulkgraph::scene {
class Mesh;
}

namespace vulkgraph::exec {

class Executor {
public:
  explicit Executor(const core::Device &device,
                    const core::CommandPool &commandPool,
                    uint32_t framesInFlight = 1);
  ~Executor();

  Executor(const Executor &) = delete;
  auto operator=(const Executor &) -> Executor & = delete;

  void beginRecording();
  void submit(const VkSubmitInfo &synchronization = {});
  void wait();
  void waitForFrame();
  void waitForPendingSubmissions() noexcept;
  void submitAndWait(const VkSubmitInfo &synchronization = {});

  void beginRendering(const VkRenderingInfo &info);
  void beginRendering(const pipe::OffscreenTarget &target,
                      VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                      VkImageAspectFlags aspects = VK_IMAGE_ASPECT_COLOR_BIT |
                                                   VK_IMAGE_ASPECT_DEPTH_BIT |
                                                   VK_IMAGE_ASPECT_STENCIL_BIT);
  void beginRendering(pipe::SwapchainTarget &target,
                      uint32_t swapchainImageIndex);
  void endRendering();
  void setViewportAndScissor(VkExtent2D extent);

  void bindPipeline(const pipe::GraphicsPipeline &pipeline);
  void bindPipeline(const pipe::ComputePipeline &pipeline);

  void bindVertices(const scene::Mesh &mesh);
  void bindVertexBuffer(uint32_t vertexBinding,
                        const scene::VertexBuffer &buffer,
                        VkDeviceSize offset = 0);
  void draw(uint32_t vertexCount, uint32_t instanceCount = 1,
            uint32_t firstVertex = 0, uint32_t firstInstance = 0);
  void drawIndexed(const scene::IndexBuffer &indexBuffer,
                   uint32_t instanceCount = 1, uint32_t firstInstance = 0);
  void drawIndexed(const scene::IndexBuffer &indexBuffer, uint32_t firstIndex,
                   uint32_t indexCount, uint32_t instanceCount,
                   uint32_t firstInstance = 0);
  void drawIndices(const scene::Mesh &mesh, uint32_t instanceCount = 1,
                   uint32_t firstInstance = 0);
  void dispatch(uint32_t groupCountX, uint32_t groupCountY,
                uint32_t groupCountZ);

  void transitionImage(VkImage image, VkImageSubresourceRange range,
                       VkImageLayout oldLayout, VkImageLayout newLayout);
  void barrier(VkPipelineStageFlags sourceStage, VkAccessFlags sourceAccess,
               VkPipelineStageFlags destinationStage,
               VkAccessFlags destinationAccess);
  void barrier(const res::BufferSlice &slice, VkPipelineStageFlags sourceStage,
               VkAccessFlags sourceAccess,
               VkPipelineStageFlags destinationStage,
               VkAccessFlags destinationAccess);

  void setProfiler(Profiler &profiler) noexcept;
  void clearProfiler() noexcept;

  [[nodiscard]] auto frameSlot() const noexcept -> uint32_t {
    return frame_slot_;
  }
  [[nodiscard]] auto framesInFlight() const noexcept -> uint32_t;
  [[nodiscard]] auto commandBuffer() const -> VkCommandBuffer;

  // FIXME: beyond responsibility boundry
  [[nodiscard]] auto device() const noexcept -> const core::Device & {
    return device_;
  }

  [[nodiscard]] auto commandPool() const noexcept -> const core::CommandPool & {
    return command_pool_;
  }

  [[nodiscard]] auto queueFlags() const noexcept -> VkQueueFlags;
  [[nodiscard]] auto profiler() const noexcept
      -> std::optional<std::reference_wrapper<Profiler>> {
    return profiler_;
  }

private:
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  std::optional<std::reference_wrapper<Profiler>> profiler_{};
  std::vector<std::vector<std::shared_ptr<const void>>> pipelines_{};
  std::shared_ptr<const pipe::GraphicsPipeline::Version> graphics_pipeline_{};
  std::vector<core::CommandBuffer> command_buffers_{};
  std::vector<VkImageMemoryBarrier> rendering_end_barriers_{};

  uint32_t frame_slot_{0};
  bool recording_{false};
  bool rendering_active_{false};

  void ensureRecording(std::string_view op) const;
  void bindPipeline(VkPipelineBindPoint point, VkPipeline pipeline,
                    VkPipelineLayout layout,
                    std::shared_ptr<const void> version);
  void transitionImage(VkImageMemoryBarrier barrier,
                       VkImageLayout previousLayout);
  void beginTargetRendering(
      VkExtent2D extent, VkImage colorImage, VkImageLayout colorOutputLayout,
      const VkRenderingAttachmentInfo &color,
      const std::optional<std::reference_wrapper<const pipe::Attachment>>
          &depth,
      VkClearDepthStencilValue depthClear,
      VkImageAspectFlags aspects = VK_IMAGE_ASPECT_DEPTH_BIT |
                                   VK_IMAGE_ASPECT_STENCIL_BIT);
};

} // namespace vulkgraph::exec
