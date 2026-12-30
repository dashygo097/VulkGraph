#include "vulkgraph/exec/passes/present.hh"
#include "shaders/present.frag.hh"
#include "shaders/present.vert.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

PresentPass::PresentPass(std::string name, const core::Device &device,
                         pipe::PipelineCache &pipelineCache,
                         const core::Swapchain &swapchain, const Pass &source)
    : Pass(std::move(name)),
      GraphicsPipelineCapability(device, pipelineCache, pipeline_desc_,
                                 Pass::name()),
      PresentCapability(device, swapchain, clear_), source_(source) {
  add(static_cast<PresentCapability &>(*this));
  add(static_cast<GraphicsPipelineCapability &>(*this));
  dependsOn(source_);
}

PresentPass::~PresentPass() = default;

void PresentPass::update(const PresentPassDesc &desc) {
  ensureConfigurable();
  clear_ = desc.colorClear;

  auto pipeline = pipe::GraphicsPipelineDesc::fullscreen("present");

  pipeline.rendering(format())
      .vertexShader(res::ShaderModuleDesc::vertexGlslSource(
          shaders::present_vert, "present.vert"))
      .fragmentShader(res::ShaderModuleDesc::fragmentGlslSource(
          shaders::present_frag, "present.frag"));

  pipeline_desc_ = std::move(pipeline);
  Pass::update();
  const auto target = source_.resource<const pipe::OffscreenTarget>();
  if (!target) {
    VULKGRAPH_EXEC_ERROR("Presentation source '{}' has no render target",
                         source_.name());
  }
  bind(0, 0, target->get());
}

void PresentPass::resizing(VkExtent2D) { pipeline_desc_.rendering(format()); }

void PresentPass::onRecord(VkCommandBuffer commands) {
  vkCmdDraw(commands, 3, 1, 0, 0);
}

} // namespace vulkgraph::exec
