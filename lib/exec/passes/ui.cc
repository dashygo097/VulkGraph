#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/ui/ui.hh"
#include <utility>

namespace vulkgraph::exec {

UiPass::UiPass(std::string name, Executor &executor, const core::Device &device,
               const Presentation &presentation, ui::UI &ui)
    : Pass(std::move(name)), executor_(executor), presentation_(presentation),
      ui_(ui), target_(device, presentation.swapchain()),
      descriptor_pool_(device) {}

UiPass::~UiPass() { destroy(); }

void UiPass::update(const UiPassDesc &desc) {
  ensureConfigurable();
  if (created_) {
    VULKGRAPH_EXEC_ERROR("UiPass '{}' must be destroyed before updating its "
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

void UiPass::create() {
  if (descriptor_sets_.empty()) {
    VULKGRAPH_EXEC_ERROR("UiPass '{}' must be configured before create",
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
  ui_.configureRenderer(target_.format(), executor_.framesInFlight());
  created_ = true;
}

void UiPass::destroy() noexcept {
  created_ = false;
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
  target_.destroy();
}

void UiPass::resize(VkExtent2D) {
  ui_.configureRenderer(target_.format(), executor_.framesInFlight());
}

void UiPass::prepare() {
  if (!created_) {
    VULKGRAPH_EXEC_ERROR("UiPass '{}' recorded before create", name());
  }

  const auto frame = executor_.frameSlot();
  auto &set = descriptorSets(frame).front();
  set.flush();
  ui_.prepare(frame, executor_.commandBuffer(), set.set());
}

void UiPass::record() {
  prepare();
  executor_.beginRendering(target_, presentation_.imageIndex());
  ui_.render(executor_.commandBuffer());
  executor_.endRendering();
}

} // namespace vulkgraph::exec
