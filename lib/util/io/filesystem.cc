#include "vulkgraph/util/io/filesystem.hh"
#include "vulkgraph/logger.hh"

#include <string>
#include <utility>

#if defined(__APPLE__)
#include <cstring>
#include <mach-o/dyld.h>

#elif defined(__linux__)
#include <unistd.h>
#include <vector>

#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#endif

namespace vulkgraph::util {

void FileSystem::update(const FileSystemDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_UTIL_ERROR("Invalid file system descriptor");
  }

  std::error_code error;
  auto appRoot = desc.appRoot;
  if (appRoot.is_relative()) {
    appRoot = executableDirectory(error) / appRoot;
  }
  if (!error) {
    appRoot = std::filesystem::weakly_canonical(appRoot, error);
  }
  if (error) {
    VULKGRAPH_UTIL_ERROR("Could not resolve app root '{}': {}",
                         desc.appRoot.string(), error.message());
  }

  auto userRoot = std::filesystem::absolute(desc.userRoot, error);
  if (!error) {
    userRoot = std::filesystem::weakly_canonical(userRoot, error);
  }
  if (error) {
    VULKGRAPH_UTIL_ERROR("Could not resolve user root '{}': {}",
                         desc.userRoot.string(), error.message());
  }

  app_root_ = std::move(appRoot);
  user_root_ = std::move(userRoot);
  VULKGRAPH_UTIL_DEBUG("App root: {}", app_root_.string());
  VULKGRAPH_UTIL_DEBUG("User root: {}", user_root_.string());
}

auto FileSystem::resolve(std::string_view path) const -> std::filesystem::path {
  std::error_code error;
  auto result = tryResolve(path, error);
  if (!result) {
    VULKGRAPH_UTIL_ERROR("Could not resolve '{}': {}", path, error.message());
  }
  return std::move(*result);
}

auto FileSystem::tryResolve(std::string_view path, std::error_code &error) const
    -> std::optional<std::filesystem::path> {
  const auto scheme = path.find("://");
  std::string_view prefix;
  if (scheme != std::string_view::npos) {
    prefix = path.substr(0, scheme);
    if (prefix != "app" && prefix != "user") {
      error = std::make_error_code(std::errc::invalid_argument);
      return std::nullopt;
    }
    path.remove_prefix(scheme + 3);
  }

  if (path.empty() || path.find('\0') != std::string_view::npos) {
    error = std::make_error_code(std::errc::invalid_argument);
    return std::nullopt;
  }

  const std::filesystem::path input{path};
  if (scheme == std::string_view::npos && input.is_absolute()) {
    auto result = std::filesystem::canonical(input, error);
    if (error) {
      return std::nullopt;
    }
    return result;
  }

  const auto &root = prefix == "user" ? user_root_ : app_root_;
  if (input.has_root_path() || root.empty()) {
    error = std::make_error_code(std::errc::invalid_argument);
    return std::nullopt;
  }
  for (const auto &part : input) {
    if (part == "..") {
      error = std::make_error_code(std::errc::permission_denied);
      return std::nullopt;
    }
  }

  auto result = std::filesystem::canonical(root / input, error);
  if (error) {
    return std::nullopt;
  }
  const auto relative = result.lexically_relative(root);
  if (relative.empty() || *relative.begin() == "..") {
    error = std::make_error_code(std::errc::permission_denied);
    return std::nullopt;
  }
  return result;
}

auto FileSystem::list(std::string_view directory, std::error_code &error) const
    -> std::vector<DirectoryEntry> {
  const auto path = tryResolve(directory, error);
  if (!path) {
    return {};
  }
  std::vector<DirectoryEntry> entries;
  std::filesystem::directory_iterator current(*path, error);
  const std::filesystem::directory_iterator end;
  for (; !error && current != end; current.increment(error)) {
    std::error_code statusError;
    const auto status = current->symlink_status(statusError);
    if (statusError) {
      continue;
    }
    const bool symlink = std::filesystem::is_symlink(status);
    const auto type =
        symlink ? current->status(statusError).type() : status.type();
    std::optional<std::uintmax_t> size;
    if (type == std::filesystem::file_type::regular && !symlink) {
      const auto bytes = current->file_size(statusError);
      if (!statusError) {
        size = bytes;
      }
    }
    entries.push_back({current->path().filename().string(),
                       statusError && symlink ? status.type() : type, symlink,
                       size});
  }
  if (error) {
    return {};
  }
  return entries;
}

auto FileSystem::createDirectory(std::string_view directory,
                                 const std::filesystem::path &name,
                                 std::error_code &error) const -> bool {
  if (name.empty() || name.has_parent_path() || name.has_root_path() ||
      name == "." || name == ".." ||
      name.native().find(std::filesystem::path::value_type{}) !=
          std::filesystem::path::string_type::npos) {
    error = std::make_error_code(std::errc::invalid_argument);
    return false;
  }
  const auto path = tryResolve(directory, error);
  return path && std::filesystem::create_directory(*path / name, error);
}

auto FileSystem::executableDirectory(std::error_code &error)
    -> std::filesystem::path {
  std::filesystem::path executable;
#if defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);

  std::string path(size, '\0');
  if (_NSGetExecutablePath(path.data(), &size) == 0) {
    path.resize(std::strlen(path.c_str()));
    executable = path;
  }
#elif defined(__linux__)
  std::vector<char> path(4096);
  while (true) {
    const auto count = readlink("/proc/self/exe", path.data(), path.size());
    if (count < 0) {
      break;
    }

    if (static_cast<size_t>(count) < path.size()) {
      executable = std::string(path.data(), static_cast<size_t>(count));
      break;
    }

    path.resize(path.size() * 2);
  }
#elif defined(_WIN32)
  std::string path(MAX_PATH, '\0');
  while (true) {
    const auto count = GetModuleFileNameA(nullptr, path.data(),
                                          static_cast<DWORD>(path.size()));
    if (count == 0) {
      break;
    }

    if (count < path.size()) {
      path.resize(count);
      executable = path;
      break;
    }

    path.resize(path.size() * 2);
  }
#endif

  if (!executable.empty()) {
    auto path = std::filesystem::weakly_canonical(executable, error);
    if (!error) {
      return path.parent_path();
    }
  }
  return std::filesystem::current_path(error);
}

} // namespace vulkgraph::util
