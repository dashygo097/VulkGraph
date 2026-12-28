#pragma once

#include <cstdint>
#include <map>
#include <string_view>
#include <vector>
#include <vulkan/vulkan.h>

namespace vulkgraph::util {

class SpvReflection {
public:
  [[nodiscard]] static auto parse(const std::vector<uint32_t> &code,
                                  std::string_view entryPoint) -> SpvReflection;

  [[nodiscard]] auto stage() const noexcept -> VkShaderStageFlagBits {
    return stage_;
  }

  [[nodiscard]] auto descriptorSets() const noexcept
      -> const std::map<uint32_t, std::vector<VkDescriptorSetLayoutBinding>> & {
    return descriptor_sets_;
  }

  [[nodiscard]] auto pushConstants() const noexcept
      -> const std::vector<VkPushConstantRange> & {
    return push_constants_;
  }

private:
  SpvReflection() = default;

  // components
  VkShaderStageFlagBits stage_{};
  std::map<uint32_t, std::vector<VkDescriptorSetLayoutBinding>>
      descriptor_sets_{};
  std::vector<VkPushConstantRange> push_constants_{};
};

} // namespace vulkgraph::util
