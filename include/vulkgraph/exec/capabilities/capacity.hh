#pragma once

#include <vulkan/vulkan.h>

namespace vulkgraph::exec {

class Capacity {
public:
  virtual ~Capacity() = default;

  Capacity(const Capacity &) = delete;
  auto operator=(const Capacity &) -> Capacity & = delete;

  virtual void onUpdate() {}
  virtual void onCreate() {}
  virtual void onDestroy() noexcept {}
  virtual void onResize(VkExtent2D) {}
  virtual void onBegin(VkCommandBuffer) {}
  virtual void onEnd(VkCommandBuffer) const {}

protected:
  explicit Capacity() = default;
};

} // namespace vulkgraph::exec
