#include "vulkgraph/util/shader/reflection.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <limits>
#include <spirv_reflect.h>

namespace vulkgraph::util {

auto SpvReflection::parse(const std::vector<uint32_t> &code,
                          std::string_view entryPoint) -> SpvReflection {
  if (code.size() < 5 || code.size() > std::numeric_limits<uint32_t>::max()) {
    VULKGRAPH_UTIL_ERROR("Invalid SPIR-V size for entry point '{}'",
                         entryPoint);
  }

  const spv_reflect::ShaderModule reflection(code,
                                             SPV_REFLECT_MODULE_FLAG_NO_COPY);
  if (reflection.GetResult() != SPV_REFLECT_RESULT_SUCCESS) {
    VULKGRAPH_UTIL_ERROR("SPIR-V reflection failed for entry point '{}': {}",
                         entryPoint, static_cast<int>(reflection.GetResult()));
  }

  const auto &module = reflection.GetShaderModule();
  auto selected = module.entry_point_count;
  for (uint32_t index = 0; index < module.entry_point_count; ++index) {
    if (entryPoint == module.entry_points[index].name) {
      if (selected != module.entry_point_count) {
        VULKGRAPH_UTIL_ERROR("Ambiguous SPIR-V entry point '{}'", entryPoint);
      }
      selected = index;
    }
  }
  if (selected == module.entry_point_count) {
    VULKGRAPH_UTIL_ERROR("SPIR-V entry point '{}' was not found", entryPoint);
  }

  const auto &entry = module.entry_points[selected];
  if (entry.shader_stage == 0) {
    VULKGRAPH_UTIL_ERROR("Unsupported SPIR-V stage for entry point '{}'",
                         entryPoint);
  }

  SpvReflection result;
  result.stage_ = static_cast<VkShaderStageFlagBits>(entry.shader_stage);
  const bool singleEntry = module.entry_point_count == 1;
  const auto setCount =
      singleEntry ? module.descriptor_set_count : entry.descriptor_set_count;
  const auto *sets =
      singleEntry ? module.descriptor_sets : entry.descriptor_sets;
  for (uint32_t index = 0; index < setCount; ++index) {
    const auto &set = sets[index];
    auto &bindings = result.descriptor_sets_[set.set];
    bindings.reserve(set.binding_count);
    for (uint32_t slot = 0; slot < set.binding_count; ++slot) {
      const auto &binding = *set.bindings[slot];
      bindings.push_back(
          {binding.binding,
           static_cast<VkDescriptorType>(binding.descriptor_type),
           binding.count, result.stage_, nullptr});
      if (binding.descriptor_type ==
          SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
        const bool canRead = (binding.decoration_flags &
                              SPV_REFLECT_DECORATION_NON_READABLE) == 0;
        const bool canWrite = (binding.decoration_flags &
                               SPV_REFLECT_DECORATION_NON_WRITABLE) == 0;
        const VkAccessFlags access = (canRead ? VK_ACCESS_SHADER_READ_BIT : 0) |
                                     (canWrite ? VK_ACCESS_SHADER_WRITE_BIT : 0);
        if (access != 0) {
          result.storage_buffer_accesses_.emplace(
              std::pair{set.set, binding.binding}, access);
        }
      }
    }
  }

  uint32_t blockCount{0};
  auto status = reflection.EnumerateEntryPointPushConstantBlocks(
      entry.name, &blockCount, nullptr);
  if (status != SPV_REFLECT_RESULT_SUCCESS) {
    VULKGRAPH_UTIL_ERROR("Could not reflect push constants for '{}': {}",
                         entryPoint, static_cast<int>(status));
  }

  std::vector<SpvReflectBlockVariable *> blocks(blockCount);
  if (!blocks.empty()) {
    status = reflection.EnumerateEntryPointPushConstantBlocks(
        entry.name, &blockCount, blocks.data());
    if (status != SPV_REFLECT_RESULT_SUCCESS) {
      VULKGRAPH_UTIL_ERROR("Could not reflect push constants for '{}': {}",
                           entryPoint, static_cast<int>(status));
    }
  }

  constexpr uint32_t alignment = 4;
  result.push_constants_.reserve(blocks.size());
  for (const auto &block : blocks) {
    uint64_t end = block->offset;
    for (uint32_t index = 0; index < block->member_count; ++index) {
      const auto &member = block->members[index];
      end = std::max(end, static_cast<uint64_t>(member.offset) + member.size);
    }

    const auto offset = block->offset - block->offset % alignment;
    const auto alignedEnd = (end + alignment - 1) / alignment * alignment;
    if (end <= block->offset ||
        alignedEnd > std::numeric_limits<uint32_t>::max()) {
      VULKGRAPH_UTIL_ERROR("Invalid SPIR-V push constant range for '{}'",
                           entryPoint);
    }
    result.push_constants_.push_back(
        {result.stage_, offset, static_cast<uint32_t>(alignedEnd - offset)});
  }

  return result;
}

} // namespace vulkgraph::util
