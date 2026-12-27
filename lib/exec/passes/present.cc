#include "vulkgraph/exec/passes/present.hh"
#include "shaders/present.frag.hh"
#include "shaders/present.vert.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"
#include <utility>

namespace vulkgraph::exec {

PresentPass::PresentPass(std::string name, Executor &executor,
                         const core::Device &device,
                         const Presentation &presentation)
    : Pass(std::move(name)), executor_(executor), presentation_(presentation),
      target_(device, presentation.swapchain()), descriptor_pool_(device),
      pipeline_(device) {}

PresentPass::~PresentPass() { destroy(); }

void PresentPass::update(const PresentPassDesc &desc) {
  ensureConfigurable();
  if (pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "PresentPass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }

  pipe::DescriptorSetDesc layout;
  layout.texture(0, VK_SHADER_STAGE_FRAGMENT_BIT);
  const auto frames = executor_.framesInFlight();
  descriptor_sets_.clear();
  descriptor_pool_.update(pipe::DescriptorPoolDesc::sets({layout}, frames));
  auto sets = descriptor_pool_.allocate(layout, frames);
  std::vector<std::vector<pipe::DescriptorSet>> descriptors(frames);
  for (uint32_t frame = 0; frame < frames; ++frame) {
    descriptors[frame].push_back(std::move(sets[frame]));
  }
  descriptor_sets_ = std::move(descriptors);
  desc_ = desc;
}

void PresentPass::onCreate() {
  if (descriptor_sets_.empty()) {
    VULKGRAPH_EXEC_ERROR("PresentPass '{}' must be configured before create",
                         name());
  }

  if (!descriptor_pool_.valid()) {
    descriptor_pool_.create();
    for (auto &sets : descriptor_sets_) {
      for (auto &set : sets) {
        set.create();
      }
    }
  }
  target_.update({.colorClear = desc_.colorClear});

  auto pipeline = pipe::GraphicsPipelineDesc::fullscreen("present");
  pipeline.rendering(target_.format());
  pipeline.descriptorSetLayout(descriptorSets(0).front().layout());
  pipeline
      .vertexShader(res::ShaderModuleDesc::vertexGlslSource(
          shaders::present_vert, "present.vert"))
      .fragmentShader(res::ShaderModuleDesc::fragmentGlslSource(
          shaders::present_frag, "present.frag"));
  if (!pipeline_.update(pipeline)) {
    VULKGRAPH_EXEC_ERROR("Failed to build presentation pipeline '{}'", name());
  }
}

void PresentPass::onDestroy() noexcept {
  pipeline_.destroy();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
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

  executor_.beginRendering(target_, presentation_.imageIndex());
  executor_.bindPipeline(pipeline_);
  auto &set = descriptorSets(executor_.frameSlot()).front();
  set.flush();
  const auto handle = set.set();
  vkCmdBindDescriptorSets(executor_.commandBuffer(),
                          VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.layout(),
                          0, 1, &handle, 0, nullptr);
  executor_.draw(3);
  executor_.endRendering();
}

} // namespace vulkgraph::exec
