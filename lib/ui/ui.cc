#include "vulkgraph/ui/ui.hh"
#include "components/texture_preview.hh"
#include "icons.hh"
#include "shaders/ui.frag.hh"
#include "shaders/ui.vert.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/shader/glsl.hh"
#include <ImGuizmo.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>

#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
#include <imgui_impl_sdl3.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
#include <imgui_impl_glfw.h>

#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
#include <imgui_impl_android.h>
#endif

#include <imgui_impl_vulkan.h>
#include <imgui_internal.h>
#include <string_view>
#include <utility>
#include <vector>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::ui {
namespace {

constexpr char fullscreenViewportName[] = "Fullscreen Viewport";
constexpr auto anyPopup =
    ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel;

void checkVkResult(VkResult result) noexcept {
  if (result == VK_SUCCESS) {
    return;
  }

  const bool fatal = result < VK_SUCCESS;
  try {
    auto &logger = Logger::getUiLogger();
    logger->log(fatal ? spdlog::level::critical : spdlog::level::trace,
                "ImGui Vulkan VkResult: {}", static_cast<int>(result));
    if (fatal) {
      logger->flush();
    }
  } catch (...) {
  }
  if (fatal) {
    std::abort();
  }
}

} // namespace

UI::UI(core::Window &window, const core::Instance &instance,
       const core::Device &device, scene::Scene &scene,
       const scene::ResourceTree &resources, const util::FileSystem &fs,
       scene::Camera &camera, const util::InputTracer &input,
       util::Timer &timer)
    : window_(window), instance_(instance), device_(device), scene_(scene),
      resources_(resources), fs_(fs), camera_(camera), input_(input),
      timer_(timer) {}

UI::~UI() { destroy(); }

void UI::update(const UiDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_UI_ERROR("Invalid UI descriptor");
  }
  layout_mode_ = desc.layoutMode;
  theme_.update(desc.theme);
  font_.update(desc.font);
  viewport_flip_y_ = desc.viewportFlipY;
  theme_dirty_ = true;
  if (created_) {
    viewport_panel_->flipY(viewport_flip_y_);
  } else {
    create();
  }
}

void UI::restore(const UiSnapshot &snapshot) {
  if (!snapshot.isValid()) {
    VULKGRAPH_UI_ERROR("Invalid UI snapshot");
  }
  layout_mode_ = snapshot.layoutMode;
  theme_.restore(snapshot.theme);
  font_.restore(snapshot.font);
  viewport_flip_y_ = snapshot.viewportFlipY;
  theme_dirty_ = true;
  if (viewport_panel_) {
    viewport_panel_->flipY(viewport_flip_y_);
  }
}

auto UI::snapshot() const noexcept -> UiSnapshot {
  return {.layoutMode = layout_mode_,
          .theme = theme_.snapshot(),
          .viewportFlipY = viewport_flip_y_,
          .font = font_.snapshot()};
}

void UI::create() {
  if (!snapshot().isValid()) {
    VULKGRAPH_UI_ERROR("Invalid UI state");
  }
  destroy();

  try {
    VULKGRAPH_UI_DEBUG("Initializing ImGui UI...");
    IMGUI_CHECKVERSION();

    context_.reset(ImGui::CreateContext());
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    dockspace_id_ = ImHashStr("DockSpace", 0, ImHashStr("DockSpace"));
    font_.create(*io.Fonts);
    io.FontDefault = &font_.body();

    viewport_panel_ = std::make_unique<ViewportPanel>(
        viewport_, viewport_focused_, viewport_hovered_, scene_, camera_,
        selection_);
    viewport_panel_->flipY(viewport_flip_y_);

    const auto onSelect = [this](Selection selection) -> void {
      select(std::move(selection));
    };

    inspector_panel_ = std::make_unique<InspectorPanel>(
        device_, scene_, resources_, fs_, selection_, *viewport_panel_);
    graph_panel_ = std::make_unique<ExecGraphPanel>(selection_, onSelect);
    filesystem_panel_ = std::make_unique<FileSystemPanel>(fs_);
    camera_panel_ = std::make_unique<CameraPanel>(
        camera_, viewport_, viewport_focused_, viewport_hovered_);
    scene_panel_ = std::make_unique<ScenePanel>(scene_, selection_);
    fps_panel_ = std::make_unique<FPSPanel>(timer_);
    shader_editor_ = std::make_unique<ShaderEditor>(font_.editor());
    logging_panel_ = std::make_unique<LoggingPanel>();
    resources_panel_ = std::make_unique<ResourcesPanel>(resources_, selection_);

    dock_components_ = {*viewport_panel_, *resources_panel_,  *scene_panel_,
                        *graph_panel_,    *filesystem_panel_, *camera_panel_,
                        *shader_editor_,  *fps_panel_,        *logging_panel_,
                        *inspector_panel_};

    updateTheme();
    created_ = true;
    VULKGRAPH_UI_DEBUG("ImGui UI initialized successfully.");
  } catch (...) {
    destroy();
    throw;
  }
}

