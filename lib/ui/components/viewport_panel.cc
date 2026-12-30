#include "vulkgraph/ui/components/viewport_panel.hh"
#include "panel_text.hh"
#include "texture_preview.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/scene/camera.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/ui/icons.hh"
#include "vulkgraph/ui/scene_editor.hh"
#include <ImGuizmo.h>
#include <algorithm>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_internal.h>

namespace vulkgraph::ui {

ViewportPanel::ViewportPanel(VkViewport &viewport, bool &focused, bool &hovered,
                             scene::Scene &scene, scene::Camera &camera,
                             const Selection &selection, SceneEditor &editor)
    : UiComponent("Viewport", true, PanelRegion::Workspace),
      viewport_(viewport), focused_(focused), hovered_(hovered), scene_(scene),
      camera_(camera), selection_(selection), editor_(editor),
      transform_operation_(ImGuizmo::TRANSLATE) {}

void ViewportPanel::bindGraph(exec::Graph &graph, const exec::Pass &output) {
  unbindGraph();
  for (const exec::Pass &pass : graph.executionOrder()) {
    if (&pass == &output) {
      break;
    }
    if (const auto overlay = graph.getPass<exec::OverlayPass>(pass.name())) {
      overlays_.push_back(*overlay);
      if (const auto saved = overlay_visibility_.find(pass.name());
          saved != overlay_visibility_.end()) {
        overlay->get().visible(saved->second);
      }
    }
    const auto target = pass.resource<const pipe::OffscreenTarget>();
    if (!target) {
      continue;
    }
    const auto &attachments = target->get();
    if (attachments.hasColor() &&
        TexturePreview::canPreview(attachments.color())) {
      outputs_.emplace_back(pass, VK_IMAGE_ASPECT_COLOR_BIT);
    }
    if (attachments.hasDepthStencil() &&
        TexturePreview::canPreview(attachments.depthStencil())) {
      outputs_.emplace_back(pass, VK_IMAGE_ASPECT_DEPTH_BIT);
    }
  }
  show(output_, aspect_);
}

void ViewportPanel::unbindGraph() noexcept {
  cancelTransform();
  outputs_.clear();
  overlays_.clear();
}

void ViewportPanel::show(std::string_view pass, VkImageAspectFlagBits aspect) {
  for (const auto &[candidate, candidateAspect] : outputs_) {
    if (candidate.get().name() == pass && candidateAspect == aspect) {
      output_ = candidate.get().name();
      aspect_ = aspect;
      return;
    }
  }
  output_.clear();
  aspect_ = VK_IMAGE_ASPECT_COLOR_BIT;
}

void ViewportPanel::prepare(VkDescriptorSet texture, TexturePreview &preview,
                            bool inputBlocked) {
  const auto &io = ImGui::GetIO();
  const bool held = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  input_blocked_ = inputBlocked || io.AppFocusLost || io.WantTextInput;
  if (!held) {
    blocked_until_release_ = false;
  } else if (input_blocked_) {
    blocked_until_release_ = true;
  }
  if (transform_node_ != 0) {
    if (input_blocked_ || blocked_until_release_ || viewport_.width <= 0.0f ||
        selection_.type != SelectionType::Node ||
        selection_.instance != transform_node_ ||
        editor_.editing() != transform_node_) {
      cancelTransform();
      blocked_until_release_ = held;
    } else if (!held) {
      editor_.commit();
      cancelTransform();
    }
  }
  if ((!held || io.AppFocusLost) && ImGui::GetActiveID() == input_item_id_ &&
      input_item_id_ != 0) {
    ImGui::ClearActiveID();
  }
  texture_ = texture;
  preview_ = preview;
  input_item_id_ = 0;
  transform_controls_hovered_ = false;
}

auto ViewportPanel::windowFlags() const noexcept -> ImGuiWindowFlags {
  return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
}

void ViewportPanel::focusSelection() {
  if (selection_.type != SelectionType::Node ||
      !scene_.contains(selection_.instance) || !camera_.valid()) {
    return;
  }
  const glm::vec3 pivot{scene_.node(selection_.instance).worldTransform()[3]};
  auto pose = camera_.snapshot();
  const float depth = glm::length(pivot - pose.pos);
  if (!std::isfinite(depth)) {
    return;
  }
  const float margin = (pose.farPlane - pose.nearPlane) * 0.05f;
  const float closest =
      std::min(pose.nearPlane * 2.0f, pose.nearPlane + margin);
  const float distance = std::clamp(depth, closest, pose.farPlane - margin);
  pose.pos = pivot - camera_.front() * distance;
  if (pose.isValid()) {
    camera_.restore(pose);
    show({}, VK_IMAGE_ASPECT_COLOR_BIT);
    openRef() = true;
    ImGui::SetWindowFocus(name().c_str());
  }
}

void ViewportPanel::render() {
  const auto &style = ImGui::GetStyle();
  const float available = ImGui::GetContentRegionAvail().x;
  const float viewWidth =
      ImGui::CalcTextSize("View").x + style.FramePadding.x * 2.0f;
  const float height = ImGui::GetFrameHeight();
  const float toolsWidth = height * 3.0f;
  const bool editable = output_.empty() && selection_.type == SelectionType::Node &&
                        scene_.contains(selection_.instance);
  const float inlineWidth = available - viewWidth - style.ItemSpacing.x;
  const bool inlineView = inlineWidth >= height * 2.0f;
  const bool inlineTools = editable &&
      inlineWidth - toolsWidth - style.ItemSpacing.x >= height * 2.0f;
  const float outputWidth = inlineTools
                                ? inlineWidth - toolsWidth - style.ItemSpacing.x
                                : (inlineView ? inlineWidth : available);
  const auto output =
      output_.empty()
          ? "Final"
          : output_ + (aspect_ == VK_IMAGE_ASPECT_DEPTH_BIT ? " / Depth"
                                                            : " / Color");

  ImGui::SetNextItemWidth(outputWidth);
  if (ImGui::BeginCombo("##viewport_output", output.c_str(),
                        ImGuiComboFlags_HeightLarge)) {
    const bool final = output_.empty();
    if (panelSelectable("Final", final)) {
      output_.clear();
      aspect_ = VK_IMAGE_ASPECT_COLOR_BIT;
    }
    if (final) {
      ImGui::SetItemDefaultFocus();
    }
    if (!outputs_.empty()) {
      ImGui::Separator();
    }
    for (const auto &[pass, channel] : outputs_) {
      const auto &name = pass.get().name();
      const bool selected = name == output_ && channel == aspect_;
      const auto label =
          name +
          (channel == VK_IMAGE_ASPECT_DEPTH_BIT ? " / Depth" : " / Color");
      if (panelSelectable(label.c_str(), selected)) {
        output_ = name;
        aspect_ = channel;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  if (ImGui::CalcTextSize(output.c_str()).x >
      outputWidth - ImGui::GetFrameHeight() - style.FramePadding.x * 2.0f) {
    ImGui::SetItemTooltip("%s", output.c_str());
  }

  if (inlineView) {
    ImGui::SameLine();
  }
  if (ImGui::Button("View")) {
    ImGui::OpenPopup("##view_options");
  }
  if (ImGui::BeginPopup("##view_options")) {
    if (ImGui::MenuItem("Fullscreen", "F11")) {
      fullscreen_requested_ = true;
    }
    if (!overlays_.empty()) {
      ImGui::SeparatorText("Overlays");
      for (exec::OverlayPass &overlay : overlays_) {
        if (ImGui::MenuItem(overlay.name().c_str(), nullptr,
                            overlay.visible())) {
          overlay.visible(!overlay.visible());
          overlay_visibility_.insert_or_assign(overlay.name(),
                                               overlay.visible());
        }
      }
    }
    if (aspect_ == VK_IMAGE_ASPECT_DEPTH_BIT) {
      ImGui::SeparatorText("Depth range");
      ImGui::DragFloatRange2("##depth_range", &depth_range_.x, &depth_range_.y,
                             0.001f, 0.0f, 1.0f, "%.3f", nullptr,
                             ImGuiSliderFlags_AlwaysClamp);
      if (ImGui::MenuItem("Reset range")) {
        depth_range_ = {0.0f, 1.0f};
      }
    }
    if (editable) {
      ImGui::SeparatorText("Transform");
      if (ImGui::MenuItem("Focus Selection")) {
        focusSelection();
      }
      if (!inlineTools) {
        if (ImGui::MenuItem("Move", nullptr,
                            transform_operation_ == ImGuizmo::TRANSLATE)) {
          transform_operation_ = ImGuizmo::TRANSLATE;
        }
        if (ImGui::MenuItem("Rotate", nullptr,
                            transform_operation_ == ImGuizmo::ROTATE)) {
          transform_operation_ = ImGuizmo::ROTATE;
        }
        if (ImGui::MenuItem("Scale", nullptr,
                            transform_operation_ == ImGuizmo::SCALE)) {
          transform_operation_ = ImGuizmo::SCALE;
        }
      }
      ImGui::Checkbox("Local axes", &local_axes_);
      ImGui::Checkbox("Snapping", &snapping_);
      if (snapping_) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::DragFloat("Move step", &snap_steps_.x, 0.01f, 0.001f, 1000.0f,
                         "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::DragFloat("Angle step", &snap_steps_.y, 1.0f, 1.0f, 180.0f,
                         "%.0f°", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::DragFloat("Scale step", &snap_steps_.z, 0.01f, 0.001f, 10.0f,
                         "%.3f", ImGuiSliderFlags_AlwaysClamp);
      }
    }
    ImGui::EndPopup();
  }
  if (!inlineTools) {
    ImGui::Separator();
    drawOutput();
    return;
  }
  ImGui::SameLine();
  const float toolWidth = std::clamp(ImGui::GetContentRegionAvail().x / 3.0f,
                                     ImGui::GetFontSize(), height);
  const ImVec2 buttonSize{toolWidth, height};
  const auto toolbarMin = ImGui::GetCursorScreenPos();
  const ImVec2 toolbarMax{toolbarMin.x + toolWidth * 3.0f,
                          toolbarMin.y + height};
  ImGui::BeginGroup();
  ImGui::BeginDisabled(transform_node_ != 0 || editor_.editing() != 0);
  const auto tool = [this, buttonSize](const char *icon, const char *label,
                                       ImGuizmo::OPERATION mode) -> void {
    if (panelIconButton(icon, label, buttonSize, transform_operation_ == mode)) {
      transform_operation_ = mode;
    }
  };
  tool(icons::move, "Move", ImGuizmo::TRANSLATE);
  ImGui::SameLine(0.0f, 0.0f);
  tool(icons::rotate, "Rotate", ImGuizmo::ROTATE);
  ImGui::SameLine(0.0f, 0.0f);
  tool(icons::scale, "Scale", ImGuizmo::SCALE);
  ImGui::EndDisabled();
  ImGui::EndGroup();
  transform_controls_hovered_ =
      ImGui::IsWindowHovered() &&
      ImGui::IsMouseHoveringRect(toolbarMin, toolbarMax);
  ImGui::Separator();
  drawOutput();
}

void ViewportPanel::drawOutput() {
  const auto available = ImGui::GetContentRegionAvail();
  if (available.x < 1.0f || available.y < 1.0f) {
    return;
  }

  if (texture_ == VK_NULL_HANDLE) {
    panelMessage("No render output.");
    return;
  }

  const auto origin = ImGui::GetCursorScreenPos();
  ImVec2 size = available;
  if (canvas_aspect_ > 0.0f) {
    size = {std::min(available.x, available.y * canvas_aspect_),
            std::min(available.y, available.x / canvas_aspect_)};
  }
  if (size.x < 1.0f || size.y < 1.0f) {
    return;
  }
  const ImVec2 position{origin.x + (available.x - size.x) * 0.5f,
                        origin.y + (available.y - size.y) * 0.5f};
  const ImVec2 end{position.x + size.x, position.y + size.y};
  viewport_ = {position.x, position.y, size.x, size.y, 0.0f, 1.0f};
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(origin, {origin.x + available.x, origin.y + available.y},
                     ImGui::GetColorU32(ImGuiCol_ChildBg));
  const auto selected =
      std::find_if(outputs_.begin(), outputs_.end(), [this](const auto &entry) {
        return entry.first.get().name() == output_ && entry.second == aspect_;
      });
  if (selected != outputs_.end() && preview_) {
    const auto &target =
        selected->first.get().resource<const pipe::OffscreenTarget>()->get();
    const auto &attachment = aspect_ == VK_IMAGE_ASPECT_DEPTH_BIT
                                 ? target.depthStencil()
                                 : target.color();
    preview_->get().draw(attachment, position, size, flip_y_, depth_range_);
    if (transform_node_ != 0) {
      cancelTransform();
      blocked_until_release_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
  } else {
    draw.AddImage(reinterpret_cast<ImTextureID>(texture_), position, end,
                  {0.0f, flip_y_ ? 1.0f : 0.0f}, {1.0f, flip_y_ ? 0.0f : 1.0f});
    drawTransform(draw, position, size);
  }

  const auto inputId = ImGui::GetID("##viewport_input");
  ImGui::ItemSize(available);
  if (ImGui::ItemAdd(ImRect(position, end), inputId, nullptr,
                     ImGuiItemFlags_NoNav)) {
    input_item_id_ = inputId;
    if (ImGui::GetActiveID() == inputId) {
      transform_controls_hovered_ = false;
    }
    hovered_ = ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride) &&
               !transform_controls_hovered_ && transform_node_ == 0;
    if (!input_blocked_ && !blocked_until_release_ &&
        (hovered_ || transform_node_ != 0) && !ImGui::IsAnyItemActive() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      auto *window = ImGui::GetCurrentWindow();
      ImGui::SetActiveID(inputId, window);
      ImGui::SetKeyOwner(ImGuiKey_MouseLeft, inputId);
      ImGui::FocusWindow(window);
    }
  }

  focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
}

void ViewportPanel::drawTransform(ImDrawList &draw, ImVec2 position,
                                  ImVec2 size) {
  const auto id = selection_.instance;
  const bool selected = output_.empty() &&
                        selection_.type == SelectionType::Node &&
                        scene_.contains(id);
  const bool popup = ImGui::IsPopupOpen(
      nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  if (!selected || input_blocked_ || popup || blocked_until_release_) {
    if (transform_node_ != 0) {
      cancelTransform();
      blocked_until_release_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
    return;
  }

  const auto parent = scene_.parent(id);
  const auto parentModel =
      parent == 0 ? glm::mat4{1.0f} : scene_.node(parent).worldTransform();
  const auto &node = scene_.node(id);
  auto model = parentModel * node.transform();
  const glm::vec3 pivot(model[3]);
  const auto view = camera_.view();
  const bool orthographic =
      camera_.snapshot().projection == scene::CameraProjection::Orthographic;
  auto projection = camera_.proj();
  projection[0][0] = -projection[1][1] / (size.x / size.y);
  if (!flip_y_) {
    projection[1][1] *= -1.0f;
  }
  const auto clip = projection * view * model[3];
  const auto determinant = glm::determinant(glm::mat3{model});
  if (!(clip.w > 0.0f && clip.z >= (orthographic ? 0.0f : 0.001f) &&
        clip.z <= clip.w) ||
      !std::isfinite(determinant) || determinant == 0.0f) {
    if (transform_node_ != 0) {
      cancelTransform();
      blocked_until_release_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
    return;
  }

  const bool dragging = transform_node_ != 0;
  const auto operation = static_cast<ImGuizmo::OPERATION>(transform_operation_);
  if (dragging && operation == ImGuizmo::TRANSLATE) {
    glm::vec3 rayOrigin{}, rayDirection{};
    ImGuizmo::ComputeMouseRay(glm::value_ptr(view), glm::value_ptr(projection),
                              ImGui::GetIO().MousePos, position, size,
                              glm::value_ptr(rayOrigin),
                              glm::value_ptr(rayDirection));
    const glm::vec3 normal(translation_plane_);
    const float alignment = glm::dot(normal, rayDirection);
    const float distance = translation_plane_.w - glm::dot(normal, rayOrigin);
    // Near-parallel rays amplify pointer motion. A negative intersection is
    // behind the ray origin and cannot be used for dragging.
    if (!(std::abs(alignment) >= 0.05f) || !std::isfinite(distance) ||
        !(distance * alignment >= 0.0f)) {
      cancelTransform();
      blocked_until_release_ = true;
      return;
    }
  }

  const ImVec2 end{position.x + size.x, position.y + size.y};
  const bool canStart = !editor_.editing() && ImGui::IsWindowHovered() &&
                        !ImGui::IsAnyItemActive() &&
                        ImGui::IsMouseHoveringRect(position, end);
  ImGuizmo::PushID(this);
  ImGuizmo::SetDrawlist(&draw);
  ImGuizmo::SetRect(position.x, position.y, size.x, size.y);
  ImGuizmo::SetOrthographic(orthographic);
  ImGuizmo::SetGizmoSizeClipSpace(
      std::min(0.25f, ImGui::GetFontSize() * 8.0f / std::max(size.x, size.y)));
  ImGuizmo::Enable(dragging || canStart);
  const float step = operation == ImGuizmo::TRANSLATE ? snap_steps_.x
                     : operation == ImGuizmo::ROTATE  ? snap_steps_.y
                                                      : snap_steps_.z;
  const glm::vec3 snap{step};
  const bool changed = ImGuizmo::Manipulate(
      glm::value_ptr(view), glm::value_ptr(projection), operation,
      local_axes_ ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(model),
      nullptr, snapping_ ? glm::value_ptr(snap) : nullptr);
  const bool usingGizmo = ImGuizmo::IsUsing();
  if (!dragging && usingGizmo) {
    editor_.begin(id);
    editor_.preview(node.transform());
    transform_node_ = id;
  }
  if (!dragging && usingGizmo && operation == ImGuizmo::TRANSLATE) {
    const auto handle = ImGuizmo::GetActiveHandleType();
    auto normal = camera_.front();
    if (handle >= ImGuizmo::MT_MOVE_X && handle <= ImGuizmo::MT_MOVE_XY) {
      const auto axis = (handle - ImGuizmo::MT_MOVE_X) % 3;
      normal = glm::vec3{0.0f};
      normal[axis] = 1.0f;
      if (local_axes_) {
        normal = glm::normalize(glm::vec3(model[axis]));
      }
      if (handle <= ImGuizmo::MT_MOVE_Z) {
        const auto offset = pivot - camera_.pos();
        normal = glm::normalize(offset - normal * glm::dot(offset, normal));
      }
    }
    translation_plane_ = glm::vec4{normal, glm::dot(normal, pivot)};
  }
  ImGuizmo::Enable(true);
  ImGuizmo::PopID();
  if (changed && transform_node_ != 0) {
    const auto nextClip = projection * view * model[3];
    if (!(nextClip.w > 0.0f && nextClip.z >= 0.0f &&
          nextClip.z <= nextClip.w)) {
      cancelTransform();
      blocked_until_release_ = true;
      return;
    }
    const auto local = parent == 0 ? model : glm::inverse(parentModel) * model;
    const auto translation = glm::vec3(local[3]);
    const auto basis = glm::determinant(glm::mat3{local});
    if (std::isfinite(translation.x) && std::isfinite(translation.y) &&
        std::isfinite(translation.z) && std::isfinite(basis) && basis != 0.0f) {
      editor_.preview(local);
    }
  }
  if (dragging && !usingGizmo) {
    editor_.commit();
    cancelTransform();
  }
}

void ViewportPanel::cancelTransform() noexcept {
  if (transform_node_ != 0) {
    editor_.cancel();
    ImGuizmo::PushID(this);
    ImGuizmo::Enable(false);
    ImGuizmo::Enable(true);
    ImGuizmo::PopID();
    transform_node_ = 0;
  }
}

void ViewportPanel::renderFullscreen() { drawOutput(); }

} // namespace vulkgraph::ui
