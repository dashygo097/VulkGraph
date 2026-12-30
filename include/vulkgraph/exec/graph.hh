#pragma once

#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/res/buffer.hh"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

class Graph {
public:
  explicit Graph() = default;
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

  auto readback(const res::Buffer &buffer) -> Graph &;
  auto readback(const res::BufferSlice &slice) -> Graph &;

  void create(VkQueueFlags queueFlags);
  void resize(VkExtent2D framebuffer);
  void destroy() noexcept;
  void record(VkCommandBuffer commands, const Pass &pass);

  [[nodiscard]] auto passes() -> std::vector<std::reference_wrapper<Pass>>;
  [[nodiscard]] auto passes() const
      -> std::vector<std::reference_wrapper<const Pass>>;

  [[nodiscard]] auto executionOrder()
      -> std::vector<std::reference_wrapper<Pass>>;
  [[nodiscard]] auto executionOrder() const
      -> std::vector<std::reference_wrapper<const Pass>>;
  [[nodiscard]] auto dependencies(const Pass &pass) const
      -> std::vector<std::reference_wrapper<const Pass>>;

  template <typename PassT>
  [[nodiscard]] auto getPass(std::string_view name)
      -> std::optional<std::reference_wrapper<PassT>> {
    static_assert(std::is_base_of_v<Pass, PassT>);
    for (const auto &pass : passes_) {
      if (pass->name() == name) {
        if (auto *value = dynamic_cast<PassT *>(pass.get())) {
          return *value;
        }
        return std::nullopt;
      }
    }
    return std::nullopt;
  }

  template <typename PassT>
  [[nodiscard]] auto getPass(std::string_view name) const
      -> std::optional<std::reference_wrapper<const PassT>> {
    static_assert(std::is_base_of_v<Pass, PassT>);
    for (const auto &pass : passes_) {
      if (pass->name() == name) {
        if (const auto *value = dynamic_cast<const PassT *>(pass.get())) {
          return *value;
        }
        return std::nullopt;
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

  // components
  std::vector<std::unique_ptr<Pass>> passes_{};

  // states
  State state_{State::Building};

  std::vector<res::BufferSlice> readbacks_{};
  std::vector<std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>>>
      buffer_barriers_{};
  std::vector<std::vector<
      std::pair<std::reference_wrapper<const res::Texture>, VkMemoryBarrier2>>>
      image_barriers_{};
  std::vector<std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>>>
      readback_barriers_{};
  std::unordered_map<std::string, size_t> indices_{};
  std::vector<size_t> ordered_passes_{};
  std::vector<std::vector<size_t>> dependent_passes_{};

  // helpers
  void ensureBuilding() const;
  void compile(VkQueueFlags queueFlags);
};

} // namespace vulkgraph::exec