void UI::configureRenderer(VkFormat colorFormat, uint32_t framesInFlight) {
  if (!created_ || colorFormat == VK_FORMAT_UNDEFINED || framesInFlight == 0) {
    VULKGRAPH_UI_ERROR(
        "UI renderer requires an initialized session, a color format, and at "
        "least one frame slot");
  }
  if (color_format_ == colorFormat && frames_in_flight_ == framesInFlight) {
    return;
  }

  shutdownRenderer();
  ImGui::SetCurrentContext(context_.get());
  try {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
    if (!ImGui_ImplSDL3_InitForVulkan(&window_.nativeWindow())) {
      VULKGRAPH_UI_ERROR("Failed to initialize the ImGui SDL3 backend");
    }
    platform_initialized_ = true;
    platform_events_ = core::Window::observeEvents(
        window_.nativeWindow(), [this](const SDL_Event &event) -> void {
          auto *previousContext = ImGui::GetCurrentContext();
          ImGui::SetCurrentContext(context_.get());
          ImGui_ImplSDL3_ProcessEvent(&event);
          ImGui::SetCurrentContext(previousContext);
        });
    if (!platform_events_) {
      VULKGRAPH_UI_ERROR("Failed to subscribe to SDL window events");
    }
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
    if (!ImGui_ImplGlfw_InitForVulkan(&window_.nativeWindow(), true)) {
      VULKGRAPH_UI_ERROR("Failed to initialize the ImGui GLFW backend");
    }
    platform_initialized_ = true;
#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
    if (!ImGui_ImplAndroid_Init(&window_.nativeWindow())) {
      VULKGRAPH_UI_ERROR("Failed to initialize the ImGui Android backend");
    }
    platform_initialized_ = true;
#endif

    const auto format = static_cast<vk::Format>(colorFormat);
    theme_color_space_ =
        std::string_view(vk::componentNumericFormat(format, 0)) == "SRGB"
            ? ThemeColorSpace::Linear
            : ThemeColorSpace::Srgb;
    ImGui_ImplVulkan_PipelineInfo pipelineInfo{};
    pipelineInfo.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    auto &rendering = pipelineInfo.PipelineRenderingCreateInfo;
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &colorFormat;

    if (vertex_spirv_.empty()) {
      const auto vertex = util::GlslCompileDesc::glslSource(
          shaderc_glsl_vertex_shader, shaders::ui_vert, "ui.vert");
      const auto fragment = util::GlslCompileDesc::glslSource(
          shaderc_glsl_fragment_shader, shaders::ui_frag, "ui.frag");

      auto compiledVertex = util::GlslCompiler::compile(vertex);
      auto compiledFragment = util::GlslCompiler::compile(fragment);
      if (!compiledVertex || !compiledFragment) {
        VULKGRAPH_UI_ERROR("Failed to compile the UI shader: {}",
                           compiledVertex ? compiledFragment.error
                                          : compiledVertex.error);
      }
      vertex_spirv_ = std::move(compiledVertex.spv);
      fragment_spirv_ = std::move(compiledFragment.spv);
    }

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion = device_.apiVersion();
    initInfo.UseDynamicRendering = true;
    initInfo.Instance = instance_.instance();
    initInfo.PhysicalDevice = device_.physicalDevice();
    initInfo.Device = device_.device();
    initInfo.QueueFamily = device_.graphicsFamily();
    initInfo.Queue = device_.graphicsQueue();
    initInfo.PipelineCache = VK_NULL_HANDLE;
    initInfo.DescriptorPoolSize =
        IMGUI_IMPL_VULKAN_MINIMUM_IMAGE_SAMPLER_POOL_SIZE;
    initInfo.Allocator = nullptr;
    initInfo.MinImageCount = 2;
    initInfo.ImageCount = std::max(2U, framesInFlight);
    initInfo.CheckVkResultFn = checkVkResult;
    initInfo.PipelineInfoMain = pipelineInfo;
    initInfo.CustomShaderVertCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = vertex_spirv_.size() * sizeof(uint32_t),
        .pCode = vertex_spirv_.data(),
    };
    initInfo.CustomShaderFragCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = fragment_spirv_.size() * sizeof(uint32_t),
        .pCode = fragment_spirv_.data(),
    };

    if (!ImGui_ImplVulkan_Init(&initInfo)) {
      VULKGRAPH_UI_ERROR("Failed to initialize the ImGui Vulkan backend");
    }
    color_format_ = colorFormat;
    frames_in_flight_ = framesInFlight;
    theme_dirty_ = true;
    preview_ = std::make_unique<TexturePreview>(
        device_, colorFormat, framesInFlight, resources_, selection_);
    inspector_panel_->preview(*preview_);
  } catch (...) {
    shutdownRenderer();
    throw;
  }
}

