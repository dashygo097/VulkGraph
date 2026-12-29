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
  for (const auto &[set, reflected] : shader.descriptorSets()) {
    if (set >= set_layouts_.size() || !set_layouts_[set].supports(reflected)) {
      return false;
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
      return false;
    }
  }
  return true;
}

} // namespace vulkgraph::pipe
