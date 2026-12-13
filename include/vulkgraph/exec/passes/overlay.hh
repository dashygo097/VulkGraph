#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

struct OverlayPassDesc {
  std::vector<pipe::DescriptorSetDesc> descriptorLayouts{};
  pipe::GraphicsPipelineDesc pipeline{};

  auto layout(uint32_t setIndex) -> pipe::DescriptorSetDesc & {
    if (setIndex >= descriptorLayouts.size()) {
      descriptorLayouts.resize(static_cast<size_t>(setIndex) + 1);
    }
    return descriptorLayouts[setIndex];
  }

  auto uniform(uint32_t setIndex, uint32_t binding,
               VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT)
      -> OverlayPassDesc & {
    layout(setIndex).uniform(binding, stages);
    return *this;
  }

  auto texture(uint32_t setIndex, uint32_t binding,
               VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT)
      -> OverlayPassDesc & {
    layout(setIndex).texture(binding, stages);
    return *this;
  }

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
                          public DescriptorSetsCapability {
public:
  explicit OverlayPass(std::string name, Executor &executor,
                       const core::Device &device,
                       const core::CommandPool &commandPool,
                       const Pass &source);
  ~OverlayPass() override;

  OverlayPass(const OverlayPass &) = delete;
  auto operator=(const OverlayPass &) -> OverlayPass & = delete;

  void update(const OverlayPassDesc &desc);

  auto mesh(const scene::IMesh &mesh, uint32_t instances = 1,
            uint32_t firstInstance = 0) -> OverlayPass &;
  void clearMesh();

  void visible(bool value) noexcept { visible_ = value; }
  [[nodiscard]] auto visible() const noexcept -> bool { return visible_; }

  [[nodiscard]] auto target(uint32_t frameIndex) const
      -> const pipe::OffscreenTarget & override;

  [[nodiscard]] auto descriptorSets(uint32_t frame)
      -> std::vector<pipe::DescriptorSet> & override {
    return descriptor_sets_.at(frame);
  }

  [[nodiscard]] auto pipeline() noexcept
      -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> override;
  [[nodiscard]] auto pipeline() const noexcept -> std::optional<
      std::reference_wrapper<const pipe::GraphicsPipeline>> override;

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void create() override;
  void destroy() noexcept override;
  void record() override;

  // dependencies
  Executor &executor_;
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  const Pass &source_;

  // components
  pipe::DescriptorPool descriptor_pool_;
  std::vector<std::vector<pipe::DescriptorSet>> descriptor_sets_{};
  pipe::GraphicsPipeline pipeline_;
  OverlayPassDesc desc_{};
  std::optional<std::reference_wrapper<const scene::IMesh>> mesh_{};
  std::unique_ptr<scene::IndexBuffer> line_indices_;
  uint32_t instances_{1};
  uint32_t first_instance_{0};
  bool visible_{true};

  void validate(const OverlayPassDesc &desc) const;
  [[nodiscard]] auto validateTargets() const -> VkFormat;
  [[nodiscard]] auto createIndices(const scene::IndexBuffer &triangles) const
      -> std::unique_ptr<scene::IndexBuffer>;
};

} // namespace vulkgraph::exec
