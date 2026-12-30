#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <utility>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::pipe {

GraphicsPipeline::GraphicsPipeline(const core::Device &device,
                                   const PipelineLayout &layout,
                                   PipelineCache &cache)
    : device_(device), layout_(layout), cache_(cache) {}

GraphicsPipeline::~GraphicsPipeline() { destroy(); }

void GraphicsPipeline::destroy() { pipeline_.reset(); }

void GraphicsPipeline::update(const GraphicsPipelineDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_PIPE_ERROR("Invalid graphics pipeline descriptor");
  }

  auto modules = compile(desc.shaders);
  auto next = desc;
  shaders_ = std::move(next.shaders);
  desc_ = std::move(next);
  shader_modules_ = std::move(modules);
}

void GraphicsPipeline::create() {
  pipeline_ = build(shaders_, shader_modules_);
  ++revision_;
}

void GraphicsPipeline::reload(std::vector<GraphicsShaderStageDesc> shaders) {
  auto desc = desc_;
  desc.shadersList(std::move(shaders));
  if (!valid() || !desc.isValid()) {
    VULKGRAPH_PIPE_ERROR(
        "Reload requires a created graphics pipeline and valid shaders");
  }

  auto modules = compile(desc.shaders);
  auto next = build(desc.shaders, modules);
  device_.waitIdle();
  pipeline_ = std::move(next);
  shaders_ = std::move(desc.shaders);
  shader_modules_ = std::move(modules);
  ++revision_;
}

auto GraphicsPipeline::compile(
    const std::vector<GraphicsShaderStageDesc> &shaders) const
    -> std::vector<std::unique_ptr<res::ShaderModule>> {
  std::vector<std::unique_ptr<res::ShaderModule>> modules;
  modules.reserve(shaders.size());
  for (const auto &shader : shaders) {
    auto module = std::make_unique<res::ShaderModule>(device_);
    module->update(shader.module);
    modules.push_back(std::move(module));
  }
  return modules;
}

