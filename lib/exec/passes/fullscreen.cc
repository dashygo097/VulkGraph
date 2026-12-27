#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::exec {

FullscreenPass::FullscreenPass(std::string name, Executor &executor,
                               const core::Device &device)
    : Pass(std::move(name)), executor_(executor), device_(device),
      descriptor_pool_(device), pipeline_(device) {}

FullscreenPass::~FullscreenPass() { destroy(); }

void FullscreenPass::onCreate() {
  validate(desc_);

  target_ = std::make_unique<pipe::OffscreenTarget>(device_);
  target_->update(desc_.target);

  if (!descriptor_pool_.valid() && !desc_.descriptorLayouts.empty()) {
    descriptor_pool_.create();
    for (auto &sets : descriptor_sets_) {
      for (auto &set : sets) {
        set.create();
      }
    }
  }

  auto pipeline = desc_.pipeline;
  pipeline.rendering(desc_.target);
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

void FullscreenPass::onDestroy() noexcept {
  pipeline_.destroy();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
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
    executor_.bindPipeline(pipeline_);
    const auto commands = executor_.commandBuffer();
    uint32_t setIndex = 0;
    for (auto &set : descriptorSets(executor_.frameSlot())) {
      set.flush();
      const auto handle = set.set();
      vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              pipeline_.layout(), setIndex++, 1, &handle, 0,
                              nullptr);
    }
    executor_.draw(3);
  }

  executor_.endRendering();
}

auto FullscreenPass::target(uint32_t) const -> const pipe::OffscreenTarget & {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("FullscreenPass '{}' target requested before create",
                         name());
  }

  return *target_;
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

auto FullscreenPass::pipeline() noexcept
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

auto FullscreenPass::pipeline() const noexcept
    -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

} // namespace vulkgraph::exec
