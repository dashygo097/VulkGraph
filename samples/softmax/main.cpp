#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <utility>
#include <vector>
#include <vulkgraph.hh>
#include <vulkgraph/pipe/descriptors/pool.hh>

using namespace vulkgraph::util;
using namespace vulkgraph::core;
using namespace vulkgraph::pipe;
using namespace vulkgraph::exec;
using namespace vulkgraph::res;

constexpr uint32_t ElementCount = 4096;

auto main(int, char **) -> int {
  vulkgraph::Logger::init(spdlog::level::trace);

  Instance instance;
  instance.update({.name = "softmax"});
  Device device{instance};
  device.update({});
  CommandPool commandPool{device};
  commandPool.update({.queueRole = CommandQueueRole::Compute});

  // buffers
  std::vector<float> in(ElementCount);
  std::vector<float> out(ElementCount);
  std::iota(in.begin(), in.end(), 0.0f);
  StorageBuffer<float> inBuffer{device, StorageBufferDesc::input(ElementCount)};
  StorageBuffer<float> outBuffer{device,
                                 StorageBufferDesc::output(ElementCount)};

  inBuffer.write(in);

  // pass
  FileSystem fs;
  fs.update({});

#ifdef VULKGRAPH_HAS_SLANG
  auto shader =
      ShaderModuleDesc::computeSlangFile(fs.resolve("shaders/softmax.slang"));
#else
  auto shader =
      ShaderModuleDesc::computeGlslFile(fs.resolve("shaders/softmax.comp"));
#endif
  ComputePassDesc passDesc{};
  passDesc.shader("softmax", std::move(shader)).dispatchX(1);

  PipelineCache pipelineCache{device};
  pipelineCache.create();

  DescriptorPool descriptorPool{device};
  Graph graph;
  auto &pass = graph.addPass<ComputePass>("softmax", device, pipelineCache);
  pass.update(passDesc);

  pass.bind(0, 0, inBuffer).bind(0, 1, outBuffer);
  graph.readback(outBuffer);
  graph.create(commandPool.queueFlags());

  // execution
  auto commands = commandPool.allocate();
  descriptorPool.allocate({pass.resource<DescriptorSets>().value()},
                          {commands.buffer()});
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  graph.record(commands.buffer(), pass);
  commands.end();
  commands.submitAndWait();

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
