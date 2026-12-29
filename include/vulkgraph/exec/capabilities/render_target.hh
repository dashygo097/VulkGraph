#pragma once

#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <cstdint>
#include <memory>

namespace vulkgraph::exec {

class RenderTargetCapability {
public:
  virtual ~RenderTargetCapability() = default;

  [[nodiscard]] virtual auto target(uint32_t) const
      -> const pipe::OffscreenTarget & {
    if (!target_) {
      VULKGRAPH_EXEC_ERROR("Render target requested before initialization");
    }

    return *target_;
  }

protected:
  // components
  std::unique_ptr<pipe::OffscreenTarget> target_{};
};

} // namespace vulkgraph::exec
