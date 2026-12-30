#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"

namespace vulkgraph::exec {

void GraphicsPipelineCapability::onUpdate() {
  pipeline_.update(desc_);
  resetDescriptors();
  for (const auto &module : pipeline_.shaderModules()) {
    reflectDescriptors(*module->reflection());
  }
  createLayouts();
}

void GraphicsPipelineCapability::onCreate() {
  DescriptorCapability::onCreate();
  pipeline_.create();
}

void GraphicsPipelineCapability::onDestroy() noexcept {
  pipeline_.destroy();
  DescriptorCapability::onDestroy();
}

void GraphicsPipelineCapability::onResize(VkExtent2D) {
  if (pipeline_.colorFormats() != desc_.colorFormats) {
    auto next = desc_;
    next.shadersList(pipeline_.shaders());
    pipeline_.update(next);
    pipeline_.create();
  }
}

void GraphicsPipelineCapability::onBegin(VkCommandBuffer commands) {
  vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipeline_.pipeline());
  DescriptorCapability::onBegin(commands);
}

} // namespace vulkgraph::exec
