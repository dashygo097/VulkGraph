#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <stdexcept>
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

auto timingStats(std::vector<double> samples) -> ProfileSample {
  if (samples.empty()) {
    return {};
  }

  std::sort(samples.begin(), samples.end());
  const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
  double median = samples[samples.size() / 2];
  if (samples.size() % 2 == 0) {
    median = (samples[(samples.size() / 2) - 1] + median) * 0.5;
  }

  return ProfileSample{
      .name = "cpu",
      .milliseconds = sum / static_cast<double>(samples.size()),
      .minMilliseconds = samples.front(),
      .medianMilliseconds = median,
      .maxMilliseconds = samples.back(),
      .captureCount = 1,
  };
}

} // namespace

class MMulApplication final : public ComputeApplication {
  std::vector<float> A_{};
  std::vector<float> B_{};
  std::vector<float> C_{};
  std::unique_ptr<StorageBuffer<float>> input_A_{};
  std::unique_ptr<StorageBuffer<float>> input_B_{};
  std::unique_ptr<StorageBuffer<float>> output_C_{};
  std::unique_ptr<UniformBuffer> params_{};

  void createResources() override {
    A_.resize(M * K);
    B_.resize(K * N);
    C_.assign(M * N, 0.0f);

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

    const auto descA = StorageBufferDesc::input(M * K);
    const auto descB = StorageBufferDesc::input(K * N);
    const auto descC = StorageBufferDesc::output(M * N);

    input_A_ = std::make_unique<StorageBuffer<float>>(engine().device(), descA);
    input_B_ = std::make_unique<StorageBuffer<float>>(engine().device(), descB);
    output_C_ =
        std::make_unique<StorageBuffer<float>>(engine().device(), descC);
    params_ =
        std::make_unique<UniformBuffer>(engine().device(), sizeof(MMulParams));

    input_A_->write(A_);
    input_B_->write(B_);
    output_C_->write(C_);
    params_->update(MMulParams{M, K, N});
  }

  void buildGraph() override {
    ComputePassDesc passDesc{};
    passDesc.storage(0, 0)
        .storage(0, 1)
        .storage(0, 2)
        .uniform(1, 0)
        .shader(
            "mmul",
#ifdef VULKGRAPH_HAS_SLANG
            ShaderModuleDesc::computeSlangFile(resolve("shaders/mmul.slang")))
#else
            ShaderModuleDesc::computeGlslFile(resolve("shaders/mmul.comp")))
#endif
        .dispatch2D(LocalSize, M, LocalSize, N);

    auto &pass = engine().graph().compute("mmul", passDesc);
    auto &sets = pass.descriptorSets();
    sets[0].storage(0, *input_A_).storage(1, *input_B_).storage(2, *output_C_);
    sets[1].uniform(0, *params_);
    pass.read(*input_A_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .read(*input_B_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
              VK_ACCESS_SHADER_READ_BIT)
        .write(*output_C_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
               VK_ACCESS_SHADER_WRITE_BIT);
    engine().graph().readback(*output_C_);
  }

  void afterExecute(const ProfileReport &report) override {
    output_C_->read(C_);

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

    std::vector<double> cpuSamples{};
    cpuSamples.reserve(MeasuredRuns);
    for (uint32_t i = 0; i < MeasuredRuns; ++i) {
      timer().reset();
      runCpuMMul();
      timer().sample();
      cpuSamples.push_back(timer().elapsedMilliseconds());
    }

    const auto cpuStats = timingStats(cpuSamples);

    for (uint32_t i = 0; i < M * N; ++i) {
      if (std::fabs(C_[i] - cpuResult[i]) > 0.01f) {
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
