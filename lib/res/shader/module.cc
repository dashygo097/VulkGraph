#include "vulkgraph/res/shader/module.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/shader/result.hh"

namespace vulkgraph::res {

ShaderModule::ShaderModule(const core::Device &device) : device_(device) {}

ShaderModule::~ShaderModule() { destroy(); }

void ShaderModule::create() {
  if (!desc_.isValid()) {
    VULKGRAPH_RES_ERROR("Invalid shader module descriptor");
    return;
  }

  util::ShaderCompileResult result{};
  switch (desc_.sourceKind) {
  case ShaderModuleSourceKind::SpirvFile:
    result = util::SpvCompiler::compile(desc_.spvCompile);
    break;
  case ShaderModuleSourceKind::Glsl:
    result = util::GlslCompiler::compile(desc_.glslCompile);
    break;
  case ShaderModuleSourceKind::Slang:
    result = util::SlangCompiler::compile(desc_.slangCompile);
    break;
  }

  if (!result) {
    VULKGRAPH_RES_ERROR("Failed to prepare shader '{}': {}", desc_.label(),
                        result.error);
    return;
  }

  if (result.spv.empty()) {
    VULKGRAPH_RES_ERROR("Shader module SPIR-V is empty");
    return;
  }

  VkShaderModuleCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  info.codeSize = result.spv.size() * sizeof(uint32_t);
  info.pCode = result.spv.data();

  if (vkCreateShaderModule(device_.device(), &info, nullptr, &vk_module_) !=
      VK_SUCCESS) {
    VULKGRAPH_RES_ERROR("Failed to create shader module");
    vk_module_ = VK_NULL_HANDLE;
    return;
  }

  VULKGRAPH_RES_DEBUG("Shader module created");
}

void ShaderModule::destroy() {
  if (vk_module_ != VK_NULL_HANDLE) {
    vkDestroyShaderModule(device_.device(), vk_module_, nullptr);
    vk_module_ = VK_NULL_HANDLE;
  }
}

void ShaderModule::update(const ShaderModuleDesc &desc) {
  destroy();
  desc_ = desc;
  create();
}

} // namespace vulkgraph::res
