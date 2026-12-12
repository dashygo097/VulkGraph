#include <cstddef>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vulkan/vulkan.h>
#include <vulkgraph.hh>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

struct Uniform3DObject {
  alignas(16) glm::mat4 model;
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 proj;
};

} // namespace

class TeapotApp : public RenderApplication {
private:
  void createResources() override {
    engine().scene().loadMesh<VertexNormalTexture3D>(
        "teapot", resolve("objects/teapot/teapot.obj"));
    engine().scene().loadTexture("teapot_texture",
                                 resolve("objects/teapot/default.png"));
    engine().scene().createUniformBuffer<Uniform3DObject>("default", {});
  }

  void buildGraph() override {
    auto desc = RasterPassDesc::offscreen(
        "teapot-local", VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT,
        VertexNormalTexture3D::vertexInputDesc());
    desc.uniform(0, 0, VK_SHADER_STAGE_VERTEX_BIT)
        .texture(1, 0, VK_SHADER_STAGE_FRAGMENT_BIT)
        .clearColor(0.0f, 0.0f, 0.0f, 1.0f)
        .clearDepth();
    desc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/teapot/teapot.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/teapot/teapot.frag")))
        .noCull();

    auto &rasterPass = engine().graph().raster("raster", desc);
    rasterPass.mesh(engine().scene().mesh("teapot"));

    const auto &rasterUniforms = engine().scene().uniformBuffer("default");
    for (uint32_t frame = 0; frame < engine().executor().framesInFlight();
         ++frame) {
      auto &sets = rasterPass.descriptorSets(frame);
      sets[0].uniform(0, rasterUniforms[frame]);
      sets[1].texture(0, engine().scene().texture("teapot_texture"));
    }

    auto postDesc = FullscreenPassDesc::postProcess("postprocess",
                                                    VK_FORMAT_R8G8B8A8_UNORM);
    postDesc.texture(1, 0);
    postDesc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/postprocess/postprocess.vert")))
        .fragmentShader(ShaderModuleDesc::fragmentGlslFile(
            resolve("shaders/postprocess/postprocess.frag")));

    auto &postProcessPass =
        engine().graph().fullscreen("postprocess", postDesc);
    engine().graph().sample(postProcessPass, rasterPass, 1, 0);
    present(postProcessPass);
  }

  void onDraw() override {
    const uint32_t frameIndex = engine().executor().frameSlot();
    const auto &viewport = ui().viewport();
    camera().aspect(ui().layoutMode() == vulkgraph::ui::LayoutMode::Standard &&
                            viewport.height > 0.0f
                        ? viewport.width / viewport.height
                        : window().ratio());

    Uniform3DObject ubo{};
    ubo.model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.4f, -7.0f));
    ubo.model = glm::scale(ubo.model, glm::vec3(0.04f));
    ubo.view = camera().view();
    ubo.proj = camera().proj();

    engine().scene().uniformBuffer("default")[frameIndex].update(ubo);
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
