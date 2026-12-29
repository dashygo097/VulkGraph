#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace vulkgraph::exec {

struct OverlayPassDesc {
  pipe::GraphicsPipelineDesc pipeline{};

  [[nodiscard]] static auto wireframe(pipe::GraphicsPipelineDesc pipelineDesc)
      -> OverlayPassDesc {
    pipelineDesc.name += "-wireframe";
    pipelineDesc.inputAssembly.lines();
    pipelineDesc.rasterization = pipe::GraphicsRasterizationDesc::noCull();
    pipelineDesc.depthStencil = pipe::GraphicsDepthStencilDesc::readOnly();
    pipelineDesc.colorBlend.opaque().disableLogic();

    return {.pipeline = std::move(pipelineDesc)};
  }
};

class OverlayPass final : public Pass,
                          public GraphicsPipelineCapability,
                          public RenderTargetCapability,
                          public DescriptorCapability {
public:
  explicit OverlayPass(std::string name, Executor &executor,
                       const core::Device &device,
                       pipe::PipelineCache &pipelineCache,
                       const core::CommandPool &commandPool,
                       const Pass &source);
  ~OverlayPass() override;

  OverlayPass(const OverlayPass &) = delete;
  auto operator=(const OverlayPass &) -> OverlayPass & = delete;

  void update(const OverlayPassDesc &desc);
  auto mesh(const scene::Mesh &mesh, uint32_t instances = 1,
            uint32_t firstInstance = 0) -> OverlayPass &;
  void clear();

  void visible(bool value) noexcept { visible_ = value; }
  [[nodiscard]] auto visible() const noexcept -> bool { return visible_; }

  [[nodiscard]] auto target(uint32_t frameIndex) const
      -> const pipe::OffscreenTarget & override;

  [[nodiscard]] auto pipeline() noexcept
      -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> override;
  [[nodiscard]] auto pipeline() const noexcept -> std::optional<
      std::reference_wrapper<const pipe::GraphicsPipeline>> override;

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onCreate() override;
  void onDestroy() noexcept override;
  void record() override;

  // dependencies
  Executor &executor_;
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  const Pass &source_;

  // components
  pipe::GraphicsPipeline pipeline_;
  OverlayPassDesc desc_{};
  std::optional<std::reference_wrapper<const scene::Mesh>> mesh_{};
  std::unique_ptr<scene::IndexBuffer> line_indices_;
  uint64_t mesh_revision_{0};
  uint32_t instances_{1};
  uint32_t first_instance_{0};
  bool visible_{true};

  void validate(const OverlayPassDesc &desc) const;
  [[nodiscard]] auto validateTargets() const -> VkFormat;
  [[nodiscard]] auto createIndices(const scene::IndexBuffer &triangles) const
      -> std::unique_ptr<scene::IndexBuffer>;
};

} // namespace vulkgraph::exec
