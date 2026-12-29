#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include <vulkgraph.hh>

using namespace vulkgraph::exec;
using namespace vulkgraph::res;

namespace {

constexpr uint32_t ElementCount = 1U << 18U;
constexpr uint32_t WarmupRuns = 8;
constexpr uint32_t MeasuredRuns = 16;
constexpr uint32_t LocalSize = 64;
constexpr uint32_t Iterations = 32;

struct alignas(16) VectorOpsParams {
  uint32_t elementCount{0};
  uint32_t iterations{0};
};

auto nonlinearOp(float a, float b, uint32_t iterations) -> float {
  float x = a * 0.000123F + b * 0.000071F;
  float y = b * 0.000097F + 0.25F;

  for (uint32_t i = 0; i < iterations; ++i) {
    x = std::sin(x) * 0.73F + std::cos(y) * 0.19F +
        std::sqrt(std::fabs(x * y) + 0.001F);
    y = std::sin(y + x * 0.13F) * 0.61F + std::cos(x - y * 0.07F) * 0.29F;
    x = std::clamp(x, -8.0F, 8.0F);
    y = std::clamp(y, -8.0F, 8.0F);
  }

  return x + y * 0.5F;
}

} // namespace

class VectorOpsApp final : public ComputeApplication {
private:
  std::vector<float> a_{};
  std::vector<float> b_{};
  std::optional<StorageBuffer<float>> input_a_{};
  std::optional<StorageBuffer<float>> input_b_{};
  std::optional<StorageBuffer<float>> output_c_{};
  std::optional<UniformBuffer> params_{};

  void createResources() override {
    a_.resize(ElementCount);
    b_.resize(ElementCount);

    for (uint32_t i = 0; i < ElementCount; ++i) {
      a_[i] = static_cast<float>(i);
      b_[i] = static_cast<float>(ElementCount - i);
    }

    const auto inputDesc = StorageBufferDesc::input(ElementCount);
    const auto &device = engine().device();
    input_a_.emplace(device, inputDesc).write(a_);
    input_b_.emplace(device, inputDesc).write(b_);
    output_c_.emplace(device, StorageBufferDesc::output(ElementCount));
    params_.emplace(device, sizeof(VectorOpsParams))
        .update(VectorOpsParams{ElementCount, Iterations});
  }

  void buildGraph() override {
#ifdef VULKGRAPH_HAS_SLANG
    auto shader =
        ShaderModuleDesc::computeSlangFile(resolve("shaders/vector_ops.slang"));
#else
    auto shader =
        ShaderModuleDesc::computeGlslFile(resolve("shaders/vector_ops.comp"));
#endif
    ComputePassDesc passDesc{};
    passDesc.shader("vector_ops", std::move(shader))
        .dispatch1D(LocalSize, ElementCount);

    auto &graph = engine().graph();
    auto &pass =
        graph.addPass<ComputePass>("vector_ops", engine().executor(),
                                   engine().device(), engine().pipelineCache());
    pass.update(passDesc);
    pass.bind(0, 0, *input_a_)
        .bind(0, 1, *input_b_)
        .bind(0, 2, *output_c_)
        .bind(1, 0, *params_);
    pass.read(*input_a_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .read(*input_b_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .write(*output_c_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
               VK_ACCESS_SHADER_WRITE_BIT);
    graph.readback(*output_c_);
  }

  void afterExecute(const ProfileReport &report) override {
    std::vector<float> gpuResult(ElementCount);
    output_c_->read(gpuResult);

    std::vector<float> cpuResult(ElementCount, 0.0f);
    auto runCpuVectorOps = [&]() -> void {
      for (uint32_t i = 0; i < ElementCount; ++i) {
        cpuResult[i] = nonlinearOp(a_[i], b_[i], Iterations);
      }
    };

    for (uint32_t i = 0; i < WarmupRuns; ++i) {
      runCpuVectorOps();
    }

    std::vector<ProfileReport> cpuRuns(MeasuredRuns);
    for (auto &run : cpuRuns) {
      timer().reset();
      runCpuVectorOps();
      timer().sample();
      run.cpuSamples.push_back(
          {.name = "cpu", .milliseconds = timer().elapsedMilliseconds()});
    }

    const auto cpuStats = ProfileReport::aggregate(cpuRuns).cpuSamples.front();

    for (uint32_t i = 0; i < ElementCount; ++i) {
      if (!std::isfinite(gpuResult[i]) ||
          std::fabs(gpuResult[i] - cpuResult[i]) > 0.01f) {
        throw std::runtime_error("vector_ops validation failed at index " +
                                 std::to_string(i));
      }
    }

    std::cout << "vector_ops passed: " << ElementCount << " elements, "
              << Iterations << " nonlinear iterations\n";
    std::cout << std::fixed << std::setprecision(6);
    std::cout << "captures:       " << MeasuredRuns << " profiled, "
              << WarmupRuns << " warmup\n";
    std::cout << "cpu vector_ops: min=" << cpuStats.minMilliseconds
              << " ms, mean=" << cpuStats.milliseconds
              << " ms, median=" << cpuStats.medianMilliseconds
              << " ms, max=" << cpuStats.maxMilliseconds << " ms\n";

    const auto gpuSample =
        std::find_if(report.gpuSamples.begin(), report.gpuSamples.end(),
                     [](const ProfileSample &sample) -> bool {
                       return sample.name == "vector_ops";
                     });

    if (gpuSample != report.gpuSamples.end() && gpuSample->milliseconds > 0.0) {
      std::cout << "gpu dispatch:   min=" << gpuSample->minMilliseconds
                << " ms, mean=" << gpuSample->milliseconds
                << " ms, median=" << gpuSample->medianMilliseconds
                << " ms, max=" << gpuSample->maxMilliseconds << " ms\n";
      std::cout << "gpu speedup:    mean="
                << cpuStats.milliseconds / gpuSample->milliseconds
                << "x, median="
                << cpuStats.medianMilliseconds / gpuSample->medianMilliseconds
                << "x\n";
    } else {
      std::cout << "gpu dispatch:   unavailable\n";
      std::cout << "gpu speedup:    unavailable\n";
    }

    for (uint32_t i = 0; i < 8; ++i) {
      std::cout << "op(" << a_[i] << ", " << b_[i] << ") = " << gpuResult[i]
                << std::endl;
    }
  }

  void configure() override {
    ctx.engine.instance.name = "vector_ops";
    ctx.engine.profiler.enableGpuTimestamps = true;
  }
};

VULKGRAPH_COMP_APP_BENCHMARK(VectorOpsApp, WarmupRuns, MeasuredRuns)
