#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <utility>

namespace vulkgraph::exec {

ComputePass::ComputePass(std::string name, const core::Device &device,
                         pipe::PipelineCache &pipelineCache)
    : Pass(std::move(name)),
      ComputePipelineCapability(device, pipelineCache, pipeline_desc_,
                                Pass::name()),
      device_(device) {
  add(static_cast<ComputePipelineCapability &>(*this));
}

ComputePass::~ComputePass() = default;

void ComputePass::update(const ComputePassDesc &desc) {
  ensureConfigurable();

  validate(desc);

  pipeline_desc_ = desc.pipeline;
  groups_ = desc.groupCount;

  Pass::update();
}

void ComputePass::onRecord(VkCommandBuffer commands) {
  vkCmdDispatch(commands, groups_.width, groups_.height, groups_.depth);
}

auto ComputePass::buffers() const
    -> std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> {
  const auto declared = Pass::buffers();
  auto accesses = declared;
  constexpr auto computeStages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                 VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  constexpr auto readAccess =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
  constexpr auto writeAccess =
      VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  for (const auto &access : storageAccesses()) {
    const auto &slice = access.first;
    const auto &reflected = access.second;
    if (reflected.srcAccessMask && reflected.dstAccessMask &&
        std::any_of(declared.begin(), declared.end(),
                    [&](const auto &entry) -> bool {
                      const auto &[range, scope] = entry;
                      const bool covers = range.buffer() == slice.buffer() &&
                                          range.offset() <= slice.offset() &&
                                          range.offset() + range.size() >=
                                              slice.offset() + slice.size();
                      const bool reads = (scope.dstStageMask & computeStages) &&
                                         (scope.dstAccessMask & readAccess);
                      const bool writes = (scope.srcStageMask & computeStages) &&
                                          (scope.srcAccessMask & writeAccess);
                      return covers && (reads || writes);
                    })) {
      continue;
    }
    const auto existing = std::find_if(
        accesses.begin(), accesses.end(), [&slice](const auto &entry) -> bool {
          const auto &declared = entry.first;
          return declared.buffer() == slice.buffer() &&
                 declared.offset() == slice.offset() &&
                 declared.size() == slice.size();
        });
    if (existing == accesses.end()) {
      accesses.emplace_back(slice, reflected);
      continue;
    }
    auto &scope = existing->second;
    scope.srcStageMask |= reflected.srcStageMask;
    scope.srcAccessMask |= reflected.srcAccessMask;
    scope.dstStageMask |= reflected.dstStageMask;
    scope.dstAccessMask |= reflected.dstAccessMask;
  }
  return accesses;
}

void ComputePass::validate(const ComputePassDesc &desc) const {
  if (!desc.pipeline.isValid()) {
    VULKGRAPH_EXEC_ERROR("ComputePass '{}' has an invalid pipeline descriptor",
                         name());
  }

  const auto &limits = device_.properties().limits.maxComputeWorkGroupCount;
  const auto &groups = desc.groupCount;
  if (groups.width == 0 || groups.width > limits[0] || groups.height == 0 ||
      groups.height > limits[1] || groups.depth == 0 ||
      groups.depth > limits[2]) {
    VULKGRAPH_EXEC_ERROR("ComputePass '{}' has invalid dispatch group counts",
                         name());
  }
}

} // namespace vulkgraph::exec
