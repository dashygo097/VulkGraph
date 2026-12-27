#include <vulkgraph.hh>

#include <array>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

struct alignas(16) CameraUBO {
  glm::mat4 viewProjection{1.0f};
  glm::mat4 skyFromClip{1.0f};
  glm::vec4 eyeInScene{0.0f};
};

struct alignas(16) LightUBO {
  glm::mat4 viewProjection;
  glm::vec4 position;
};

struct alignas(16) ExhibitMaterial {
  glm::vec4 baseColor;
  glm::vec4 emission;
  float roughness;
  float metallic;
  float tileScale;
};

struct alignas(16) Exhibit {
  glm::mat4 model;
  ExhibitMaterial material;
};

constexpr uint32_t ExhibitCapacity = 8;

constexpr auto HdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr auto DepthFormat = VK_FORMAT_D32_SFLOAT;
constexpr VkExtent2D ShadowExtent{1536, 1536};
constexpr uint32_t BloomDownsample = 4;
constexpr char SelectionOverlay[] = "Mesh selection";
constexpr char ShadowPass[] = "Shadow depth";

} // namespace

class SkyboxApp : public RenderApplication {
private:
  void createResources() override {
    auto &resources = engine().resources();
    resources.createCubemap(
        "environment",
        CubemapDesc::files({resolve("textures/skybox/right.ppm").string(),
                            resolve("textures/skybox/left.ppm").string(),
                            resolve("textures/skybox/top.ppm").string(),
                            resolve("textures/skybox/bottom.ppm").string(),
                            resolve("textures/skybox/front.ppm").string(),
                            resolve("textures/skybox/back.ppm").string()},
                           VK_FORMAT_R8G8B8A8_SRGB));

    resources.create<Material>(
        "concrete", ExhibitMaterial{.baseColor = {0.60f, 0.64f, 0.70f, 1.0f},
                                    .emission = glm::vec4{0.0f},
                                    .roughness = 0.54f});
    resources.create<Material>(
        "light", ExhibitMaterial{.baseColor = {1.0f, 0.91f, 0.72f, 1.0f},
                                 .emission = {7.0f, 5.4f, 3.3f, 0.0f},
                                 .roughness = 0.75f});
    resources.create<Material>(
        "copper", ExhibitMaterial{.baseColor = {0.95f, 0.46f, 0.20f, 1.0f},
                                  .emission = glm::vec4{0.0f},
                                  .roughness = 0.32f,
                                  .metallic = 1.0f});
    resources.create<Material>(
        "steel", ExhibitMaterial{.baseColor = {0.70f, 0.84f, 0.95f, 1.0f},
                                 .emission = glm::vec4{0.0f},
                                 .roughness = 0.14f,
                                 .metallic = 1.0f});

    addCornell("Floor", "floor", "concrete", false);
    addCornell("Left wall", "left", "concrete", false);
    addCornell("Right wall", "right", "concrete", false);
    addCornell("Light", "light", "light", false);
    addCornell("Short plinth", "shortbox", "concrete", true);
    addCornell("Tall plinth", "tallbox", "concrete", true);

    const auto [vertices, indices] =
        Geometry::uvSphere<SurfaceVBO>(1.0f, 48, 24);
    resources.createMesh("sphere", vertices, indices);

    auto &scene = engine().scene();
    resources.createPrefab(
        "Copper sphere",
        {.name = "Copper sphere",
         .mesh = "sphere",
         .material = "copper",
         .model =
             glm::scale(glm::translate(glm::mat4{1.0f}, {1.86f, 2.31f, 1.68f}),
                        glm::vec3{0.66f})});
    shadow_casters_.insert(scene.add("Copper sphere"));

    resources.createPrefab(
        "Steel sphere",
        {.name = "Steel sphere",
         .mesh = "sphere",
         .material = "steel",
         .model =
             glm::scale(glm::translate(glm::mat4{1.0f}, {3.69f, 3.92f, 3.51f}),
                        glm::vec3{0.62f})});
    shadow_casters_.insert(scene.add("Steel sphere"));

    resources.createUniformBuffer<CameraUBO>("camera");
    resources.createUniformBuffer<std::array<Exhibit, ExhibitCapacity>>(
        "exhibits");

    const glm::vec3 lightPosition{2.78f, 5.37f, 2.80f};
    const glm::vec3 lightTarget{2.78f, 0.0f, 2.80f};
    auto lightProjection =
        glm::perspectiveRH_ZO(glm::radians(112.0f), 1.0f, 0.35f, 12.0f);
    lightProjection[1][1] *= -1.0f;
    resources.createUniformBuffer(
        "light",
        LightUBO{lightProjection * glm::lookAt(lightPosition, lightTarget,
                                               glm::vec3{0.0f, 0.0f, -1.0f}),
                 glm::vec4{lightPosition, 1.0f}});
  }

