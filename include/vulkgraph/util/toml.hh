#pragma once

#include <filesystem>
#include <optional>
#include <toml++/toml.hpp>
#include <type_traits>

namespace vulkgraph::util {

template <typename T>
[[nodiscard]] auto readToml(toml::node_view<const toml::node> node, T &field)
    -> bool {
  if (!node) {
    return true;
  }
  if constexpr (std::is_same_v<T, bool>) {
    if (!node.is_boolean()) {
      return false;
    }
  } else if constexpr (std::is_integral_v<T>) {
    if (!node.is_integer()) {
      return false;
    }
  }
  const auto value = node.value<T>();
  if (!value) {
    return false;
  }
  field = *value;
  return true;
}

[[nodiscard]] auto loadTomlFile(const std::filesystem::path &path)
    -> std::optional<toml::table>;

[[nodiscard]] auto saveTomlFile(const std::filesystem::path &path,
                                const toml::table &data) -> bool;

} // namespace vulkgraph::util
