#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capability.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include "vulkgraph/util/asset.hh"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vulkgraph::ui {

class TexturePreview;

class InspectorPanel final : public UiComponent {
public:
  InspectorPanel(const core::Device &device, const scene::Scene &scene,
                 const util::AssetSystem &assetSystem,
                 const Selection &selection);
  ~InspectorPanel() override;

  void createPreview(VkFormat colorFormat, uint32_t framesInFlight);
  void destroyPreview() noexcept;
  void bindGraph(const exec::Graph &graph, const exec::Pass &output);
  void unbindGraph() noexcept;
  void prepare(uint32_t frameIndex, VkCommandBuffer commandBuffer);

private:
  void render() override;
  void renderResource();
  void renderSelectedPass();
  [[nodiscard]] auto relativePath(std::string_view path) const -> std::string;

  const core::Device &device_;
  const scene::Scene &scene_;
  const util::AssetSystem &asset_system_;
  const Selection &selection_;
  std::unique_ptr<TexturePreview> texture_preview_;
  std::optional<std::reference_wrapper<const exec::Graph>> graph_{};
  std::string_view output_name_{};

  // Resolved once per pass selection, not once per UI frame.
  struct PassEntry {
    std::reference_wrapper<const exec::Pass> pass;
    std::optional<
        std::reference_wrapper<const exec::GraphicsPipelineCapability>>
        pipeline;
    std::optional<std::reference_wrapper<const exec::RenderTargetCapability>>
        target;
    bool presents{false};
    std::vector<std::reference_wrapper<const exec::Pass>> dependencies;
  };
  std::optional<PassEntry> inspected_pass_{};
};

} // namespace vulkgraph::ui
