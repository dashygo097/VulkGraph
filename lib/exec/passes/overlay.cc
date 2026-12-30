#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/logger.hh"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace vulkgraph::exec {

OverlayPass::OverlayPass(std::string name, const core::Device &device,
                         pipe::PipelineCache &pipelineCache,
                         const core::CommandPool &commandPool,
                         const Pass &source)
    : Pass(std::move(name)),
      GraphicsPipelineCapability(device, pipelineCache, pipeline_desc_,
                                 Pass::name()),
      RenderTargetCapability(aspects_), device_(device),
      command_pool_(commandPool), source_(source) {
  add(static_cast<RenderTargetCapability &>(*this));
  add(static_cast<GraphicsPipelineCapability &>(*this));
  dependsOn(source_);
}

OverlayPass::~OverlayPass() = default;

void OverlayPass::update(const OverlayPassDesc &desc) {
  ensureConfigurable();
  validate(desc);
  pipeline_desc_ = desc.pipeline;
  pipeline_desc_.rendering(target().color().format(), validateTargets());
  aspects_ = VK_IMAGE_ASPECT_COLOR_BIT;
  if (pipeline_desc_.depthFormat != VK_FORMAT_UNDEFINED) {
    aspects_ |= VK_IMAGE_ASPECT_DEPTH_BIT;
  }
  if (pipeline_desc_.stencilFormat != VK_FORMAT_UNDEFINED) {
    aspects_ |= VK_IMAGE_ASPECT_STENCIL_BIT;
  }
  Pass::update();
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
  if (!mesh_ || &mesh_->get() != &mesh || mesh_revision_ != mesh.revision()) {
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

auto OverlayPass::target() const -> const pipe::OffscreenTarget & {
  const auto target = source_.resource<const pipe::OffscreenTarget>();
  if (!target) {
    VULKGRAPH_EXEC_ERROR("Overlay source '{}' has no render target",
                         source_.name());
  }
  return target->get();
}

auto OverlayPass::onPrepare(VkCommandBuffer) -> bool {
  if (!visible_ || !mesh_) {
    return false;
  }

  const auto &mesh = mesh_->get();
  if (!line_indices_ || mesh_revision_ != mesh.revision()) {
    auto next = createIndices(mesh.indexBuffer());
    if (line_indices_) {
      device_.waitIdle();
    }
    line_indices_ = std::move(next);
    mesh_revision_ = mesh.revision();
  }
  return true;
}

void OverlayPass::onRecord(VkCommandBuffer commands) {
  const auto &mesh = mesh_->get();
  const auto &bindings = graphicsPipeline().vertexBindings();
  if (!bindings.empty()) {
    const auto &binding = bindings.front();
    const auto &vertices = mesh.vertexBuffer();
    const auto buffer = vertices.buffer();
    if (bindings.size() != 1 ||
        binding.inputRate != VK_VERTEX_INPUT_RATE_VERTEX ||
        buffer == VK_NULL_HANDLE || vertices.vertexCount() == 0 ||
        vertices.stride() != binding.stride) {
      VULKGRAPH_EXEC_ERROR("Pass '{}' has an incompatible vertex buffer",
                           name());
    }
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, binding.binding, 1, &buffer, &offset);
  }
  vkCmdBindIndexBuffer(commands, line_indices_->buffer(), 0,
                       line_indices_->indexType());
  vkCmdDrawIndexed(commands,
                   static_cast<uint32_t>(line_indices_->indices().size()),
                   instances_, 0, 0, first_instance_);
}

auto OverlayPass::validateTargets() const -> VkFormat {
  const auto &output = target();
  const auto &depthState = pipeline_desc_.depthStencil;
  const bool useDepthStencil =
      depthState.depthTestEnable || depthState.depthWriteEnable ||
      depthState.depthBoundsTestEnable || depthState.stencilTestEnable;
  if (!output.hasColor() ||
      output.color().storeOp() != VK_ATTACHMENT_STORE_OP_STORE) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires a preserved color attachment", name());
  }
  if (useDepthStencil &&
      (!output.hasDepthStencil() ||
       output.depthStencil().storeOp() != VK_ATTACHMENT_STORE_OP_STORE)) {
    VULKGRAPH_EXEC_ERROR(
        "OverlayPass '{}' requires a preserved depth/stencil attachment",
        name());
  }
  return useDepthStencil ? output.depthStencil().format() : VK_FORMAT_UNDEFINED;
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

} // namespace vulkgraph::exec
