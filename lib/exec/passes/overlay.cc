#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace vulkgraph::exec {

OverlayPass::OverlayPass(std::string name, Executor &executor,
                         const core::Device &device,
                         pipe::PipelineCache &pipelineCache,
                         const core::CommandPool &commandPool,
                         const Pass &source)
    : Pass(std::move(name)), DescriptorCapability(device), executor_(executor),
      device_(device), command_pool_(commandPool), source_(source),
      pipeline_(device, layout_, pipelineCache) {
  dependsOn(source_);
}

OverlayPass::~OverlayPass() { destroy(); }

void OverlayPass::update(const OverlayPassDesc &desc) {
  ensureConfigurable();
  if (pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' must be destroyed before updating its "
        "configuration",
        name());
  }
  validate(desc);
  auto pipeline = desc.pipeline;
  pipeline.rendering(target(0).color().format(), validateTargets());
  pipeline_.update(pipeline);
  resetDescriptors();
  for (const auto &module : pipeline_.shaderModules()) {
    reflectDescriptors(*module->reflection());
  }
  allocateDescriptors(executor_.framesInFlight());
  pipeline_.create();
  desc_ = desc;
}

void OverlayPass::onCreate() {
  validate(desc_);
  if (!pipeline_.valid()) {
    auto pipeline = desc_.pipeline;
    pipeline.rendering(target(0).color().format(), validateTargets());
    pipeline_.update(pipeline);
    pipeline_.create();
  }
  createDescriptors();
  if (mesh_) {
    const auto &mesh = mesh_->get();
    line_indices_ = createIndices(mesh.indexBuffer());
    mesh_revision_ = mesh.revision();
  }
}

void OverlayPass::onDestroy() noexcept {
  line_indices_.reset();
  pipeline_.destroy();
  destroyDescriptors();
}

auto OverlayPass::mesh(const scene::Mesh &mesh, uint32_t instances,
                       uint32_t firstInstance) -> OverlayPass & {
  const auto &triangles = mesh.indexBuffer();
  if (triangles.buffer() == VK_NULL_HANDLE || instances == 0) {
    VULKGRAPH_EXEC_ERROR("OverlayPass '{}' requires indexed geometry and "
                         "at least one instance",
                         name());
  }
  if (triangles.indices().size() % 3 != 0) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires triangle-list source meshes", name());
  }
  if (pipeline_.valid() &&
      (!mesh_ || &mesh_->get() != &mesh || mesh_revision_ != mesh.revision())) {
    auto next = createIndices(triangles);
    if (line_indices_) {
      device_.waitIdle();
    }
    line_indices_ = std::move(next);
    mesh_revision_ = mesh.revision();
  }
  mesh_ = std::cref(mesh);
  instances_ = instances;
  first_instance_ = firstInstance;
  return *this;
}

void OverlayPass::clear() {
  if (line_indices_) {
    device_.waitIdle();
    line_indices_.reset();
  }
  mesh_.reset();
}

auto OverlayPass::target(uint32_t frameIndex) const
    -> const pipe::OffscreenTarget & {
  const auto target = source_.capability<RenderTargetCapability>();
  if (!target) {
    VULKGRAPH_EXEC_ERROR("Overlay source '{}' has no render target",
                         source_.name());
  }
  return target->get().target(frameIndex);
}

void OverlayPass::record() {
  if (!pipeline_.valid()) {
    VULKGRAPH_EXEC_ERROR("OverlayPass '{}' recorded before create", name());
  }
  if (!visible_ || !mesh_) {
    return;
  }

  if (!line_indices_) {
    VULKGRAPH_EXEC_ERROR("OverlayPass '{}' selected mesh has no line indices",
                         name());
  }
  const auto &mesh = mesh_->get();
  if (mesh_revision_ != mesh.revision()) {
    auto next = createIndices(mesh.indexBuffer());
    device_.waitIdle();
    line_indices_ = std::move(next);
    mesh_revision_ = mesh.revision();
  }
  const auto &output = target(executor_.frameSlot());
  VkImageAspectFlags aspects = VK_IMAGE_ASPECT_COLOR_BIT;
  if (pipeline_.depthFormat() != VK_FORMAT_UNDEFINED) {
    aspects |= VK_IMAGE_ASPECT_DEPTH_BIT;
  }
  if (pipeline_.stencilFormat() != VK_FORMAT_UNDEFINED) {
    aspects |= VK_IMAGE_ASPECT_STENCIL_BIT;
  }
  const auto frame = executor_.frameSlot();
  flushDescriptors(frame);
  executor_.beginRendering(output, VK_ATTACHMENT_LOAD_OP_LOAD, aspects);
  executor_.bindPipeline(pipeline_, layout_);
  const auto commands = executor_.commandBuffer();
  uint32_t setIndex = 0;
  for (const auto &set : descriptorSets(frame)) {
    const auto handle = set.set();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            layout_.layout(), setIndex++, 1, &handle, 0,
                            nullptr);
  }
  executor_.bindVertices(mesh);
  executor_.drawIndexed(*line_indices_, instances_, first_instance_);
  executor_.endRendering();
}

