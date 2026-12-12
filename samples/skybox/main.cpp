#include <vulkgraph.hh>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

struct ExhibitVertex {
  glm::vec3 position;
  glm::vec3 normal;

  [[nodiscard]] static auto vertexImportDesc() -> VertexImportDesc {
    auto input = vulkgraph::pipe::VertexInputDesc{};
    input.binding<ExhibitVertex>(0)
        .attribute(0, VK_FORMAT_R32G32B32_SFLOAT,
                   offsetof(ExhibitVertex, position))
        .attribute(1, VK_FORMAT_R32G32B32_SFLOAT,
                   offsetof(ExhibitVertex, normal));
    return {input,
            {{0, VertexSemantic::Position}, {1, VertexSemantic::Normal}}};
  }
};

struct alignas(16) FrameUniform {
  glm::mat4 viewProjection;
  glm::mat4 skyFromClip;
  glm::mat4 lightViewProjection;
  glm::vec4 eye;
  glm::vec4 lightPosition;
};

struct alignas(16) Material {
  glm::vec4 baseColor;
  glm::vec4 emission;
  float roughness;
  float metallic;
  float tileScale;
};

struct alignas(16) Exhibit {
  glm::mat4 model;
  Material material;
};

enum ExhibitSlot : uint32_t {
  Room,
  RedWall,
  GreenWall,
  Lamp,
  ShortPlinth,
  TallPlinth,
  CopperSphere,
  SteelSphere,
  ExhibitCount,
};

constexpr std::array<std::string_view, CopperSphere> CornellParts{
    "floor", "left", "right", "light", "shortbox", "tallbox"};

constexpr auto HdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr auto DepthFormat = VK_FORMAT_D32_SFLOAT;
constexpr VkExtent2D ShadowExtent{1536, 1536};
constexpr uint32_t BloomDownsample = 4;
constexpr char SelectionOverlay[] = "Mesh selection";

const glm::vec3 KeyLight{2.78f, 5.37f, 2.80f};
const glm::vec3 CopperCenter{1.86f, 2.31f, 1.68f};
const glm::vec3 SteelCenter{3.69f, 3.92f, 3.51f};

static_assert(sizeof(FrameUniform) == 224);
static_assert(sizeof(Material) == 48 && sizeof(Exhibit) == 112);

} // namespace

class SkyboxApp : public RenderApplication {
private:
  void createResources() override {
    engine().scene().createCubemap(
        "environment",
        {resolve("textures/skybox/right.ppm").string(),
         resolve("textures/skybox/left.ppm").string(),
         resolve("textures/skybox/top.ppm").string(),
         resolve("textures/skybox/bottom.ppm").string(),
         resolve("textures/skybox/front.ppm").string(),
         resolve("textures/skybox/back.ppm").string()},
        VK_FORMAT_R8G8B8A8_SRGB);

    for (const auto part : CornellParts) {
      const std::string name{part};
      engine().scene().loadMesh<ExhibitVertex>(
          name, resolve("objects/cornellbox/" + name + ".obj"));
    }
    createSphere();

    const std::array<Exhibit, ExhibitCount> exhibits{{
        {glm::mat4{1.0f}, {{0.60f, 0.64f, 0.70f, 1.0f}, {}, 0.54f, 0.0f, 1.5f}},
        {glm::mat4{1.0f},
         {{0.53f, 0.055f, 0.037f, 1.0f}, {}, 0.65f, 0.0f, 0.0f}},
        {glm::mat4{1.0f},
         {{0.037f, 0.37f, 0.22f, 1.0f}, {}, 0.65f, 0.0f, 0.0f}},
        {glm::mat4{1.0f},
         {{1.0f, 0.91f, 0.72f, 1.0f},
          {7.0f, 5.4f, 3.3f, 0.0f},
          0.75f,
          0.0f,
          0.0f}},
        {glm::mat4{1.0f},
         {{0.26f, 0.18f, 0.13f, 1.0f}, {}, 0.42f, 0.18f, 0.0f}},
        {glm::mat4{1.0f},
         {{0.12f, 0.17f, 0.22f, 1.0f}, {}, 0.38f, 0.18f, 0.0f}},
        {glm::scale(glm::translate(glm::mat4{1.0f}, CopperCenter),
                    glm::vec3{0.66f}),
         {{0.95f, 0.46f, 0.20f, 1.0f}, {}, 0.32f, 1.0f, 0.0f}},
        {glm::scale(glm::translate(glm::mat4{1.0f}, SteelCenter),
                    glm::vec3{0.62f}),
         {{0.70f, 0.84f, 0.95f, 1.0f}, {}, 0.14f, 1.0f, 0.0f}},
    }};

    engine().scene().createUniformBuffer("frame", FrameUniform{});
    engine().scene().createUniformBuffer("exhibits", exhibits);

    auto lightProjection =
        glm::perspectiveRH_ZO(glm::radians(112.0f), 1.0f, 0.35f, 12.0f);
    lightProjection[1][1] *= -1.0f;
    light_view_projection_ =
        lightProjection * glm::lookAt(KeyLight, glm::vec3{2.78f, 0.0f, 2.80f},
                                      glm::vec3{0.0f, 0.0f, -1.0f});
  }

