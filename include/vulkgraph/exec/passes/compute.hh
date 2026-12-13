#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipeline/compute_pipeline.hh"
#include "vulkgraph/pipeline/descriptors/pool.hh"
#include "vulkgraph/pipeline/descriptors/set.hh"
#include "vulkgraph/resource/shader/module.hh"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

struct ComputePassDesc {
  std::vector<pipe::DescriptorSetDesc> descriptorLayouts{};
  pipe::ComputePipelineDesc pipeline{};
  VkExtent3D groupCount{1, 1, 1};

  auto layout(uint32_t setIndex) -> pipe::DescriptorSetDesc & {
    if (setIndex >= descriptorLayouts.size()) {
      descriptorLayouts.resize(static_cast<size_t>(setIndex) + 1);
    }
    return descriptorLayouts[setIndex];
  }

  auto storage(uint32_t setIndex, uint32_t binding) -> ComputePassDesc & {
    layout(setIndex).storage(binding, VK_SHADER_STAGE_COMPUTE_BIT);
    return *this;
  }

  auto storageImage(uint32_t setIndex, uint32_t binding) -> ComputePassDesc & {
    layout(setIndex).storageImage(binding, VK_SHADER_STAGE_COMPUTE_BIT);
    return *this;
  }

  auto uniform(uint32_t setIndex, uint32_t binding) -> ComputePassDesc & {
    layout(setIndex).uniform(binding, VK_SHADER_STAGE_COMPUTE_BIT);
    return *this;
  }

  auto texture(uint32_t setIndex, uint32_t binding) -> ComputePassDesc & {
    layout(setIndex).texture(binding, VK_SHADER_STAGE_COMPUTE_BIT);
    return *this;
  }

  auto shader(std::string name, res::ShaderModuleDesc shaderDesc)
      -> ComputePassDesc & {
    pipeline.name = std::move(name);
    pipeline.shader = std::move(shaderDesc);
    return *this;
  }

  auto dispatchX(uint32_t X) -> ComputePassDesc & {
    return dispatchXYZ(X, 1, 1);
  }

  auto dispatchXY(uint32_t X, uint32_t Y) -> ComputePassDesc & {
    return dispatchXYZ(X, Y, 1);
  }

  auto dispatchXYZ(uint32_t X, uint32_t Y, uint32_t Z) -> ComputePassDesc & {
    groupCount = {X, Y, Z};
    return *this;
  }

  auto dispatch1D(uint32_t localSize, uint32_t elementCount)
      -> ComputePassDesc & {
    return dispatchX(groupsFor(localSize, elementCount));
  }

  auto dispatch2D(uint32_t localSizeX, uint32_t elementCountX,
                  uint32_t localSizeY, uint32_t elementCountY)
      -> ComputePassDesc & {
    return dispatchXY(groupsFor(localSizeX, elementCountX),
                      groupsFor(localSizeY, elementCountY));
  }

  auto dispatch3D(uint32_t localSizeX, uint32_t elementCountX,
                  uint32_t localSizeY, uint32_t elementCountY,
                  uint32_t localSizeZ, uint32_t elementCountZ)
      -> ComputePassDesc & {
    return dispatchXYZ(groupsFor(localSizeX, elementCountX),
                       groupsFor(localSizeY, elementCountY),
                       groupsFor(localSizeZ, elementCountZ));
  }

private:
  static auto groupsFor(uint32_t localSize, uint32_t elementCount) -> uint32_t {
    return localSize == 0
               ? 0
               : elementCount / localSize + (elementCount % localSize != 0);
  }
};

class ComputePass final : public Pass, public DescriptorSetsCapability {
public:
  explicit ComputePass(std::string name, Executor &executor,
                       const core::Device &device);
  ~ComputePass() override;

  ComputePass(const ComputePass &) = delete;
  auto operator=(const ComputePass &) -> ComputePass & = delete;

  void update(const ComputePassDesc &desc);

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_COMPUTE_BIT;
  }

  void create() override;
  void destroy() noexcept override;
  void record() override;

  // dependencies
  Executor &executor_;

  // components
  pipe::DescriptorPool descriptor_pool_;
  ComputePassDesc desc_{};
  pipe::ComputePipeline pipeline_;

  void validate(const ComputePassDesc &desc) const;
};

} // namespace vulkgraph::exec
