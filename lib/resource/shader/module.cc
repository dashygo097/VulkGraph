#include "vulkgraph/resource/shader/module.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/io.hh"
#include <exception>
#include <utility>

namespace vulkgraph::res {

ShaderModule::ShaderModule(const core::Device &device) : device_(device) {}

ShaderModule::~ShaderModule() { destroy(); }

void ShaderModule::create() {
  if (!desc_.isValid()) {
    VULKGRAPH_RES_ERROR("Invalid shader module descriptor");
    return;
  }

  auto code = loadSpirv();

  if (code.empty()) {
    VULKGRAPH_RES_ERROR("Shader module SPIR-V is empty");
    return;
  }

  VkShaderModuleCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  info.codeSize = code.size() * sizeof(uint32_t);
  info.pCode = code.data();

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

auto ShaderModule::loadSpirv() const -> std::vector<uint32_t> {
  switch (desc_.sourceKind) {
  case ShaderModuleSourceKind::SpirvCode:
    return desc_.spirv;

  case ShaderModuleSourceKind::SpirvFile:
    try {
      return util::fread_uint32(desc_.spirvPath);
    } catch (const std::exception &e) {
      VULKGRAPH_RES_ERROR("Failed to read SPIR-V file '{}': {}",
                          desc_.spirvPath, e.what());
      return {};
    }

  case ShaderModuleSourceKind::Glsl: {
    auto result = util::GlslCompiler::compile(desc_.glslCompile);

    if (!result) {
      VULKGRAPH_RES_ERROR("Shader compilation failed '{}': {}",
                          desc_.glslCompile.label, result.error);
      return {};
    }

    return std::move(result.spv);
  }

  case ShaderModuleSourceKind::Slang: {
    auto result = util::SlangCompiler::compile(desc_.slangCompile);

    if (!result) {
      VULKGRAPH_RES_ERROR("Slang compilation failed '{}': {}",
                          desc_.slangCompile.label, result.error);
      return {};
    }

    return std::move(result.spv);
  }
  }

  return {};
}

} // namespace vulkgraph::res
