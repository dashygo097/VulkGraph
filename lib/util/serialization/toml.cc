#include "vulkgraph/util/serialization/toml.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/file.hh"
#include <glm/vec3.hpp>
#include <sstream>

namespace vulkgraph::util {

auto Toml::load(const std::filesystem::path &path)
    -> std::optional<toml::table> {
  std::error_code error;
  const auto text = File::readText(path, error);
  if (error) {
    VULKGRAPH_UTIL_WARN("Failed to read TOML file '{}': {}", path.string(),
                        error.message());
    return std::nullopt;
  }
  try {
    return toml::parse(text, path.string());
  } catch (const toml::parse_error &parseError) {
    VULKGRAPH_UTIL_WARN("Failed to parse TOML file '{}': {}", path.string(),
                        parseError.description());
    return std::nullopt;
  }
}

auto Toml::save(const std::filesystem::path &path, const toml::table &data)
    -> bool {
  std::ostringstream text;
  constexpr auto flags =
      toml::toml_formatter::default_flags & ~toml::format_flags::indentation;
  text << toml::toml_formatter{data, flags};
  std::error_code error;
  if (!text || !File::writeText(path, text.str(), error)) {
    VULKGRAPH_UTIL_WARN("Failed to save TOML file '{}': {}", path.string(),
                        error ? error.message() : "formatting failed");
    return false;
  }
  return true;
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