auto OverlayPass::validateTargets() const -> VkFormat {
  const auto &first = target(0);
  const auto &depthState = desc_.pipeline.depthStencil;
  const bool useDepthStencil =
      depthState.depthTestEnable || depthState.depthWriteEnable ||
      depthState.depthBoundsTestEnable || depthState.stencilTestEnable;
  for (uint32_t frame = 0; frame < executor_.framesInFlight(); ++frame) {
    const auto &output = target(frame);
    if (!output.hasColor() || output.extent().width != first.extent().width ||
        output.extent().height != first.extent().height ||
        output.color().format() != first.color().format() ||
        output.color().storeOp() != VK_ATTACHMENT_STORE_OP_STORE) {
      VULKGRAPH_EXEC_ERROR(
          "OverlayPass '{}' requires matching preserved color targets", name());
    }
    if (useDepthStencil &&
        (!output.hasDepthStencil() ||
         output.depthStencil().format() != first.depthStencil().format() ||
         output.depthStencil().storeOp() != VK_ATTACHMENT_STORE_OP_STORE)) {
      VULKGRAPH_EXEC_ERROR(
          "OverlayPass '{}' requires matching preserved depth/stencil targets",
          name());
    }
  }
  return useDepthStencil ? first.depthStencil().format() : VK_FORMAT_UNDEFINED;
}

void OverlayPass::validate(const OverlayPassDesc &desc) const {
  if (!desc.pipeline.isValid() ||
      desc.pipeline.inputAssembly.topology != VK_PRIMITIVE_TOPOLOGY_LINE_LIST) {
    VULKGRAPH_EXEC_ERROR("OverlayPass '{}' requires a valid line pipeline",
                         name());
  }

  VkShaderStageFlags stages{};
  for (const auto &shader : desc.pipeline.shaders) {
    if (shader.stage != VK_SHADER_STAGE_VERTEX_BIT &&
        shader.stage != VK_SHADER_STAGE_FRAGMENT_BIT) {
      VULKGRAPH_EXEC_ERROR("OverlayPass '{}' supports only vertex and fragment "
                           "shader stages; received stage {}",
                           name(), static_cast<int>(shader.stage));
    }
    if ((stages & shader.stage) != 0) {
      VULKGRAPH_EXEC_ERROR("OverlayPass '{}' has duplicate shader stage {}",
                           name(), static_cast<int>(shader.stage));
    }
    stages |= shader.stage;
  }
  if (stages != (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires one vertex and one fragment "
        "shader stage",
        name());
  }
  if (desc.pipeline.inputAssembly.primitiveRestartEnable) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' line indices do not use primitive restart", name());
  }
}

auto OverlayPass::createIndices(const scene::IndexBuffer &indices) const
    -> std::unique_ptr<scene::IndexBuffer> {
  const auto &triangles = indices.indices();
  if (triangles.size() % 3 != 0) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires triangle-list source meshes", name());
  }
  std::vector<uint32_t> lines{};
  lines.reserve(triangles.size() * 2);
  std::unordered_set<uint64_t> edges{};
  edges.reserve(triangles.size());
  for (size_t triangle = 0; triangle < triangles.size(); triangle += 3) {
    for (size_t edge = 0; edge < 3; ++edge) {
      const auto a = triangles[triangle + edge];
      const auto b = triangles[triangle + (edge + 1) % 3];
      const auto lo = std::min(a, b);
      const auto hi = std::max(a, b);
      const uint64_t key = (static_cast<uint64_t>(lo) << 32) | hi;
      if (lo != hi && edges.insert(key).second) {
        lines.push_back(a);
        lines.push_back(b);
      }
    }
  }
  if (lines.empty()) {
    VULKGRAPH_EXEC_ERROR("OverlayPass '{}' mesh has no drawable edges", name());
  }
  auto buffer = std::make_unique<scene::IndexBuffer>(device_, command_pool_);
  if (indices.indexType() == VK_INDEX_TYPE_UINT16) {
    buffer->update(std::vector<uint16_t>(lines.begin(), lines.end()));
  } else {
    buffer->update(std::move(lines));
  }
  return buffer;
}

auto OverlayPass::pipeline() noexcept
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

auto OverlayPass::pipeline() const noexcept
    -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>> {
  if (pipeline_.valid()) {
    return pipeline_;
  }
  return std::nullopt;
}

} // namespace vulkgraph::exec
