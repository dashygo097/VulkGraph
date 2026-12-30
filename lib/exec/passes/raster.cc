#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/scene.hh"
#include <utility>

namespace vulkgraph::exec {

RasterPass::RasterPass(std::string name, const core::Device &device,
                       pipe::PipelineCache &pipelineCache,
                       const scene::Scene &scene)
    : Pass(std::move(name)),
      GraphicsPipelineCapability(device, pipelineCache, pipeline_desc_,
                                 Pass::name()),
      RenderTargetCapability(device, target_desc_), scene_(scene) {
  add(static_cast<RenderTargetCapability &>(*this));
  add(static_cast<GraphicsPipelineCapability &>(*this));
}

RasterPass::~RasterPass() = default;

void RasterPass::update(const RasterPassDesc &desc) {
  ensureConfigurable();
  validate(desc);

  target_desc_ = desc.target;
  pipeline_desc_ = desc.pipeline;
  pipeline_desc_.rendering(target_desc_);

  Pass::update();
}

void RasterPass::onRecord(VkCommandBuffer commands) {
  const auto &bindings = graphicsPipeline().vertexBindings();
  const auto instances = scene_.instances();
  for (uint32_t first = 0; first < instances.size();) {
    const auto &primitives = scene_.node(instances[first]).primitives();
    uint32_t end = first + 1;
    while (primitives.size() == 1 && end < instances.size()) {
      const auto &next = scene_.node(instances[end]).primitives();
      if (next.size() != 1 || &next.front().mesh != &primitives.front().mesh) {
        break;
      }
      ++end;
    }

    for (const auto &primitive : primitives) {
      const auto &mesh = primitive.mesh;
      const auto &indices = mesh.indexBuffer();
      if (indices.indices().empty()) {
        continue;
      }
      if (indices.buffer() == VK_NULL_HANDLE ||
          indices.maxIndex() >= mesh.vertexBuffer().vertexCount()) {
        VULKGRAPH_EXEC_ERROR("RasterPass '{}' has invalid mesh indices",
                             name());
      }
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
      vkCmdBindIndexBuffer(commands, indices.buffer(), 0, indices.indexType());
      vkCmdDrawIndexed(commands,
                       static_cast<uint32_t>(indices.indices().size()),
                       end - first, 0, 0, first);
    }

    first = end;
  }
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

} // namespace vulkgraph::exec