void UI::shutdownRenderer() noexcept {
  if (!context_) {
    return;
  }
  ImGui::SetCurrentContext(context_.get());
  if (color_format_ != VK_FORMAT_UNDEFINED) {
    device_.waitIdle();
    if (frame_started_) {
      ImGui::EndFrame();
    }
    inspector_panel_->clearPreview();
    viewport_panel_->clearPreview();
    preview_.reset();
    // Renderer shutdown also clears the platform handles used for input.
    ImGui_ImplVulkan_Shutdown();
    color_format_ = VK_FORMAT_UNDEFINED;
    frames_in_flight_ = 0;
  }
  frame_started_ = false;
  if (platform_initialized_) {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
    platform_events_.reset();
    ImGui_ImplSDL3_Shutdown();
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
    ImGui_ImplGlfw_Shutdown();
#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
    ImGui_ImplAndroid_Shutdown();
#endif
    platform_initialized_ = false;
  }
}

void UI::bindGraph(exec::Graph &graph, const exec::Pass &source,
                   const exec::Pass &output) {
  try {
    output_name_ = source.name();
    viewport_panel_->bindGraph(graph, output);
    graph_panel_->attachGraph(graph, output);
    shader_editor_->attachGraph(graph);
    inspector_panel_->bindGraph(graph, output);
  } catch (...) {
    unbindGraph();
    throw;
  }
}

void UI::unbindGraph() noexcept {
  if (viewport_panel_) {
    viewport_panel_->unbindGraph();
  }
  if (inspector_panel_) {
    inspector_panel_->unbindGraph();
  }
  if (shader_editor_) {
    shader_editor_->detachGraph();
  }
  if (graph_panel_) {
    graph_panel_->detachGraph();
  }
  output_name_.clear();
}

void UI::destroy() noexcept {
  unbindGraph();
  shutdownRenderer();
  dock_components_.clear();
  panels_.clear();
  inspector_panel_.reset();
  shader_editor_.reset();
  logging_panel_.reset();
  fps_panel_.reset();
  scene_panel_.reset();
  camera_panel_.reset();
  filesystem_panel_.reset();
  graph_panel_.reset();
  resources_panel_.reset();
  viewport_panel_.reset();

  font_.destroy();
  context_.reset();
  created_ = false;
  frame_started_ = false;
  selection_ = {};
  viewport_ = {};
  viewport_input_blocked_ = false;
  viewport_focused_ = false;
  viewport_hovered_ = false;
  viewport_focus_requested_ = false;
  dockspace_id_ = 0;
  dock_layout_dirty_ = false;
  dpi_scale_ = 1.0f;
  theme_dirty_ = true;
}

void UI::addPanel(std::unique_ptr<UiComponent> panel) {
  if (!created_ || !panel ||
      std::any_of(dock_components_.begin(), dock_components_.end(),
                  [&panel](const UiComponent &existing) -> bool {
                    return existing.name() == panel->name();
                  })) {
    VULKGRAPH_UI_ERROR(
        "Adding a panel requires an initialized UI and a unique panel name");
  }
  panels_.push_back(std::move(panel));
  try {
    dock_components_.emplace_back(*panels_.back());
    theme_dirty_ = true;
  } catch (...) {
    panels_.pop_back();
    throw;
  }
}

