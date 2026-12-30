#include "vulkgraph/pipe/compute_pipeline.hh"
#include "vulkgraph/logger.hh"
#include <string_view>
#include <utility>

namespace vulkgraph::pipe {

ComputePipeline::ComputePipeline(const core::Device &device,
                                 const PipelineLayout &layout,
                                 PipelineCache &cache)
    : device_(device), layout_(layout), cache_(cache) {}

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
  const auto cache = cache_.cache();
  VkPipelineCreationFeedback feedback{};
  VkPipelineCreationFeedback stageFeedback{};
  VkPipelineCreationFeedbackCreateInfo feedbackInfo{};
  if (cache != VK_NULL_HANDLE && device_.apiVersion() >= VK_API_VERSION_1_3) {
    feedbackInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO;
    feedbackInfo.pPipelineCreationFeedback = &feedback;
    feedbackInfo.pipelineStageCreationFeedbackCount = 1;
    feedbackInfo.pPipelineStageCreationFeedbacks = &stageFeedback;
    info.pNext = &feedbackInfo;
  }

  VkPipeline pipeline = VK_NULL_HANDLE;
  const auto result =
      vkCreateComputePipelines(device, cache, 1, &info, nullptr, &pipeline);
  vk::UniquePipeline next{vk::Pipeline{pipeline}, vk::Device{device}};
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create compute pipeline '{}'", desc_.name);
  }

  pipeline_ = std::move(next);
  ++revision_;
  constexpr auto valid = VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT;
  constexpr auto hit =
      VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT;
  std::string_view pipelineHit = "unavailable";
  if (feedback.flags & valid) {
    pipelineHit = (feedback.flags & hit) != 0 ? "yes" : "no";
  }
  std::string_view stageHit = "unavailable";
  if (stageFeedback.flags & valid) {
    stageHit = (stageFeedback.flags & hit) != 0 ? "yes" : "no";
  }
  VULKGRAPH_PIPE_DEBUG(
      "Compute pipeline '{}' created (pipeline cache hit: {}, shader stage "
      "cache hit: {})",
      desc_.name, pipelineHit, stageHit);
}

} // namespace vulkgraph::pipe
