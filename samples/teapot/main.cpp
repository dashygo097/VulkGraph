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
    auto &resources = engine().resources();
    resources.loadMesh<TexturedSurfaceVBO>(
        "teapot", resolve("objects/teapot/teapot.obj"));
    resources.loadTexture("teapot", resolve("objects/teapot/default.png"));

    const auto placement =
        glm::translate(glm::mat4{1.0f}, {0.0f, -1.4f, -7.0f});
    resources.createPrefab("teapot",
                           {.name = "teapot",
                            .model = glm::scale(placement, glm::vec3{0.04f}),
                            .primitives = {{"teapot"}}});

    teapot_ = engine().scene().add("teapot");
    resources.createUniformBuffer<CameraUBO>("camera");
    resources.createUniformBuffer(
        "teapot_model", engine().scene().node(teapot_).worldTransform());
  }

  void buildGraph() override {
    auto desc = RasterPassDesc::offscreen(
        "teapot-local", VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT,
        TexturedSurfaceVBO::vertexInputDesc());
    desc.target = desc.target.resolve(engine().swapchain().extent2D());
    desc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/teapot/teapot.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/teapot/teapot.frag")))
        .noCull();

    auto &graph = engine().graph();
    auto &raster = graph.addPass<RasterPass>(
        "raster", engine().device(), engine().pipelineCache(), engine().scene(),
        engine().executor());
    raster.update(desc);
    auto &resources = engine().resources();
    raster.bind(0, 0, resources.uniform("camera"))
        .bind(0, 1, resources.uniform("teapot_model"))
        .bind(1, 0, resources.texture("teapot"));

    auto postDesc = FullscreenPassDesc::postProcess("postprocess",
                                                    VK_FORMAT_R8G8B8A8_UNORM);
    postDesc.target = postDesc.target.resolve(engine().swapchain().extent2D());
    postDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/postprocess/postprocess.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/postprocess/postprocess.frag")));

    auto &post = graph.addPass<FullscreenPass>(
        "postprocess", engine().executor(), engine().device(),
        engine().pipelineCache());

    post.update(postDesc);
    graph.sample(post, raster, 1, 0);
    engine().present(post);
  }

  void onDraw() override {
    const uint32_t frameIndex = engine().executor().frameSlot();

    const CameraUBO uniform{camera().view(), camera().proj()};
    auto &resources = engine().resources();
    resources.uniform("camera")[frameIndex].update(uniform);
    const auto &scene = engine().scene();
    if (scene.contains(teapot_)) {
      resources.uniform("teapot_model")[frameIndex].update(
          scene.node(teapot_).worldTransform());
    }
  }

  void configure() override {
    ctx = RenderAppDesc::windowed("teapot", "Teapot");
    ctx.ui.emplace();
    ctx.camera = {
        .movementSpeed = 5.0f,
        .mouseSensitivity = 0.5f,
    };
  }

  NodeId teapot_{};
};

VULKGRAPH_APP_RUN(TeapotApp)
