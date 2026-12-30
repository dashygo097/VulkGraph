#pragma once

#include "vulkgraph/exec/pass.hh"
#include "vulkgraph/pipe/attachment.hh"
#include "vulkgraph/res/buffer.hh"
#include <cstddef>
#include <string>
#include <vector>

namespace vulkgraph::exec {

struct ReadbackPassDesc {
  VkImageAspectFlagBits aspect{VK_IMAGE_ASPECT_COLOR_BIT};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return aspect == VK_IMAGE_ASPECT_COLOR_BIT ||
           aspect == VK_IMAGE_ASPECT_DEPTH_BIT ||
           aspect == VK_IMAGE_ASPECT_STENCIL_BIT;
  }
};

struct ReadbackImage {
  VkExtent2D extent{};
  VkFormat format{VK_FORMAT_UNDEFINED};
  std::size_t rowPitch{};
  std::vector<std::byte> pixels{};
};

class ReadbackPass final : public Pass {
public:
  explicit ReadbackPass(std::string name, const core::Device &device,
                        const Pass &source);
  ~ReadbackPass() override = default;

  void update(const ReadbackPassDesc &desc);

  [[nodiscard]] auto read() -> ReadbackImage;

private:
  [[nodiscard]] auto requiredQueueFlags() const noexcept
      -> VkQueueFlags override {
    return VK_QUEUE_TRANSFER_BIT;
  }
  void resizing(VkExtent2D) override;
  void onRecord(VkCommandBuffer commands) override;

  [[nodiscard]] auto attachment(VkImageAspectFlagBits aspect) const
      -> const pipe::Attachment &;

  // dependencies
  const Pass &source_;

  // components
  ReadbackPassDesc desc_{};
  res::Buffer buffer_;

  // states
  VkExtent2D extent_{};
  VkFormat format_{VK_FORMAT_UNDEFINED};
  std::size_t row_pitch_{};
  bool recorded_{false};
};

} // namespace vulkgraph::exec
