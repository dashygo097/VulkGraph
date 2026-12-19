#pragma once

#include "vulkgraph/logger.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include "vulkgraph/resource/buffers/uniform_buffer.hh"
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace vulkgraph::exec {

class GraphicsPipelineCapability {
public:
  virtual ~GraphicsPipelineCapability() = default;

  [[nodiscard]] virtual auto pipeline() noexcept
      -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> = 0;
  [[nodiscard]] virtual auto pipeline() const noexcept -> std::optional<
      std::reference_wrapper<const pipe::GraphicsPipeline>> = 0;
};

class RenderTargetCapability {
public:
  virtual ~RenderTargetCapability() = default;

  [[nodiscard]] virtual auto target(uint32_t frameIndex) const
      -> const pipe::OffscreenTarget & = 0;
};

class DescriptorSetsCapability {
public:
  virtual ~DescriptorSetsCapability() = default;

  [[nodiscard]] auto descriptorSets(uint32_t frame = 0)
      -> std::vector<pipe::DescriptorSet> & {
    return descriptor_sets_.at(frame);
  }

  [[nodiscard]] auto descriptorSets(uint32_t frame = 0) const
      -> const std::vector<pipe::DescriptorSet> & {
    return descriptor_sets_.at(frame);
  }

  auto uniform(uint32_t set, uint32_t binding,
               const std::vector<res::UniformBuffer> &buffers)
      -> DescriptorSetsCapability & {
    if (descriptor_sets_.empty() || buffers.size() != descriptor_sets_.size()) {
      VULKGRAPH_EXEC_ERROR(
          "Uniform binding requires one buffer per pass frame");
    }
    for (size_t frame = 0; frame < buffers.size(); ++frame) {
      descriptor_sets_[frame].at(set).uniform(binding, buffers[frame]);
    }
    return *this;
  }

  auto texture(uint32_t set, uint32_t binding, const res::Texture2D &texture)
      -> DescriptorSetsCapability & {
    if (descriptor_sets_.empty()) {
      VULKGRAPH_EXEC_ERROR("Configure the pass before binding textures");
    }
    for (auto &sets : descriptor_sets_) {
      sets.at(set).texture(binding, texture);
    }
    return *this;
  }

  auto texture(uint32_t set, uint32_t binding, const res::Cubemap &cubemap)
      -> DescriptorSetsCapability & {
    if (descriptor_sets_.empty()) {
      VULKGRAPH_EXEC_ERROR("Configure the pass before binding textures");
    }
    for (auto &sets : descriptor_sets_) {
      sets.at(set).texture(binding, cubemap);
    }
    return *this;
  }

protected:
  std::vector<std::vector<pipe::DescriptorSet>> descriptor_sets_{};
};

} // namespace vulkgraph::exec
