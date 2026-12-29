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

constexpr uint32_t M{1U << 10};
constexpr uint32_t N{1U << 10};
constexpr uint32_t K{1U << 10};
constexpr uint32_t WarmupRuns = 2;
constexpr uint32_t MeasuredRuns = 5;
constexpr uint32_t LocalSize = 16;

struct alignas(16) MMulParams {
  uint32_t M;
  uint32_t K;
  uint32_t N;
};

} // namespace

class MMulApplication final : public ComputeApplication {
  std::vector<float> A_{};
  std::vector<float> B_{};
  std::optional<StorageBuffer<float>> input_A_{};
  std::optional<StorageBuffer<float>> input_B_{};
  std::optional<StorageBuffer<float>> output_C_{};
  std::optional<UniformBuffer> params_{};

  void createResources() override {
    A_.resize(M * K);
    B_.resize(K * N);

    for (uint32_t m = 0; m < M; m++) {
      for (uint32_t k = 0; k < K; k++) {
        A_[m * K + k] = static_cast<float>((m * 13u + k * 7u) % 257u) / 257.0f;
      }
    }

    for (uint32_t k = 0; k < K; k++) {
      for (uint32_t n = 0; n < N; n++) {
        B_[k * N + n] = static_cast<float>((k * 11u + n * 5u) % 263u) / 263.0f;
      }
    }

    const auto &device = engine().device();
    input_A_.emplace(device, StorageBufferDesc::input(M * K)).write(A_);
    input_B_.emplace(device, StorageBufferDesc::input(K * N)).write(B_);
    output_C_.emplace(device, StorageBufferDesc::output(M * N));
    params_.emplace(device, sizeof(MMulParams)).update(MMulParams{M, K, N});
  }

  void buildGraph() override {
#ifdef VULKGRAPH_HAS_SLANG
    auto shader =
        ShaderModuleDesc::computeSlangFile(resolve("shaders/mmul.slang"));
#else
    auto shader =
        ShaderModuleDesc::computeGlslFile(resolve("shaders/mmul.comp"));
#endif
    ComputePassDesc passDesc{};
    passDesc.shader("mmul", std::move(shader))
        .dispatch2D(LocalSize, M, LocalSize, N);

    auto &graph = engine().graph();
    auto &pass =
        graph.addPass<ComputePass>("mmul", engine().executor(),
                                   engine().device(), engine().pipelineCache());
    pass.update(passDesc);
    pass.bind(0, 0, *input_A_)
        .bind(0, 1, *input_B_)
        .bind(0, 2, *output_C_)
        .bind(1, 0, *params_);
    pass.read(*input_A_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .read(*input_B_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .write(*output_C_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
               VK_ACCESS_SHADER_WRITE_BIT);
    graph.readback(*output_C_);
  }

  void afterExecute(const ProfileReport &report) override {
    std::vector<float> gpuResult(M * N);
    output_C_->read(gpuResult);

    std::vector<float> cpuResult(M * N, 0.0f);
    auto runCpuMMul = [&]() -> void {
      for (uint32_t m = 0; m < M; m++) {
        for (uint32_t n = 0; n < N; n++) {
          float sum = 0.0f;
          for (uint32_t k = 0; k < K; k++) {
            sum += A_[m * K + k] * B_[k * N + n];
          }
          cpuResult[m * N + n] = sum;
        }
      }
    };

    std::vector<ProfileReport> cpuRuns(MeasuredRuns);
    for (auto &run : cpuRuns) {
      timer().reset();
      runCpuMMul();
      timer().sample();
      run.cpuSamples.push_back(
          {.name = "cpu", .milliseconds = timer().elapsedMilliseconds()});
    }

    const auto cpuStats = ProfileReport::aggregate(cpuRuns).cpuSamples.front();

    for (uint32_t i = 0; i < M * N; ++i) {
      if (!std::isfinite(gpuResult[i]) ||
          std::fabs(gpuResult[i] - cpuResult[i]) > 0.01f) {
        throw std::runtime_error("mmul validation failed at index " +
                                 std::to_string(i));
      }
    }

    std::cout << "mmul passed: " << N << "x" << M << "x" << K << " elements\n";
    std::cout << std::fixed << std::setprecision(6);
    std::cout << "gpu captures:   " << MeasuredRuns << " profiled, "
              << WarmupRuns << " warmup\n";
    std::cout << "cpu mmul: min=" << cpuStats.minMilliseconds
              << " ms, mean=" << cpuStats.milliseconds
              << " ms, median=" << cpuStats.medianMilliseconds
              << " ms, max=" << cpuStats.maxMilliseconds << " ms\n";

    const auto gpuSample =
        std::find_if(report.gpuSamples.begin(), report.gpuSamples.end(),
                     [](const ProfileSample &sample) -> bool {
                       return sample.name == "mmul";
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
  }

  void configure() override {
    ctx.engine.instance.name = "mmul";
    ctx.engine.profiler.enableGpuTimestamps = true;
  }
};

VULKGRAPH_COMP_APP_BENCHMARK(MMulApplication, WarmupRuns, MeasuredRuns)
