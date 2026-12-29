#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace vulkgraph::util {

class File {
public:
  File() = delete;

  [[nodiscard]] static auto readText(const std::filesystem::path &path,
                                     std::error_code &error) -> std::string;
  [[nodiscard]] static auto readBytes(const std::filesystem::path &path,
                                      std::error_code &error)
      -> std::vector<std::byte>;
  [[nodiscard]] static auto writeText(const std::filesystem::path &path,
                                      std::string_view text,
                                      std::error_code &error) -> bool;
  [[nodiscard]] static auto writeBytes(const std::filesystem::path &path,
                                       const std::vector<std::byte> &bytes,
                                       std::error_code &error) -> bool;

private:
  static auto write(const std::filesystem::path &path, const char *data,
                    std::size_t size, std::error_code &error) -> bool;

  template <typename Buffer>
  static auto read(const std::filesystem::path &path, std::error_code &error)
      -> Buffer;
};

} // namespace vulkgraph::util
