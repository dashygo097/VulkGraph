#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/geometry/vertex_input.hh"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace vulkgraph::scene {
class Scene;
}

namespace vulkgraph::exec {

struct RasterPassDesc {
  pipe::OffscreenTargetDesc target{};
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
      -> RasterPassDesc & {
    layout(setIndex).uniform(binding, stages);
    return *this;
  }

  auto texture(uint32_t setIndex, uint32_t binding,
               VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT)
      -> RasterPassDesc & {
    layout(setIndex).texture(binding, stages);
    return *this;
  }

  auto clearColor(float r, float g, float b, float a) -> RasterPassDesc & {
    target.colorClear = {{r, g, b, a}};
    return *this;
  }

  auto clearDepth(float depthValue = 1.0f, uint32_t stencil = 0)
      -> RasterPassDesc & {
    target.depthClear = {depthValue, stencil};
    return *this;
  }

  [[nodiscard]] static auto offscreen(std::string pipelineName,
                                      VkExtent2D extent, VkFormat colorFormat,
                                      scene::VertexInputDesc vertexInput)
      -> RasterPassDesc {
    RasterPassDesc desc{};
    desc.target =
        pipe::OffscreenTargetDesc::sampledColorOnly(extent, colorFormat);
    desc.pipeline = pipe::GraphicsPipelineDesc::mesh(
        std::move(pipelineName), std::move(vertexInput.bindings),
        std::move(vertexInput.attributes));
    desc.pipeline.disableDepth();
    return desc;
  }

  [[nodiscard]] static auto offscreen(std::string pipelineName, uint32_t width,
                                      uint32_t height, VkFormat colorFormat,
                                      VkFormat depthFormat,
                                      scene::VertexInputDesc vertexInputDesc)
      -> RasterPassDesc {
    RasterPassDesc desc{};
    desc.target = pipe::OffscreenTargetDesc::sampledColorDepth(
        {width, height}, colorFormat, depthFormat);
    desc.pipeline = pipe::GraphicsPipelineDesc::mesh(
        std::move(pipelineName), std::move(vertexInputDesc.bindings),
        std::move(vertexInputDesc.attributes));
    return desc;
  }

  [[nodiscard]] static auto
  offscreen(std::string pipelineName, VkExtent2D extent2D, VkFormat colorFormat,
            VkFormat depthFormat, scene::VertexInputDesc vertexInputDesc)
      -> RasterPassDesc {
    return RasterPassDesc::offscreen(std::move(pipelineName), extent2D.width,
                                     extent2D.height, colorFormat, depthFormat,
                                     std::move(vertexInputDesc));
  }

  [[nodiscard]] static auto offscreen(std::string pipelineName,
                                      VkFormat colorFormat,
                                      scene::VertexInputDesc vertexInput)
      -> RasterPassDesc {
    auto desc = offscreen(std::move(pipelineName), VkExtent2D{}, colorFormat,
                          std::move(vertexInput));
    desc.target.framebufferDivisor = 1;
    return desc;
  }

  [[nodiscard]] static auto
  offscreen(std::string pipelineName, VkFormat colorFormat,
            VkFormat depthFormat, scene::VertexInputDesc vertexInput)
      -> RasterPassDesc {
    auto desc = offscreen(std::move(pipelineName), VkExtent2D{}, colorFormat,
                          depthFormat, std::move(vertexInput));
    desc.target.framebufferDivisor = 1;
    return desc;
  }

  [[nodiscard]] static auto
  shadowMap(std::string pipelineName, uint32_t width, uint32_t height,
            VkFormat depthFormat, scene::VertexInputDesc vertexInputDesc,
            float depthBiasConstant = 1.25F, float depthBiasSlope = 1.75F,
            VkCullModeFlags shadowCullMode = VK_CULL_MODE_BACK_BIT,
            VkCompareOp compareOp = VK_COMPARE_OP_LESS) -> RasterPassDesc {
    RasterPassDesc desc{};
    desc.target =
        pipe::OffscreenTargetDesc::shadowMap({width, height}, depthFormat);
    desc.pipeline = pipe::GraphicsPipelineDesc::shadowMap(
        std::move(pipelineName), std::move(vertexInputDesc.bindings),
        std::move(vertexInputDesc.attributes), depthBiasConstant,
        depthBiasSlope, shadowCullMode, compareOp);
    desc.clearDepth();
    return desc;
  }

  [[nodiscard]] static auto
  shadowMap(std::string pipelineName, VkExtent2D extent2D, VkFormat depthFormat,
            scene::VertexInputDesc vertexInputDesc,
            float depthBiasConstant = 1.25F, float depthBiasSlope = 1.75F,
            VkCullModeFlags shadowCullMode = VK_CULL_MODE_BACK_BIT,
            VkCompareOp compareOp = VK_COMPARE_OP_LESS) -> RasterPassDesc {
    return RasterPassDesc::shadowMap(
        std::move(pipelineName), extent2D.width, extent2D.height, depthFormat,
        std::move(vertexInputDesc), depthBiasConstant, depthBiasSlope,
        shadowCullMode, compareOp);
  }
};

class RasterPass final : public Pass,
                         public GraphicsPipelineCapability,
                         public RenderTargetCapability,
                         public DescriptorSetsCapability {
public:
  explicit RasterPass(std::string name, Executor &executor,
                      const core::Device &device);
  ~RasterPass() override;

  RasterPass(const RasterPass &) = delete;
  auto operator=(const RasterPass &) -> RasterPass & = delete;

  void update(const RasterPassDesc &desc);
  auto mesh(const scene::Mesh &mesh, uint32_t instanceCount = 1,
            uint32_t firstInstance = 0) -> RasterPass &;
  auto scene(const scene::Scene &scene) noexcept -> RasterPass &;
  void clear() noexcept;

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

  void create() override;
  void destroy() noexcept override;
  void record() override;
  void resize(VkExtent2D framebuffer) override;

  // dependencies
  Executor &executor_;
  const core::Device &device_;

  // components
  pipe::DescriptorPool descriptor_pool_;
  pipe::GraphicsPipeline pipeline_;
  RasterPassDesc desc_{};
  std::unique_ptr<pipe::OffscreenTarget> target_{};
  std::vector<
      std::tuple<std::reference_wrapper<const scene::Mesh>, uint32_t, uint32_t>>
      meshes_{};
  std::optional<std::reference_wrapper<const scene::Scene>> scene_{};

  // helpers
  void validate(const RasterPassDesc &desc) const;
};

} // namespace vulkgraph::exec
