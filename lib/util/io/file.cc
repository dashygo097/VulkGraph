#include "vulkgraph/util/io/file.hh"
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <limits>

namespace vulkgraph::util {

template <typename Buffer>
auto File::read(const std::filesystem::path &path, std::error_code &error)
    -> Buffer {
  const auto status = std::filesystem::status(path, error);
  if (error) {
    return {};
  }
  if (!std::filesystem::exists(status)) {
    error = std::make_error_code(std::errc::no_such_file_or_directory);
    return {};
  }
  if (!std::filesystem::is_regular_file(status)) {
    error = std::make_error_code(std::filesystem::is_directory(status)
                                     ? std::errc::is_a_directory
                                     : std::errc::invalid_argument);
    return {};
  }

  errno = 0;
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) {
    error = errno ? std::error_code(errno, std::generic_category())
                  : std::make_error_code(std::errc::io_error);
    return {};
  }

  const std::streamoff size = file.tellg();
  if (size < 0 || !file.seekg(0)) {
    error = std::make_error_code(std::errc::io_error);
    return {};
  }

  Buffer buffer;
  const auto length = static_cast<std::uintmax_t>(size);
  if (length > buffer.max_size() ||
      length > std::numeric_limits<std::streamsize>::max()) {
    error = std::make_error_code(std::errc::file_too_large);
    return {};
  }

  buffer.resize(static_cast<typename Buffer::size_type>(length));
  if (!buffer.empty() && !file.read(reinterpret_cast<char *>(buffer.data()),
                                    static_cast<std::streamsize>(length))) {
    error = std::make_error_code(std::errc::io_error);
    return {};
  }
  return buffer;
}

auto File::readText(const std::filesystem::path &path, std::error_code &error)
    -> std::string {
  return read<std::string>(path, error);
}

auto File::readBytes(const std::filesystem::path &path, std::error_code &error)
    -> std::vector<std::byte> {
  return read<std::vector<std::byte>>(path, error);
}

auto File::writeText(const std::filesystem::path &path, std::string_view text,
                     std::error_code &error) -> bool {
  return write(path, text.data(), text.size(), error);
}

auto File::writeBytes(const std::filesystem::path &path,
                      const std::vector<std::byte> &bytes,
                      std::error_code &error) -> bool {
  return write(path, reinterpret_cast<const char *>(bytes.data()), bytes.size(),
               error);
}

auto File::write(const std::filesystem::path &path, const char *data,
                 std::size_t size, std::error_code &error) -> bool {
  if (!path.has_filename()) {
    error = std::make_error_code(std::errc::invalid_argument);
    return false;
  }
  if (size > std::numeric_limits<std::streamsize>::max()) {
    error = std::make_error_code(std::errc::file_too_large);
    return false;
  }

  auto target = std::filesystem::absolute(path, error);
  if (error) {
    return false;
  }
  auto status = std::filesystem::symlink_status(target, error);
  if (status.type() == std::filesystem::file_type::not_found) {
    error.clear();
  } else if (!error && std::filesystem::is_symlink(status)) {
    target = std::filesystem::canonical(target, error);
    if (error) {
      return false;
    }
    status = std::filesystem::status(target, error);
  }
  if (error) {
    return false;
  }
  if (std::filesystem::exists(status) &&
      !std::filesystem::is_regular_file(status)) {
    error = std::make_error_code(std::filesystem::is_directory(status)
                                     ? std::errc::is_a_directory
                                     : std::errc::invalid_argument);
    return false;
  }

  static std::atomic_uint64_t sequence{0};
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  std::filesystem::path staging;
  do {
    staging =
        target.parent_path() /
        (".vulkgraph-tmp-" + std::to_string(stamp) + "-" +
         std::to_string(sequence.fetch_add(1, std::memory_order_relaxed)));
    if (std::filesystem::create_directory(staging, error)) {
      break;
    }
    if (error && error != std::errc::file_exists) {
      return false;
    }
  } while (true);

  const auto temporary = staging / "content";
  {
    errno = 0;
    std::ofstream file(temporary, std::ios::binary);
    if (file) {
      if (size != 0) {
        file.write(data, static_cast<std::streamsize>(size));
      }
      file.close();
    }
    if (!file) {
      error = errno ? std::error_code(errno, std::generic_category())
                    : std::make_error_code(std::errc::io_error);
    }
  }
  if (!error && std::filesystem::is_regular_file(status)) {
    std::filesystem::permissions(temporary, status.permissions(), error);
  }
  if (!error) {
    std::filesystem::rename(temporary, target, error);
  }

  std::error_code cleanupError;
  std::filesystem::remove(temporary, cleanupError);
  std::filesystem::remove(staging, cleanupError);
  return !error;
}

} // namespace vulkgraph::util
