#include "vulkgraph/util/serialization/toml.hh"
#include "vulkgraph/logger.hh"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <glm/vec3.hpp>
#include <string>

namespace vulkgraph::util {

auto Toml::load(const std::filesystem::path &path)
    -> std::optional<toml::table> {
  try {
    return toml::parse_file(path.string());
  } catch (const toml::parse_error &error) {
    VULKGRAPH_UTIL_WARN("Failed to parse TOML file '{}': {}", path.string(),
                        error.description());
    return std::nullopt;
  }
}

auto Toml::save(const std::filesystem::path &path, const toml::table &data)
    -> bool {
  static std::atomic<uint64_t> sequence{0};
  auto staging = path;
  staging += ".tmp-" +
             std::to_string(
                 std::chrono::steady_clock::now().time_since_epoch().count()) +
             "-" +
             std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));

  std::error_code error;
  if (!std::filesystem::create_directory(staging, error)) {
    VULKGRAPH_UTIL_WARN(
        "Failed to create staging directory for TOML file '{}': {}",
        path.string(), error ? error.message() : "directory exists");
    return false;
  }

  const auto temporary = staging / path.filename();
  std::ofstream file(temporary);
  constexpr auto flags =
      toml::toml_formatter::default_flags & ~toml::format_flags::indentation;
  file << toml::toml_formatter{data, flags};
  file.close();
  bool saved = false;
  if (file) {
    std::filesystem::rename(temporary, path, error);
    saved = !error;
  }

  if (!saved) {
    VULKGRAPH_UTIL_WARN("Failed to save TOML file '{}': {}", path.string(),
                        error ? error.message() : "write failed");
  }

  std::error_code cleanupError;
  std::filesystem::remove(temporary, cleanupError);
  std::filesystem::remove(staging, cleanupError);
  return saved;
}

void Toml::write(toml::table &data, std::string_view key,
                 const glm::vec3 &field) {
  data.insert(key, toml::array{field.x, field.y, field.z});
}

auto Toml::read(toml::node_view<const toml::node> node, glm::vec3 &field)
    -> bool {
  if (!node) {
    return true;
  }
  const auto *array = node.as_array();
  if (!array || array->size() != 3) {
    return false;
  }
  const auto x = (*array)[0].value<float>();
  const auto y = (*array)[1].value<float>();
  const auto z = (*array)[2].value<float>();
  if (!x || !y || !z) {
    return false;
  }
  field = glm::vec3{*x, *y, *z};
  return true;
}

} // namespace vulkgraph::util