  void createSphere() {
    constexpr uint16_t Segments = 48;
    constexpr uint16_t Bands = 24;

    std::vector<ExhibitVertex> vertices;
    std::vector<uint16_t> indices;
    vertices.reserve((Bands + 1) * (Segments + 1));
    indices.reserve(Bands * Segments * 6);
    for (uint16_t band = 0; band <= Bands; ++band) {
      const float latitude = glm::pi<float>() * band / Bands;
      const float radius = std::sin(latitude);
      const float height = std::cos(latitude);
      for (uint16_t segment = 0; segment <= Segments; ++segment) {
        const float longitude = glm::two_pi<float>() * segment / Segments;
        const glm::vec3 normal{radius * std::cos(longitude), height,
                               radius * std::sin(longitude)};
        vertices.push_back({normal, normal});

        if (band < Bands && segment < Segments) {
          const auto a = static_cast<uint16_t>(band * (Segments + 1) + segment);
          const auto b = static_cast<uint16_t>(a + Segments + 1);
          const auto c = static_cast<uint16_t>(b + 1);
          const auto d = static_cast<uint16_t>(a + 1);
          indices.insert(indices.end(), {a, b, d, d, b, c});
        }
      }
    }
    engine().scene().createMesh<ExhibitVertex>("sphere", vertices, indices);
  }

  void buildGraph() override {
    vulkgraph::pipe::VertexInputDesc shadowInput{};
    shadowInput.binding<ExhibitVertex>(0).attribute(
        0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ExhibitVertex, position));
    auto shadowDesc =
        RasterPassDesc::shadowMap("Shadow depth", ShadowExtent, DepthFormat,
                                  shadowInput, 1.2f, 1.75f, VK_CULL_MODE_NONE);
    shadowDesc.uniform(0, 0).uniform(0, 1);
    shadowDesc.pipeline.vertexShader(ShaderModuleDesc::vertexGlslFile(
        resolve("shaders/shadow/shadow.vert")));
    auto &shadow = engine().graph().raster("Shadow depth", shadowDesc);
    shadow
        .mesh(engine().scene().mesh(CornellParts[ShortPlinth]), 1, ShortPlinth)
        .mesh(engine().scene().mesh(CornellParts[TallPlinth]), 1, TallPlinth)
        .mesh(engine().scene().mesh("sphere"), 2, CopperSphere);

