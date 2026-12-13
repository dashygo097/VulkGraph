#include "vulkgraph/ui/components/viewport_panel.hh"
#include "texture_preview.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/passes/overlay.hh"
#include <algorithm>
#include <imgui.h>

namespace vulkgraph::ui {

ViewportPanel::ViewportPanel(VkViewport &viewport, bool &focused, bool &hovered)
    : UiComponent("Viewport", true, PanelRegion::Workspace),
      viewport_(viewport), focused_(focused), hovered_(hovered) {}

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
    const auto target = pass.capability<exec::RenderTargetCapability>();
    if (!target) {
      continue;
    }
    const auto &attachments = target->get().target(0);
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
  outputs_.clear();
  overlays_.clear();
}

void ViewportPanel::show(std::string_view pass, VkImageAspectFlagBits aspect) {
  select_tab_ = true;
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

void ViewportPanel::prepare(uint32_t frame, VkDescriptorSet texture,
                            TexturePreview &preview) {
  frame_index_ = frame;
  texture_ = texture;
  preview_ = preview;
  input_item_id_ = 0;
}

auto ViewportPanel::windowFlags() const noexcept -> ImGuiWindowFlags {
  return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
}

void ViewportPanel::render() {
  if (ImGui::BeginTabBar("##outputs",
                         ImGuiTabBarFlags_FittingPolicyScroll |
                             ImGuiTabBarFlags_TabListPopupButton |
                             ImGuiTabBarFlags_DrawSelectedOverline)) {
    const bool sync = std::exchange(select_tab_, false);
    if (ImGui::BeginTabItem(
            "Final###final", nullptr,
            sync && output_.empty() ? ImGuiTabItemFlags_SetSelected : 0)) {
      if (!sync) {
        output_.clear();
        aspect_ = VK_IMAGE_ASPECT_COLOR_BIT;
      }
      ImGui::EndTabItem();
    }
    std::string_view previous;
    for (const auto &[pass, channel] : outputs_) {
      const auto &name = pass.get().name();
      if (name == previous) {
        continue;
      }
      previous = name;
      const bool selected = name == output_;
      std::string label = name;
      if (selected && aspect_ == VK_IMAGE_ASPECT_DEPTH_BIT) {
        label += " / Depth";
      }
      label += "###pass/" + name;
      if (ImGui::BeginTabItem(label.c_str(), nullptr,
                              sync && selected ? ImGuiTabItemFlags_SetSelected
                                               : 0)) {
        if (!sync && !selected) {
          output_ = name;
          aspect_ = channel;
        }
        ImGui::EndTabItem();
      }
    }
    if (ImGui::TabItemButton("View###view_options",
                             ImGuiTabItemFlags_Trailing)) {
      ImGui::OpenPopup("##view_options");
    }
    if (ImGui::BeginPopup("##view_options")) {
      if (!output_.empty()) {
        for (const auto &[pass, channel] : outputs_) {
          if (pass.get().name() == output_ &&
              ImGui::MenuItem(channel == VK_IMAGE_ASPECT_DEPTH_BIT ? "Depth"
                                                                   : "Color",
                              nullptr, aspect_ == channel)) {
            aspect_ = channel;
          }
        }
        ImGui::Separator();
      }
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
        ImGui::DragFloatRange2("##depth_range", &depth_range_.x,
                               &depth_range_.y, 0.001f, 0.0f, 1.0f, "%.3f",
                               "%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::MenuItem("Reset range")) {
          depth_range_ = {0.0f, 1.0f};
        }
      }
      ImGui::EndPopup();
    }
    ImGui::EndTabBar();
  }
  drawOutput();
}

void ViewportPanel::drawOutput() {
  const auto available = ImGui::GetContentRegionAvail();
  if (available.x < 1.0f || available.y < 1.0f) {
    return;
  }

  if (texture_ == VK_NULL_HANDLE) {
    ImGui::TextDisabled("No render output");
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
  auto &draw = *ImGui::GetWindowDrawList();
  if (canvas_aspect_ > 0.0f) {
    draw.AddRectFilled(origin, {origin.x + available.x, origin.y + available.y},
                       ImGui::GetColorU32(ImGuiCol_ChildBg));
    ImGui::SetCursorScreenPos(position);
  }
  ImGui::InvisibleButton("##viewport_input", size);
  input_item_id_ = ImGui::GetItemID();
  const ImVec2 end{position.x + size.x, position.y + size.y};
  const auto selected =
      std::find_if(outputs_.begin(), outputs_.end(), [this](const auto &entry) {
        return entry.first.get().name() == output_ && entry.second == aspect_;
      });
  if (selected == outputs_.end() || !preview_) {
    draw.AddImage(reinterpret_cast<ImTextureID>(texture_), position, end,
                  {0.0f, flip_y_ ? 1.0f : 0.0f}, {1.0f, flip_y_ ? 0.0f : 1.0f});
  } else {
    const auto &target = selected->first.get()
                             .capability<exec::RenderTargetCapability>()
                             ->get()
                             .target(frame_index_);
    const auto &attachment = aspect_ == VK_IMAGE_ASPECT_DEPTH_BIT
                                 ? target.depthStencil()
                                 : target.color();
    preview_->get().draw(attachment, position, size, flip_y_, depth_range_);
  }

  viewport_ = {position.x, position.y, size.x, size.y, 0.0f, 1.0f};
  focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  hovered_ = ImGui::IsItemHovered();

  displayed_aspect_ = size.x / size.y;
}

void ViewportPanel::renderFullscreen() { drawOutput(); }

} // namespace vulkgraph::ui
