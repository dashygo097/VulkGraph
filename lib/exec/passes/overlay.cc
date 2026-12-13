#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace vulkgraph::exec {

OverlayPass::OverlayPass(std::string name, Executor &executor,
                         const core::Device &device,
                         const core::CommandPool &commandPool,
                         const Pass &source)
    : Pass(std::move(name)), executor_(executor), device_(device),
      command_pool_(commandPool), source_(source), descriptor_pool_(device),
      pipeline_(device) {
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
  if (mesh_) {
    const auto &mesh = mesh_->get();
    mesh.validate(desc.pipeline.vertexInput, instances_, mesh.indexBuffer(),
                  first_instance_);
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

void OverlayPass::create() {
  validate(desc_);

  if (!descriptor_pool_.valid() && !desc_.descriptorLayouts.empty()) {
    descriptor_pool_.create();
    for (auto &sets : descriptor_sets_) {
      for (auto &set : sets) {
        set.create();
      }
    }
  }

  auto pipeline = desc_.pipeline;
  const auto depthFormat = validateTargets();
  pipeline.rendering(target(0).color().desc().format, depthFormat);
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
  if (mesh_) {
    const auto &mesh = mesh_->get();
    const auto triangles = mesh.indexBuffer();
    mesh.validate(desc_.pipeline.vertexInput, instances_, triangles,
                  first_instance_);
    line_indices_ = createIndices(triangles->get());
  }
}

void OverlayPass::destroy() noexcept {
  line_indices_.reset();
  pipeline_.destroy();
  for (auto &sets : descriptor_sets_) {
    for (auto &set : sets) {
      set.destroy();
    }
  }
  descriptor_pool_.destroy();
}

auto OverlayPass::mesh(const scene::IMesh &mesh, uint32_t instances,
                       uint32_t firstInstance) -> OverlayPass & {
  const auto &input = pipeline_.valid() ? pipeline_.desc().vertexInput
                                        : desc_.pipeline.vertexInput;
  const auto triangles = mesh.indexBuffer();
  mesh.validate(input, instances, triangles, firstInstance);
  if (triangles->get().indices().size() % 3 != 0) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires triangle-list source meshes", name());
  }
  if (pipeline_.valid()) {
    auto next = createIndices(triangles->get());
    if (line_indices_) {
      device_.waitIdle();
    }
    line_indices_ = std::move(next);
  }
  mesh_ = std::cref(mesh);
  instances_ = instances;
  first_instance_ = firstInstance;
  return *this;
}

void OverlayPass::clearMesh() {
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
  const auto &output = target(executor_.frameSlot());
  const auto &pipelineDesc = pipeline_.desc();
  VkImageAspectFlags aspects = VK_IMAGE_ASPECT_COLOR_BIT;
  if (pipelineDesc.depthFormat != VK_FORMAT_UNDEFINED) {
    aspects |= VK_IMAGE_ASPECT_DEPTH_BIT;
  }
  if (pipelineDesc.stencilFormat != VK_FORMAT_UNDEFINED) {
    aspects |= VK_IMAGE_ASPECT_STENCIL_BIT;
  }
  executor_.beginRendering(output, VK_ATTACHMENT_LOAD_OP_LOAD, aspects);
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
  const auto &input = pipelineDesc.vertexInput;
  const auto &mesh = mesh_->get();
  mesh.validate(input, instances_, std::cref(*line_indices_), first_instance_);
  for (const auto &binding : input.bindings) {
    executor_.bindVertexBuffer(binding.binding,
                               mesh.stream(binding.binding)->get());
  }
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
        output.color().desc().format != first.color().desc().format ||
        output.color().desc().outputStoreOp() != VK_ATTACHMENT_STORE_OP_STORE) {
      VULKGRAPH_EXEC_ERROR(
          "OverlayPass '{}' requires matching preserved color targets", name());
    }
    if (useDepthStencil && (!output.hasDepthStencil() ||
                            output.depthStencil().desc().format !=
                                first.depthStencil().desc().format ||
                            output.depthStencil().desc().outputStoreOp() !=
                                VK_ATTACHMENT_STORE_OP_STORE)) {
      VULKGRAPH_EXEC_ERROR(
          "OverlayPass '{}' requires matching preserved depth/stencil targets",
          name());
    }
  }
  return useDepthStencil ? first.depthStencil().desc().format
                         : VK_FORMAT_UNDEFINED;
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
  std::vector<uint16_t> lines{};
  lines.reserve(triangles.size() * 2);
  std::unordered_set<uint32_t> edges{};
  edges.reserve(triangles.size());
  for (size_t triangle = 0; triangle < triangles.size(); triangle += 3) {
    for (size_t edge = 0; edge < 3; ++edge) {
      const auto a = triangles[triangle + edge];
      const auto b = triangles[triangle + (edge + 1) % 3];
      const auto lo = std::min(a, b);
      const auto hi = std::max(a, b);
      const uint32_t key = (static_cast<uint32_t>(lo) << 16) | hi;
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
  buffer->update(lines);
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