    auto sceneDesc =
        RasterPassDesc::offscreen("Cornell lighting", HdrFormat, DepthFormat,
                                  ExhibitVertex::vertexImportDesc().input);
    sceneDesc.target.depthStencil->storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    sceneDesc
        .uniform(0, 0,
                 VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
        .uniform(0, 1,
                 VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
        .texture(0, 2)
        .texture(0, 3)
        .clearColor(0.0f, 0.0f, 0.0f, 0.0f);
    sceneDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/cornell/cornell.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/cornell/cornell.frag")))
        .noCull();
    auto &lighting = engine().graph().raster("Cornell lighting", sceneDesc);
    for (uint32_t index = Room; index < CornellParts.size(); ++index) {
      lighting.mesh(engine().scene().mesh(CornellParts[index]), 1, index);
    }
    lighting.mesh(engine().scene().mesh("sphere"), 2, CopperSphere);

    const auto &frameUniforms = engine().scene().uniformBuffer("frame");
    const auto &objectUniforms = engine().scene().uniformBuffer("exhibits");
    const auto &environment = engine().scene().cubemap("environment");
    for (uint32_t frame = 0; frame < engine().executor().framesInFlight();
         ++frame) {
      shadow.descriptorSets(frame)[0]
          .uniform(0, frameUniforms[frame])
          .uniform(1, objectUniforms[frame]);
      lighting.descriptorSets(frame)[0]
          .uniform(0, frameUniforms[frame])
          .uniform(1, objectUniforms[frame])
          .texture(3, environment);
    }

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
            SelectionOverlay, shadowInput));
    selectionDesc.uniform(0, 0).uniform(0, 1);
    selectionDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/selection/selection.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/selection/selection.frag")));
    auto &selection =
        engine().graph().overlay(SelectionOverlay, lighting, selectionDesc);
    selection.dependsOn(extract);
    for (uint32_t frame = 0; frame < engine().executor().framesInFlight();
         ++frame) {
      selection.descriptorSets(frame)[0]
          .uniform(0, frameUniforms[frame])
          .uniform(1, objectUniforms[frame]);
    }
    highlighted_mesh_.clear();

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
    for (uint32_t frame = 0; frame < engine().executor().framesInFlight();
         ++frame) {
      composite.descriptorSets(frame)[0]
          .texture(2, environment)
          .uniform(3, frameUniforms[frame]);
    }

    engine()
        .graph()
        .sample(lighting, shadow, 0, 2, VK_IMAGE_ASPECT_DEPTH_BIT)
        .sample(extract, lighting, 0, 0)
        .sample(horizontal, extract, 0, 0)
        .sample(vertical, horizontal, 0, 0)
        .sample(composite, selection, 0, 0)
        .sample(composite, vertical, 0, 1);
    present(composite);
  }

  void onDraw() override {
    const auto &viewport = ui().viewport();
    camera().aspect(viewport.height > 0.0f ? viewport.width / viewport.height
                                           : window().ratio());
    const auto frame = engine().executor().frameSlot();
    const auto view = camera().view();
    const auto projection = camera().proj();
    const FrameUniform cameraUniform{
        projection * view,
        glm::inverse(projection * glm::mat4{glm::mat3{view}}),
        light_view_projection_, glm::vec4{camera().pos(), 1.0f},
        glm::vec4{KeyLight, 1.0f}};
    engine().scene().uniformBuffer("frame")[frame].update(cameraUniform);

    const auto &scene = engine().scene();
    const auto &selected = scene.selectedMeshName();
    if (selected != highlighted_mesh_) {
      auto &overlay =
          engine().graph().getPass<OverlayPass>(SelectionOverlay)->get();
      if (selected == "sphere") {
        overlay.mesh(scene.mesh(selected), 2, CopperSphere);
      } else if (const auto part = std::find(CornellParts.begin(),
                                             CornellParts.end(), selected);
                 part != CornellParts.end()) {
        overlay.mesh(scene.mesh(selected), 1,
                     static_cast<uint32_t>(part - CornellParts.begin()));
      } else {
        overlay.clearMesh();
      }
      highlighted_mesh_ = selected;
    }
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
  glm::mat4 light_view_projection_{1.0f};
  std::string highlighted_mesh_{};
};

VULKGRAPH_APP_RUN(SkyboxApp)
