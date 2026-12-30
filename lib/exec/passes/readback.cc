#include "vulkgraph/exec/passes/readback.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/pipe/targets/offscreen.hh"
#include <limits>
#include <utility>
#include <vulkan/vulkan_format_traits.hpp>

namespace vulkgraph::exec {

ReadbackPass::ReadbackPass(std::string name, const core::Device &device,
                           const Pass &source)
    : Pass(std::move(name)), source_(source), buffer_(device) {
  dependsOn(source_);
}

auto ReadbackPass::attachment(VkImageAspectFlagBits aspect) const
    -> const pipe::Attachment & {
  const auto target = source_.resource<const pipe::OffscreenTarget>();
  if (!target) {
    VULKGRAPH_EXEC_ERROR("Readback source '{}' has no offscreen target",
                         source_.name());
  }
  const auto &output = target->get();
  const bool color = aspect == VK_IMAGE_ASPECT_COLOR_BIT;
  if (color ? !output.hasColor() : !output.hasDepthStencil()) {
    VULKGRAPH_EXEC_ERROR("Readback source '{}' has no requested attachment",
                         source_.name());
  }
  return color ? output.color() : output.depthStencil();
}

void ReadbackPass::update(const ReadbackPassDesc &desc) {
  ensureConfigurable();
  if (!desc.isValid()) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' requires one image aspect",
                         name());
  }

  const auto &source = attachment(desc.aspect);
  if ((source.aspects() & desc.aspect) == 0 ||
      (source.usage() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0) {
    VULKGRAPH_EXEC_ERROR(
        "Readback pass '{}' requires a matching aspect and TRANSFER_SRC usage",
        name());
  }

  auto format = source.format();
  if (desc.aspect == VK_IMAGE_ASPECT_STENCIL_BIT) {
    format = VK_FORMAT_S8_UINT;
  } else if (desc.aspect == VK_IMAGE_ASPECT_DEPTH_BIT) {
    switch (format) {
    case VK_FORMAT_D16_UNORM_S8_UINT:
      format = VK_FORMAT_D16_UNORM;
      break;
    case VK_FORMAT_D24_UNORM_S8_UINT:
      format = VK_FORMAT_X8_D24_UNORM_PACK32;
      break;
    case VK_FORMAT_D32_SFLOAT_S8_UINT:
      format = VK_FORMAT_D32_SFLOAT;
      break;
    default:
      break;
    }
  }
  const auto pixelFormat = static_cast<vk::Format>(format);
  const auto blocks = vk::blockExtent(pixelFormat);
  if (blocks[0] != 1 || blocks[1] != 1 || blocks[2] != 1 ||
      vk::blockSize(pixelFormat) == 0) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' has unsupported pixel format {}",
                         name(), static_cast<int>(format));
  }

  desc_ = desc;
  format_ = format;
  recorded_ = false;
  Pass::update();
}

void ReadbackPass::resizing(VkExtent2D) {
  if (format_ == VK_FORMAT_UNDEFINED) {
    VULKGRAPH_EXEC_ERROR("Configure readback pass '{}' before rendering",
                         name());
  }
  const auto extent = attachment(desc_.aspect).extent();
  const auto pixelSize = vk::blockSize(static_cast<vk::Format>(format_));
  if (extent.width == 0 || extent.height == 0 ||
      extent.width > std::numeric_limits<std::size_t>::max() / pixelSize) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' has an invalid source extent",
                         name());
  }
  const auto rowPitch = static_cast<std::size_t>(extent.width) * pixelSize;
  if (extent.height > std::numeric_limits<std::size_t>::max() / rowPitch) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' exceeds the host address space",
                         name());
  }
  const auto size = rowPitch * extent.height;
  if (buffer_.size() != size) {
    buffer_.update(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
  }
  extent_ = extent;
  row_pitch_ = rowPitch;
  recorded_ = false;
}

void ReadbackPass::onRecord(VkCommandBuffer commands) {
  const auto &source = attachment(desc_.aspect);
  const auto extent = source.extent();
  if (!buffer_.isValid() || source.image() == VK_NULL_HANDLE ||
      extent.width != extent_.width || extent.height != extent_.height) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' needs a resolved source image",
                         name());
  }

  VkImageMemoryBarrier imageBarrier{};
  imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  imageBarrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
  imageBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  imageBarrier.oldLayout = source.outputLayout();
  imageBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  imageBarrier.image = source.image();
  imageBarrier.subresourceRange = {source.aspects(), 0, 1, 0, 1};

  VkBufferMemoryBarrier bufferBarrier{};
  bufferBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  bufferBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  bufferBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  bufferBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bufferBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bufferBarrier.buffer = buffer_.buffer();
  bufferBarrier.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1,
                       &bufferBarrier, 1, &imageBarrier);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {desc_.aspect, 0, 0, 1};
  copy.imageExtent = {extent.width, extent.height, 1};
  vkCmdCopyImageToBuffer(commands, source.image(), imageBarrier.newLayout,
                         buffer_.buffer(), 1, &copy);

  std::swap(imageBarrier.oldLayout, imageBarrier.newLayout);
  imageBarrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  imageBarrier.dstAccessMask =
      VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  bufferBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT |
                           VK_PIPELINE_STAGE_HOST_BIT,
                       0, 0, nullptr, 1, &bufferBarrier, 1, &imageBarrier);
  recorded_ = true;
}

auto ReadbackPass::read() -> ReadbackImage {
  if (!recorded_) {
    VULKGRAPH_EXEC_ERROR("Readback pass '{}' has no recorded copy", name());
  }

  ReadbackImage image{};
  image.extent = extent_;
  image.format = format_;
  image.rowPitch = row_pitch_;
  image.pixels.resize(static_cast<std::size_t>(buffer_.size()));
  buffer_.read(image.pixels.data(), buffer_.size());
  return image;
}

} // namespace vulkgraph::exec
