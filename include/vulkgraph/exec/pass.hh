#pragma once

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
  virtual void record() = 0;
  virtual void resize(VkExtent2D extent) {}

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

  [[nodiscard]] auto readCount() const noexcept -> size_t;
  [[nodiscard]] auto writeCount() const noexcept -> size_t;

  template <typename Capability>
  [[nodiscard]] auto capability() noexcept
      -> std::optional<std::reference_wrapper<Capability>> {
    if (const auto capability = dynamic_cast<Capability *>(this)) {
      return *capability;
    }
    return std::nullopt;
  }

  template <typename Capability>
  [[nodiscard]] auto capability() const noexcept
      -> std::optional<std::reference_wrapper<const Capability>> {
    if (const auto capability = dynamic_cast<const Capability *>(this)) {
      return *capability;
    }
    return std::nullopt;
  }

  void dependsOn(const Pass &source);
  [[nodiscard]] auto dependencies() const noexcept
      -> const std::vector<std::reference_wrapper<const Pass>> & {
    return dependencies_;
  }

  [[nodiscard]] auto buffers() const noexcept
      -> const std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> & {
    return buffers_;
  }
  [[nodiscard]] auto textures() const noexcept
      -> const std::vector<std::pair<std::reference_wrapper<const res::Texture>,
                                     VkMemoryBarrier2>> & {
    return textures_;
  }

protected:
  explicit Pass(std::string name) noexcept : name_(std::move(name)) {}
  void ensureConfigurable() const;

private:
  virtual void onCreate() = 0;
  virtual void onDestroy() noexcept = 0;

  auto addAccess(const res::BufferSlice &slice, VkMemoryBarrier2 scope)
      -> Pass &;
  auto addAccess(const res::Texture &texture, VkMemoryBarrier2 scope) -> Pass &;

  const std::string name_;
  std::vector<std::reference_wrapper<const Pass>> dependencies_{};
  std::vector<std::pair<res::BufferSlice, VkMemoryBarrier2>> buffers_{};
  std::vector<
      std::pair<std::reference_wrapper<const res::Texture>, VkMemoryBarrier2>>
      textures_{};

  // states
  bool created_{false};
};

} // namespace vulkgraph::exec
