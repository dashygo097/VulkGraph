#pragma once

#ifdef VULKGRAPH_WINDOW_BACKEND_GLFW
#define GLFW_INCLUDE_VULKAN
#endif

#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE

#ifdef VULKGRAPH_SDL_ACTIVITY
#include <SDL3/SDL_main.h>
#endif

#include "vulkgraph/core/command/buffer.hh"
#include "vulkgraph/core/sync/fence.hh"
#include "vulkgraph/core/sync/semaphore.hh"
#include "vulkgraph/exec/apps/compute.hh"
#include "vulkgraph/exec/apps/render.hh"
#include "vulkgraph/exec/capabilities/descriptor.hh"
#include "vulkgraph/exec/capabilities/graphics_pipeline.hh"
#include "vulkgraph/exec/capabilities/present.hh"
#include "vulkgraph/exec/capabilities/render_target.hh"
#include "vulkgraph/exec/engines/compute.hh"
#include "vulkgraph/exec/engines/render.hh"
#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/graph.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/exec/profiler.hh"
#include "vulkgraph/pipe/attachment.hh"
#include "vulkgraph/pipe/compute_pipeline.hh"
#include "vulkgraph/pipe/descriptors/set_layout.hh"
#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include "vulkgraph/pipe/targets/swapchain.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/res/buffers/storage_buffer.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/texture.hh"
#include "vulkgraph/res/textures/cubemap.hh"
#include "vulkgraph/res/textures/storage_image.hh"
#include "vulkgraph/res/textures/texture_2d.hh"
#include "vulkgraph/scene/geometry/geometry.hh"
#include "vulkgraph/scene/geometry/index_buffer.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/geometry/vbos.hh"
#include "vulkgraph/scene/geometry/vertex_buffer.hh"
#include "vulkgraph/scene/geometry/vertex_import.hh"
#include "vulkgraph/scene/geometry/vertex_input.hh"
#include "vulkgraph/scene/material.hh"
#include "vulkgraph/scene/prefab.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/scene/scene.hh"
#include "vulkgraph/scene/scene_node.hh"
#include "vulkgraph/util/import/gltf.hh"
#include "vulkgraph/util/import/image.hh"
#include "vulkgraph/util/import/obj.hh"
#include "vulkgraph/util/input/key.hh"
#include "vulkgraph/util/io/file.hh"
#include "vulkgraph/util/io/filesystem.hh"
#include <exception>
#include <iostream>

// macros
#define VULKGRAPH_APP_RUN(Application)                                         \
  auto main(int, char **) -> int {                                             \
    try {                                                                      \
      Application app{};                                                       \
      app.run();                                                               \
      return 0;                                                                \
    } catch (const std::exception &e) {                                        \
      std::cerr << #Application " failed: " << e.what() << '\n';               \
      return 1;                                                                \
    }                                                                          \
  }

#define VULKGRAPH_COMP_APP_BENCHMARK(Application, WarmupRuns, MeasuredRuns)    \
  auto main(int, char **) -> int {                                             \
    try {                                                                      \
      Application app{};                                                       \
      app.benchmark((WarmupRuns), (MeasuredRuns));                             \
      return 0;                                                                \
    } catch (const std::exception &e) {                                        \
      std::cerr << #Application " failed: " << e.what() << '\n';               \
      return 1;                                                                \
    }                                                                          \
  }
