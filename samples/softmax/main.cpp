#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <vector>
#include <vulkgraph.hh>

using namespace vulkgraph::util;
using namespace vulkgraph::core;
using namespace vulkgraph::exec;
using namespace vulkgraph::res;

auto main(int, char **) -> int {
  vulkgraph::Logger::init(spdlog::level::trace);

  // instance
  InstanceDesc instDesc{};
  instDesc.name = "softmax";
  instDesc.version = VK_MAKE_VERSION(1, 0, 0);

  Instance instance;
  instance.update(instDesc);

  // device
  DeviceDesc deviceDesc{};

  Device device{instance};
  device.update(deviceDesc);

  // command pool
  CommandPoolDesc commandPoolDesc{};
  commandPoolDesc.queueRole = CommandQueueRole::Compute;

  CommandPool commandPool{device};
  commandPool.update(commandPoolDesc);

  // buffers
  constexpr uint32_t ElementCount = 4096;

  std::vector<float> in{};
  std::vector<float> out{};
  auto inBuffer = StorageBuffer<float>{device};
  auto outBuffer = StorageBuffer<float>{device};

  const auto inDesc = StorageBufferDesc::input(ElementCount);
  const auto outDesc = StorageBufferDesc::output(ElementCount);

  in.resize(ElementCount);
  out.assign(ElementCount, 0.0f);

  for (uint32_t i = 0; i < ElementCount; ++i) {
    in[i] = static_cast<float>(i);
  }

  inBuffer.update(inDesc);
  outBuffer.update(outDesc);

  inBuffer.write(in);

  // executor
  Executor executor{device, commandPool};

  // pass
  FileSystem fs;
  fs.update({});

  ComputePassDesc passDesc{};
  passDesc.storage(0, 0)
      .storage(0, 1)
      .shader("softmax",
#ifdef VULKGRAPH_HAS_SLANG
              ShaderModuleDesc::computeSlangFile(
                  fs.resolve("shaders/softmax.slang")))
#else
              ShaderModuleDesc::computeGlslFile(
                  fs.resolve("shaders/softmax.comp")))
#endif
      .dispatchX(1);

  Graph graph{executor};
  auto &pass = graph.compute("softmax", passDesc);
  pass.descriptorSets().front().storage(0, inBuffer).storage(1, outBuffer);
  pass.read(inBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_SHADER_READ_BIT)
      .write(outBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
             VK_ACCESS_SHADER_WRITE_BIT);
  graph.readback(outBuffer);
  graph.create();

  // execution
  executor.beginRecording();
  graph.record();
  executor.submitAndWait();

  // after execution
  outBuffer.read(out);

  const double maximum = *std::max_element(in.begin(), in.end());
  std::vector<double> reference(ElementCount);
  for (uint32_t i = 0; i < ElementCount; ++i) {
    reference[i] = std::exp(static_cast<double>(in[i]) - maximum);
  }
  const double denominator =
      std::accumulate(reference.begin(), reference.end(), 0.0);

  double maxError = 0.0;
  for (uint32_t i = 0; i < ElementCount; ++i) {
    reference[i] /= denominator;
    const double error = std::abs(out[i] - reference[i]);
    if (!std::isfinite(out[i]) || out[i] < 0.0f || out[i] > 1.0f ||
        error > 1.0e-6 + 1.0e-4 * reference[i]) {
      std::cerr << "softmax validation failed at index " << i << ": expected "
                << reference[i] << ", got " << out[i] << '\n';
      return 1;
    }
    maxError = std::max(maxError, error);
  }

  const double sum = std::accumulate(out.begin(), out.end(), 0.0);
  if (std::abs(sum - 1.0) > 1.0e-5) {
    std::cerr << "softmax validation failed: output sum = " << sum << '\n';
    return 1;
  }

  std::cout << std::setprecision(7) << "softmax passed: " << ElementCount
            << " elements, sum = " << sum << ", max error = " << maxError
            << '\n';
  for (uint32_t i = ElementCount - 16; i < ElementCount; ++i) {
    std::cout << "softmax[" << i << "] = " << out[i] << '\n';
  }

  return 0;
}
