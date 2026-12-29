#include "vulkgraph/pipe/pipeline_cache.hh"
#include "vulkgraph/logger.hh"
#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <spdlog/fmt/fmt.h>
#include <utility>

namespace vulkgraph::pipe {

PipelineCache::PipelineCache(const core::Device &device) noexcept
    : device_(device) {}

PipelineCache::~PipelineCache() = default;

void PipelineCache::create() { restore({}); }

void PipelineCache::restore(const PipelineCacheSnapshot &snapshot) {
  const auto &bytes = snapshot.bytes;
  VkPipelineCacheCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;

  constexpr std::size_t uuidOffset = 16;
  constexpr std::size_t headerSize = uuidOffset + VK_UUID_SIZE;
  if (bytes.size() >= headerSize) {
    std::array<uint32_t, 4> fields{};
    for (std::size_t field = 0; field < fields.size(); ++field) {
      for (std::size_t byte = 0; byte < 4; ++byte) {
        fields[field] |= std::to_integer<uint32_t>(bytes[field * 4 + byte])
                         << (byte * 8);
      }
    }

    const auto &device = device_.properties();
    if (fields[0] == headerSize &&
        fields[1] == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
        fields[2] == device.vendorID && fields[3] == device.deviceID &&
        std::memcmp(bytes.data() + uuidOffset, device.pipelineCacheUUID,
                    VK_UUID_SIZE) == 0) {
      info.initialDataSize = bytes.size();
      info.pInitialData = bytes.data();
    }
  }

  if (!bytes.empty() && info.initialDataSize == 0) {
    VULKGRAPH_PIPE_DEBUG("Ignoring incompatible pipeline cache data");
    if (cache_) {
      return;
    }
  }

  const auto device = device_.device();
  VkPipelineCache cache = VK_NULL_HANDLE;
  const auto result = vkCreatePipelineCache(device, &info, nullptr, &cache);
  if (result != VK_SUCCESS) {
    VULKGRAPH_PIPE_WARN("Failed to create pipeline cache. VkResult: {}",
                        static_cast<int>(result));
    return;
  }
  cache_ =
      vk::UniquePipelineCache{vk::PipelineCache{cache}, vk::Device{device}};
  VULKGRAPH_PIPE_DEBUG("Created pipeline cache with {} bytes of initial data",
                       info.initialDataSize);
}

void PipelineCache::destroy() noexcept { cache_.reset(); }

auto PipelineCache::snapshot() const -> PipelineCacheSnapshot {
  if (!cache_) {
    return {};
  }

  const auto device = device_.device();
  for (;;) {
    std::size_t size = 0;
    auto result = vkGetPipelineCacheData(device, cache(), &size, nullptr);
    if (result != VK_SUCCESS) {
      VULKGRAPH_PIPE_WARN("Failed to query pipeline cache size. VkResult: {}",
                          static_cast<int>(result));
      return {};
    }
    if (size == 0) {
      return {};
    }

    std::vector<std::byte> bytes(size);
    result = vkGetPipelineCacheData(device, cache(), &size, bytes.data());
    if (result == VK_INCOMPLETE) {
      continue;
    }
    if (result != VK_SUCCESS) {
      VULKGRAPH_PIPE_WARN("Failed to read pipeline cache. VkResult: {}",
                          static_cast<int>(result));
      return {};
    }
    bytes.resize(size);
    return {std::move(bytes)};
  }
}

auto PipelineCache::key() const -> std::string {
  const auto &properties = device_.properties();
  auto key =
      fmt::format("{:04x}-{:04x}-", properties.vendorID, properties.deviceID);
  for (const auto byte : properties.pipelineCacheUUID) {
    fmt::format_to(std::back_inserter(key), "{:02x}", byte);
  }
  return key;
}

} // namespace vulkgraph::pipe