void UI::prepare(uint32_t frameIndex, VkCommandBuffer commandBuffer,
                 VkDescriptorSet viewportTexture) {
  if (frameIndex >= frames_in_flight_) {
    VULKGRAPH_UI_ERROR("UI prepared with invalid state or frame index {}",
                       frameIndex);
  }
  if (frame_started_) {
    return;
  }
  beginFrame();
  fps_panel_->sampleFrame();
  shader_editor_->update();
  preview_->prepare(frameIndex, commandBuffer);
  inspector_panel_->frame(frameIndex);
  viewport_panel_->prepare(frameIndex, viewportTexture, *preview_,
                           viewport_input_blocked_);
  viewport_ = {};
  viewport_focused_ = false;
  viewport_hovered_ = false;

  switch (layout_mode_) {
  case LayoutMode::FullScreen:
    if (dockspace_id_ != 0) {
      ImGui::DockSpace(dockspace_id_, ImVec2(0.0f, 0.0f),
                       ImGuiDockNodeFlags_KeepAliveOnly);
    }
    renderFullScreen();
    break;
  case LayoutMode::Standard:
    renderStatusBar();
    renderDockspace();
    renderWorkspacePanels();
    break;
  }
}

void UI::profile(uint64_t frame, exec::ProfileReport report) {
  fps_panel_->report(frame, std::move(report));
}

void UI::viewportAspect(float ratio) noexcept {
  if (viewport_panel_) {
    viewport_panel_->aspect(ratio);
  }
}

void UI::beginFrame() {
  if (color_format_ == VK_FORMAT_UNDEFINED) {
    VULKGRAPH_UI_ERROR("UI frame started without a presentation target");
  }
  ImGui::SetCurrentContext(context_.get());
  if (frame_started_) {
    return;
  }

  ImGui_ImplVulkan_NewFrame();
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  ImGui_ImplSDL3_NewFrame();
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
  ImGui_ImplGlfw_NewFrame();
#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
  ImGui_ImplAndroid_NewFrame();
#endif
  updateTheme();
  ImGui::GetIO().FontDefault = &font_.body();
  shader_editor_->font(font_.editor());
  const bool hadPopup = ImGui::IsPopupOpen(nullptr, anyPopup);
  const auto previousLayout = layout_mode_;
  ImGui::NewFrame();
  ImGuizmo::BeginFrame();
  frame_started_ = true;

  if (viewport_panel_->fullscreenRequested() ||
      ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
    switchLayoutMode();
  }

  renderMainMenu();
  viewport_input_blocked_ = hadPopup || layout_mode_ != previousLayout;
}

auto UI::viewportAcceptsInput() const -> bool {
  if (!frame_started_ || viewport_input_blocked_ ||
      viewport_panel_->capturesInput()) {
    return false;
  }
  ImGui::SetCurrentContext(context_.get());
  const auto &imgui = *context_;
  const auto &io = imgui.IO;
  if (io.AppFocusLost || io.WantTextInput || imgui.NavWindowingTarget ||
      ImGui::IsPopupOpen(nullptr, anyPopup)) {
    return false;
  }

  const auto inputId = viewport_panel_->inputItemId();
  const auto *window = ImGui::FindWindowByName(
      layout_mode_ == LayoutMode::FullScreen ? fullscreenViewportName
                                             : viewport_panel_->name().c_str());
  if (!window || !window->Active || inputId == 0 || viewport_.width <= 0.0f ||
      viewport_.height <= 0.0f) {
    return false;
  }

  const bool viewportOwnsDrag =
      imgui.ActiveId == inputId && imgui.ActiveIdWindow == window;
  if (imgui.ActiveId != 0 && !viewportOwnsDrag) {
    return false;
  }
  ImRect image(
      ImVec2{viewport_.x, viewport_.y},
      ImVec2{viewport_.x + viewport_.width, viewport_.y + viewport_.height});
  image.ClipWith(window->InnerClipRect);
  const auto cursor = input_.cursorPosition();
  const auto origin = ImGui::GetMainViewport()->Pos;
  const ImVec2 pointer{origin.x + static_cast<float>(cursor.x),
                       origin.y + static_cast<float>(cursor.y)};
  // ImGui may defer cursor events while processing a key or button transition.
  const bool hovered = imgui.HoveredWindow == window && image.Contains(pointer);
  const bool focused = imgui.NavWindow == window;
  const bool keyboardOnly =
      focused && !ImGui::IsMousePosValid(&io.MousePos) &&
      !input_.isMouseButtonDown(util::mouseButton::left) &&
      input_.scrollOffset().y == 0.0;
  if (!hovered && !keyboardOnly) {
    return false;
  }
  if (io.MouseDown[ImGuiMouseButton_Left] && !viewportOwnsDrag &&
      !(hovered && io.MouseClicked[ImGuiMouseButton_Left])) {
    return false;
  }
  if (imgui.NavCursorVisible && imgui.NavWindow && !focused &&
      !io.MouseClicked[ImGuiMouseButton_Left]) {
    return false;
  }
  return true;
}

