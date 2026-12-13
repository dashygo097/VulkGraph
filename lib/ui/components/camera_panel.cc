#include "vulkgraph/ui/components/camera_panel.hh"
#include "property_table.hh"
#include <imgui.h>
#include <spdlog/fmt/fmt.h>

namespace vulkgraph::ui {
namespace {

auto angleField(const char *label, float &degrees, float minimum, float maximum)
    -> bool {
  propertyRow(label);
  ImGui::PushID(label);
  const bool changed =
      ImGui::DragFloat("##angle", &degrees, 1.0f, minimum, maximum, "%.1f deg",
                       ImGuiSliderFlags_AlwaysClamp);
  ImGui::SetItemTooltip("Drag to adjust. Ctrl-click to enter degrees.");
  ImGui::PopID();
  return changed;
}

} // namespace

CameraPanel::CameraPanel(scene::Camera &camera, const VkViewport &viewport,
                         const bool &viewportFocused,
                         const bool &viewportHovered)
    : UiComponent("Camera", true, PanelRegion::Inspector), camera_(camera),
      viewport_(viewport), viewport_focused_(viewportFocused),
      viewport_hovered_(viewportHovered) {}

void CameraPanel::render() {
  auto camera = camera_.snapshot();
  bool changed = false;

  ImGui::SeparatorText("Transform");
  if (beginPropertyTable("##camera_transform")) {
    propertyRow("Position");
    const float width = ImGui::GetContentRegionAvail().x;
    const bool inlineAxes = width >= ImGui::GetFontSize() * 14.0f;
    const float fieldWidth =
        inlineAxes ? (width - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f
                   : width;
    constexpr const char *formats[] = {"X %.3f", "Y %.3f", "Z %.3f"};
    for (int axis = 0; axis < 3; ++axis) {
      if (inlineAxes && axis > 0) {
        ImGui::SameLine();
      }
      ImGui::PushID(axis);
      ImGui::SetNextItemWidth(fieldWidth);
      changed |= ImGui::DragFloat("##position", &camera.pos[axis], 0.05f, 0.0f,
                                  0.0f, formats[axis]);
      ImGui::PopID();
    }
    changed |= angleField("Yaw", camera.yaw, -180.0f, 180.0f);
    changed |= angleField("Pitch", camera.pitch, -89.0f, 89.0f);
    ImGui::EndTable();
  }

  ImGui::SeparatorText("Lens");
  if (beginPropertyTable("##camera_lens")) {
    propertyRow("Projection");
    int projection = static_cast<int>(camera.projection);
    if (ImGui::Combo("##projection", &projection,
                     "Perspective\0Orthographic\0")) {
      camera.projection = static_cast<scene::CameraProjection>(projection);
      changed = true;
    }
    if (camera.projection == scene::CameraProjection::Orthographic) {
      propertyRow("View height");
      changed |= ImGui::DragFloat("##view_height", &camera.orthographicHeight,
                                  0.05f, 0.01f, 10000.0f, "%.2f",
                                  ImGuiSliderFlags_AlwaysClamp);
    } else {
      changed |= angleField("FOV", camera.fov, 1.0f, 120.0f);
    }
    propertyRow("Near plane");
    changed |= ImGui::DragFloat("##near_plane", &camera.nearPlane, 0.01f,
                                0.001f, camera.farPlane - 0.001f, "%.3f");
    propertyRow("Far plane");
    changed |= ImGui::DragFloat("##far_plane", &camera.farPlane, 1.0f,
                                camera.nearPlane + 0.001f, 10000.0f, "%.1f");
    ImGui::EndTable();
  }

  if (camera.farPlane <= camera.nearPlane) {
    camera.farPlane = camera.nearPlane + 0.001f;
    changed = true;
  }

  ImGui::SeparatorText("Input");
  if (beginPropertyTable("##camera_input")) {
    propertyRow("Locked");
    changed |= ImGui::Checkbox("##locked", &camera.locked);
    ImGui::SetItemTooltip(
        "With the camera unlocked, focus or hover the viewport to move.\n"
        "W/A/S/D move horizontally. Space and Left Shift move vertically.\n"
        "Left-drag to look around. Scroll to zoom.");
    propertyRow("Move speed");
    changed |= ImGui::DragFloat("##move_speed", &camera.movementSpeed, 0.05f,
                                0.0f, 100.0f, "%.2f");
    propertyRow("Sensitivity");
    changed |= ImGui::DragFloat("##sensitivity", &camera.mouseSensitivity,
                                0.01f, 0.0f, 10.0f, "%.2f");
    ImGui::EndTable();
  }

  ImGui::Spacing();
  if (ImGui::Button("Reset Camera")) {
    camera_.reset();
    camera = camera_.snapshot();
    changed = false;
  }

  ImGui::Spacing();
  if (ImGui::CollapsingHeader("Advanced")) {
    ImGui::SeparatorText("Orientation");
    if (beginPropertyTable("##camera_orientation")) {
      const auto front = camera_.front();
      const auto up = camera_.up();
      propertyRow("Front");
      ImGui::AlignTextToFramePadding();
      panelText(
          fmt::format("{:.2f}, {:.2f}, {:.2f}", front.x, front.y, front.z));
      propertyRow("Up");
      ImGui::AlignTextToFramePadding();
      panelText(fmt::format("{:.2f}, {:.2f}, {:.2f}", up.x, up.y, up.z));
      ImGui::EndTable();
    }
    ImGui::SeparatorText("Viewport");
    if (beginPropertyTable("##camera_viewport")) {
      propertyRow("Position");
      ImGui::AlignTextToFramePadding();
      panelText(fmt::format("{:.1f}, {:.1f}", viewport_.x, viewport_.y));
      propertyRow("Size");
      ImGui::AlignTextToFramePadding();
      panelText(
          fmt::format("{:.1f} x {:.1f}", viewport_.width, viewport_.height));
      propertyRow("Focused", viewport_focused_ ? "Yes" : "No");
      propertyRow("Hovered", viewport_hovered_ ? "Yes" : "No");
      ImGui::EndTable();
    }
  }
  if (changed && camera.isValid()) {
    camera_.restore(camera);
  }
}

} // namespace vulkgraph::ui
