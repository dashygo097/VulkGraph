#include "vulkgraph/pipe/descriptors/set_layout.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <utility>

namespace vulkgraph::pipe {

DescriptorSetLayout::DescriptorSetLayout(const core::Device &device) noexcept
    : device_(device) {}

void DescriptorSetLayout::create() {
  if (layout_) {
    return;
  }

  VkDescriptorSetLayoutCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  info.bindingCount = static_cast<uint32_t>(bindings_.size());
  info.pBindings = bindings_.data();

  const auto device = device_.device();
  VkDescriptorSetLayout layout = VK_NULL_HANDLE;
  const auto result =
      vkCreateDescriptorSetLayout(device, &info, nullptr, &layout);
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_ERROR("Failed to create descriptor set layout. VkResult: {}",
                         static_cast<int>(result));
  }
  layout_ = vk::UniqueDescriptorSetLayout{vk::DescriptorSetLayout{layout},
                                          vk::Device{device}};
}

void DescriptorSetLayout::destroy() noexcept { layout_.reset(); }

void DescriptorSetLayout::reflect(const util::SpvReflection &shader,
                                  uint32_t set) {
  if (layout_) {
    VULKGRAPH_PIPE_ERROR(
        "Destroy the descriptor set layout before reflecting set {}", set);
  }

  const auto &sets = shader.descriptorSets();
  const auto reflected = sets.find(set);
  if (reflected == sets.end()) {
    VULKGRAPH_PIPE_ERROR("Shader has no descriptor set {}", set);
  }

  auto next = bindings_;
  for (const auto &binding : reflected->second) {
    if (binding.descriptorCount != 1 || binding.stageFlags == 0) {
      VULKGRAPH_PIPE_ERROR("Shader set {}, binding {} requires one descriptor "
                           "and nonzero stages",
                           set, binding.binding);
    }
    switch (binding.descriptorType) {
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
    case VK_DESCRIPTOR_TYPE_SAMPLER:
      break;
    default:
      VULKGRAPH_PIPE_ERROR(
          "Unsupported descriptor type {} at set {}, binding {}",
          static_cast<int>(binding.descriptorType), set, binding.binding);
    }
    const auto existing = std::find_if(
        next.begin(), next.end(), [&binding](const auto &entry) -> bool {
          return entry.binding == binding.binding;
        });
    if (existing == next.end()) {
      next.push_back(binding);
    } else {
      if (existing->descriptorType != binding.descriptorType ||
          existing->descriptorCount != binding.descriptorCount) {
        VULKGRAPH_PIPE_ERROR(
            "Shaders disagree on descriptor set {}, binding {}", set,
            binding.binding);
      }
      existing->stageFlags |= binding.stageFlags;
    }
  }
  bindings_ = std::move(next);
}

auto DescriptorSetLayout::supports(
    const std::vector<VkDescriptorSetLayoutBinding> &bindings) const -> bool {
  for (const auto &binding : bindings) {
    const auto entry =
        std::find_if(bindings_.begin(), bindings_.end(),
                     [&binding](const auto &declared) -> bool {
                       return declared.binding == binding.binding;
                     });
    if (entry == bindings_.end() ||
        entry->descriptorType != binding.descriptorType ||
        entry->descriptorCount != binding.descriptorCount ||
        (entry->stageFlags & binding.stageFlags) != binding.stageFlags) {
      return false;
    }
  }
  return true;
}

} // namespace vulkgraph::pipe