void UI::render(VkCommandBuffer commandBuffer) {
  ImGui::SetCurrentContext(context_.get());
  ImGui::Render();
  frame_started_ = false;
  ImDrawData *drawData = ImGui::GetDrawData();
  ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
}

void UI::renderFullScreen() {
  const auto workRect =
      ImGui::GetCurrentContext()->Viewports[0]->GetBuildWorkRect();
  ImGui::SetNextWindowPos(workRect.Min);
  ImGui::SetNextWindowSize(workRect.GetSize());

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

  if (ImGui::Begin(fullscreenViewportName, nullptr, flags)) {
    if (viewport_panel_) {
      viewport_panel_->renderFullscreen();
    }
  }

  ImGui::End();
  ImGui::PopStyleVar(2);
}

void UI::renderDockspace() {
  const auto workRect =
      ImGui::GetCurrentContext()->Viewports[0]->GetBuildWorkRect();
  ImGui::SetNextWindowPos(workRect.Min);
  ImGui::SetNextWindowSize(workRect.GetSize());
  ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoDecoration |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
  ImGui::Begin("DockSpace", nullptr, flags);
  ImGui::PopStyleVar(3);

  dockspace_id_ = ImGui::GetID("DockSpace");
  if (dock_layout_dirty_ || !ImGui::DockBuilderGetNode(dockspace_id_)) {
    setupDockingLayout();
    dock_layout_dirty_ = false;
  }
  ImGui::DockSpace(dockspace_id_, ImVec2(0.0f, 0.0f));

  ImGui::End();
}

void UI::setupDockingLayout() {
  const ImVec2 size = ImGui::GetContentRegionAvail();
  const float width = std::max(1.0f, size.x);
  const float height = std::max(1.0f, size.y);
  const float fontSize = ImGui::GetFontSize();
  const float leftWidth =
      std::min(width * 0.24f,
               std::clamp(width * 0.19f, fontSize * 15.0f, fontSize * 22.0f));
  const float rightWidth =
      std::min(width * 0.27f,
               std::clamp(width * 0.22f, fontSize * 18.0f, fontSize * 26.0f));

  ImGui::DockBuilderRemoveNode(dockspace_id_);
  ImGui::DockBuilderAddNode(dockspace_id_, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodePos(dockspace_id_, ImGui::GetWindowPos());
  ImGui::DockBuilderSetNodeSize(dockspace_id_, size);

  ImGuiID center = dockspace_id_;
  ImGuiID left = 0;
  ImGuiID right = 0;
  if (width >= fontSize * 36.0f) {
    left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, leftWidth / width,
                                       nullptr, &center);
    right = left;
    if (width >= fontSize * 64.0f) {
      right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right,
                                          rightWidth / (width - leftWidth),
                                          nullptr, &center);
    }
  }
  left = left != 0 ? left : center;
  right = right != 0 ? right : center;
  ImGuiID diagnostics = right;
  if (right != center && height >= fontSize * 24.0f) {
    const float diagnosticsHeight =
        std::min(height * 0.38f, std::clamp(height * 0.33f, fontSize * 10.0f,
                                            fontSize * 19.0f));
    const bool sharedSidebar = right == left;
    diagnostics = ImGui::DockBuilderSplitNode(
        right, ImGuiDir_Down, diagnosticsHeight / height, nullptr, &right);
    if (sharedSidebar) {
      left = right;
    }
  }

  for (const UiComponent &panel : dock_components_) {
    ImGuiID node = center;
    switch (panel.region()) {
    case PanelRegion::Browser:
      node = left;
      break;
    case PanelRegion::Workspace:
      break;
    case PanelRegion::Inspector:
      node = right;
      break;
    case PanelRegion::Diagnostics:
      node = diagnostics;
      break;
    }
    ImGui::DockBuilderDockWindow(panel.name().c_str(), node);
  }

  ImGui::DockBuilderGetNode(center)->SelectedTabId =
      ImHashStr("#TAB", 0, ImHashStr(viewport_panel_->name().c_str()));
  if (diagnostics != right) {
    ImGui::DockBuilderGetNode(diagnostics)->SelectedTabId =
        ImHashStr("#TAB", 0, ImHashStr(fps_panel_->name().c_str()));
  }
  if (left != center) {
    ImGui::DockBuilderGetNode(left)->SelectedTabId =
        ImHashStr("#TAB", 0, ImHashStr(resources_panel_->name().c_str()));
  }
  if (right != center && right != left) {
    ImGui::DockBuilderGetNode(right)->SelectedTabId =
        ImHashStr("#TAB", 0, ImHashStr(inspector_panel_->name().c_str()));
  }

  ImGui::DockBuilderFinish(dockspace_id_);
}

