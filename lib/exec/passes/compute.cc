#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

ComputePass::ComputePass(std::string name, Executor &executor,
                         const core::Device &device)
    : Pass(std::move(name)), executor_(executor), descriptor_pool_(device),
      pipeline_(device) {}

ComputePass::~ComputePass() { destroy(); }

void ComputePass::onCreate() {
  validate(desc_);

  if (!descriptor_pool_.valid() && !desc_.descriptorLayouts.empty()) {
    descriptor_pool_.create();
    for (auto &sets : descriptor_sets_) {
      for (auto &set : sets) {
        set.create();
      }
    }
  }

  auto pipeline = desc_.pipeline;
  if (pipeline.layout.setLayouts.empty()) {
    for (const auto &set : descriptor_sets_.front()) {
      pipeline.layout.setLayouts.push_back(set.layout());
    }
  } else if (pipeline.layout.setLayouts.size() <
             descriptor_sets_.front().size()) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' has more descriptor sets than its pipeline layout", name());
  }
  pipeline_.update(pipeline);
}

void ComputePass::onDestroy() noexcept {
  pipeline_.destroy();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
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
  const auto frames = executor_.framesInFlight();
  descriptor_sets_.clear();
  descriptor_pool_.update(
      pipe::DescriptorPoolDesc::sets(desc.descriptorLayouts, frames));
  descriptor_sets_.resize(frames);
  for (const auto &layoutDesc : desc.descriptorLayouts) {
    auto sets = descriptor_pool_.allocate(layoutDesc, frames);
    for (uint32_t frame = 0; frame < frames; ++frame) {
      descriptor_sets_[frame].push_back(std::move(sets[frame]));
    }
  }
  desc_ = desc;
}

void ComputePass::record() {
  if (!pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "ComputePass '{}' recorded without a valid compute pipeline", name());
  }

  executor_.bindPipeline(pipeline_);
  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;
  for (auto &set : descriptorSets(executor_.frameSlot())) {
    set.flush();
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipeline_.layout(), setIndex++, 1, &handle, 0,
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
