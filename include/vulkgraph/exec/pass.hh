#pragma once

#include "vulkgraph/exec/capabilities/capacity.hh"
#include "vulkgraph/pipe/descriptors/sets.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/res/texture.hh"
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vulkgraph::exec {

class Pass {
public:
  virtual ~Pass() = default;

  Pass(const Pass &) = delete;
  auto operator=(const Pass &) -> Pass & = delete;

  void create();
  void destroy() noexcept;
  void record(VkCommandBuffer commands);
  void resize(VkExtent2D extent);

  [[nodiscard]] virtual auto requiredQueueFlags() const noexcept
      -> VkQueueFlags = 0;

  [[nodiscard]] auto name() const noexcept -> const std::string & {
    return name_;
  }

  auto read(const res::Buffer &buffer, VkPipelineStageFlags stages,
            VkAccessFlags access) -> Pass &;
  auto read(const res::BufferSlice &slice, VkPipelineStageFlags stages,
            VkAccessFlags access) -> Pass &;
  auto read(const res::Texture &texture, VkPipelineStageFlags stages,
            VkAccessFlags access) -> Pass &;
  auto write(const res::Buffer &buffer, VkPipelineStageFlags stages,
             VkAccessFlags access) -> Pass &;
  auto write(const res::BufferSlice &slice, VkPipelineStageFlags stages,
             VkAccessFlags access) -> Pass &;
  auto write(const res::Texture &texture, VkPipelineStageFlags stages,
             VkAccessFlags access) -> Pass &;

  [[nodiscard]] auto readCount() const -> size_t;
  [[nodiscard]] auto writeCount() const -> size_t;

  template <typename T>
  [[nodiscard]] auto resource() const
      -> std::optional<std::reference_wrapper<T>>;

  template <typename T>
  [[nodiscard]] auto resource() -> std::optional<std::reference_wrapper<T>> {
    return std::as_const(*this).resource<T>();
  }

  template <typename T>
  [[nodiscard]] auto capacity() const noexcept
      -> std::optional<std::reference_wrapper<T>> {
    return find<T>();
  }

  void dependsOn(const Pass &source);
  [[nodiscard]] auto dependencies() const noexcept
      -> const std::vector<std::reference_wrapper<const Pass>> & {
    return dependencies_;
  }

  [[nodiscard]] virtual auto buffers() const
      -> std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> {
    return buffers_;
  }
  [[nodiscard]] auto textures() const noexcept
      -> const std::vector<std::pair<std::reference_wrapper<const res::Texture>,
                                     VkMemoryBarrier2>> & {
    return textures_;
  }

protected:
  explicit Pass(std::string name) noexcept : name_(std::move(name)) {}
  void add(Capacity &capacity);
  void update();
  void ensureConfigurable() const;

private:
  template <typename T>
  [[nodiscard]] auto find() const noexcept
      -> std::optional<std::reference_wrapper<T>> {
    for (Capacity &capacity : capacities_) {
      if (auto *result = dynamic_cast<T *>(&capacity)) {
        return *result;
      }
    }
    return std::nullopt;
  }

  [[nodiscard]] virtual auto onPrepare(VkCommandBuffer) -> bool { return true; }
  virtual void onRecord(VkCommandBuffer commands) = 0;
  virtual void resizing(VkExtent2D) {}

  auto addAccess(const res::BufferSlice &slice, VkMemoryBarrier2 scope)
      -> Pass &;
  auto addAccess(const res::Texture &texture, VkMemoryBarrier2 scope) -> Pass &;

  const std::string name_;
  std::vector<std::reference_wrapper<Capacity>> capacities_{};
  std::vector<std::reference_wrapper<const Pass>> dependencies_{};
  std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> buffers_{};
  std::vector<
      std::pair<std::reference_wrapper<const res::Texture>, VkMemoryBarrier2>>
      textures_{};

  // states
  bool created_{false};
};

template <>
auto Pass::resource<const std::vector<pipe::DescriptorSetLayout>>() const
    -> std::optional<
        std::reference_wrapper<const std::vector<pipe::DescriptorSetLayout>>>;

template <>
auto Pass::resource<pipe::DescriptorSets>()
    -> std::optional<std::reference_wrapper<pipe::DescriptorSets>>;

template <>
auto Pass::resource<const pipe::DescriptorSets>() const
    -> std::optional<std::reference_wrapper<const pipe::DescriptorSets>>;

template <>
auto Pass::resource<const pipe::OffscreenTarget>() const
    -> std::optional<std::reference_wrapper<const pipe::OffscreenTarget>>;

template <>
auto Pass::resource<const pipe::GraphicsPipeline>() const
    -> std::optional<std::reference_wrapper<const pipe::GraphicsPipeline>>;

template <>
auto Pass::resource<pipe::GraphicsPipeline>() const
    -> std::optional<std::reference_wrapper<pipe::GraphicsPipeline>>;

} // namespace vulkgraph::exec
