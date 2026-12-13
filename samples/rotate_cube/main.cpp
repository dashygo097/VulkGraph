#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>
#include <vector>
#include <vulkgraph.hh>

using namespace vulkgraph::util;
using namespace vulkgraph::core;
using namespace vulkgraph::exec;
using namespace vulkgraph::res;
using namespace vulkgraph::pipe;
using namespace vulkgraph::scene;

struct Uniform3DObject {
  alignas(16) glm::mat4 model;
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 proj;
};

struct CubeVertex {
  glm::vec3 pos{};
  std::array<uint8_t, 4> color{};
};

constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

auto main(int, char **) -> int {
  vulkgraph::Logger::init(spdlog::level::trace);

  // window
  Window window;
  window.update({.title = "rotate_cube",
                 .width = 600,
                 .height = 480,
                 .resizable = false});

  // instance
  InstanceDesc instDesc{};
  instDesc.name = "rotate_cube";
  instDesc.version = VK_MAKE_VERSION(1, 0, 0);
  instDesc.presentation = true;

  Instance instance;
  instance.update(instDesc);

  // surface
  Surface surface{instance, window};

  // device
  DeviceDesc deviceDesc{};

  Device device{instance, surface};
  device.update(deviceDesc);

  // swapchain
  SwapchainDesc swapchainDesc{};
  swapchainDesc.extent = {window.width(), window.height()};

  Swapchain swapchain{surface, device};
  swapchain.update(swapchainDesc);

  // command pool
  CommandPoolDesc commandPoolDesc{};
  commandPoolDesc.queueRole = CommandQueueRole::Graphics;

  CommandPool commandPool{device};
  commandPool.update(commandPoolDesc);

  // cube geometry
  Mesh<CubeVertex> cube{device, commandPool};
  cube.load(
      {
          CubeVertex{{-0.5f, -0.5f, -0.5f}, {255, 51, 51, 255}},
          CubeVertex{{0.5f, -0.5f, -0.5f}, {51, 255, 51, 255}},
          CubeVertex{{0.5f, 0.5f, -0.5f}, {51, 51, 255, 255}},
          CubeVertex{{-0.5f, 0.5f, -0.5f}, {255, 255, 51, 255}},
          CubeVertex{{-0.5f, -0.5f, 0.5f}, {255, 51, 255, 255}},
          CubeVertex{{0.5f, -0.5f, 0.5f}, {51, 255, 255, 255}},
          CubeVertex{{0.5f, 0.5f, 0.5f}, {255, 255, 255, 255}},
          CubeVertex{{-0.5f, 0.5f, 0.5f}, {128, 77, 255, 255}},
      },
      {
          0, 2, 1, 0, 3, 2, // back
          4, 5, 6, 4, 6, 7, // front
          0, 4, 7, 0, 7, 3, // left
          1, 2, 6, 1, 6, 5, // right
          0, 1, 5, 0, 5, 4, // bottom
          3, 7, 6, 3, 6, 2, // top
      });

  std::vector<UniformBuffer> uniforms;
  uniforms.reserve(MAX_FRAMES_IN_FLIGHT);
  for (uint32_t frame = 0; frame < MAX_FRAMES_IN_FLIGHT; ++frame) {
    uniforms.emplace_back(device, sizeof(Uniform3DObject));
  }

  // render graph
  Executor executor{device, commandPool, MAX_FRAMES_IN_FLIGHT};
  Presentation presentation{executor, swapchain};
  Graph graph{executor};

  constexpr uint32_t uniformBinding = 0;
  const auto shaders = executableDir() / "assets" / "shaders";
  constexpr uint32_t vertexBinding = 0;
  VertexInputDesc vertexInput{};
  vertexInput.binding<CubeVertex>(vertexBinding)
      .attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(CubeVertex, pos),
                 vertexBinding)
      .attribute(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(CubeVertex, color),
                 vertexBinding);
  auto cubeDesc = RasterPassDesc::offscreen(
      "cube", swapchain.extent2D(), VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_D32_SFLOAT, std::move(vertexInput));
  cubeDesc.uniform(0, uniformBinding);
  cubeDesc.pipeline
      .vertexShader(ShaderModuleDesc::vertexGlslFile(shaders / "cube.vert"))
      .fragmentShader(ShaderModuleDesc::fragmentGlslFile(shaders / "cube.frag"))
      .noCull();

  auto &raster = graph.raster("cube", cubeDesc);
  raster.mesh(cube);
  raster.uniform(0, uniformBinding, uniforms);

  auto &output = graph.present("present", {}, presentation);
  graph.sample(output, raster, 0, 0);
  graph.create();

  // input tracer / timer / camera
  InputTracer inputTracer{&window.nativeWindow()};
  inputTracer.installCallbacks();

  Timer timer{};

  CameraDesc cameraDesc{};
  cameraDesc.movementSpeed = 5.0f;
  cameraDesc.mouseSensitivity = 0.5f;
  cameraDesc.aspectRatio =
      static_cast<float>(swapchain.width()) / swapchain.height();

  Camera camera{timer, inputTracer};
  camera.update(cameraDesc);

  // main loop
  while (!window.shouldClose()) {
    timer.beginFrame();
    inputTracer.beginFrame();
    window.pollEvents();
    inputTracer.update();
    if (window.shouldClose() || inputTracer.wasKeyPressed(key::escape)) {
      break;
    }
    timer.update();
    camera.track();

    const auto acquired = presentation.acquire();
    if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
      break;
    }
    const auto frameSlot = executor.frameSlot();

    Uniform3DObject ubo{};
    ubo.model = glm::translate(glm::mat4{1.0f}, {0.0f, 0.0f, -4.0f});
    ubo.model = glm::rotate(ubo.model, timer.elapsedTime(),
                            glm::vec3{0.0f, 1.0f, 0.0f});
    ubo.view = camera.view();
    ubo.proj = camera.proj();
    uniforms[frameSlot].update(ubo);

    graph.record();

    const auto presented = presentation.present();

    timer.endFrame();
    if (presented != VK_SUCCESS) {
      break;
    }
  }

  device.waitIdle();
  return 0;
}
