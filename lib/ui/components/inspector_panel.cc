#include "vulkgraph/ui/components/inspector_panel.hh"
#include "property_table.hh"
#include "texture_preview.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/textures/cubemap.hh"
#include "vulkgraph/res/textures/texture_2d.hh"
#include "vulkgraph/ui/components/viewport_panel.hh"
#include "vulkgraph/ui/scene_editor.hh"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>
#include <imgui.h>
#include <limits>
#include <string>
#include <string_view>
#include <vulkan/vulkan.hpp>

namespace vulkgraph::ui {

InspectorPanel::InspectorPanel(const core::Device &device, scene::Scene &scene,
                               const scene::ResourceTree &resources,
                               const util::FileSystem &fs,
                               const Selection &selection,
                               ViewportPanel &viewport, SceneEditor &editor)
    : UiComponent("Inspector", true, PanelRegion::Inspector), device_(device),
      scene_(scene), resources_(resources), fs_(fs), selection_(selection),
      viewport_(viewport), editor_(editor) {}

InspectorPanel::~InspectorPanel() = default;

void InspectorPanel::bindGraph(const exec::Graph &graph,
                               const exec::Pass &output) {
  inspected_pass_.reset();
  graph_ = graph;
  output_name_ = output.name();
}

void InspectorPanel::unbindGraph() noexcept {
  inspected_pass_.reset();
  graph_.reset();
  output_name_ = {};
}

auto InspectorPanel::relativePath(std::string_view path) const -> std::string {
  if (path.empty()) {
    return {};
  }
  const std::filesystem::path source{path};
  const auto appPath = source.lexically_relative(fs_.appRoot());
  if (!appPath.empty() && *appPath.begin() != "..") {
    return appPath.generic_string();
  }
  const auto userPath = source.lexically_relative(fs_.userRoot());
  if (!userPath.empty() && *userPath.begin() != "..") {
    return userPath.generic_string();
  }
  const auto workingPath =
      source.lexically_relative(std::filesystem::current_path());
  return workingPath.empty() ? source.generic_string()
                             : workingPath.generic_string();
}

void InspectorPanel::render() {
  if (!graph_) {
    return;
  }
  if (selection_.type == SelectionType::None) {
    inspected_pass_.reset();
    panelMessage("Select an instance, resource, or pass to inspect.");
    return;
  }

  std::string_view type{};
  switch (selection_.type) {
  case SelectionType::Mesh:
    type = "Mesh";
    break;
  case SelectionType::Node:
    type = "Node";
    break;
  case SelectionType::Material:
    type = "Material";
    break;
  case SelectionType::Resource:
    type =
        resources_.find<scene::Prefab>(selection_.name) ? "Prefab" : "Resource";
    break;
  case SelectionType::UniformBuffer:
    type = "Uniform buffer";
    break;
  case SelectionType::Texture:
    type = "Texture";
    break;
  case SelectionType::Cubemap:
    type = "Cubemap";
    break;
  case SelectionType::Pass:
    type = "Pass";
    break;
  case SelectionType::None:
    break;
  }
  const std::string_view name = selection_.name;
  const bool resource = selection_.type != SelectionType::Node &&
                        selection_.type != SelectionType::Pass;
  const auto slash = resource && !name.empty() && name.front() == '/'
                         ? name.rfind('/')
                         : name.npos;
  panelHeading(slash == name.npos ? name : name.substr(slash + 1), type);
  if (slash != name.npos) {
    panelText(name, ImGuiCol_TextDisabled);
  }
  ImGui::Separator();
  ImGui::PushID(static_cast<int>(selection_.type));
  const auto id = selection_.type == SelectionType::Node
                      ? std::to_string(selection_.instance)
                      : selection_.name;
  ImGui::PushID(id.c_str());
  if (selection_.type == SelectionType::Pass) {
    renderSelectedPass();
  } else {
    inspected_pass_.reset();
    renderResource();
  }
  ImGui::PopID();
  ImGui::PopID();
}

void InspectorPanel::renderResource() {
  if (selection_.type == SelectionType::Node) {
    renderTransform(selection_.instance);
    return;
  }

  if (selection_.type == SelectionType::Resource) {
    return;
  }

  if (selection_.type == SelectionType::Material) {
    if (!resources_.find<scene::Material>(selection_.name)) {
      panelMessage("Material unavailable.");
    }
    return;
  }

  if (selection_.type == SelectionType::UniformBuffer) {
    const auto buffer = resources_.find<res::UniformBuffer>(selection_.name);
    if (!buffer) {
      panelMessage("Uniform buffer unavailable.");
    } else if (beginPropertyTable("##uniform_resource")) {
      propertyRow("Size", std::to_string(buffer->get().size()) + " bytes");
      ImGui::EndTable();
    }
    return;
  }

  if (selection_.type == SelectionType::Mesh) {
    const auto mesh = resources_.find<scene::Mesh>(selection_.name);
    if (!mesh) {
      panelMessage("Mesh unavailable.");
      return;
    }

    const auto &vertexBuffer = mesh->get().vertexBuffer();
    const auto &indexBuffer = mesh->get().indexBuffer();
    const auto &sections = mesh->get().sections();
    if (beginPropertyTable("##mesh_summary")) {
      propertyRow("Vertices", std::to_string(vertexBuffer.vertexCount()));
      propertyRow("Indices", std::to_string(indexBuffer.indices().size()));
      if (!sections.empty()) {
        propertyRow("Sections", std::to_string(sections.size()));
      }
      ImGui::EndTable();
    }
    if (!sections.empty() && ImGui::CollapsingHeader("Sections") &&
        beginPropertyTable("##mesh_sections")) {
      for (size_t i = 0; i < sections.size(); ++i) {
        const auto &section = sections[i];
        ImGui::PushID(static_cast<int>(i));
        auto value = std::to_string(section.indexCount) + " indices";
        if (!section.material.empty()) {
          value += " · " + section.material;
        }
        propertyRow(section.name.empty() ? "Section" : section.name, value);
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
    if (vertexBuffer.vertexCount() != 0 &&
        ImGui::CollapsingHeader("Advanced")) {
      if (beginPropertyTable("##mesh_advanced")) {
        propertyRow("Vertex stride", std::to_string(vertexBuffer.stride()));
        propertyRow("Index width",
                    indexBuffer.indexType() == VK_INDEX_TYPE_UINT32 ? "32-bit"
                                                                    : "16-bit");
        ImGui::EndTable();
      }
    }
    return;
  }

  if (selection_.type == SelectionType::Texture) {
    const auto texture = resources_.find<res::Texture2D>(selection_.name);
    if (!texture) {
      panelMessage("Texture unavailable.");
      return;
    }

    const auto &value = texture->get();
    const auto source = relativePath(resources_.textureSource(selection_.name));
    if (beginPropertyTable("##texture_summary")) {
      propertyRow("State", value.valid() ? "Valid" : "Invalid");
      propertyRow("Size", std::to_string(value.width()) + " x " +
                              std::to_string(value.height()));
      propertyRow("Format",
                  vk::to_string(static_cast<vk::Format>(value.format())));
      propertyRow("Source", source.empty() ? "No file" : source);
      ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Preview", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (texture_preview_) {
        texture_preview_->get().render();
      }
    }
    if (ImGui::CollapsingHeader("Advanced") &&
        beginPropertyTable("##texture_advanced")) {
      propertyRow("Layout",
                  vk::to_string(static_cast<vk::ImageLayout>(value.layout())));
      propertyRow("Image", value.hasImage() ? "Available" : "Missing");
      propertyRow("View", value.hasImageView() ? "Available" : "Missing");
      propertyRow("Sampler", value.hasSampler() ? "Available" : "None");
      ImGui::EndTable();
    }
    return;
  }

  if (selection_.type == SelectionType::Cubemap) {
    const auto cubemap = resources_.find<res::Cubemap>(selection_.name);
    if (!cubemap) {
      panelMessage("Cubemap unavailable.");
      return;
    }

    const auto &value = cubemap->get();
    if (beginPropertyTable("##cubemap_summary")) {
      propertyRow("State", value.valid() ? "Valid" : "Invalid");
      propertyRow("Face size", std::to_string(value.width()) + " x " +
                                   std::to_string(value.height()));
      propertyRow("Format",
                  vk::to_string(static_cast<vk::Format>(value.format())));
      ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Preview", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (texture_preview_) {
        texture_preview_->get().render();
      }
    }
    if (ImGui::CollapsingHeader("Source files") &&
        beginPropertyTable("##cubemap_sources")) {
      constexpr std::array<std::string_view, 6> faces{"+X", "-X", "+Y",
                                                      "-Y", "+Z", "-Z"};
      for (size_t index = 0; index < faces.size(); ++index) {
        const auto path = relativePath(value.facePaths()[index]);
        propertyRow(faces[index], path.empty() ? "None" : path);
      }
      ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Advanced") &&
        beginPropertyTable("##cubemap_advanced")) {
      propertyRow("Layout",
                  vk::to_string(static_cast<vk::ImageLayout>(value.layout())));
      ImGui::EndTable();
    }
  }
}

void InspectorPanel::renderTransform(scene::NodeId id) {
  if (!scene_.contains(id)) {
    panelMessage("Node unavailable.");
    return;
  }

  if (ImGui::Button("Focus in Viewport")) {
    if (editor_.editing() == id && !editor_.previewing()) {
      editor_.commit();
    }
    viewport_.focusSelection();
  }
  if (const auto parent = scene_.parent(id); parent != 0 &&
      beginPropertyTable("##node_parent")) {
    propertyRow("Parent", scene_.node(parent).name());
    ImGui::EndTable();
  }
  ImGui::SeparatorText("Transform");

  auto matrix = editor_.draft(id);
  glm::vec3 position(matrix[3]);
  const glm::mat3 basis(matrix);
  const float determinant = glm::determinant(basis);
  const bool invertible = std::isfinite(determinant) && determinant != 0.0f;
  const glm::vec3 scale{glm::length(basis[0]), glm::length(basis[1]),
                        glm::length(basis[2])};
  glm::mat3 rotation{1.0f};
  if (invertible) {
    rotation[0] = glm::normalize(basis[0]);
    rotation[2] = glm::normalize(glm::cross(rotation[0], basis[1]));
    rotation[1] = glm::cross(rotation[2], rotation[0]);
  }

  const auto applyField = [this, id, &matrix](bool changed) {
    if (changed) {
      editor_.begin(id);
      editor_.setDraft(matrix);
    }
    if (editor_.editing() == id && !editor_.previewing() &&
        ImGui::IsItemDeactivated()) {
      if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        editor_.cancel();
      } else {
        editor_.commit();
      }
    }
  };

