#pragma once

#include "vulkgraph/logger.hh"
#include <any>
#include <utility>

namespace vulkgraph::scene {

class Material {
public:
  template <typename T> explicit Material(T data) : data_(std::move(data)) {}

  template <typename T> [[nodiscard]] auto data() const -> const T & {
    const auto *data = std::any_cast<T>(&data_);
    if (!data) {
      VULKGRAPH_SCENE_ERROR("Material data has the wrong type");
    }
    return *data;
  }

private:
  std::any data_;
};

} // namespace vulkgraph::scene
