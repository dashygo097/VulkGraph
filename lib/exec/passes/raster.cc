#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/scene.hh"
#include <memory>
#include <utility>

namespace vulkgraph::exec {

RasterPass::RasterPass(std::string name, const core::Device &device,
                       pipe::PipelineCache &pipelineCache,
                       const scene::Scene &scene, Executor &executor)
    : Pass(std::move(name)), GraphicsPipelineCapability(device, pipelineCache),
      device_(device), scene_(scene), executor_(executor) {}

RasterPass::~RasterPass() { destroy(); }

void RasterPass::onCreate() {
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

void RasterPass::onDestroy() noexcept {
  pipeline_.destroy();
  destroyDescriptors();
  target_.reset();
}

void RasterPass::update(const RasterPassDesc &desc) {
  ensureConfigurable();
  if (target_ || pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "RasterPass '{}' must be destroyed before updating its "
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

void RasterPass::resize(VkExtent2D extent) {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' must be created before resize",
                         name());
  }
  target_->resize(extent);
  desc_.target = desc_.target.resolve(extent);
}

void RasterPass::record() {
  if (!target_ || !pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' recorded before create", name());
  }

  const auto frame = executor_.frameSlot();
  flushDescriptors(frame);
  executor_.beginRendering(*target_);
  executor_.bindPipeline(pipeline_, layout_);

  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;
  for (const auto &set : descriptorSets(frame)) {
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            layout_.layout(), setIndex++, 1, &handle, 0,
                            nullptr);
  }

  const auto instances = scene_.instances();
  for (uint32_t first = 0; first < instances.size();) {
    const auto &primitives = scene_.node(instances[first]).primitives();
    uint32_t end = first + 1;
    while (primitives.size() == 1 && end < instances.size()) {
      const auto &next = scene_.node(instances[end]).primitives();
      if (next.size() != 1 || &next.front().mesh != &primitives.front().mesh) {
        break;
      }
      ++end;
    }

    for (const auto &primitive : primitives) {
      executor_.drawIndices(primitive.mesh, end - first, first);
    }

    first = end;
  }

  executor_.endRendering();
}

void RasterPass::validate(const RasterPassDesc &desc) const {
  if (!desc.target.isValid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' has an invalid target descriptor",
                         name());
  }
  if (!desc.pipeline.isValid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' has an invalid pipeline descriptor",
                         name());
  }
}

} // namespace vulkgraph::exec
