#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipe/descriptors/set_layout.hh"
#include <optional>
#include <string>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace vulkgraph::pipe {

class PipelineLayout {
public:
  explicit PipelineLayout(
      const core::Device &device,
      const std::vector<DescriptorSetLayout> &setLayouts) noexcept;
  ~PipelineLayout() = default;

  PipelineLayout(const PipelineLayout &) = delete;
  auto operator=(const PipelineLayout &) -> PipelineLayout & = delete;

  void create();
  void destroy() noexcept;
  void reflect(const util::SpvReflection &shader);

  [[nodiscard]] auto supports(const util::SpvReflection &shader) const -> bool;
  [[nodiscard]] auto incompatibility(const util::SpvReflection &shader) const
      -> std::optional<std::string>;
  [[nodiscard]] auto layout() const noexcept -> VkPipelineLayout {
    return static_cast<VkPipelineLayout>(layout_.get());
  }

private:
  // dependencies
  const core::Device &device_;
  const std::vector<DescriptorSetLayout> &set_layouts_;

  // components
  std::vector<VkPushConstantRange> push_constants_{};
  vk::UniquePipelineLayout layout_{};
};

} // namespace vulkgraph::pipe
