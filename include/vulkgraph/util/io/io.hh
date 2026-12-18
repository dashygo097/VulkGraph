#pragma once

#include "vulkgraph/logger.hh"
#include <fstream>

namespace vulkgraph::util {

static auto fread_char(const std::string &path) -> std::vector<char> {
  std::ifstream file(path, std::ios::ate | std::ios::binary);
  if (!file.is_open()) {
    VULKGRAPH_UTIL_ERROR("Failed to open file: {}", path);
  }
  auto fileSize = static_cast<size_t>(file.tellg());
  std::vector<char> buffer(fileSize);
  file.seekg(0);
  file.read(buffer.data(), fileSize);
  file.close();
  VULKGRAPH_UTIL_DEBUG("Read {} bytes from file: {}", fileSize, path);
  return buffer;
};

static auto fread_uint32(const std::string &path) -> std::vector<uint32_t> {
  std::ifstream file(path, std::ios::ate | std::ios::binary);
  if (!file.is_open()) {
    VULKGRAPH_UTIL_ERROR("Failed to open file: {}", path);
  }
  auto size = static_cast<size_t>(file.tellg());
  std::vector<uint32_t> buf(size / 4);
  file.seekg(0);
  file.read(reinterpret_cast<char *>(buf.data()), size);
  VULKGRAPH_UTIL_DEBUG("Read {} bytes ({} uint32_t) from file: {}", size,
                       buf.size(), path);
  return buf;
}

static auto fread_string(const std::string &path) -> std::string {
  std::ifstream f(path);
  if (!f.is_open()) {
    VULKGRAPH_UTIL_ERROR("Failed to open file: {}", path);
  }
  VULKGRAPH_UTIL_DEBUG("Read shader source from file: {}", path);
  return std::string{(std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>()};
}

static void fwrite_string(const std::string &path, const std::string &content) {
  std::ofstream f(path, std::ios::out | std::ios::trunc);
  if (!f.is_open()) {
    VULKGRAPH_UTIL_WARN("Could not write shader source to: {}", path);
    return;
  }
  f << content;
  VULKGRAPH_UTIL_INFO("Shader source saved to: {}", path);
}

} // namespace vulkgraph::util
