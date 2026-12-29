#include "vulkgraph/exec/passes/present.hh"
#include "shaders/present.frag.hh"
#include "shaders/present.vert.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"
#include <utility>

namespace vulkgraph::exec {

PresentPass::PresentPass(std::string name, Executor &executor,
                         const core::Device &device,
                         pipe::PipelineCache &pipelineCache,
                         const Presentation &presentation)
    : Pass(std::move(name)), DescriptorCapability(device), executor_(executor),
      presentation_(presentation), target_(device, presentation.swapchain()),
      pipeline_(device, layout_, pipelineCache) {}

PresentPass::~PresentPass() { destroy(); }

void PresentPass::update(const PresentPassDesc &desc) {
  ensureConfigurable();
  if (pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "PresentPass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }

  auto pipeline = pipe::GraphicsPipelineDesc::fullscreen("present");
  pipeline.rendering(target_.format());
  pipeline
      .vertexShader(res::ShaderModuleDesc::vertexGlslSource(
          shaders::present_vert, "present.vert"))
      .fragmentShader(res::ShaderModuleDesc::fragmentGlslSource(
          shaders::present_frag, "present.frag"));
  pipeline_.update(pipeline);
  resetDescriptors();
  for (const auto &module : pipeline_.shaderModules()) {
    reflectDescriptors(*module->reflection());
  }
  allocateDescriptors(executor_.framesInFlight());
  pipeline_.create();
  desc_ = desc;
}

void PresentPass::onCreate() {
  createDescriptors();
  target_.update({.colorClear = desc_.colorClear});
  if (pipeline_.colorFormats().front() != target_.format()) {
    auto pipeline = pipe::GraphicsPipelineDesc::fullscreen("present");
    pipeline.rendering(target_.format()).shadersList(pipeline_.shaders());
    pipeline_.update(pipeline);
    pipeline_.create();
  } else if (!pipeline_.valid()) {
    pipeline_.create();
  }
}

void PresentPass::onDestroy() noexcept {
  pipeline_.destroy();
  destroyDescriptors();
  target_.destroy();
}

void PresentPass::resize(VkExtent2D) {
  if (pipeline_.colorFormats().front() != target_.format()) {
    onCreate();
  }
}

void PresentPass::record() {
  if (!pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR("PresentPass recorded before create");
  }

  const auto frame = executor_.frameSlot();
  flushDescriptors(frame);
  executor_.beginRendering(target_, presentation_.imageIndex());
  executor_.bindPipeline(pipeline_, layout_);

  const auto handle = descriptorSets(frame).front().set();
  vkCmdBindDescriptorSets(executor_.commandBuffer(),
                          VK_PIPELINE_BIND_POINT_GRAPHICS, layout_.layout(), 0,
                          1, &handle, 0, nullptr);
  executor_.draw(3);
  executor_.endRendering();
}

} // namespace vulkgraph::exec
