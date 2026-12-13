#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

struct FullscreenPassDesc {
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
               VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT)
      -> FullscreenPassDesc & {
    layout(setIndex).uniform(binding, stages);
    return *this;
  }

  auto texture(uint32_t setIndex, uint32_t binding,
               VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT)
      -> FullscreenPassDesc & {
    layout(setIndex).texture(binding, stages);
    return *this;
  }

  auto clearColor(float r, float g, float b, float a) -> FullscreenPassDesc & {
    target.colorClear = {{r, g, b, a}};
    return *this;
  }

  auto clearDepth(float depthValue = 1.0f, uint32_t stencil = 0)
      -> FullscreenPassDesc & {
    target.depthClear = {depthValue, stencil};
    return *this;
  }

  [[nodiscard]] static auto offscreen(uint32_t width, uint32_t height,
                                      VkFormat format) -> FullscreenPassDesc {
    FullscreenPassDesc desc{};
    desc.target = pipe::OffscreenTargetDesc::colorOnly({width, height}, format);
    desc.pipeline = pipe::GraphicsPipelineDesc::fullscreen("fullscreen");
    return desc;
  }

  [[nodiscard]] static auto offscreen(VkExtent2D extent2D, VkFormat format)
      -> FullscreenPassDesc {
    return FullscreenPassDesc::offscreen(extent2D.width, extent2D.height,
                                         format);
  }

  [[nodiscard]] static auto offscreen(VkFormat format,
                                      uint32_t framebufferDivisor = 1)
      -> FullscreenPassDesc {
    auto desc = offscreen(VkExtent2D{}, format);
    desc.target.framebufferDivisor = framebufferDivisor;
    return desc;
  }

  [[nodiscard]] static auto sampledOffscreen(uint32_t width, uint32_t height,
                                             VkFormat format)
      -> FullscreenPassDesc {
    FullscreenPassDesc desc{};
    desc.target =
        pipe::OffscreenTargetDesc::sampledColorOnly({width, height}, format);
    desc.pipeline = pipe::GraphicsPipelineDesc::fullscreen("fullscreen");
    return desc;
  }

  [[nodiscard]] static auto sampledOffscreen(VkExtent2D extent2D,
                                             VkFormat format)
      -> FullscreenPassDesc {
    return FullscreenPassDesc::sampledOffscreen(extent2D.width, extent2D.height,
                                                format);
  }

  [[nodiscard]] static auto sampledOffscreen(VkFormat format,
                                             uint32_t framebufferDivisor = 1)
      -> FullscreenPassDesc {
    auto desc = sampledOffscreen(VkExtent2D{}, format);
    desc.target.framebufferDivisor = framebufferDivisor;
    return desc;
  }

  [[nodiscard]] static auto postProcess(std::string pipelineName,
                                        uint32_t width, uint32_t height,
                                        VkFormat format) -> FullscreenPassDesc {
    FullscreenPassDesc desc{};
    desc.target =
        pipe::OffscreenTargetDesc::sampledColorOnly({width, height}, format);
    desc.pipeline =
        pipe::GraphicsPipelineDesc::fullscreen(std::move(pipelineName));
    desc.clearColor(0.0F, 0.0F, 0.0F, 1.0F);
    return desc;
  }

  [[nodiscard]] static auto postProcess(std::string pipelineName,
                                        VkExtent2D extent2D, VkFormat format)
      -> FullscreenPassDesc {
    return FullscreenPassDesc::postProcess(pipelineName, extent2D.width,
                                           extent2D.height, format);
  }

  [[nodiscard]] static auto postProcess(std::string pipelineName,
                                        VkFormat format,
                                        uint32_t framebufferDivisor = 1)
      -> FullscreenPassDesc {
    auto desc = postProcess(std::move(pipelineName), VkExtent2D{}, format);
    desc.target.framebufferDivisor = framebufferDivisor;
    return desc;
  }
};

class FullscreenPass final : public Pass,
                             public GraphicsPipelineCapability,
                             public RenderTargetCapability,
                             public DescriptorSetsCapability {
public:
  explicit FullscreenPass(std::string name, Executor &executor,
                          const core::Device &device);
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
  FullscreenPassDesc desc_{};
  std::unique_ptr<pipe::OffscreenTarget> target_{};

  // helpers
  void validate(const FullscreenPassDesc &desc) const;
};

} // namespace vulkgraph::exec
