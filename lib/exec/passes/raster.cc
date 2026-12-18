#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <utility>

namespace vulkgraph::exec {

RasterPass::RasterPass(std::string name, Executor &executor,
                       const core::Device &device)
    : Pass(std::move(name)), executor_(executor), device_(device),
      descriptor_pool_(device), pipeline_(device) {}

RasterPass::~RasterPass() { destroy(); }

void RasterPass::create() {
  validate(desc_);
  for (const auto &[mesh, instances, firstInstance] : meshes_) {
    const auto &source = mesh.get();
    source.validate(desc_.pipeline.vertexBindings, instances,
                    source.indexBuffer(), firstInstance);
  }

  target_ = std::make_unique<pipe::OffscreenTarget>(device_);
  target_->update(desc_.target);

  if (!descriptor_pool_.valid() && !desc_.descriptorLayouts.empty()) {
    descriptor_pool_.create();
    for (auto &sets : descriptor_sets_) {
      for (auto &set : sets) {
        set.create();
      }
    }
  }

  auto pipeline = desc_.pipeline;
  pipeline.rendering(desc_.target);
  if (pipeline.layout.setLayouts.empty()) {
    for (const auto &set : descriptor_sets_.front()) {
      pipeline.layout.setLayouts.push_back(set.layout());
    }
  } else if (pipeline.layout.setLayouts.size() <
             descriptor_sets_.front().size()) {
    VULKGRAPH_EXEC_ERROR(
        "Pass '{}' has more descriptor sets than its pipeline layout", name());
  }
  pipeline_.update(pipeline);
}

void RasterPass::destroy() noexcept {
  pipeline_.destroy();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
  target_.reset();
}

void RasterPass::update(const RasterPassDesc &desc) {
  ensureConfigurable();
  if (target_ || pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "RasterPass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }
  validate(desc);
  for (const auto &[mesh, instances, firstInstance] : meshes_) {
    const auto &source = mesh.get();
    source.validate(desc.pipeline.vertexBindings, instances,
                    source.indexBuffer(), firstInstance);
  }
  const auto frames = executor_.framesInFlight();
  descriptor_sets_.clear();
  descriptor_pool_.update(
      pipe::DescriptorPoolDesc::sets(desc.descriptorLayouts, frames));
  descriptor_sets_.resize(frames);
  for (const auto &layoutDesc : desc.descriptorLayouts) {
    auto sets = descriptor_pool_.allocate(layoutDesc, frames);
    for (uint32_t frame = 0; frame < frames; ++frame) {
      descriptor_sets_[frame].push_back(std::move(sets[frame]));
    }
  }
  desc_ = desc;
}

void RasterPass::resize(VkExtent2D extent) {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' must be created before resize",
                         name());
  }
  target_->resize(extent);
  desc_.target = desc_.target.resolve(extent);
}

auto RasterPass::mesh(const scene::IMesh &mesh, uint32_t instanceCount,
                      uint32_t firstInstance) -> RasterPass & {
  const auto &bindings = pipeline_.valid() ? pipeline_.vertexBindings()
                                           : desc_.pipeline.vertexBindings;
  mesh.validate(bindings, instanceCount, mesh.indexBuffer(), firstInstance);
  const auto existing =
      std::find_if(meshes_.begin(), meshes_.end(),
                   [&mesh, firstInstance](const auto &entry) -> bool {
                     return &std::get<0>(entry).get() == &mesh &&
                            std::get<2>(entry) == firstInstance;
                   });
  if (existing == meshes_.end()) {
    meshes_.emplace_back(std::cref(mesh), instanceCount, firstInstance);
  } else {
    std::get<1>(*existing) = instanceCount;
  }
  return *this;
}

void RasterPass::record() {
  if (!target_ || !pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' recorded before create", name());
  }

  executor_.beginRendering(*target_);

  executor_.bindPipeline(pipeline_);
  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;
  for (auto &set : descriptorSets(executor_.frameSlot())) {
    set.flush();
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline_.layout(), setIndex++, 1, &handle, 0,
                            nullptr);
  }
  const auto &bindings = pipeline_.vertexBindings();
  for (const auto &[mesh, instances, firstInstance] : meshes_) {
    const auto &source = mesh.get();
    const auto indices = source.indexBuffer();
    source.validate(bindings, instances, indices, firstInstance);
    for (const auto &binding : bindings) {
      executor_.bindVertexBuffer(binding.binding,
                                 source.stream(binding.binding)->get());
    }
    executor_.drawIndexed(indices->get(), instances, firstInstance);
  }

  executor_.endRendering();
}

auto RasterPass::target(uint32_t) const -> const pipe::OffscreenTarget & {
  if (!target_) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' target requested before create",
                         name());
  }

  return *target_;
}

void RasterPass::validate(const RasterPassDesc &desc) const {
  if (!desc.target.isValid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' has an invalid target descriptor",
                         name());
  }
  if (!desc.pipeline.isValid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' has an invalid pipeline descriptor",
                         name());
  }
}

auto RasterPass::pipeline() noexcept
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

auto RasterPass::pipeline() const noexcept
    -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

} // namespace vulkgraph::exec
