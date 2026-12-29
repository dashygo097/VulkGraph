#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>
#include <vulkgraph.hh>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

constexpr std::size_t MaxInstances = 16;

struct alignas(16) InstanceUBO {
  glm::mat4 model{1.0f};
  glm::vec4 baseColor{1.0f};
  glm::vec4 emissive{0.0f};
  glm::vec2 metallicRoughness{0.0f, 1.0f};
};

struct alignas(16) SceneUBO {
  glm::mat4 viewProjection{1.0f};
  glm::vec4 eyePosition{0.0f};
  std::array<InstanceUBO, MaxInstances> instances{};
};

struct alignas(16) LightUBO {
  glm::mat4 viewProjection;
  glm::vec4 direction;
};

} // namespace

class GltfSceneApp final : public RenderApplication {
private:
  void configure() override {
    ctx = RenderAppDesc::windowed("gltf_scene", "glTF Sculpture");
    ctx.ui.emplace();
    ctx.camera = {
        .movementSpeed = 3.0f,
        .mouseSensitivity = 0.5f,
        .pos = {2.4f, 1.6f, 5.2f},
        .yaw = -115.0f,
        .pitch = -15.0f,
    };
  }

  void createResources() override {
    auto &resources = engine().resources();
    resources.loadGltf<SurfaceVBO>("sculpture", resolve("sculpture.gltf"));
    engine().scene().add("sculpture");
    resources.createUniformBuffer<SceneUBO>("scene");

    const auto direction = glm::normalize(glm::vec3{-0.9f, 1.8f, 1.1f});
    const glm::vec3 center{0.0f, -0.35f, 0.0f};
    auto projection = glm::orthoRH_ZO(-4.0f, 4.0f, -4.0f, 4.0f, 0.1f, 16.0f);
    projection[1][1] *= -1.0f;
    const auto view = glm::lookAtRH(center + direction * 7.0f, center,
                                    glm::vec3{0.0f, 1.0f, 0.0f});
    resources.createUniformBuffer(
        "key_light", LightUBO{projection * view, glm::vec4{direction, 0.0f}});
  }

  void buildGraph() override {
    auto &graph = engine().graph();
    auto &device = engine().device();
    auto &cache = engine().pipelineCache();
    auto &scene = engine().scene();
    auto &executor = engine().executor();
    const auto &sceneUniforms = engine().resources().uniform("scene");
    const auto &lightUniforms = engine().resources().uniform("key_light");

    const auto vertex =
        ShaderModuleDesc::vertexGlslFile(resolve("shaders/scene.vert"));
    auto shadowVertex = vertex;
    shadowVertex.glslCompile.macros.emplace_back("SHADOW_PASS", "1");

    auto shadowDesc = RasterPassDesc::shadowMap(
        "Key light shadows", VkExtent2D{2048, 2048}, VK_FORMAT_D32_SFLOAT,
        SurfaceVBO::positionInputDesc(), 0.9f, 1.6f, VK_CULL_MODE_NONE);
    shadowDesc.pipeline.vertexShader(std::move(shadowVertex));

    auto &shadow =
        graph.addPass<RasterPass>("Shadows", device, cache, scene, executor);
    shadow.update(shadowDesc);
    shadow.bind(0, 0, sceneUniforms).bind(0, 1, lightUniforms);

    auto desc = RasterPassDesc::offscreen("glTF scene", VK_FORMAT_R8G8B8A8_SRGB,
                                          VK_FORMAT_D32_SFLOAT,
                                          SurfaceVBO::vertexInputDesc());
    desc.target = desc.target.resolve(engine().swapchain().extent2D());
    desc.clearColor(0.023f, 0.032f, 0.05f, 1.0f);
    desc.pipeline.vertexShader(vertex)
        .fragmentShader(
            ShaderModuleDesc::fragmentGlslFile(resolve("shaders/scene.frag")))
        .noCull();

    auto &raster =
        graph.addPass<RasterPass>("glTF scene", device, cache, scene, executor);
    raster.update(desc);
    raster.bind(0, 0, sceneUniforms).bind(0, 1, lightUniforms);
    graph.sample(raster, shadow, 0, 2, VK_IMAGE_ASPECT_DEPTH_BIT);
    engine().present(raster);
  }

  void onDraw() override {
    SceneUBO uniform{camera().proj() * camera().view(),
                     glm::vec4{camera().pos(), 1.0f}};
    const auto &scene = engine().scene();
    std::size_t slot = 0;
    for (const auto id : scene.instances()) {
      const auto &node = scene.node(id);
      const auto &material =
          node.primitives().front().material.value().get().data<PbrMaterial>();
      uniform.instances.at(slot++) = {node.worldTransform(),
                                      material.baseColor,
                                      glm::vec4{material.emissive, 0.0f},
                                      {material.metallic, material.roughness}};
    }
    const auto frame = engine().executor().frameSlot();
    engine().resources().uniform("scene")[frame].update(uniform);
  }
};

VULKGRAPH_APP_RUN(GltfSceneApp)
