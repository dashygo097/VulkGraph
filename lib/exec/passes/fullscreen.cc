#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <memory>
#include <utility>

namespace vulkgraph::exec {

FullscreenPass::FullscreenPass(std::string name, Executor &executor,
                               const core::Device &device,
                               pipe::PipelineCache &pipelineCache)
    : Pass(std::move(name)), GraphicsPipelineCapability(device, pipelineCache),
      executor_(executor), device_(device) {}

void FullscreenPass::onCreate() {
  validate(desc_);
  if (!target_) {
    target_ = std::make_unique<pipe::OffscreenTarget>(device_);
    target_->update(desc_.target);
  }
  if (!pipeline_.valid()) {
    pipeline_.create();
  }
  createDescriptors();
}

void FullscreenPass::onDestroy() noexcept {
  pipeline_.destroy();
  destroyDescriptors();
  target_.reset();
}

void FullscreenPass::update(const FullscreenPassDesc &desc) {
  ensureConfigurable();
  if (target_ || pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "FullscreenPass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }
  validate(desc);
  auto target = std::make_unique<pipe::OffscreenTarget>(device_);
  target->update(desc.target);

  auto pipeline = desc.pipeline;
  pipeline.rendering(desc.target);
  pipeline_.update(pipeline);
  resetDescriptors();
  for (const auto &module : pipeline_.shaderModules()) {
    reflectDescriptors(*module->reflection());
  }
  allocateDescriptors(executor_.framesInFlight());
  pipeline_.create();
  target_ = std::move(target);
  desc_ = desc;
}

void FullscreenPass::resize(VkExtent2D extent) {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("FullscreenPass '{}' must be created before resize",
                         name());
  }
  target_->resize(extent);
  desc_.target = desc_.target.resolve(extent);
}

void FullscreenPass::record() {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("FullscreenPass '{}' recorded before create", name());
  }

  executor_.beginRendering(*target_);

  if (pipeline_.valid()) {
    const auto frame = executor_.frameSlot();
    flushDescriptors(frame);
    executor_.bindPipeline(pipeline_, layout_);
    const auto commands = executor_.commandBuffer();
    uint32_t setIndex = 0;
    for (const auto &set : descriptorSets(frame)) {
      const auto handle = set.set();
      vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              layout_.layout(), setIndex++, 1, &handle, 0,
                              nullptr);
    }
    executor_.draw(3);
  }

  executor_.endRendering();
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
