#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

ComputePass::ComputePass(std::string name, Executor &executor,
                         const core::Device &device,
                         pipe::PipelineCache &pipelineCache)
    : Pass(std::move(name)), DescriptorCapability(device), executor_(executor),
      pipeline_(device, layout_, pipelineCache) {}

ComputePass::~ComputePass() { destroy(); }

void ComputePass::onCreate() {
  validate(desc_);
  if (!pipeline_.valid()) {
    pipeline_.create();
  }
  createDescriptors();
}

void ComputePass::onDestroy() noexcept {
  pipeline_.destroy();
  destroyDescriptors();
}

void ComputePass::update(const ComputePassDesc &desc) {
  ensureConfigurable();

  if (pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "ComputePass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }

  validate(desc);
  pipeline_.update(desc.pipeline);

  resetDescriptors();
  reflectDescriptors(*pipeline_.shaderModule()->reflection());
  allocateDescriptors(executor_.framesInFlight());

  pipeline_.create();
  desc_ = desc;
}

void ComputePass::record() {
  if (!pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "ComputePass '{}' recorded without a valid compute pipeline", name());
  }

  const auto frame = executor_.frameSlot();

  flushDescriptors(frame);

  executor_.bindPipeline(pipeline_, layout_);
  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;

  for (const auto &set : descriptorSets(frame)) {
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE,
                            layout_.layout(), setIndex++, 1, &handle, 0,
                            nullptr);
  }

  const auto &groups = desc_.groupCount;
  executor_.dispatch(groups.width, groups.height, groups.depth);
}

void ComputePass::validate(const ComputePassDesc &desc) const {
  if (!desc.pipeline.isValid()) {
    VULKGRAPH_EXEC_ERROR("ComputePass '{}' has an invalid pipeline descriptor",
                         name());
  }
  if (desc.groupCount.width == 0 || desc.groupCount.height == 0 ||
      desc.groupCount.depth == 0) {
    VULKGRAPH_EXEC_ERROR("ComputePass '{}' has invalid dispatch group counts",
                         name());
  }
}

} // namespace vulkgraph::exec
