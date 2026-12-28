#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/presentation.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/ui/ui.hh"
#include <utility>

namespace vulkgraph::exec {

UiPass::UiPass(std::string name, Executor &executor, const core::Device &device,
               const Presentation &presentation, ui::UI &ui)
    : Pass(std::move(name)), DescriptorCapability(device), executor_(executor),
      presentation_(presentation), ui_(ui),
      target_(device, presentation.swapchain()) {}

UiPass::~UiPass() { destroy(); }

void UiPass::update(const UiPassDesc &desc) {
  ensureConfigurable();

  resetDescriptors();
  reflectDescriptors(ui_.fragmentReflection());
  allocateDescriptors(executor_.framesInFlight());
  desc_ = desc;
}

void UiPass::onCreate() {
  createDescriptors();
  target_.update({.colorClear = desc_.colorClear});
  ui_.configureRenderer(target_.format(), executor_.framesInFlight());
}

void UiPass::onDestroy() noexcept {
  destroyDescriptors();
  target_.destroy();
}

void UiPass::resize(VkExtent2D) {
  ui_.configureRenderer(target_.format(), executor_.framesInFlight());
}

void UiPass::record() {
  flushDescriptors(executor_.frameSlot());

  const auto commands = executor_.commandBuffer();

  ui_.recordReadback(commands);

  executor_.beginRendering(target_, presentation_.imageIndex());
  ui_.render(commands);
  executor_.endRendering();
}

} // namespace vulkgraph::exec
