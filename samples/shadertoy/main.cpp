#include <cstdint>
#include <ctime>
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <string_view>
#include <vector>
#include <vulkan/vulkan.h>
#include <vulkgraph.hh>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::scene;

namespace {

struct ShaderToyUBO {
  alignas(16) glm::vec3 iResolution;
  alignas(4) float iTime;
  alignas(4) float iTimeDelta;
  alignas(4) float iFrameRate;
  alignas(4) int iFrame;
  alignas(16) glm::vec4 iMouse;
  alignas(16) glm::vec4 iDate;
  alignas(16) glm::vec4 iChannelTime;
  alignas(16) glm::vec4 iChannelResolution[4];
};

} // namespace

class ShaderToyApp : public RenderApplication {
private:
  uint64_t shadertoy_pipeline_revision_{0};
  uint64_t shadertoy_frame_offset_{0};
  float shadertoy_time_offset_{0.0f};
  std::vector<std::reference_wrapper<GraphicsPipelineCapability>>
      shader_pipelines_{};

  [[nodiscard]] auto shadertoyMouse() const -> glm::vec4 {
    const auto &editor = ui();
    const auto viewport = editor.viewport();
    if (viewport.width <= 0.0f || viewport.height <= 0.0f ||
        (editor.layoutMode() != vulkgraph::ui::LayoutMode::FullScreen &&
         !editor.viewportFocused())) {
      return glm::vec4{0.0f};
    }

    const auto cursor = inputTracer().cursorPosition();
    const auto extent = engine().swapchain().extent2D();
    const float localX = static_cast<float>(cursor.x) - viewport.x;
    const float localY = static_cast<float>(cursor.y) - viewport.y;
    const float x = localX * static_cast<float>(extent.width) / viewport.width;
    const float y = (viewport.height - localY) *
                    static_cast<float>(extent.height) / viewport.height;
    const bool mouseDown =
        inputTracer().isMouseButtonDown(vulkgraph::util::mouseButton::left);
    return {x, y, mouseDown ? x : 0.0f, mouseDown ? y : 0.0f};
  }

  [[nodiscard]] auto fullscreenDesc(const std::string &name,
                                    const std::string &fragmentShader)
      -> FullscreenPassDesc {
    auto desc =
        FullscreenPassDesc::postProcess(name, VK_FORMAT_R16G16B16A16_SFLOAT);
    desc.target = desc.target.resolve(engine().swapchain().extent2D());
    auto fragment = ShaderModuleDesc::fragmentGlslFile(
        resolve("shaders/shadertoy/" + fragmentShader));
    fragment.glslCompile.optimization = shaderc_optimization_level_zero;
    desc.pipeline
        .vertexShader(ShaderModuleDesc::vertexGlslFile(
            resolve("shaders/shadertoy/shadertoy.vert")))
        .fragmentShader(std::move(fragment));
    return desc;
  }

  [[nodiscard]] auto shadertoyPipelineRevision() -> uint64_t {
    uint64_t hash = 1469598103934665603ULL;

    for (const auto &capability : shader_pipelines_) {
      auto pipeline = capability.get().pipeline();
      if (!pipeline) {
        continue;
      }

      hash ^= pipeline->get().revision() + 0x9E3779B97F4A7C15ULL +
              (hash << 6U) + (hash >> 2U);
    }

    return hash;
  }

  void createResources() override {
    engine().resources().createUniformBuffer<ShaderToyUBO>("shadertoy");
  }