void UI::resetDockingLayout() noexcept {
  for (auto component : dock_components_) {
    component.get().resetOpen();
  }

  dock_layout_dirty_ = true;
}

void UI::renderMainMenu() {
  if (!ImGui::BeginMainMenuBar()) {
    return;
  }

  const auto &style = ImGui::GetStyle();
  const float menuWidth =
      ImGui::CalcTextSize("vulkgraphFileViewPanelsAppearance").x +
      10.0f * style.ItemSpacing.x + 2.0f * style.WindowPadding.x;
  if (ImGui::GetContentRegionAvail().x >= menuWidth) {
    ImGui::TextUnformatted("vulkgraph");
    ImGui::SameLine(0.0f, style.WindowPadding.x);
  }

  if (ImGui::BeginMenu("File")) {
    if (ImGui::MenuItem("Exit")) {
      window_.requestClose();
    }

    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("View")) {
    if (ImGui::MenuItem("Fullscreen Viewport", "F11",
                        layout_mode_ == LayoutMode::FullScreen)) {
      layoutMode(LayoutMode::FullScreen);
    }

    if (ImGui::MenuItem("Editor Workspace", "F11",
                        layout_mode_ == LayoutMode::Standard)) {
      layoutMode(LayoutMode::Standard);
    }

    if (ImGui::MenuItem("Reset Dock Layout")) {
      resetDockingLayout();
      layoutMode(LayoutMode::Standard);
    }

    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Panels")) {
    constexpr std::pair<PanelRegion, const char *> groups[] = {
        {PanelRegion::Workspace, "Workspace"},
        {PanelRegion::Browser, "Browse"},
        {PanelRegion::Inspector, "Inspect"},
        {PanelRegion::Diagnostics, "Diagnostics"}};
    for (const auto &[region, label] : groups) {
      if (region != groups[0].first) {
        ImGui::Separator();
      }
      ImGui::TextDisabled("%s", label);
      for (UiComponent &panel : dock_components_) {
        if (panel.region() == region &&
            ImGui::MenuItem(panel.name().c_str(), nullptr, panel.open())) {
          panel.openRef() = !panel.open();
          if (panel.open()) {
            layoutMode(LayoutMode::Standard);
          }
        }
      }
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Appearance")) {
    renderThemeControls();
    ImGui::EndMenu();
  }

  const auto modeLabel = layout_mode_ == LayoutMode::Standard
                             ? std::string(icons::maximize) + "  Viewport"
                             : std::string(icons::minimize) + "  Editor";
  const float buttonWidth = ImGui::CalcTextSize(modeLabel.c_str()).x +
                            ImGui::GetStyle().FramePadding.x * 2.0f;
  const float right =
      ImGui::GetWindowWidth() - buttonWidth - ImGui::GetStyle().WindowPadding.x;
  if (right > ImGui::GetCursorPosX() + ImGui::GetFontSize()) {
    ImGui::SetCursorPosX(right);
    if (ImGui::Button(modeLabel.c_str())) {
      switchLayoutMode();
    }
    ImGui::SetItemTooltip("Switch viewport mode (F11)");
  }

  ImGui::EndMainMenuBar();
}

void UI::renderStatusBar() {
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_MenuBar;
  if (ImGui::BeginViewportSideBar("##EditorStatus", ImGui::GetMainViewport(),
                                  ImGuiDir_Down, ImGui::GetFrameHeight(),
                                  flags)) {
    if (ImGui::BeginMenuBar()) {
      const auto &profile = fps_panel_->latest();
      std::array<char, 48> cpu{};
      std::array<char, 48> gpu{};
      std::array<char, 48> warnings{};
      if (profile.cpuSamples.empty()) {
        std::snprintf(cpu.data(), cpu.size(), "CPU -- ms###cpu");
      } else {
        std::snprintf(cpu.data(), cpu.size(), "CPU %.2f ms###cpu",
                      profile.cpuSamples.front().milliseconds);
      }
      if (profile.gpuSamples.empty()) {
        const char *state = profile.empty() || profile.gpuTimestampsEnabled
                                ? "GPU pending"
                                : "GPU timing off";
        std::snprintf(gpu.data(), gpu.size(), "%s###gpu", state);
      } else {
        std::snprintf(gpu.data(), gpu.size(), "GPU %.2f ms###gpu",
                      profile.gpuSamples.front().milliseconds);
      }
      std::snprintf(warnings.data(), warnings.size(), "Warnings %zu###warnings",
                    Logger::getUiSink()->count(spdlog::level::warn));
      const auto &style = ImGui::GetStyle();
      const char *labels[] = {cpu.data(), gpu.data(), warnings.data()};
      const char *hints[] = {
          "Average CPU time preparing and recording a frame (1 s refresh)",
          "Average GPU time for the render graph (1 s refresh)",
          "Warnings and errors in the log"};
      UiComponent &performance = *fps_panel_;
      UiComponent &logging = *logging_panel_;
      const std::reference_wrapper<UiComponent> panels[] = {
          performance, performance, logging};
      for (size_t index = 0; index < std::size(labels); ++index) {
        const float width =
            ImGui::CalcTextSize(labels[index], nullptr, true).x +
            2.0f * style.FramePadding.x;
        if (ImGui::GetContentRegionAvail().x < width) {
          break;
        }
        if (ImGui::Button(labels[index])) {
          auto &panel = panels[index].get();
          panel.openRef() = true;
          ImGui::SetWindowFocus(panel.name().c_str());
        }
        ImGui::SetItemTooltip("%s", hints[index]);
        ImGui::SameLine();
      }
      if (ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 16.0f) {
        ImGui::TextDisabled("%s", output_name_.c_str());
      }
      ImGui::EndMenuBar();
    }
  }
  ImGui::End();
}

void UI::select(Selection selection) { selection_ = std::move(selection); }

void UI::renderWorkspacePanels() {
  for (auto component : dock_components_) {
    auto &panel = component.get();
    if (panel.open()) {
      if (!ImGui::FindWindowByName(panel.name().c_str())) {
        for (const UiComponent &peer : dock_components_) {
          if (peer.region() != panel.region()) {
            continue;
          }
          const auto *window = ImGui::FindWindowByName(peer.name().c_str());
          if (window && window->DockId) {
            ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_FirstUseEver);
            break;
          }
        }
      }
      panel.renderWindow();
    }
  }

  if (viewport_focus_requested_ && viewport_panel_->open()) {
    ImGui::SetWindowFocus(viewport_panel_->name().c_str());
    if (viewport_.width > 0.0f) {
      viewport_focused_ = true;
      viewport_focus_requested_ = false;
    }
  }
}

