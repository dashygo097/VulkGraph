#include "vulkgraph/ui/components/inspector_panel.hh"
#include "property_table.hh"
#include "texture_preview.hh"
#include "vulkgraph/pipeline/graphics_pipeline.hh"
#include "vulkgraph/pipeline/targets/offscreen.hh"
#include "vulkgraph/resource/buffers/uniform_buffer.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include "vulkgraph/ui/components/viewport_panel.hh"
#include <ImGuizmo.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <imgui.h>
#include <string>
#include <string_view>
#include <vulkan/vulkan.hpp>

namespace vulkgraph::ui {

InspectorPanel::InspectorPanel(const core::Device &device, scene::Scene &scene,
                               const scene::ResourceTree &resources,
                               const util::FileSystem &fs,
                               const Selection &selection,
                               ViewportPanel &viewport)
    : UiComponent("Inspector", true, PanelRegion::Inspector), device_(device),
      scene_(scene), resources_(resources), fs_(fs), selection_(selection),
      viewport_(viewport) {}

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
  case SelectionType::Instance:
    type = "Instance";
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
  const bool resource = selection_.type != SelectionType::Instance &&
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
  const auto id = selection_.type == SelectionType::Instance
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
  if (selection_.type == SelectionType::Instance) {
    const auto id = selection_.instance;
    if (!scene_.contains(id)) {
      panelMessage("Instance unavailable.");
      return;
    }
    ImGui::SeparatorText("Transform");
    if (!beginPropertyTable("##instance_transform")) {
      return;
    }
    auto matrix = scene_.localModel(id);
    glm::vec3 position{matrix[3]};
    propertyRow("Position");
    if (ImGui::DragFloat3("##position", glm::value_ptr(position), 0.01f)) {
      matrix[3] = glm::vec4{position, matrix[3].w};
      scene_.localModel(id, matrix);
    }
    const auto determinant = glm::determinant(glm::mat3{matrix});
    const bool invertible = std::isfinite(determinant) && determinant != 0.0f;
    if (invertible) {
      glm::vec3 rotation{}, scale{};
      ImGuizmo::DecomposeMatrixToComponents(
          glm::value_ptr(matrix), glm::value_ptr(position),
          glm::value_ptr(rotation), glm::value_ptr(scale));
      propertyRow("Rotation");
      const bool rotated =
          ImGui::DragFloat3("##rotation", glm::value_ptr(rotation), 0.5f);
      propertyRow("Scale");
      const bool scaled =
          ImGui::DragFloat3("##scale", glm::value_ptr(scale), 0.01f);
      if (rotated || scaled) {
        ImGuizmo::RecomposeMatrixFromComponents(
            glm::value_ptr(position), glm::value_ptr(rotation),
            glm::value_ptr(scale), glm::value_ptr(matrix));
        scene_.localModel(id, matrix);
      }
    }
    ImGui::EndTable();
    if (!invertible) {
      panelMessage("Rotation and scale require an invertible model basis.");
    }
    if (ImGui::Button("Reset transform")) {
      scene_.reset(id);
    }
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
    const auto copies =
        resources_.find<std::vector<res::UniformBuffer>>(selection_.name);
    const auto count = buffer ? size_t{1} : copies ? copies->get().size() : 0;
    if (count == 0) {
      panelMessage("Uniform buffer unavailable.");
    } else if (beginPropertyTable("##uniform_resource")) {
      propertyRow("Copies", std::to_string(count));
      const auto &first = buffer ? buffer->get() : copies->get().front();
      const bool sameSize =
          !copies || std::all_of(copies->get().begin(), copies->get().end(),
                                 [&first](const auto &copy) {
                                   return copy.size() == first.size();
                                 });
      propertyRow("Size", sameSize
                              ? std::to_string(first.size()) + " bytes per copy"
                              : "Varies by copy");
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
    const auto source = relativePath(value.filePath());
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
        pass->get().capability<exec::GraphicsPipelineCapability>(),
        pass->get().capability<exec::RenderTargetCapability>(),
        pass->get().name() == output_name_,
        previewable,
        graph_->get().dependencies(pass->get()),
    };
  }
  const auto &entry = *inspected_pass_;
  const auto &pass = entry.pass.get();
  const auto pipeline =
      entry.pipeline ? entry.pipeline->get().pipeline() : std::nullopt;

  if (beginPropertyTable("##pass_summary")) {
    if (pipeline) {
      const std::string_view name = pipeline->get().name();
      propertyRow("Pipeline", name.empty() ? "<unnamed>" : name);
    } else {
      propertyRow("Pipeline", entry.pipeline ? "Unavailable" : "None");
    }
    propertyRow("Presentation", entry.presents ? "After submit" : "No");
    ImGui::EndTable();
  }

  const auto target =
      entry.target
          ? std::optional{std::cref(entry.target->get().target(frame_index_))}
          : std::nullopt;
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
        const float displayAspect = viewport_.displayAspect();
        const float ratio =
            displayAspect > 0.0f
                ? displayAspect
                : static_cast<float>(extent.width) / extent.height;
        const float width = ImGui::GetContentRegionAvail().x;
        const float height =
            std::min(width / ratio, ImGui::GetFontSize() * 11.0f);
        if (width >= 1.0f && height >= 1.0f) {
          const ImVec2 size{height * ratio, height};
          const auto left = ImGui::GetCursorPosX();
          ImGui::SetCursorPosX(left + (width - size.x) * 0.5f);
          const auto position = ImGui::GetCursorScreenPos();
          if (ImGui::InvisibleButton("##attachment", size,
                                     ImGuiButtonFlags_EnableNav)) {
            viewport_.show(pass.name(), aspect);
            viewport_.openRef() = true;
            if (!viewport_.inputItemId()) {
              ImGui::SetWindowFocus(viewport_.name().c_str());
            }
          }
          texture_preview_->get().draw(attachment, position, size,
                                       viewport_.flipY());
          if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) {
            ImGui::GetWindowDrawList()->AddRect(
                position, ImGui::GetItemRectMax(),
                ImGui::GetColorU32(ImGuiCol_NavCursor));
          }
          ImGui::SetItemTooltip("Open in viewport");
        }
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }
  }

  if (const auto descriptors =
          pass.capability<exec::DescriptorSetsCapability>();
      descriptors && ImGui::CollapsingHeader("Uniform buffers")) {
    const auto &sets = descriptors->get().descriptorSets(frame_index_);
    bool bound = false;
    if (beginPropertyTable("##pass_uniforms")) {
      for (size_t set = 0; set < sets.size(); ++set) {
        for (const auto &[binding, info] :
             sets[set].buffers(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)) {
          propertyRow("Set " + std::to_string(set) + ", binding " +
                          std::to_string(binding),
                      info.range == VK_WHOLE_SIZE
                          ? "Whole buffer"
                          : std::to_string(info.range) + " bytes");
          bound = true;
        }
      }
      ImGui::EndTable();
    }
    if (!bound) {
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
      propertyRow("Graphics pipeline", entry.pipeline ? "Yes" : "No");
      propertyRow("Render target", entry.target ? "Yes" : "No");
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
