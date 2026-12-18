#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace vulkgraph::util {

struct AssetDesc {
  std::string appRoot{"assets"};
  std::string userRoot{"."};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return !appRoot.empty() && !userRoot.empty();
  }
};

class AssetSystem {
public:
  AssetSystem() = default;

  AssetSystem(const AssetSystem &) = delete;
  auto operator=(const AssetSystem &) -> AssetSystem & = delete;

  void update(const AssetDesc &desc);

  [[nodiscard]] auto appRoot() const noexcept -> const std::filesystem::path & {
    return app_root_;
  }
  [[nodiscard]] auto userRoot() const noexcept
      -> const std::filesystem::path & {
    return user_root_;
  }

  [[nodiscard]] auto resolve(std::string_view logicalPath) const
      -> std::filesystem::path;

  [[nodiscard]] auto tryResolve(std::string_view logicalPath) const
      -> std::optional<std::filesystem::path>;

  [[nodiscard]] auto resolveApp(std::string_view path) const
      -> std::filesystem::path {
    return resolveWithPrefix("app://", path);
  }

  [[nodiscard]] auto resolveUser(std::string_view path) const
      -> std::filesystem::path {
    return resolveWithPrefix("user://", path);
  }

  [[nodiscard]] auto readText(std::string_view logicalPath) const
      -> std::string;

private:
  // components
  std::filesystem::path app_root_{"assets"};
  std::filesystem::path user_root_{"."};

  // helpers
  [[nodiscard]] static auto startsWith(std::string_view value,
                                       std::string_view prefix) noexcept
      -> bool;

  [[nodiscard]] static auto
  isSafeRelativePath(const std::filesystem::path &path) noexcept -> bool;

  [[nodiscard]] auto resolveFromRoot(const std::filesystem::path &root,
                                     std::string_view relativePath) const
      -> std::optional<std::filesystem::path>;

  [[nodiscard]] auto resolveWithPrefix(std::string_view prefix,
                                       std::string_view path) const
      -> std::filesystem::path;
};

} // namespace vulkgraph::util