void UI::updateTheme() {
#ifdef VULKGRAPH_WINDOW_BACKEND_SDL3
  auto *window = &window_.nativeWindow();
  const float displayScale = SDL_GetWindowDisplayScale(window);
  const float pixelDensity = SDL_GetWindowPixelDensity(window);
  const float reportedScale =
      pixelDensity > 0.0f ? displayScale / pixelDensity : 1.0f;
#elif defined(VULKGRAPH_WINDOW_BACKEND_GLFW)
  const float reportedScale =
      ImGui_ImplGlfw_GetContentScaleForWindow(&window_.nativeWindow());
#elif defined(VULKGRAPH_WINDOW_BACKEND_ANDROID)
  constexpr float reportedScale = 1.0f;
#endif
  const float dpiScale = std::isfinite(reportedScale) && reportedScale > 0.0f
                             ? reportedScale
                             : 1.0f;
  if (theme_dirty_ || std::abs(dpiScale - dpi_scale_) > 0.001f) {
    dpi_scale_ = dpiScale;
    auto &style = ImGui::GetStyle();
    theme_.apply(style, dpi_scale_, theme_color_space_);
    if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
      style.WindowRounding = 0.0f;
      style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }
    for (UiComponent &panel : dock_components_) {
      panel.applyTheme(theme_, theme_color_space_);
    }
    theme_dirty_ = false;
  }
}