  void addCornell(std::string_view name, std::string_view object,
                  std::string_view material, bool castsShadow) {
    auto &resources = engine().resources();
    const std::string filename(object);
    const auto mesh = "cornell/" + filename;
    resources.loadMesh<SurfaceVBO>(
        mesh, resolve("objects/cornellbox/" + filename + ".obj"));
    resources.createPrefab(mesh, {.name = std::string(name),
                                  .mesh = mesh,
                                  .material = std::string(material)});
    const auto instance = engine().scene().add(mesh);
    if (castsShadow) {
      shadow_casters_.insert(instance);
    }
  }

  void buildGraph() override {
    const auto positionInput = SurfaceVBO::positionInputDesc();
    auto shadowDesc = RasterPassDesc::shadowMap(ShadowPass, ShadowExtent,
                                                DepthFormat, positionInput,
                                                1.2f, 1.75f, VK_CULL_MODE_NONE);
    shadowDesc.uniform(0, 0).uniform(0, 1);
    shadowDesc.pipeline.vertexShader(ShaderModuleDesc::vertexGlslFile(
        resolve("shaders/shadow/shadow.vert")));
    auto &shadow = engine().graph().raster(ShadowPass, shadowDesc);

    auto sceneDesc =
        RasterPassDesc::offscreen("Cornell lighting", HdrFormat, DepthFormat,
                                  SurfaceVBO::vertexInputDesc());
    sceneDesc.target.depthStencil->storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    sceneDesc
        .uniform(0, 0,
                 VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
        .uniform(0, 1,
                 VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
        .texture(0, 2)
        .texture(0, 3)
        .uniform(0, 4, VK_SHADER_STAGE_FRAGMENT_BIT)
        .clearColor(0.0f, 0.0f, 0.0f, 0.0f);
    sceneDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/cornell/cornell.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/cornell/cornell.frag")))
        .noCull();
    auto &lighting = engine().graph().raster("Cornell lighting", sceneDesc);

    lighting.scene(engine().scene());

    auto &resources = engine().resources();
    const auto &cameraUniforms = resources.uniform("camera");
    const auto &lightUniforms = resources.uniform("light");
    const auto &exhibitUniforms = resources.uniform("exhibits");
    const auto &environment = resources.cubemap("environment");
    shadow.uniform(0, 0, lightUniforms).uniform(0, 1, exhibitUniforms);
    lighting.uniform(0, 0, cameraUniforms)
        .uniform(0, 1, exhibitUniforms)
        .texture(0, 3, environment)
        .uniform(0, 4, lightUniforms);

    const auto fullscreenVertex = ShaderModuleDesc::vertexGlslFile(
        resolve("shaders/composite/composite.vert"));

    auto extractDesc = FullscreenPassDesc::postProcess(
        "Bloom extract", HdrFormat, BloomDownsample);
    extractDesc.texture(0, 0);
    extractDesc.pipeline.vertexShader(fullscreenVertex)
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/bloom/extract.frag")));
    auto &extract = engine().graph().fullscreen("Bloom extract", extractDesc);

    auto selectionDesc =
        OverlayPassDesc::wireframe(vulkgraph::pipe::GraphicsPipelineDesc::mesh(
            SelectionOverlay, positionInput.bindings,
            positionInput.attributes));
    selectionDesc.uniform(0, 0).uniform(0, 1);
    selectionDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/selection/selection.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/selection/selection.frag")));
    auto &selection =
        engine().graph().overlay(SelectionOverlay, lighting, selectionDesc);
    selection.dependsOn(extract);
    selection.uniform(0, 0, cameraUniforms).uniform(0, 1, exhibitUniforms);

    auto horizontalDesc = FullscreenPassDesc::postProcess(
        "Bloom horizontal", HdrFormat, BloomDownsample);
    horizontalDesc.texture(0, 0);
    const auto blur =
        ShaderModuleDesc::fragmentGlslFile(resolve("shaders/bloom/blur.frag"));
    auto horizontalShader = blur;
    horizontalShader.glslCompile.macros.emplace_back("HORIZONTAL", "1");
    horizontalDesc.pipeline.vertexShader(fullscreenVertex)
        .fragmentShader(std::move(horizontalShader));
    auto &horizontal =
        engine().graph().fullscreen("Bloom horizontal", horizontalDesc);

    auto verticalDesc = horizontalDesc;
    verticalDesc.pipeline.setName("Bloom vertical").fragmentShader(blur);
    auto &vertical =
        engine().graph().fullscreen("Bloom vertical", verticalDesc);

    auto compositeDesc = FullscreenPassDesc::postProcess(
        "Skybox and tone mapping", VK_FORMAT_R8G8B8A8_SRGB);
    compositeDesc.texture(0, 0).texture(0, 1).texture(0, 2).uniform(0, 3);
    compositeDesc.pipeline.vertexShader(fullscreenVertex)
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/composite/composite.frag")));
    auto &composite =
        engine().graph().fullscreen("Skybox and tone mapping", compositeDesc);
    composite.texture(0, 2, environment).uniform(0, 3, cameraUniforms);

    engine()
        .graph()
        .sample(lighting, shadow, 0, 2, VK_IMAGE_ASPECT_DEPTH_BIT)
        .sample(extract, lighting, 0, 0)
        .sample(horizontal, extract, 0, 0)
        .sample(vertical, horizontal, 0, 0)
        .sample(composite, selection, 0, 0)
        .sample(composite, vertical, 0, 1);
    engine().output(composite);
  }

  void onDraw() override {
    auto &scene = engine().scene();
    const auto frame = engine().executor().frameSlot();
    const auto view = camera().view();
    const auto projection = camera().proj();
    const CameraUBO cameraUniform{
        projection * view,
        glm::inverse(projection * glm::mat4{glm::mat3{view}}),
        glm::vec4{camera().pos(), 1.0f}};
    auto &graph = engine().graph();
    auto &resources = engine().resources();
    resources.uniform("camera")[frame].update(cameraUniform);

    auto &shadow = graph.getPass<RasterPass>(ShadowPass)->get();
    auto &overlay = graph.getPass<OverlayPass>(SelectionOverlay)->get();
    shadow.clear();

    const auto &selection = ui().selection();
    const auto selected = selection.type == vulkgraph::ui::SelectionType::Node
                              ? selection.instance
                              : NodeId{0};
    const auto instances = scene.instances();
    std::array<Exhibit, ExhibitCapacity> exhibits{};
    bool highlighted = false;
    for (uint32_t index = 0; index < instances.size(); ++index) {
      const auto id = instances[index];
      const auto &node = scene.node(id);
      exhibits.at(index) = {node.worldTransform(),
                            node.material()->get().data<ExhibitMaterial>()};
      const auto &mesh = node.mesh();
      if (shadow_casters_.find(id) != shadow_casters_.end()) {
        shadow.mesh(mesh, 1, index);
      }
      if (id == selected) {
        overlay.mesh(mesh, 1, index);
        highlighted = true;
      }
    }
    if (!highlighted) {
      overlay.clear();
    }
    resources.uniform("exhibits")[frame].update(exhibits);
  }

  void configure() override {
    ctx = RenderAppDesc::windowed("skybox", "Cornell Light Gallery");
    ctx.ui.emplace();
    ctx.camera = {
        .movementSpeed = 3.0f,
        .mouseSensitivity = 0.4f,
        .fov = 49.0f,
        .pos = {2.00f, 2.95f, -8.2f},
        .yaw = 85.5f,
        .pitch = -1.6f,
    };
  }

  // state
  std::set<NodeId> shadow_casters_{};
};

VULKGRAPH_APP_RUN(SkyboxApp)
