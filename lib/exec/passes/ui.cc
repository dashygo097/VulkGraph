#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/ui/ui.hh"
#include <utility>

namespace vulkgraph::exec {

UiPass::UiPass(std::string name, const core::Device &device,
               const core::Swapchain &swapchain, const Pass &source, ui::UI &ui)
    : Pass(std::move(name)),
      DescriptorCapability(device, ui.fragmentReflection(), Pass::name()),
      PresentCapability(device, swapchain), ui_(ui) {
  add(static_cast<PresentCapability &>(*this));
  add(static_cast<DescriptorCapability &>(*this));
  Pass::update();

  const auto target = source.resource<const pipe::OffscreenTarget>();
  if (!target) {
    VULKGRAPH_EXEC_ERROR("Presentation source '{}' has no render target",
                         source.name());
  }
  bind(0, 0, target->get());
  dependsOn(source);
}

UiPass::~UiPass() = default;

auto UiPass::onPrepare(VkCommandBuffer commands) -> bool {
  ui_.recordReadback(commands);
  return true;
}

void UiPass::onRecord(VkCommandBuffer commands) { ui_.render(commands); }

} // namespace vulkgraph::exec
