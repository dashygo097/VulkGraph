#include <cstddef>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vulkan/vulkan.h>
#include <vulkgraph.hh>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

struct CameraUBO {
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 proj;
};

} // namespace

class TeapotApp : public RenderApplication {
private:
  void createResources() override {
    auto &scene = engine().scene();
    auto &teapot = scene.loadMesh<TexturedSurfaceVBO>(
        "teapot", resolve("objects/teapot/teapot.obj"));
    const auto placement =
        glm::translate(glm::mat4{1.0f}, {0.0f, -1.4f, -7.0f});
    teapot.transform().matrix(glm::scale(placement, glm::vec3{0.04f}));
    scene.loadTexture("teapot_texture", resolve("objects/teapot/default.png"));
    scene.createUniformBuffer("scene", CameraUBO{});
    scene.createUniformBuffer("teapot_model", teapot.transform().matrix());
  }

  void buildGraph() override {
    auto desc = RasterPassDesc::offscreen(
        "teapot-local", VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT,
        TexturedSurfaceVBO::vertexInputDesc());
    desc.uniform(0, 0, VK_SHADER_STAGE_VERTEX_BIT)
        .uniform(0, 1, VK_SHADER_STAGE_VERTEX_BIT)
        .texture(1, 0, VK_SHADER_STAGE_FRAGMENT_BIT)
        .clearColor(0.0f, 0.0f, 0.0f, 1.0f)
        .clearDepth();
    desc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/teapot/teapot.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/teapot/teapot.frag")))
        .noCull();

    auto &scene = engine().scene();
    auto &graph = engine().graph();
    auto &raster = graph.raster("raster", desc);
    raster.mesh(scene.mesh("teapot"));
    raster.uniform(0, 0, scene.uniformBuffer("scene"))
        .uniform(0, 1, scene.uniformBuffer("teapot_model"))
        .texture(1, 0, scene.texture("teapot_texture"));

    auto postDesc = FullscreenPassDesc::postProcess("postprocess",
                                                    VK_FORMAT_R8G8B8A8_UNORM);
    postDesc.texture(1, 0);
    postDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/postprocess/postprocess.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/postprocess/postprocess.frag")));

    auto &post = graph.fullscreen("postprocess", postDesc);
    graph.sample(post, raster, 1, 0);
    engine().output(post);
  }

  void onDraw() override {
    const uint32_t frameIndex = engine().executor().frameSlot();

    auto &scene = engine().scene();
    const CameraUBO uniform{camera().view(), camera().proj()};
    scene.uniformBuffer("scene")[frameIndex].update(uniform);
    scene.uniformBuffer("teapot_model")[frameIndex].update(
        scene.mesh("teapot").transform().matrix());
  }

  void configure() override {
    ctx = RenderAppDesc::windowed("teapot", "Teapot");
    ctx.ui.emplace();
    ctx.camera = {
        .movementSpeed = 5.0f,
        .mouseSensitivity = 0.5f,
    };
  }
};

VULKGRAPH_APP_RUN(TeapotApp)
