#pragma once

#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/ui/components/ui_component.hh"
#include <vulkan/vulkan.h>

namespace vulkgraph::ui {

class CameraPanel final : public UiComponent {
public:
  CameraPanel(scene::Camera &camera, const VkViewport &viewport);

private:
  void render() override;

  scene::Camera &camera_;
  const VkViewport &viewport_;
};

} // namespace vulkgraph::ui
