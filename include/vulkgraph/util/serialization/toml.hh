#pragma once

#include <cstdint>
#include <filesystem>
#include <glm/fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>
#include <tuple>
#include <type_traits>
#include <utility>

namespace vulkgraph::util {

template <typename T> class Snapshot;
template <typename T> struct SnapshotFields;

class Toml {
public:
  Toml() = delete;

  [[nodiscard]] static auto load(const std::filesystem::path &path)
      -> std::optional<toml::table>;
  [[nodiscard]] static auto save(const std::filesystem::path &path,
                                 const toml::table &data) -> bool;

  template <typename T>
  [[nodiscard]] static auto encode(const T &snapshot) -> toml::table {
    toml::table data;
    std::apply(
        [&](const auto &...field) -> void {
          (write(data, field.first, snapshot.*(field.second)), ...);
        },
        SnapshotFields<T>::fields());
    return data;
  }

  template <typename T>
  [[nodiscard]] static auto decode(const toml::table &data, T &snapshot)
      -> bool {
    auto next = snapshot;
    const bool valid = std::apply(
        [&](const auto &...field) -> bool {
          return (read(data[field.first], next.*(field.second)) && ...);
        },
        SnapshotFields<T>::fields());
    if (!valid || !next.isValid()) {
      return false;
    }
    snapshot = std::move(next);
    return true;
  }

private:
  template <typename T>
  static void write(toml::table &data, std::string_view key, const T &field) {
    if constexpr (std::is_base_of_v<Snapshot<T>, T>) {
      data.insert(key, encode(field));
    } else if constexpr (std::is_enum_v<T>) {
      data.insert(key, static_cast<int64_t>(field));
    } else {
      data.insert(key, field);
    }
  }

  template <typename T>
  static void write(toml::table &data, std::string_view key,
                    const std::optional<T> &field) {
    if (field) {
      write(data, key, *field);
    }
  }

  static void write(toml::table &data, std::string_view key,
                    const glm::vec3 &field);

  template <typename T>
  [[nodiscard]] static auto read(toml::node_view<const toml::node> node,
                                 T &field) -> bool {
    if (!node) {
      return true;
    }
    if constexpr (std::is_base_of_v<Snapshot<T>, T>) {
      const auto *table = node.as_table();
      return table && decode(*table, field);
    } else if constexpr (std::is_enum_v<T>) {
      auto value = static_cast<std::underlying_type_t<T>>(field);
      if (!read(node, value)) {
        return false;
      }
      field = static_cast<T>(value);
      return true;
    } else {
      static_assert(std::is_arithmetic_v<T> || std::is_same_v<T, std::string>,
                    "Unsupported TOML snapshot field type");
      if constexpr (std::is_same_v<T, bool>) {
        if (!node.is_boolean()) {
          return false;
        }
      } else if constexpr (std::is_integral_v<T>) {
        if (!node.is_integer()) {
          return false;
        }
      }
      auto value = node.value<T>();
      if (!value) {
        return false;
      }
      field = std::move(*value);
      return true;
    }
  }

  template <typename T>
  [[nodiscard]] static auto read(toml::node_view<const toml::node> node,
                                 std::optional<T> &field) -> bool {
    if (!node) {
      return true;
    }
    auto next = field.value_or(T{});
    if (!read(node, next)) {
      return false;
    }
    field = std::move(next);
    return true;
  }

  [[nodiscard]] static auto read(toml::node_view<const toml::node> node,
                                 glm::vec3 &field) -> bool;
};

} // namespace vulkgraph::util
