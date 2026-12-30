#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/render_target.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <optional>
#include <string>
#include <utility>

namespace vulkgraph::exec {

struct FullscreenPassDesc {
  pipe::OffscreenTargetDesc target{};
  pipe::GraphicsPipelineDesc pipeline{};

  auto clearColor(float r, float g, float b, float a) -> FullscreenPassDesc & {
    target.colorClear = {{r, g, b, a}};
    return *this;
  }

  auto clearDepth(float depthValue = 1.0f, uint32_t stencil = 0)
      -> FullscreenPassDesc & {
    target.depthClear = {depthValue, stencil};
    return *this;
  }

  [[nodiscard]] static auto postProcess(std::string pipelineName,
                                        VkFormat format,
                                        uint32_t framebufferDivisor = 1)
      -> FullscreenPassDesc {
    FullscreenPassDesc desc{};
    desc.target = pipe::OffscreenTargetDesc::sampledColorOnly({}, format);
    desc.target.framebufferDivisor = framebufferDivisor;
    desc.pipeline =
        pipe::GraphicsPipelineDesc::fullscreen(std::move(pipelineName));
    desc.clearColor(0.0F, 0.0F, 0.0F, 1.0F);
    return desc;
  }
};

class FullscreenPass final : public Pass,
                             public GraphicsPipelineCapability,
                             public RenderTargetCapability {
public:
  explicit FullscreenPass(std::string name, const core::Device &device,
                          pipe::PipelineCache &pipelineCache);
  ~FullscreenPass() override = default;

  FullscreenPass(const FullscreenPass &) = delete;
  auto operator=(const FullscreenPass &) -> FullscreenPass & = delete;

  void update(const FullscreenPassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_GRAPHICS_BIT;
  }

  void onRecord(VkCommandBuffer commands) override;

  // components
  pipe::GraphicsPipelineDesc pipeline_desc_{};
  pipe::OffscreenTargetDesc target_desc_{};

  // helpers
  void validate(const FullscreenPassDesc &desc) const;
};

} // namespace vulkgraph::exec
