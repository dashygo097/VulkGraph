#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <functional>
#include <memory>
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
                             public RenderTargetCapability,
                             public DescriptorCapability {
public:
  explicit FullscreenPass(std::string name, Executor &executor,
                          const core::Device &device,
                          pipe::PipelineCache &pipelineCache);
  ~FullscreenPass() override;

  FullscreenPass(const FullscreenPass &) = delete;
  auto operator=(const FullscreenPass &) -> FullscreenPass & = delete;

  void update(const FullscreenPassDesc &desc);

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
  void resize(VkExtent2D framebuffer) override;

  // dependencies
  Executor &executor_;
  const core::Device &device_;

  // components
  pipe::GraphicsPipeline pipeline_;
  FullscreenPassDesc desc_{};
  std::unique_ptr<pipe::OffscreenTarget> target_{};

  // helpers
  void validate(const FullscreenPassDesc &desc) const;
};

} // namespace vulkgraph::exec
