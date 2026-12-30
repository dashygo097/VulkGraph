#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>
#include <vector>
#include <vulkgraph.hh>
#include <vulkgraph/pipe/descriptors/pool.hh>

using namespace vulkgraph::util;
using namespace vulkgraph::core;
using namespace vulkgraph::res;
using namespace vulkgraph::pipe;
using namespace vulkgraph::scene;
using namespace vulkgraph::exec;

struct CameraUBO {
  alignas(16) glm::mat4 view;
  alignas(16) glm::mat4 proj;
};

struct CubeVBO {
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
  Instance instance;
  instance.update({.name = "rotate_cube", .presentation = true});

  // surface and device
  Surface surface{instance, window};
  Device device{instance, surface};
  device.update({});

  // swapchain and command pool
  Swapchain swapchain{surface, device};
  swapchain.update({.extent = {window.width(), window.height()}});
  CommandPool commandPool{device};
  commandPool.update({.queueRole = CommandQueueRole::Graphics});

  // resource & scene
  ResourceTree resources{device, commandPool};

  Scene scene{resources};

  // cube geometry
  resources.createMesh<CubeVBO>(
      "cube",
      {
          CubeVBO{{-0.5f, -0.5f, -0.5f}, {255, 51, 51, 255}},
          CubeVBO{{0.5f, -0.5f, -0.5f}, {51, 255, 51, 255}},
          CubeVBO{{0.5f, 0.5f, -0.5f}, {51, 51, 255, 255}},
          CubeVBO{{-0.5f, 0.5f, -0.5f}, {255, 255, 51, 255}},
          CubeVBO{{-0.5f, -0.5f, 0.5f}, {255, 51, 255, 255}},
          CubeVBO{{0.5f, -0.5f, 0.5f}, {51, 255, 255, 255}},
          CubeVBO{{0.5f, 0.5f, 0.5f}, {255, 255, 255, 255}},
          CubeVBO{{-0.5f, 0.5f, 0.5f}, {128, 77, 255, 255}},
      },
      {
          0, 2, 1, 0, 3, 2, // back
          4, 5, 6, 4, 6, 7, // front
          0, 4, 7, 0, 7, 3, // left
          1, 2, 6, 1, 6, 5, // right
          0, 1, 5, 0, 5, 4, // bottom
          3, 7, 6, 3, 6, 2, // top
      });

  resources.createPrefab("cube", {.name = "cube", .primitives = {{"cube"}}});
  scene.add("cube");

  // pipeline cache
  PipelineCache pipelineCache{device};
  pipelineCache.create();

  // descriptor pool
  DescriptorPool descriptorPool{device};

  // render graph
  Graph graph;

  auto &sceneUniforms = resources.createUniformBuffer<CameraUBO>("camera");
  auto &modelUniforms =
      resources.createUniformBuffer("cube_model", glm::mat4{1.0f});

  FileSystem fs;
  fs.update({});

  constexpr uint32_t vertexBinding = 0;
  VertexInputDesc vertexInput{};
  vertexInput.binding<CubeVBO>(vertexBinding)
      .attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(CubeVBO, pos),
                 vertexBinding)
      .attribute(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(CubeVBO, color),
                 vertexBinding);
  auto cubeDesc = RasterPassDesc::offscreen(
      "cube", swapchain.extent2D(), VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_D32_SFLOAT, std::move(vertexInput));
  cubeDesc.pipeline
      .vertexShader(
          ShaderModuleDesc::vertexGlslFile(fs.resolve("shaders/cube.vert")))
      .fragmentShader(
          ShaderModuleDesc::fragmentGlslFile(fs.resolve("shaders/cube.frag")))
      .noCull();

  auto &raster =
      graph.addPass<RasterPass>("cube", device, pipelineCache, scene);
  raster.update(cubeDesc);
  raster.bind(0, 0, sceneUniforms).bind(0, 1, modelUniforms);

  auto &output = graph.addPass<PresentPass>("present", device, pipelineCache,
                                            swapchain, raster);
  output.update({});
  graph.create(commandPool.queueFlags());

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
  auto buffers = commandPool.allocate(MAX_FRAMES_IN_FLIGHT);
  std::vector<VkCommandBuffer> handles;
  for (const auto &buffer : buffers) {
    handles.push_back(buffer.buffer());
  }

  descriptorPool.allocate({raster.resource<DescriptorSets>().value(),
                           output.resource<DescriptorSets>().value()},
                          handles);
  uint32_t slot = 0;
  while (!window.shouldClose()) {
    timer.beginFrame();
    inputTracer.beginFrame();
    window.pollEvents();
    inputTracer.update();
    if (window.shouldClose() || inputTracer.wasKeyPressed(key::escape)) {
      break;
    }
    timer.sample();
    camera.track();

    auto &commands = buffers[slot];

    const auto acquired = swapchain.acquire(commands);
    if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
      break;
    }

    const auto placement = glm::translate(glm::mat4{1.0f}, {0.0f, 0.0f, -4.0f});
    sceneUniforms.update(CameraUBO{camera.view(), camera.proj()});
    modelUniforms.update(
        glm::rotate(placement, timer.elapsedTime(), {0.0f, 1.0f, 0.0f}));

    commands.reset();
    commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    graph.record(commands.buffer(), raster);
    graph.record(commands.buffer(), output);
    commands.end();
    const auto presented = swapchain.present(commands);

    timer.endFrame();
    if (presented != VK_SUCCESS) {
      break;
    }
  }

  device.waitIdle();
  return 0;
}
