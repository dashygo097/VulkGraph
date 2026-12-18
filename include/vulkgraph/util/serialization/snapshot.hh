#pragma once

#include "vulkgraph/util/serialization/toml.hh"
#include <filesystem>
#include <string_view>
#include <tuple>
#include <utility>

namespace vulkgraph::util {

template <typename T> class Snapshot {
public:
  [[nodiscard]] auto load(const std::filesystem::path &path) -> bool {
    const auto data = Toml::load(path);
    return data && Toml::decode(*data, static_cast<T &>(*this));
  }

  [[nodiscard]] auto save(const std::filesystem::path &path) const -> bool {
    return Toml::save(path, Toml::encode(static_cast<const T &>(*this)));
  }

  [[nodiscard]] auto isValid() const noexcept -> bool { return true; }
};

} // namespace vulkgraph::util

#define VULKGRAPH_SNAPSHOT_FIELD(Member)                                       \
  std::pair { std::string_view{#Member}, &SnapshotType::Member }

#define VULKGRAPH_SNAPSHOT_FIELDS(Type, ...)                                   \
  template <> struct vulkgraph::util::SnapshotFields<Type> {                   \
    using SnapshotType = Type;                                                 \
                                                                               \
    [[nodiscard]] static constexpr auto fields() noexcept {                    \
      return std::make_tuple(__VA_ARGS__);                                     \
    }                                                                          \
  }
