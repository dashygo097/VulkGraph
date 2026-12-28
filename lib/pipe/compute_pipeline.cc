#include "vulkgraph/pipe/compute_pipeline.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::pipe {

ComputePipeline::ComputePipeline(const core::Device &device,
                                 const PipelineLayout &layout)
    : device_(device), layout_(layout) {}

ComputePipeline::~ComputePipeline() { destroy(); }

void ComputePipeline::destroy() { pipeline_.reset(); }

void ComputePipeline::update(const ComputePipelineDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_PIPE_ERROR("Invalid compute pipeline descriptor");
  }

  auto module = std::make_unique<res::ShaderModule>(device_);
  module->update(desc.shader);
  if (module->reflection()->stage() != VK_SHADER_STAGE_COMPUTE_BIT) {
    VULKGRAPH_PIPE_ERROR("Shader '{}' entry point '{}' is not a compute stage",
                         desc.shader.label(), desc.shader.entryPoint());
  }
  desc_ = desc;
  shader_module_ = std::move(module);
}

void ComputePipeline::create() {
  if (layout_.layout() == VK_NULL_HANDLE || !shader_module_ ||
      !shader_module_->valid()) {
    VULKGRAPH_PIPE_ERROR(
        "Compute pipeline requires a shader module and a layout");
  }
  if (!layout_.supports(*shader_module_->reflection())) {
    VULKGRAPH_PIPE_ERROR("Shader '{}' requires a different pipeline layout",
                         desc_.shader.label());
  }

  VkComputePipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  info.layout = layout_.layout();
  info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  info.stage.module = shader_module_->module();
  info.stage.pName = desc_.shader.entryPoint().c_str();
  info.basePipelineIndex = -1;

  const auto device = device_.device();
  VkPipeline pipeline = VK_NULL_HANDLE;
  const auto result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &info,
                                               nullptr, &pipeline);
  vk::UniquePipeline next{vk::Pipeline{pipeline}, vk::Device{device}};
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create compute pipeline '{}'", desc_.name);
  }

  pipeline_ = std::move(next);
  ++revision_;
  VULKGRAPH_PIPE_DEBUG("Compute pipeline '{}' created", desc_.name);
}

} // namespace vulkgraph::pipe
