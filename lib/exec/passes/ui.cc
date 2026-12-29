#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/ui/ui.hh"
#include <utility>

namespace vulkgraph::exec {

UiPass::UiPass(std::string name, const core::Device &device,
               const core::Swapchain &swapchain, ui::UI &ui, Executor &executor)
    : Pass(std::move(name)), DescriptorCapability(device),
      PresentCapability(executor, device, swapchain), ui_(ui) {}

UiPass::~UiPass() { destroy(); }

void UiPass::update() {
  ensureConfigurable();

  resetDescriptors();
  reflectDescriptors(ui_.fragmentReflection());
  allocateDescriptors(executor_.framesInFlight());
}

void UiPass::onCreate() {
  createDescriptors();
  updateTarget({});
  ui_.configureRenderer(target_.format(), executor_.framesInFlight());
}

void UiPass::onDestroy() noexcept {
  destroyTarget();
  destroyDescriptors();
}

void UiPass::resize(VkExtent2D) { onCreate(); }

void UiPass::record() {
  flushDescriptors(executor_.frameSlot());

  const auto commands = executor_.commandBuffer();
  ui_.recordReadback(commands);

  executor_.beginRendering(target_, imageIndex());
  ui_.render(commands);
  executor_.endRendering();
}

} // namespace vulkgraph::exec
