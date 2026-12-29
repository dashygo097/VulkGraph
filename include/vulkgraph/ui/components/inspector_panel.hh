#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/render_target.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/ui/selection.hh"
#include "vulkgraph/util/io/filesystem.hh"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vulkgraph::ui {

class TexturePreview;
class ViewportPanel;

class InspectorPanel final : public UiComponent {
public:
  InspectorPanel(const core::Device &device, scene::Scene &scene,
                 const scene::ResourceTree &resources,
                 const util::FileSystem &fs, const Selection &selection,
                 ViewportPanel &viewport);
  ~InspectorPanel() override;

  void preview(TexturePreview &preview) noexcept { texture_preview_ = preview; }
  void clearPreview() noexcept { texture_preview_.reset(); }
  void bindGraph(const exec::Graph &graph, const exec::Pass &output);
  void unbindGraph() noexcept;
  void frame(uint32_t index) noexcept { frame_index_ = index; }
  void viewportAspect(float ratio) noexcept {
    if (ratio > 0.0f) {
      viewport_aspect_ = ratio;
    }
  }

private:
  void render() override;
  void renderResource();
  void renderSelectedPass();
  [[nodiscard]] auto relativePath(std::string_view path) const -> std::string;

  const core::Device &device_;
  scene::Scene &scene_;
  const scene::ResourceTree &resources_;
  const util::FileSystem &fs_;
  const Selection &selection_;
  std::optional<std::reference_wrapper<TexturePreview>> texture_preview_{};
  ViewportPanel &viewport_;
  uint32_t frame_index_{0};
  float viewport_aspect_{0.0f};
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
    bool previewable{false};
    std::vector<std::reference_wrapper<const exec::Pass>> dependencies;
  };
  std::optional<PassEntry> inspected_pass_{};
};

} // namespace vulkgraph::ui
