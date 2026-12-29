#pragma once

#include "vulkgraph/exec/executor.hh"
#include "vulkgraph/exec/pass.hh"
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
                 const core::CommandPool &commandPool);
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

  // components
  std::vector<std::unique_ptr<Pass>> passes_{};

  // states
  State state_{State::Building};

  std::vector<res::BufferSlice> readbacks_{};
  std::vector<VkMemoryBarrier2> barriers_{};
  std::map<std::tuple<size_t, uint32_t, uint32_t>,
           std::pair<size_t, VkImageAspectFlagBits>>
      sampled_targets_{};
  std::vector<size_t> ordered_passes_{};
  std::vector<std::vector<size_t>> dependent_passes_{};

  // helpers
  void ensureBuilding() const;
  void compile();
  void bindAttachments(size_t consumer);
  void refresh();
};

} // namespace vulkgraph::exec