  ImGui::BeginDisabled(editor_.previewing());
  if (beginPropertyTable("##instance_transform")) {
    propertyRow("Position");
    const bool moved =
        ImGui::DragFloat3("##position", glm::value_ptr(position), 0.01f);
    if (moved) {
      matrix[3] = glm::vec4{position, matrix[3].w};
    }
    applyField(moved);

    if (invertible) {
      auto angles = glm::degrees(glm::eulerAngles(glm::quat_cast(rotation)));
      propertyRow("Rotation (°)");
      const bool rotated =
          ImGui::DragFloat3("##rotation", glm::value_ptr(angles), 0.5f);
      if (rotated) {
        const auto delta = glm::mat3_cast(glm::quat(glm::radians(angles))) *
                           glm::transpose(rotation);
        for (int axis = 0; axis < 3; ++axis) {
          matrix[axis] = glm::vec4{delta * glm::vec3(matrix[axis]), matrix[axis].w};
        }
      }
      applyField(rotated);

      auto nextScale = scale;
      propertyRow("Scale");
      const bool scaled = ImGui::DragFloat3(
          "##scale", glm::value_ptr(nextScale), 0.01f, 0.0001f,
          std::numeric_limits<float>::max(), "%.3f", ImGuiSliderFlags_AlwaysClamp);
      ImGui::SetItemTooltip("Local axis lengths. Use Modifiers to mirror an axis.");
      if (scaled) {
        for (int axis = 0; axis < 3; ++axis) {
          const auto column = glm::vec3(matrix[axis]) * (nextScale[axis] / scale[axis]);
          matrix[axis] = glm::vec4{column, matrix[axis].w};
        }
      }
      applyField(scaled);
    }
    ImGui::EndTable();
  }
  if (!invertible) {
    panelMessage("Rotation and scale require an invertible transform.");
  }

