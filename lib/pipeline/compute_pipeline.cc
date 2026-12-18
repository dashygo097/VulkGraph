#include "vulkgraph/pipeline/compute_pipeline.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::pipe {

ComputePipeline::ComputePipeline(const core::Device &device)
    : device_(device) {}

ComputePipeline::~ComputePipeline() { destroy(); }

ComputePipeline::Version::Version(const core::Device &device,
                                  const VkPipelineLayoutCreateInfo &layoutInfo,
                                  VkComputePipelineCreateInfo pipelineInfo,
                                  std::string_view name)
    : device_(device) {
  if (vkCreatePipelineLayout(device_.device(), &layoutInfo, nullptr,
                             &layout_) != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create compute pipeline layout for '{}'",
                         name);
  }

  pipelineInfo.layout = layout_;
  if (vkCreateComputePipelines(device_.device(), VK_NULL_HANDLE, 1,
                               &pipelineInfo, nullptr,
                               &pipeline_) != VK_SUCCESS) {
    if (pipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_.device(), pipeline_, nullptr);
    }
    vkDestroyPipelineLayout(device_.device(), layout_, nullptr);
    VULKGRAPH_PIPE_ERROR("Failed to create compute pipeline '{}'", name);
  }
}

ComputePipeline::Version::~Version() {
  if (pipeline_ != VK_NULL_HANDLE) {
    vkDestroyPipeline(device_.device(), pipeline_, nullptr);
  }
  if (layout_ != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device_.device(), layout_, nullptr);
  }
}

void ComputePipeline::destroy() {
  version_.reset();
  shader_module_.reset();
}

auto ComputePipeline::update(const ComputePipelineDesc &desc) -> bool {
  if (!desc.isValid()) {
    VULKGRAPH_PIPE_ERROR("Invalid compute pipeline descriptor");
  }

  auto shaderDesc = desc.shader;
  shaderDesc.setEntryPoint(desc.entryPoint);

  auto nextShaderModule = std::make_unique<res::ShaderModule>(device_);
  nextShaderModule->update(shaderDesc);

  if (!nextShaderModule->valid()) {
    VULKGRAPH_PIPE_ERROR(
        "Failed to create compute shader module for pipeline '{}'",
        desc.name);
  }

  VkPipelineShaderStageCreateInfo shaderStage{};
  shaderStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  shaderStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  shaderStage.module = nextShaderModule->module();
  shaderStage.pName = desc.entryPoint.c_str();

  VkPipelineLayoutCreateInfo layoutInfo{};
  layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  layoutInfo.setLayoutCount =
      static_cast<uint32_t>(desc.layout.setLayouts.size());
  layoutInfo.pSetLayouts = desc.layout.setLayouts.empty()
                               ? nullptr
                               : desc.layout.setLayouts.data();
  layoutInfo.pushConstantRangeCount =
      static_cast<uint32_t>(desc.layout.pushConstants.size());
  layoutInfo.pPushConstantRanges = desc.layout.pushConstants.empty()
                                       ? nullptr
                                       : desc.layout.pushConstants.data();

  VkComputePipelineCreateInfo pipelineInfo{};
  pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  pipelineInfo.stage = shaderStage;
  pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
  pipelineInfo.basePipelineIndex = -1;

  auto next = std::make_shared<Version>(device_, layoutInfo, pipelineInfo,
                                        desc.name);

  shader_module_ = std::move(nextShaderModule);
  version_ = std::move(next);
  ++revision_;

  VULKGRAPH_PIPE_DEBUG("Compute pipeline '{}' created", desc.name);
  return true;
}

} // namespace vulkgraph::pipe