void UI::renderThemeControls() {
  auto theme = theme_.snapshot();
  auto font = font_.snapshot();
  bool changed = false;

  if (ImGui::BeginMenu("Color theme")) {
    if (ImGui::MenuItem("Dark", nullptr, theme.dark)) {
      theme.dark = true;
      changed = true;
    }
    if (ImGui::MenuItem("Light", nullptr, !theme.dark)) {
      theme.dark = false;
      changed = true;
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Accent color")) {
    auto accentItem = [&](const char *label, ThemeAccent accent) -> void {
      if (ImGui::MenuItem(label, nullptr, theme.accent == accent)) {
        theme.accent = accent;
        changed = true;
      }
    };
    accentItem("Red", ThemeAccent::Red);
    accentItem("Blue", ThemeAccent::Blue);
    accentItem("Green", ThemeAccent::Green);
    accentItem("Purple", ThemeAccent::Purple);
    accentItem("Amber", ThemeAccent::Amber);
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Density")) {
    if (ImGui::MenuItem("Comfortable", nullptr,
                        theme.density == ThemeDensity::Comfortable)) {
      theme.density = ThemeDensity::Comfortable;
      changed = true;
    }
    if (ImGui::MenuItem("Compact", nullptr,
                        theme.density == ThemeDensity::Compact)) {
      theme.density = ThemeDensity::Compact;
      changed = true;
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Interface font")) {
    if (ImGui::MenuItem("Inter", nullptr, font.body == FontFamily::Inter)) {
      font.body = FontFamily::Inter;
    }
    if (ImGui::MenuItem("IBM Plex Mono", nullptr,
                        font.body == FontFamily::PlexMono)) {
      font.body = FontFamily::PlexMono;
    }
    if (ImGui::MenuItem("Dear ImGui", nullptr,
                        font.body == FontFamily::ImGui)) {
      font.body = FontFamily::ImGui;
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Shader editor font")) {
    if (ImGui::MenuItem("IBM Plex Mono", nullptr,
                        font.editor == FontFamily::PlexMono)) {
      font.editor = FontFamily::PlexMono;
    }
    if (ImGui::MenuItem("Dear ImGui", nullptr,
                        font.editor == FontFamily::ImGui)) {
      font.editor = FontFamily::ImGui;
    }
    ImGui::EndMenu();
  }

  ImGui::Separator();
  ImGui::PushItemWidth(ImGui::GetFontSize() * 10.0f);
  constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;

  bool scaleEdited =
      ImGui::SliderFloat("UI scale", &theme.scale, 0.75f, 2.0f, "%.2fx", clamp);
  changed |= ImGui::IsItemDeactivatedAfterEdit();
  scaleEdited |=
      ImGui::SliderFloat("Text size", &theme.textScale, Theme::minTextScale,
                         Theme::maxTextScale, "%.2fx", clamp);
  changed |= ImGui::IsItemDeactivatedAfterEdit();
  changed |= ImGui::SliderFloat("Rounding", &theme.rounding, 0.0f, 10.0f,
                                "%.1f", clamp);
  changed |=
      ImGui::SliderFloat("Opacity", &theme.alpha, 0.35f, 1.0f, "%.2f", clamp);

  ImGui::PopItemWidth();
  changed |= ImGui::Checkbox("Control borders", &theme.controlBorders);

  ImGui::Separator();
  if (ImGui::MenuItem("Reset appearance")) {
    theme = {};
    font = {};
    changed = true;
  }

  font_.restore(font);
  if (scaleEdited || changed) {
    theme_.restore(theme);
  }
  if (changed) {
    theme_dirty_ = true;
  }
}

} // namespace vulkgraph::ui
