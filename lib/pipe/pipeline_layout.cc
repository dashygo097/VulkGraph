#include "vulkgraph/pipe/pipeline_layout.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>

namespace vulkgraph::pipe {

PipelineLayout::PipelineLayout(
    const core::Device &device,
    const std::vector<DescriptorSetLayout> &setLayouts) noexcept
    : device_(device), set_layouts_(setLayouts) {}

void PipelineLayout::reflect(const util::SpvReflection &shader) {
  if (layout_) {
    VULKGRAPH_PIPE_ERROR(
        "Destroy the pipeline layout before reflecting push constants");
  }

  const auto limit = device_.properties().limits.maxPushConstantsSize;
  for (const auto &range : shader.pushConstants()) {
    if (range.stageFlags != shader.stage() || range.size == 0 ||
        range.offset % 4 != 0 || range.size % 4 != 0 || range.offset >= limit ||
        range.size > limit - range.offset) {
      VULKGRAPH_PIPE_ERROR(
          "Invalid push constant range at offset {} with size {}", range.offset,
          range.size);
    }
    const auto existing =
        std::find_if(push_constants_.begin(), push_constants_.end(),
                     [&range](const VkPushConstantRange &entry) -> bool {
                       return entry.stageFlags == range.stageFlags;
                     });
    if (existing == push_constants_.end()) {
      push_constants_.push_back(range);
    } else {
      const auto end = std::max(existing->offset + existing->size,
                                range.offset + range.size);
      existing->offset = std::min(existing->offset, range.offset);
      existing->size = end - existing->offset;
    }
  }
}

void PipelineLayout::create() {
  if (layout_) {
    return;
  }

  if (set_layouts_.size() >
      device_.properties().limits.maxBoundDescriptorSets) {
    VULKGRAPH_PIPE_ERROR("Pipeline layout exceeds the descriptor set limit");
  }

  std::vector<VkDescriptorSetLayout> layouts;
  layouts.reserve(set_layouts_.size());
  for (const auto &set : set_layouts_) {
    if (set.layout() == VK_NULL_HANDLE) {
      VULKGRAPH_PIPE_ERROR("Descriptor set layout {} has not been created",
                           layouts.size());
    }
    layouts.push_back(set.layout());
  }

  std::vector<VkPushConstantRange> ranges;
  ranges.reserve(push_constants_.size());
  for (const auto &range : push_constants_) {
    const auto existing = std::find_if(
        ranges.begin(), ranges.end(),
        [&range](const VkPushConstantRange &entry) -> bool {
          return entry.offset == range.offset && entry.size == range.size;
        });
    if (existing == ranges.end()) {
      ranges.push_back(range);
    } else {
      existing->stageFlags |= range.stageFlags;
    }
  }

  VkPipelineLayoutCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  info.setLayoutCount = static_cast<uint32_t>(layouts.size());
  info.pSetLayouts = layouts.data();
  info.pushConstantRangeCount = static_cast<uint32_t>(ranges.size());
  info.pPushConstantRanges = ranges.data();

  const auto device = device_.device();
  VkPipelineLayout layout = VK_NULL_HANDLE;
  const auto result = vkCreatePipelineLayout(device, &info, nullptr, &layout);
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR(
        "Failed to create Vulkan pipeline layout. VkResult: {}",
        static_cast<int>(result));
  }
  layout_ =
      vk::UniquePipelineLayout{vk::PipelineLayout{layout}, vk::Device{device}};
}

void PipelineLayout::destroy() noexcept {
  layout_.reset();
  push_constants_.clear();
}

auto PipelineLayout::supports(const util::SpvReflection &shader) const -> bool {
  return !incompatibility(shader);
}

auto PipelineLayout::incompatibility(const util::SpvReflection &shader) const
    -> std::optional<std::string> {
  for (const auto &[set, reflected] : shader.descriptorSets()) {
    if (set >= set_layouts_.size()) {
      return fmt::format("descriptor set {} is not in the current layout", set);
    }
    const auto &layout = set_layouts_[set];
    if (!layout.supports(reflected)) {
      for (const auto &binding : reflected) {
        if (!layout.supports({binding})) {
          return fmt::format(
              "set {}, binding {} requires type {}, count {}, stages 0x{:x}",
              set, binding.binding, static_cast<int>(binding.descriptorType),
              binding.descriptorCount, binding.stageFlags);
        }
      }
    }
  }
  for (const auto &range : shader.pushConstants()) {
    if (std::none_of(push_constants_.begin(), push_constants_.end(),
                     [&range](const VkPushConstantRange &entry) {
                       const uint64_t end =
                           static_cast<uint64_t>(range.offset) + range.size;
                       const uint64_t covered =
                           static_cast<uint64_t>(entry.offset) + entry.size;
                       return entry.offset <= range.offset && covered >= end &&
                              (entry.stageFlags & range.stageFlags) ==
                                  range.stageFlags;
                     })) {
      return fmt::format(
          "push constants at offset {} with size {} and stages 0x{:x} "
          "are not covered by the current layout",
          range.offset, range.size, range.stageFlags);
    }
  }
  return std::nullopt;
}

} // namespace vulkgraph::pipe
