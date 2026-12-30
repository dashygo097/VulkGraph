#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

FullscreenPass::FullscreenPass(std::string name, const core::Device &device,
                               pipe::PipelineCache &pipelineCache)
    : Pass(std::move(name)),
      GraphicsPipelineCapability(device, pipelineCache, pipeline_desc_,
                                 Pass::name()),
      RenderTargetCapability(device, target_desc_) {
  add(static_cast<RenderTargetCapability &>(*this));
  add(static_cast<GraphicsPipelineCapability &>(*this));
}

void FullscreenPass::update(const FullscreenPassDesc &desc) {
  ensureConfigurable();
  validate(desc);
  target_desc_ = desc.target;
  pipeline_desc_ = desc.pipeline;
  pipeline_desc_.rendering(target_desc_);
  Pass::update();
}

void FullscreenPass::onRecord(VkCommandBuffer commands) {
  vkCmdDraw(commands, 3, 1, 0, 0);
}

void FullscreenPass::validate(const FullscreenPassDesc &desc) const {
  if (!desc.target.isValid()) {
    VULKGRAPH_EXEC_ERROR("FullscreenPass '{}' has an invalid target descriptor",
                         name());
  }
  if (!desc.pipeline.isValid()) {
    VULKGRAPH_EXEC_ERROR(
        "FullscreenPass '{}' has an invalid pipeline descriptor", name());
  }
}

} // namespace vulkgraph::exec
