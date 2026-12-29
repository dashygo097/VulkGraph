#pragma once

#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/exec/passes/compute.hh"
#include "vulkgraph/exec/passes/fullscreen.hh"
#include "vulkgraph/exec/passes/overlay.hh"
#include "vulkgraph/exec/passes/present.hh"
#include "vulkgraph/exec/passes/raster.hh"
#include "vulkgraph/exec/passes/ui.hh"
#include "vulkgraph/res/buffer.hh"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

class Graph {
public:
  explicit Graph(Executor &executor, const core::Device &device,
                 const core::CommandPool &commandPool,
                 pipe::PipelineCache &pipelineCache);
  ~Graph();

  Graph(const Graph &) = delete;
  auto operator=(const Graph &) -> Graph & = delete;

  template <typename PassT, typename... Args>
  auto addPass(std::string name, Args &&...args) -> PassT & {
    ensureBuilding();
    auto pass =
        std::make_unique<PassT>(std::move(name), std::forward<Args>(args)...);
    auto &result = *pass;
    passes_.push_back(std::move(pass));
    return result;
  }

  auto compute(std::string name, const ComputePassDesc &desc) -> ComputePass &;
  auto raster(std::string name, const RasterPassDesc &desc) -> RasterPass &;
  auto overlay(std::string name, const Pass &source,
               const OverlayPassDesc &desc) -> OverlayPass &;
  auto fullscreen(std::string name, const FullscreenPassDesc &desc)
      -> FullscreenPass &;
  auto present(std::string name, const PresentPassDesc &desc,
               const Presentation &presentation) -> PresentPass &;
  auto ui(std::string name, const UiPassDesc &desc,
          const Presentation &presentation, vulkgraph::ui::UI &ui) -> UiPass &;
  auto sample(Pass &consumer, const Pass &source, uint32_t set,
              uint32_t binding,
              VkImageAspectFlagBits aspect = VK_IMAGE_ASPECT_COLOR_BIT)
      -> Graph &;
  auto readback(const res::Buffer &buffer) -> Graph &;
  auto readback(const res::BufferSlice &slice) -> Graph &;

  void create();
  void resize(VkExtent2D framebuffer);
  void destroy() noexcept;
  void record();

  [[nodiscard]] auto passes() -> std::vector<std::reference_wrapper<Pass>>;
  [[nodiscard]] auto passes() const
      -> std::vector<std::reference_wrapper<const Pass>>;

  [[nodiscard]] auto executionOrder() const
      -> std::vector<std::reference_wrapper<const Pass>>;
  [[nodiscard]] auto dependencies(const Pass &pass) const
      -> std::vector<std::reference_wrapper<const Pass>>;

  template <typename PassT>
  [[nodiscard]] auto getPass(std::string_view name)
      -> std::optional<std::reference_wrapper<PassT>> {
    for (const auto &pass : passes_) {
      if (pass->name() == name) {
        return pass->template capability<PassT>();
      }
    }
    return std::nullopt;
  }

  template <typename PassT>
  [[nodiscard]] auto getPass(std::string_view name) const
      -> std::optional<std::reference_wrapper<const PassT>> {
    for (const auto &pass : passes_) {
      if (pass->name() == name) {
        return std::as_const(*pass).template capability<PassT>();
      }
    }
    return std::nullopt;
  }

private:
  enum class State {
    Building,
    Creating,
    Created,
  };

  // dependencies
  Executor &executor_;
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  pipe::PipelineCache &pipeline_cache_;

  // components
  std::vector<std::unique_ptr<Pass>> passes_{};

  // states
  std::vector<res::BufferSlice> readbacks_{};
  std::vector<VkMemoryBarrier2> barriers_{};
  std::map<std::tuple<size_t, uint32_t, uint32_t>,
           std::pair<size_t, VkImageAspectFlagBits>>
      sampled_targets_{};
  std::vector<size_t> ordered_passes_{};
  std::vector<std::vector<size_t>> dependent_passes_{};

  State state_{State::Building};
  VkExtent2D framebuffer_{};

  // helpers
  template <typename PassT, typename Desc, typename... Args>
  auto addConfiguredPass(std::string name, const Desc &desc, Args &&...args)
      -> PassT &;
  void ensureBuilding() const;
  void compile();
  void bindAttachments(size_t consumer);
  void refresh();
};

} // namespace vulkgraph::exec