  if (ImGui::Button("Reset…")) {
    ImGui::OpenPopup("##reset_transform");
  }
  if (ImGui::BeginPopup("##reset_transform")) {
    const bool resetPosition = ImGui::MenuItem("Position");
    const bool resetRotation = ImGui::MenuItem("Rotation", nullptr, false, invertible);
    const bool resetScale = ImGui::MenuItem("Scale", nullptr, false, invertible);
    ImGui::Separator();
    if (ImGui::MenuItem("Original Transform")) {
      editor_.reset(id);
    } else if (resetPosition || resetRotation || resetScale) {
      editor_.begin(id);
      if (resetPosition) {
        matrix[3] = glm::vec4{0.0f, 0.0f, 0.0f, matrix[3].w};
      } else {
        for (int axis = 0; axis < 3; ++axis) {
          const glm::vec3 column(matrix[axis]);
          matrix[axis] = glm::vec4{resetRotation ? glm::transpose(rotation) * column
                                                 : column / scale[axis],
                                   matrix[axis].w};
        }
      }
      editor_.setDraft(matrix);
      editor_.commit();
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  if (ImGui::Button("Modifiers…")) {
    ImGui::OpenPopup("##transform_modifiers");
  }
  if (ImGui::BeginPopup("##transform_modifiers")) {
    constexpr const char *mirrors[] = {"Mirror Local X", "Mirror Local Y",
                                       "Mirror Local Z"};
    for (int axis = 0; axis < 3; ++axis) {
      if (ImGui::MenuItem(mirrors[axis], nullptr, false, invertible)) {
        editor_.begin(id);
        matrix[axis] = glm::vec4{-glm::vec3(matrix[axis]), matrix[axis].w};
        editor_.setDraft(matrix);
        editor_.commit();
      }
    }
    ImGui::EndPopup();
  }
  ImGui::EndDisabled();
}

void InspectorPanel::renderSelectedPass() {
  if (!inspected_pass_ ||
      inspected_pass_->pass.get().name() != selection_.name) {
    const auto pass = graph_->get().getPass<exec::Pass>(selection_.name);
    if (!pass) {
      inspected_pass_.reset();
      panelMessage("Pass unavailable.");
      return;
    }
    bool previewable = false;
    for (const exec::Pass &candidate : graph_->get().executionOrder()) {
      if (candidate.name() == output_name_) {
        break;
      }
      if (&candidate == &pass->get()) {
        previewable = true;
        break;
      }
    }
    inspected_pass_ = PassEntry{
        *pass,
        pass->get().name() == output_name_,
        previewable,
        graph_->get().dependencies(pass->get()),
    };
  }
  const auto &entry = *inspected_pass_;
  const auto &pass = entry.pass.get();
  const auto pipeline = pass.resource<const pipe::GraphicsPipeline>();

  if (beginPropertyTable("##pass_summary")) {
    if (pipeline) {
      const std::string_view name = pipeline->get().name();
      propertyRow("Pipeline", name.empty() ? "<unnamed>" : name);
    } else {
      propertyRow("Pipeline", "None");
    }
    propertyRow("Presentation", entry.presents ? "After submit" : "No");
    ImGui::EndTable();
  }

  const auto target = pass.resource<const pipe::OffscreenTarget>();
  if (target) {
    const auto &attachments = target->get();
    const auto extent = attachments.extent();
    ImGui::SeparatorText("Render target");
    if (beginPropertyTable("##target_summary")) {
      propertyRow("Extent", std::to_string(extent.width) + " x " +
                                std::to_string(extent.height));
      propertyRow("Color format", attachments.hasColor()
                                      ? vk::to_string(static_cast<vk::Format>(
                                            attachments.color().format()))
                                      : "None");
      propertyRow("Depth/stencil format",
                  attachments.hasDepthStencil()
                      ? vk::to_string(static_cast<vk::Format>(
                            attachments.depthStencil().format()))
                      : "None");
      ImGui::EndTable();
    }
    if (entry.previewable && texture_preview_ &&
        ImGui::BeginTabBar("##attachments",
                           ImGuiTabBarFlags_DrawSelectedOverline)) {
      for (const auto aspect :
           {VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_ASPECT_DEPTH_BIT}) {
        const bool depth = aspect == VK_IMAGE_ASPECT_DEPTH_BIT;
        if (depth ? !attachments.hasDepthStencil() : !attachments.hasColor()) {
          continue;
        }
        const auto &attachment =
            depth ? attachments.depthStencil() : attachments.color();
        if (!TexturePreview::canPreview(attachment) ||
            !ImGui::BeginTabItem(depth ? "Depth" : "Color")) {
          continue;
        }
        if (ImGui::Button("View in Viewport")) {
          viewport_.show(pass.name(), aspect);
          viewport_.openRef() = true;
          ImGui::SetWindowFocus(viewport_.name().c_str());
        }
        const auto attachmentExtent = attachment.extent();
        const float ratio = viewport_aspect_ > 0.0f
                                ? viewport_aspect_
                                : static_cast<float>(attachmentExtent.width) /
                                      attachmentExtent.height;
        const float width = ImGui::GetContentRegionAvail().x;
        const float height =
            std::min(width / ratio, ImGui::GetFontSize() * 11.0f);
        if (width >= 1.0f && height >= 1.0f) {
          const ImVec2 size{height * ratio, height};
          const auto left = ImGui::GetCursorPosX();
          ImGui::SetCursorPosX(left + (width - size.x) * 0.5f);
          const auto position = ImGui::GetCursorScreenPos();
          ImGui::Dummy(size);
          texture_preview_->get().draw(attachment, position, size,
                                       viewport_.flipY());
        }
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }
  }

  if (const auto sets =
          pass.resource<const std::vector<pipe::DescriptorSetLayout>>();
      sets && !sets->get().empty() &&
      ImGui::CollapsingHeader("Uniform buffers")) {
    bool hasUniforms = false;
    if (beginPropertyTable("##pass_uniforms")) {
      for (uint32_t set = 0; set < sets->get().size(); ++set) {
        for (const auto &binding : sets->get()[set].bindings()) {
          if (binding.descriptorType != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
            continue;
          }
          propertyRow("Set " + std::to_string(set),
                      "Binding " + std::to_string(binding.binding));
          hasUniforms = true;
        }
      }
      ImGui::EndTable();
    }
    if (!hasUniforms) {
      panelMessage("No uniform buffer bindings.");
    }
  }

  if (ImGui::CollapsingHeader("Dependencies")) {
    if (entry.dependencies.empty()) {
      panelMessage("No dependencies.");
    } else if (beginPropertyTable("##pass_dependencies")) {
      for (size_t index = 0; index < entry.dependencies.size(); ++index) {
        propertyRow("Producer " + std::to_string(index + 1),
                    entry.dependencies[index].get().name());
      }
      ImGui::EndTable();
    }
  }

  if (ImGui::CollapsingHeader("Advanced")) {
    ImGui::SeparatorText("Capabilities");
    if (beginPropertyTable("##pass_capabilities")) {
      propertyRow("Graphics pipeline", pipeline ? "Yes" : "No");
      propertyRow("Render target", target ? "Yes" : "No");
      propertyRow("Presentation", entry.presents ? "Yes" : "No");
      ImGui::EndTable();
    }
    if (target) {
      const auto &attachments = target->get();
      ImGui::SeparatorText("Attachments");
      if (beginPropertyTable("##target_advanced")) {
        if (attachments.hasColor()) {
          const bool sampled =
              (attachments.color().usage() & VK_IMAGE_USAGE_SAMPLED_BIT) != 0;
          propertyRow("Color sampled", sampled ? "Yes" : "No");
        }
        if (attachments.hasDepthStencil()) {
          const bool retained = attachments.depthStencil().storeOp() ==
                                VK_ATTACHMENT_STORE_OP_STORE;
          propertyRow("Depth/stencil retained", retained ? "Yes" : "No");
        }
        ImGui::EndTable();
      }
    }
    if (beginPropertyTable("##pass_resource_access")) {
      propertyRow("Declared reads", std::to_string(pass.readCount()));
      propertyRow("Declared writes", std::to_string(pass.writeCount()));
      ImGui::EndTable();
    }
  }
}

} // namespace vulkgraph::ui
