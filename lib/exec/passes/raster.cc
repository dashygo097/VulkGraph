#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/scene.hh"
#include <algorithm>
#include <limits>
#include <utility>

namespace vulkgraph::exec {

RasterPass::RasterPass(std::string name, Executor &executor,
                       const core::Device &device,
                       pipe::PipelineCache &pipelineCache)
    : Pass(std::move(name)), DescriptorCapability(device), executor_(executor),
      device_(device), pipeline_(device, layout_, pipelineCache) {}

RasterPass::~RasterPass() { destroy(); }

void RasterPass::onCreate() {
  validate(desc_);
  if (!target_) {
    target_ = std::make_unique<pipe::OffscreenTarget>(device_);
    target_->update(desc_.target);
  }
  if (!pipeline_.valid()) {
    pipeline_.create();
  }
  createDescriptors();
}

void RasterPass::onDestroy() noexcept {
  pipeline_.destroy();
  destroyDescriptors();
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
  auto target = std::make_unique<pipe::OffscreenTarget>(device_);
  target->update(desc.target);
  auto pipeline = desc.pipeline;
  pipeline.rendering(desc.target);
  pipeline_.update(pipeline);
  resetDescriptors();
  for (const auto &module : pipeline_.shaderModules()) {
    reflectDescriptors(*module->reflection());
  }
  allocateDescriptors(executor_.framesInFlight());
  pipeline_.create();
  target_ = std::move(target);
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

auto RasterPass::mesh(const scene::Mesh &mesh, uint32_t instanceCount,
                      uint32_t firstInstance) -> RasterPass & {
  if (mesh.indexBuffer().buffer() == VK_NULL_HANDLE || instanceCount == 0) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' requires indexed geometry and "
                         "at least one instance",
                         name());
  }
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

auto RasterPass::scene(const scene::Scene &scene) noexcept -> RasterPass & {
  scene_ = scene;
  return *this;
}

void RasterPass::clear() noexcept {
  meshes_.clear();
  scene_.reset();
}

void RasterPass::record() {
  if (!target_ || !pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR("RasterPass '{}' recorded before create", name());
  }

  const auto frame = executor_.frameSlot();
  flushDescriptors(frame);
  executor_.beginRendering(*target_);
  executor_.bindPipeline(pipeline_, layout_);

  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;
  for (const auto &set : descriptorSets(frame)) {
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            layout_.layout(), setIndex++, 1, &handle, 0,
                            nullptr);
  }

  for (const auto &[mesh, instances, firstInstance] : meshes_) {
    executor_.drawIndices(mesh.get(), instances, firstInstance);
  }

  if (scene_) {
    const auto &scene = scene_->get();
    const auto instances = scene.instances();
    if (instances.size() > std::numeric_limits<uint32_t>::max()) {
      VULKGRAPH_EXEC_ERROR("RasterPass '{}' has too many scene instances",
                           name());
    }
    for (uint32_t first = 0; first < instances.size();) {
      const auto &mesh = scene.node(instances[first]).mesh();
      uint32_t end = first + 1;
      while (end < instances.size() &&
             &scene.node(instances[end]).mesh() == &mesh) {
        ++end;
      }
      executor_.drawIndices(mesh, end - first, first);
      first = end;
    }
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