auto GraphicsPipeline::build(
    const std::vector<GraphicsShaderStageDesc> &shaders,
    const std::vector<std::unique_ptr<res::ShaderModule>> &modules) const
    -> vk::UniquePipeline {
  if (layout_.layout() == VK_NULL_HANDLE || shaders.empty() ||
      shaders.size() != modules.size()) {
    VULKGRAPH_PIPE_ERROR(
        "Graphics pipeline requires shader modules and a layout");
  }
  const auto &nextDesc = desc_;

  const auto &bindings = nextDesc.vertexBindings;
  const auto &attributes = nextDesc.vertexAttributes;
  const auto &limits = device_.properties().limits;
  if (bindings.size() > limits.maxVertexInputBindings ||
      attributes.size() > limits.maxVertexInputAttributes) {
    VULKGRAPH_PIPE_ERROR(
        "Vertex input exceeds device binding/attribute limits");
  }
  for (auto binding = bindings.begin(); binding != bindings.end(); ++binding) {
    if (binding->binding >= limits.maxVertexInputBindings ||
        binding->stride == 0 ||
        binding->stride > limits.maxVertexInputBindingStride) {
      VULKGRAPH_PIPE_ERROR(
          "Vertex binding {} has an unsupported index or stride {}",
          binding->binding, binding->stride);
    }
    if (binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX &&
        binding->inputRate != VK_VERTEX_INPUT_RATE_INSTANCE) {
      VULKGRAPH_PIPE_ERROR("Vertex binding {} has an invalid input rate",
                           binding->binding);
    }
    if (std::any_of(bindings.begin(), binding,
                    [binding](const auto &previous) -> bool {
                      return previous.binding == binding->binding;
                    })) {
      VULKGRAPH_PIPE_ERROR("Duplicate vertex binding {}", binding->binding);
    }
  }
  std::vector<uint32_t> locations;
  locations.reserve(attributes.size());
  for (const auto &attribute : attributes) {
    if (attribute.location >= limits.maxVertexInputAttributes ||
        attribute.offset > limits.maxVertexInputAttributeOffset) {
      VULKGRAPH_PIPE_ERROR(
          "Vertex attribute {} exceeds device location/offset limits",
          attribute.location);
    }
    if (attribute.format == VK_FORMAT_UNDEFINED ||
        (device_.formatProperties(attribute.format).bufferFeatures &
         VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) == 0) {
      VULKGRAPH_PIPE_ERROR("Format {} cannot be used for vertex attributes",
                           static_cast<int>(attribute.format));
    }
    const auto binding =
        std::find_if(bindings.begin(), bindings.end(),
                     [&attribute](const auto &value) -> bool {
                       return value.binding == attribute.binding;
                     });
    if (binding == bindings.end()) {
      VULKGRAPH_PIPE_ERROR("Vertex attribute {} refers to missing binding {}",
                           attribute.location, attribute.binding);
    }
    const auto format = static_cast<vk::Format>(attribute.format);
    const auto bytes = vk::blockSize(format);
    if (bytes == 0 || attribute.offset >= binding->stride ||
        bytes > binding->stride - attribute.offset) {
      VULKGRAPH_PIPE_ERROR("Vertex attribute {} exceeds binding {} stride",
                           attribute.location, attribute.binding);
    }
    const uint32_t span =
        vk::componentBits(format, 0) == 64 && vk::componentCount(format) > 2
            ? 2U
            : 1U;
    if (span > limits.maxVertexInputAttributes - attribute.location) {
      VULKGRAPH_PIPE_ERROR("Vertex attribute {} spans beyond the device limit",
                           attribute.location);
    }
    for (uint32_t index = 0; index < span; ++index) {
      const auto location = attribute.location + index;
      if (std::find(locations.begin(), locations.end(), location) !=
          locations.end()) {
        VULKGRAPH_PIPE_ERROR("Vertex attribute locations overlap at {}",
                             location);
      }
      locations.push_back(location);
    }
  }

  if (nextDesc.colorFormats.size() > limits.maxColorAttachments ||
      nextDesc.colorFormats.size() != nextDesc.colorBlend.attachments.size()) {
    VULKGRAPH_PIPE_ERROR(
        "Graphics pipeline '{}' has incompatible color formats and "
        "blend attachments",
        nextDesc.name);
  }
  if (((nextDesc.depthStencil.depthTestEnable ||
        nextDesc.depthStencil.depthWriteEnable ||
        nextDesc.depthStencil.depthBoundsTestEnable) &&
       nextDesc.depthFormat == VK_FORMAT_UNDEFINED) ||
      (nextDesc.depthStencil.stencilTestEnable &&
       nextDesc.stencilFormat == VK_FORMAT_UNDEFINED)) {
    VULKGRAPH_PIPE_ERROR(
        "Graphics pipeline '{}' enables depth or stencil without a "
        "corresponding format",
        nextDesc.name);
  }

  std::vector<VkPipelineShaderStageCreateInfo> shaderStages;
  shaderStages.reserve(shaders.size());
  for (size_t index = 0; index < shaders.size(); ++index) {
    const auto &shader = shaders[index];
    const auto &module = modules[index];
    if (!module || !module->valid() ||
        module->reflection()->stage() != shader.stage) {
      VULKGRAPH_PIPE_ERROR(
          "Graphics pipeline '{}' has an incompatible shader stage for '{}'",
          nextDesc.name, shader.module.label());
    }
    if (const auto reason = layout_.incompatibility(*module->reflection())) {
      VULKGRAPH_PIPE_ERROR("Shader '{}' is incompatible with pipeline '{}': {}",
                           shader.module.label(), nextDesc.name, *reason);
    }

    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = shader.stage;
    stage.module = module->module();
    stage.pName = shader.module.entryPoint().c_str();
    shaderStages.push_back(stage);
  }

  VkPipelineVertexInputStateCreateInfo vertexInput{};
  vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  vertexInput.vertexBindingDescriptionCount =
      static_cast<uint32_t>(bindings.size());
  vertexInput.pVertexBindingDescriptions = bindings.data();
  vertexInput.vertexAttributeDescriptionCount =
      static_cast<uint32_t>(attributes.size());
  vertexInput.pVertexAttributeDescriptions = attributes.data();

  auto inputAssembly = nextDesc.inputAssembly.createInfo();
  auto tessellation = nextDesc.tessellation.createInfo();
  auto viewport = nextDesc.viewport.createInfo();
  auto rasterization = nextDesc.rasterization.createInfo();
  auto multisample = nextDesc.multisample.createInfo();
  auto depthStencil = nextDesc.depthStencil.createInfo();
  auto colorBlend = nextDesc.colorBlend.createInfo();
  auto dynamicState = nextDesc.dynamicState.createInfo();

  VkPipelineRenderingCreateInfo rendering{};
  rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
  rendering.viewMask = nextDesc.viewMask;
  rendering.colorAttachmentCount =
      static_cast<uint32_t>(nextDesc.colorFormats.size());
  rendering.pColorAttachmentFormats = nextDesc.colorFormats.data();
  rendering.depthAttachmentFormat = nextDesc.depthFormat;
  rendering.stencilAttachmentFormat = nextDesc.stencilFormat;

  VkGraphicsPipelineCreateInfo pipelineInfo{};
  pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
  pipelineInfo.pNext = &rendering;
  pipelineInfo.flags = nextDesc.flags;
  pipelineInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
  pipelineInfo.pStages = shaderStages.data();
  pipelineInfo.pVertexInputState = &vertexInput;
  pipelineInfo.pInputAssemblyState = &inputAssembly;
  pipelineInfo.pTessellationState =
      nextDesc.tessellation.enabled() ? &tessellation : nullptr;
  pipelineInfo.pViewportState = &viewport;
  pipelineInfo.pRasterizationState = &rasterization;
  pipelineInfo.pMultisampleState = &multisample;
  pipelineInfo.pDepthStencilState = &depthStencil;
  pipelineInfo.pColorBlendState = &colorBlend;
  pipelineInfo.pDynamicState = &dynamicState;
  pipelineInfo.basePipelineHandle = nextDesc.basePipeline;
  pipelineInfo.basePipelineIndex = nextDesc.basePipelineIndex;

  pipelineInfo.layout = layout_.layout();

  const auto device = device_.device();
  const auto cache = cache_.cache();
  VkPipelineCreationFeedback feedback{};
  std::vector<VkPipelineCreationFeedback> stageFeedback;
  VkPipelineCreationFeedbackCreateInfo feedbackInfo{};
  if (cache != VK_NULL_HANDLE && device_.apiVersion() >= VK_API_VERSION_1_3) {
    stageFeedback.resize(shaderStages.size());
    feedbackInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO;
    feedbackInfo.pNext = pipelineInfo.pNext;
    feedbackInfo.pPipelineCreationFeedback = &feedback;
    feedbackInfo.pipelineStageCreationFeedbackCount = pipelineInfo.stageCount;
    feedbackInfo.pPipelineStageCreationFeedbacks = stageFeedback.data();
    pipelineInfo.pNext = &feedbackInfo;
  }

  VkPipeline pipeline = VK_NULL_HANDLE;
  const auto result = vkCreateGraphicsPipelines(device, cache, 1, &pipelineInfo,
                                                nullptr, &pipeline);
  vk::UniquePipeline next{vk::Pipeline{pipeline}, vk::Device{device}};
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create graphics pipeline '{}'", desc_.name);
  }

  constexpr auto valid = VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT;
  constexpr auto hit =
      VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT;
  uint32_t reportedStages = 0;
  uint32_t stageHits = 0;
  for (const auto &stage : stageFeedback) {
    if (stage.flags & valid) {
      ++reportedStages;
      if (stage.flags & hit) {
        ++stageHits;
      }
    }
  }
  std::string_view pipelineHit = "unavailable";
  if (feedback.flags & valid) {
    pipelineHit = (feedback.flags & hit) != 0 ? "yes" : "no";
  }
  VULKGRAPH_PIPE_DEBUG(
      "Graphics pipeline '{}' created (pipeline cache hit: {}, shader stage "
      "cache hits: {}/{} reported)",
      desc_.name, pipelineHit, stageHits, reportedStages);
  return next;
}

} // namespace vulkgraph::pipe
