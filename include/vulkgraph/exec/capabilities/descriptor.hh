#pragma once

#include "vulkgraph/pipe/attachment.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/pipe/pipeline_layout.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/texture.hh"
#include <cstdint>
#include <map>
#include <utility>
#include <variant>
#include <vector>

namespace vulkgraph::exec {

class DescriptorCapability {
public:
  explicit DescriptorCapability(const core::Device &device) noexcept;
  virtual ~DescriptorCapability() = default;

  [[nodiscard]] auto descriptorSets(uint32_t frame = 0) const
      -> const std::vector<pipe::DescriptorSet> & {
    return descriptor_sets_.at(frame);
  }

  auto bind(uint32_t set, uint32_t binding, const res::Buffer &buffer)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding, const res::BufferSlice &slice)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding,
            const std::vector<res::UniformBuffer> &buffers)
      -> DescriptorCapability &;
  auto bind(uint32_t set, uint32_t binding, const res::Texture &texture)
      -> DescriptorCapability &;
  void bind(uint32_t set, uint32_t binding, uint32_t frame,
            const pipe::Attachment &attachment);

protected:
  void reflectDescriptors(const util::SpvReflection &shader);
  void allocateDescriptors(uint32_t frames);
  void createDescriptors();
  void destroyDescriptors() noexcept;
  void resetDescriptors() noexcept;
  void flushDescriptors(uint32_t frame);

  // components
  std::vector<pipe::DescriptorSetLayout> set_layouts_{};
  pipe::PipelineLayout layout_;

private:
  // dependencies
  const core::Device &device_;

  // components
  pipe::DescriptorPool descriptor_pool_;
  std::vector<std::vector<pipe::DescriptorSet>> descriptor_sets_{};

  // states
  std::vector<
      std::map<std::pair<uint32_t, uint32_t>,
               std::variant<VkDescriptorBufferInfo, VkDescriptorImageInfo>>>
      resources_{};
  std::vector<bool> dirty_{};
};

} // namespace vulkgraph::exec
