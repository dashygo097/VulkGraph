#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/render_target.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/scene/geometry/vertex_input.hh"
#include "vulkgraph/scene/scene.hh"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

struct RasterPassDesc {
  pipe::OffscreenTargetDesc target{};
  pipe::GraphicsPipelineDesc pipeline{};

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
                         public RenderTargetCapability {
public:
  explicit RasterPass(std::string name, const core::Device &device,
                      pipe::PipelineCache &pipelineCache,
                      const scene::Scene &scene, Executor &executor);
  ~RasterPass() override;

  RasterPass(const RasterPass &) = delete;
  auto operator=(const RasterPass &) -> RasterPass & = delete;

  void update(const RasterPassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onCreate() override;
  void onDestroy() noexcept override;
  void record() override;
  void resize(VkExtent2D framebuffer) override;

  // dependencies
  const core::Device &device_;
  const scene::Scene &scene_;
  Executor &executor_;

  // components
  RasterPassDesc desc_{};

  // helpers
  void validate(const RasterPassDesc &desc) const;
};

} // namespace vulkgraph::exec
