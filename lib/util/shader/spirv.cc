#include "vulkgraph/util/shader/spirv.hh"
#include "vulkgraph/util/io/file.hh"
#include <cstdint>
#include <cstring>
#include <system_error>

namespace vulkgraph::util {

auto SpvCompiler::compile(const SpvCompileDesc &desc) -> ShaderCompileResult {
  ShaderCompileResult result{};
  if (!desc.isValid()) {
    result.error = "SPIR-V file path is empty";
    return result;
  }

  std::error_code error;
  const auto bytes = File::readBytes(desc.path, error);
  if (error) {
    result.error = "could not read SPIR-V file '" + desc.path.string() +
                   "': " + error.message();
    return result;
  }

  constexpr auto wordSize = sizeof(uint32_t);
  constexpr auto headerSize = 5 * wordSize;
  if (bytes.size() < headerSize || bytes.size() % wordSize != 0) {
    result.error = "invalid SPIR-V file size: '" + desc.path.string() + "'";
    return result;
  }

  constexpr uint32_t magic = 0x07230203;
  constexpr uint32_t swappedMagic = 0x03022307;
  uint32_t firstWord{};
  std::memcpy(&firstWord, bytes.data(), wordSize);
  if (firstWord != magic && firstWord != swappedMagic) {
    result.error = "invalid SPIR-V magic number: '" + desc.path.string() + "'";
    return result;
  }

  result.spv.resize(bytes.size() / wordSize);
  std::memcpy(result.spv.data(), bytes.data(), bytes.size());
  if (firstWord == swappedMagic) {
    for (auto &word : result.spv) {
      word = (word >> 24) | ((word >> 8) & 0x0000ff00u) |
             ((word << 8) & 0x00ff0000u) | (word << 24);
    }
  }

  result.success = true;
  return result;
}

} // namespace vulkgraph::util
