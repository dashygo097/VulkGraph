#pragma once

#include <cstdint>
#include <string>

namespace vulkgraph::ui {

enum class SelectionType {
  None,
  Mesh,
  Instance,
  Material,
  Resource,
  UniformBuffer,
  Texture,
  Cubemap,
  Pass,
};

struct Selection {
  SelectionType type{SelectionType::None};
  std::string name{};
  uint64_t instance{0};
};

} // namespace vulkgraph::ui
