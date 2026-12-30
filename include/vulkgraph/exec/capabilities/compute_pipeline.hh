#pragma once

#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/pipe/compute_pipeline.hh"

namespace vulkgraph::exec {

class ComputePipelineCapability : public DescriptorCapability {
public:
  ~ComputePipelineCapability() override = default;

protected:
  explicit ComputePipelineCapability(const core::Device &device,
                                     pipe::PipelineCache &cache,
                                     const pipe::ComputePipelineDesc &desc,
                                     const std::string &name = "unnamed");

  [[nodiscard]] auto storageAccesses() const
      -> std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>>;

private:
  void onUpdate() override;
  void onCreate() override;
  void onDestroy() noexcept override;
  void onBegin(VkCommandBuffer commands) override;

  // dependencies
  const pipe::ComputePipelineDesc &desc_;

  // components
  pipe::ComputePipeline pipeline_;
};

} // namespace vulkgraph::exec
