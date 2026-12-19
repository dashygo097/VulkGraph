#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::pipe {

GraphicsPipeline::GraphicsPipeline(const core::Device &device)
    : device_(device) {}

GraphicsPipeline::~GraphicsPipeline() { destroy(); }

GraphicsPipeline::Version::Version(const core::Device &device,
                                   const VkPipelineLayoutCreateInfo &layoutInfo,
                                   VkGraphicsPipelineCreateInfo pipelineInfo,
                                   std::string_view name)
    : device_(device) {
  const auto *input = pipelineInfo.pVertexInputState;
  if (input && input->vertexBindingDescriptionCount != 0) {
    const auto *bindings = input->pVertexBindingDescriptions;
    vertex_bindings_.assign(bindings,
                            bindings + input->vertexBindingDescriptionCount);
  }
  if (vkCreatePipelineLayout(device_.device(), &layoutInfo, nullptr,
                             &layout_) != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create graphics pipeline layout for '{}'",
                         name);
  }

  pipelineInfo.layout = layout_;
  if (vkCreateGraphicsPipelines(device_.device(), VK_NULL_HANDLE, 1,
                                &pipelineInfo, nullptr,
                                &pipeline_) != VK_SUCCESS) {
    if (pipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_.device(), pipeline_, nullptr);
    }
    vkDestroyPipelineLayout(device_.device(), layout_, nullptr);
    VULKGRAPH_PIPE_ERROR("Failed to create graphics pipeline '{}'", name);
  }
}

GraphicsPipeline::Version::~Version() {
  if (pipeline_ != VK_NULL_HANDLE) {
    vkDestroyPipeline(device_.device(), pipeline_, nullptr);
  }
  if (layout_ != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device_.device(), layout_, nullptr);
  }
}

void GraphicsPipeline::destroy() {
  version_.reset();
  shader_modules_.clear();
}

auto GraphicsPipeline::update(const GraphicsPipelineDesc &desc) -> bool {
  auto nextDesc = desc;

  if (!nextDesc.isValid()) {
    VULKGRAPH_PIPE_ERROR("Invalid graphics pipeline descriptor");
  }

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
    if (std::any_of(bindings.begin(), binding, [binding](const auto &previous) {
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

  std::vector<std::unique_ptr<res::ShaderModule>> nextShaderModules{};
  std::vector<VkPipelineShaderStageCreateInfo> shaderStages{};

  nextShaderModules.reserve(nextDesc.shaders.size());
  shaderStages.reserve(nextDesc.shaders.size());

  for (const auto &shader : nextDesc.shaders) {
    auto module = std::make_unique<res::ShaderModule>(device_);
    module->update(shader.module);

    if (!module->valid()) {
      VULKGRAPH_PIPE_ERROR("Failed to create shader module for pipeline '{}'",
                           nextDesc.name);
    }

    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = shader.stage;
    stage.module = module->module();
    stage.pName = shader.entryPoint.c_str();

    shaderStages.push_back(stage);
    nextShaderModules.push_back(std::move(module));
  }

  VkPipelineVertexInputStateCreateInfo vertexInput{};
  vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  vertexInput.vertexBindingDescriptionCount =
      static_cast<uint32_t>(bindings.size());
  vertexInput.pVertexBindingDescriptions =
      bindings.empty() ? nullptr : bindings.data();
  vertexInput.vertexAttributeDescriptionCount =
      static_cast<uint32_t>(attributes.size());
  vertexInput.pVertexAttributeDescriptions =
      attributes.empty() ? nullptr : attributes.data();

  auto inputAssembly = nextDesc.inputAssembly.createInfo();
  auto tessellation = nextDesc.tessellation.createInfo();
  auto viewport = nextDesc.viewport.createInfo();
  auto rasterization = nextDesc.rasterization.createInfo();
  auto multisample = nextDesc.multisample.createInfo();
  auto depthStencil = nextDesc.depthStencil.createInfo();
  auto colorBlend = nextDesc.colorBlend.createInfo();
  auto dynamicState = nextDesc.dynamicState.createInfo();

  VkPipelineLayoutCreateInfo layoutInfo{};
  layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  layoutInfo.setLayoutCount =
      static_cast<uint32_t>(nextDesc.layout.setLayouts.size());
  layoutInfo.pSetLayouts = nextDesc.layout.setLayouts.empty()
                               ? nullptr
                               : nextDesc.layout.setLayouts.data();
  layoutInfo.pushConstantRangeCount =
      static_cast<uint32_t>(nextDesc.layout.pushConstants.size());
  layoutInfo.pPushConstantRanges = nextDesc.layout.pushConstants.empty()
                                       ? nullptr
                                       : nextDesc.layout.pushConstants.data();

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

  auto next = std::make_shared<Version>(device_, layoutInfo, pipelineInfo,
                                        nextDesc.name);

  shader_modules_ = std::move(nextShaderModules);
  desc_ = std::move(nextDesc);
  version_ = std::move(next);
  ++revision_;

  VULKGRAPH_PIPE_DEBUG("Graphics pipeline '{}' created", desc_.name);
  return true;
}

auto GraphicsPipeline::updateShaders(
    std::vector<GraphicsShaderStageDesc> shaders) -> bool {
  auto desc = desc_;
  desc.shaders = std::move(shaders);
  return update(desc);
}

} // namespace vulkgraph::pipe
