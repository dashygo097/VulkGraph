#include "vulkgraph/util/io/asset.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/io/runtime_path.hh"
#include <fstream>
#include <sstream>
#include <utility>

namespace vulkgraph::util {

void AssetSystem::update(const AssetDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_UTIL_ERROR("Invalid asset descriptor");
  }

  std::filesystem::path appRoot(desc.appRoot);
  if (appRoot.is_relative()) {
    appRoot = executableDir() / appRoot;
  }
  auto resolvedAppRoot = appRoot.lexically_normal();
  auto resolvedUserRoot = std::filesystem::path(desc.userRoot).lexically_normal();
  app_root_ = std::move(resolvedAppRoot);
  user_root_ = std::move(resolvedUserRoot);

  VULKGRAPH_UTIL_DEBUG("Asset app root: {}", app_root_.string());
  VULKGRAPH_UTIL_DEBUG("Asset user root: {}", user_root_.string());
}

auto AssetSystem::resolve(std::string_view logicalPath) const
    -> std::filesystem::path {
  auto result = tryResolve(logicalPath);

  if (!result) {
    VULKGRAPH_UTIL_ERROR("Asset not found: {}", std::string(logicalPath));
  }

  return *result;
}

auto AssetSystem::tryResolve(std::string_view logicalPath) const
    -> std::optional<std::filesystem::path> {
  auto raw = std::string(logicalPath);

  if (startsWith(raw, "app://")) {
    return resolveFromRoot(app_root_, raw.substr(6));
  }

  if (startsWith(raw, "user://")) {
    return resolveFromRoot(user_root_, raw.substr(7));
  }

  auto path = std::filesystem::path(raw);

  if (path.is_absolute()) {
    auto normalized = path.lexically_normal();

    if (std::filesystem::exists(normalized)) {
      return normalized;
    }

    return std::nullopt;
  }

  if (auto app = resolveFromRoot(app_root_, raw)) {
    return app;
  }

  return std::nullopt;
}

auto AssetSystem::readText(std::string_view logicalPath) const -> std::string {
  auto path = resolve(logicalPath);

  std::ifstream file(path);
  if (!file) {
    VULKGRAPH_UTIL_ERROR("Failed to open text asset: {}", path.string());
  }

  std::ostringstream ss;
  ss << file.rdbuf();
  return ss.str();
}

auto AssetSystem::startsWith(std::string_view value,
                             std::string_view prefix) noexcept -> bool {
  return value.size() >= prefix.size() &&
         value.substr(0, prefix.size()) == prefix;
}

auto AssetSystem::isSafeRelativePath(const std::filesystem::path &path) noexcept
    -> bool {
  if (path.empty() || path.is_absolute()) {
    return false;
  }

  for (const auto &part : path) {
    if (part == "..") {
      return false;
    }
  }

  return true;
}

auto AssetSystem::resolveFromRoot(const std::filesystem::path &root,
                                  std::string_view relativePath) const
    -> std::optional<std::filesystem::path> {
  auto rel = std::filesystem::path(std::string(relativePath));

  if (!isSafeRelativePath(rel)) {
    VULKGRAPH_UTIL_WARN("Unsafe asset path rejected: {}", rel.string());
    return std::nullopt;
  }

  auto candidate = (root / rel).lexically_normal();

  if (std::filesystem::exists(candidate)) {
    return candidate;
  }

  return std::nullopt;
}

auto AssetSystem::resolveWithPrefix(std::string_view prefix,
                                    std::string_view path) const
    -> std::filesystem::path {
  std::string logical;
  logical.reserve(prefix.size() + path.size());
  logical.append(prefix);
  logical.append(path);
  return resolve(logical);
}

} // namespace vulkgraph::util