  void buildGraph() override {
    shader_pipelines_.clear();
    auto &graph = engine().graph();
    auto &executor = engine().executor();
    const auto &device = engine().device();
    auto &pipelineCache = engine().pipelineCache();

    auto &bufferA = graph.addPass<FullscreenPass>("buffer.a", executor, device,
                                                  pipelineCache);
    bufferA.update(fullscreenDesc("shadertoy.buffer.a", "buffer_a.frag"));
    auto &bufferB = graph.addPass<FullscreenPass>("buffer.b", executor, device,
                                                  pipelineCache);
    bufferB.update(fullscreenDesc("shadertoy.buffer.b", "buffer_b.frag"));
    auto &bufferC = graph.addPass<FullscreenPass>("buffer.c", executor, device,
                                                  pipelineCache);
    bufferC.update(fullscreenDesc("shadertoy.buffer.c", "buffer_c.frag"));
    auto &bufferD = graph.addPass<FullscreenPass>("buffer.d", executor, device,
                                                  pipelineCache);
    bufferD.update(fullscreenDesc("shadertoy.buffer.d", "buffer_d.frag"));

    auto &imagePass =
        graph.addPass<FullscreenPass>("image", executor, device, pipelineCache);
    imagePass.update(fullscreenDesc("shadertoy.image", "image.frag"));

    graph.sample(bufferB, bufferA, 0, 1)
        .sample(bufferC, bufferA, 0, 1)
        .sample(bufferC, bufferB, 0, 2)
        .sample(bufferD, bufferA, 0, 1)
        .sample(bufferD, bufferB, 0, 2)
        .sample(bufferD, bufferC, 0, 3)
        .sample(imagePass, bufferA, 0, 1)
        .sample(imagePass, bufferB, 0, 2)
        .sample(imagePass, bufferC, 0, 3)
        .sample(imagePass, bufferD, 0, 4);

    const auto &uniforms = engine().resources().uniform("shadertoy");
    for (auto entry : {std::ref(bufferA), std::ref(bufferB), std::ref(bufferC),
                       std::ref(bufferD), std::ref(imagePass)}) {
      auto &pass = entry.get();
      pass.bind(0, 0, uniforms);
      shader_pipelines_.emplace_back(pass);
    }
    engine().present(imagePass);
  }

  void onDraw() override {
    const uint64_t revision = shadertoyPipelineRevision();
    if (revision != shadertoy_pipeline_revision_) {
      shadertoy_pipeline_revision_ = revision;
      shadertoy_frame_offset_ = timer().frameCount();
      shadertoy_time_offset_ = timer().elapsedTime();
    }

    std::time_t t = std::time(nullptr);
    std::tm *now = std::localtime(&t);
    const uint64_t frameCount = timer().frameCount();
    const uint64_t shadertoyFrame = frameCount >= shadertoy_frame_offset_
                                        ? frameCount - shadertoy_frame_offset_
                                        : 0;
    const float shadertoyTime = timer().elapsedTime() - shadertoy_time_offset_;

    const auto extent = engine().swapchain().extent2D();
    const auto width = static_cast<float>(extent.width);
    const auto height = static_cast<float>(extent.height);
    ShaderToyUBO ubo{};
    ubo.iResolution = glm::vec3(width, height, width / height);
    ubo.iTime = shadertoyTime;
    ubo.iTimeDelta = timer().deltaTime();
    ubo.iFrameRate = timer().fps();
    ubo.iFrame = static_cast<int>(shadertoyFrame);
    ubo.iMouse = shadertoyMouse();
    ubo.iDate = glm::vec4(static_cast<float>(now->tm_year + 1900),
                          static_cast<float>(now->tm_mon),
                          static_cast<float>(now->tm_mday),
                          static_cast<float>(now->tm_hour * 3600 +
                                             now->tm_min * 60 + now->tm_sec));
    ubo.iChannelTime = glm::vec4(shadertoyTime);

    const glm::vec4 channelResolution{
        width,
        height,
        1.0f,
        0.0f,
    };
    for (auto &resolution : ubo.iChannelResolution) {
      resolution = channelResolution;
    }

    auto &uniforms = engine().resources().uniform("shadertoy");
    uniforms[engine().executor().frameSlot()].update(ubo);
  }

  void configure() override {
    ctx = RenderAppDesc::windowed("shadertoy", "ShaderToy Viewer");
    ctx.camera = {
        .locked = true,
    };

    ctx.ui.emplace().viewportFlipY = true;
  }
};

VULKGRAPH_APP_RUN(ShaderToyApp)
