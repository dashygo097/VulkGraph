#include "vulkgraph/exec/capabilities/compute_pipeline.hh"

namespace vulkgraph::exec {

ComputePipelineCapability::ComputePipelineCapability(
    const core::Device &device, pipe::PipelineCache &cache,
    const pipe::ComputePipelineDesc &desc, const std::string &name)
    : DescriptorCapability(device, name), desc_(desc),
      pipeline_(device, layout(), cache) {}

auto ComputePipelineCapability::storageAccesses() const
    -> std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> {
  std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> accesses;
  const auto &module = pipeline_.shaderModule();
  if (!module || !module->reflection()) {
    return accesses;
  }

  const auto &reflected = module->reflection()->storageBufferAccesses();
  accesses.reserve(reflected.size());
  for (const auto &[location, access] : reflected) {
    if (const auto slice = buffer(location.first, location.second)) {
      VkMemoryBarrier2 scope{};
      if (access & VK_ACCESS_SHADER_READ_BIT) {
        scope.dstStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        scope.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      }
      if (access & VK_ACCESS_SHADER_WRITE_BIT) {
        scope.srcStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        scope.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      }
      accesses.emplace_back(*slice, scope);
    }
  }
  return accesses;
}

void ComputePipelineCapability::onUpdate() {
  pipeline_.update(desc_);
  resetDescriptors();
  reflectDescriptors(*pipeline_.shaderModule()->reflection());
  createLayouts();
}

void ComputePipelineCapability::onCreate() {
  DescriptorCapability::onCreate();
  pipeline_.create();
}

void ComputePipelineCapability::onDestroy() noexcept {
  pipeline_.destroy();
  DescriptorCapability::onDestroy();
}

void ComputePipelineCapability::onBegin(VkCommandBuffer commands) {
  vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE,
                    pipeline_.pipeline());
  DescriptorCapability::onBegin(commands);
}

} // namespace vulkgraph::exec
