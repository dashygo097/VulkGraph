#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace vulkgraph::util {

struct FileSystemDesc {
  std::filesystem::path appRoot{"assets"};
  std::filesystem::path userRoot{"."};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return !appRoot.empty() && !userRoot.empty();
  }
};

struct DirectoryEntry {
  std::string name;
  std::filesystem::file_type type{std::filesystem::file_type::none};
  bool symlink{false};
  std::optional<std::uintmax_t> size;
};

class FileSystem {
public:
  void update(const FileSystemDesc &desc);

  [[nodiscard]] auto appRoot() const noexcept -> const std::filesystem::path & {
    return app_root_;
  }
  [[nodiscard]] auto userRoot() const noexcept
      -> const std::filesystem::path & {
    return user_root_;
  }

  [[nodiscard]] auto resolve(std::string_view path) const
      -> std::filesystem::path;
  [[nodiscard]] auto tryResolve(std::string_view path,
                                std::error_code &error) const
      -> std::optional<std::filesystem::path>;
  [[nodiscard]] auto list(std::string_view directory,
                          std::error_code &error) const
      -> std::vector<DirectoryEntry>;
  [[nodiscard]] auto createDirectory(std::string_view directory,
                                     const std::filesystem::path &name,
                                     std::error_code &error) const -> bool;

private:
  // components
  std::filesystem::path app_root_;
  std::filesystem::path user_root_;

  [[nodiscard]] static auto executableDirectory(std::error_code &error)
      -> std::filesystem::path;
};

} // namespace vulkgraph::util
