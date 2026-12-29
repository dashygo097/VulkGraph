#include "vulkgraph/exec/apps/render.hh"
#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/scene/geometry/vbos.hh"
#include <android/log.h>
#include <android/native_activity.h>
#include <atomic>
#include <exception>
#include <filesystem>
#include <memory>
#include <thread>
#include <utility>

namespace {

using vulkgraph::exec::RasterPass;
using vulkgraph::exec::RasterPassDesc;
using vulkgraph::res::ShaderModuleDesc;
using vulkgraph::scene::CanvasVBO;

constexpr auto vertexShader = R"glsl(#version 450
layout(location = 0) in vec2 position;
layout(location = 1) in vec3 color;
layout(location = 0) out vec3 vertexColor;

void main() {
    gl_Position = vec4(position, 0.0, 1.0);
    vertexColor = color;
}
)glsl";

constexpr auto fragmentShader = R"glsl(#version 450
layout(location = 0) in vec3 vertexColor;
layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = vec4(vertexColor, 1.0);
}
)glsl";

class TriangleApp final : public vulkgraph::exec::RenderApplication {
public:
  TriangleApp(ANativeWindow &nativeWindow, std::filesystem::path dataPath,
              const std::atomic_bool &stopRequested)
      : native_window_(nativeWindow), data_path_(std::move(dataPath)),
        stop_requested_(stopRequested) {}

private:
  void configure() override {
    ctx.engine.instance.name = "android_triangle";
    ctx.window.nativeWindow = native_window_;
    ctx.engine.instance.apiVersion = VK_API_VERSION_1_3;
    ctx.fs.appRoot = data_path_;
    ctx.fs.userRoot = ctx.fs.appRoot;
  }

  void createResources() override {
    auto &resources = engine().resources();
    resources.createMesh<CanvasVBO>("triangle",
                                    {{{0.0f, -0.60f}, {1.0f, 0.15f, 0.25f}},
                                     {{0.62f, 0.48f}, {0.15f, 0.95f, 0.45f}},
                                     {{-0.62f, 0.48f}, {0.24f, 0.42f, 1.0f}}},
                                    {0, 1, 2});
    resources.createPrefab("triangle",
                           {.name = "triangle", .primitives = {{"triangle"}}});
    engine().scene().add("triangle");
  }

  void buildGraph() override {
    auto desc = RasterPassDesc::offscreen("triangle", VK_FORMAT_R8G8B8A8_UNORM,
                                          CanvasVBO::vertexInputDesc());
    desc.target = desc.target.resolve(engine().swapchain().extent2D());
    desc.clearColor(0.025f, 0.035f, 0.055f, 1.0f);
    desc.pipeline.noCull()
        .vertexShader(ShaderModuleDesc::vertexGlslSource(vertexShader))
        .fragmentShader(ShaderModuleDesc::fragmentGlslSource(fragmentShader));

    auto &triangle = engine().graph().addPass<RasterPass>(
        "triangle", engine().device(), engine().pipelineCache(),
        engine().scene(), engine().executor());
    triangle.update(desc);
    engine().present(triangle);
  }

  [[nodiscard]] auto shouldClose() const -> bool override {
    return stop_requested_.load();
  }

  [[nodiscard]] auto snapshotPath() const -> std::filesystem::path override {
    return data_path_ / "snapshot.toml";
  }

  ANativeWindow &native_window_;
  std::filesystem::path data_path_;
  const std::atomic_bool &stop_requested_;
};

class TriangleActivity {
public:
  explicit TriangleActivity(std::filesystem::path dataPath)
      : data_path_(std::move(dataPath)) {}

  ~TriangleActivity() { stopRendering(); }

  void startRendering(ANativeWindow &nativeWindow) {
    stopRendering();
    stop_requested_.store(false);
    render_thread_ = std::thread([this, &nativeWindow] {
      try {
        TriangleApp app{nativeWindow, data_path_, stop_requested_};
        app.run();
      } catch (const std::exception &error) {
        __android_log_write(ANDROID_LOG_ERROR, "android_triangle",
                            error.what());
      }
    });
  }

  void stopRendering() {
    stop_requested_.store(true);
    if (render_thread_.joinable()) {
      render_thread_.join();
    }
  }

private:
  std::filesystem::path data_path_;
  std::atomic_bool stop_requested_{false};
  std::thread render_thread_;
};

} // namespace

extern "C" void ANativeActivity_onCreate(ANativeActivity *activity, void *,
                                         size_t) {
  try {
    auto state = std::make_unique<TriangleActivity>(activity->internalDataPath);
    activity->callbacks->onNativeWindowCreated = [](ANativeActivity *owner,
                                                    ANativeWindow *window) {
      try {
        static_cast<TriangleActivity *>(owner->instance)
            ->startRendering(*window);
      } catch (const std::exception &error) {
        __android_log_write(ANDROID_LOG_ERROR, "android_triangle",
                            error.what());
        ANativeActivity_finish(owner);
      }
    };
    activity->callbacks->onNativeWindowDestroyed = [](ANativeActivity *owner,
                                                      ANativeWindow *) {
      static_cast<TriangleActivity *>(owner->instance)->stopRendering();
    };
    activity->callbacks->onDestroy = [](ANativeActivity *owner) {
      std::unique_ptr<TriangleActivity> state{
          static_cast<TriangleActivity *>(owner->instance)};
      owner->instance = nullptr;
    };
    activity->instance = state.release();
  } catch (const std::exception &error) {
    __android_log_write(ANDROID_LOG_ERROR, "android_triangle", error.what());
    ANativeActivity_finish(activity);
  }
}
