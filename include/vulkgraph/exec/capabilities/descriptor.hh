#pragma once

#include "vulkgraph/exec/capabilities/capacity.hh"
#include "vulkgraph/pipe/descriptors/sets.hh"
#include "vulkgraph/pipe/pipeline_layout.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/texture.hh"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace vulkgraph::exec {

class DescriptorCapability : public Capacity {
public:
  explicit DescriptorCapability(const core::Device &device,
                                std::string name = "unnamed");
  ~DescriptorCapability() override = default;

  auto bind(uint32_t set, uint32_t binding, const res::Buffer &buffer)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding, const res::BufferSlice &slice)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding, const pipe::OffscreenTarget &target,
            VkImageAspectFlagBits aspect = VK_IMAGE_ASPECT_COLOR_BIT)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding, const res::Texture &texture)
      -> DescriptorCapability &;

  [[nodiscard]] auto sets() noexcept -> pipe::DescriptorSets & { return sets_; }
  [[nodiscard]] auto sets() const noexcept -> const pipe::DescriptorSets & {
    return sets_;
  }
  [[nodiscard]] auto layouts() const noexcept
      -> const std::vector<pipe::DescriptorSetLayout> & {
    return set_layouts_;
  }

protected:
  explicit DescriptorCapability(const core::Device &device,
                                util::SpvReflection shader,
                                std::string name = "unnamed");
  void onUpdate() override;
  void onCreate() override;
  void onBegin(VkCommandBuffer commands) override;
  void onDestroy() noexcept override;

  void reflectDescriptors(const util::SpvReflection &shader);
  void createLayouts();
  void resetDescriptors() noexcept;

  [[nodiscard]] auto buffer(uint32_t set, uint32_t binding) const
      -> std::optional<res::BufferSlice>;

  [[nodiscard]] auto layout() const noexcept -> const pipe::PipelineLayout & {
    return layout_;
  }

private:
  // dependencies
  const core::Device &device_;

  // components
  const std::string name_;
  std::vector<pipe::DescriptorSetLayout> set_layouts_{};
  pipe::PipelineLayout layout_;
  pipe::DescriptorSets sets_{set_layouts_};
  std::optional<util::SpvReflection> shader_{};

  // states
  std::map<std::pair<uint32_t, uint32_t>,
           std::variant<
               VkDescriptorImageInfo, res::BufferSlice,
               std::reference_wrapper<const res::UniformBuffer>,
               std::pair<std::reference_wrapper<const pipe::OffscreenTarget>,
                         VkImageAspectFlagBits>>>
      resources_{};
  std::map<std::pair<VkDescriptorSet, uint32_t>, res::Buffer> uploads_{};
  VkPipelineBindPoint bind_point_{VK_PIPELINE_BIND_POINT_GRAPHICS};

  [[nodiscard]] auto type(uint32_t set, uint32_t binding) const
      -> VkDescriptorType;
};

} // namespace vulkgraph::exec
