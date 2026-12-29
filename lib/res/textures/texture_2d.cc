#include "vulkgraph/res/textures/texture_2d.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/res/buffer.hh"
#include <limits>

namespace vulkgraph::res {

Texture2D::Texture2D(const core::Device &device,
                     const core::CommandPool &commandPool)
    : Texture(device), device_(device), command_pool_(commandPool) {}

void Texture2D::update(const Texture2DDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_RES_ERROR("Texture2D requires a valid single-layer 2D image");
  }

  try {
    Texture::create(desc.image, desc.view);
    if (desc.layout != image_.layout()) {
      auto commands = command_pool_.allocate();
      commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
      barrier(commands.buffer(), image_.layout(), desc.layout);
      commands.end();
      commands.submitAndWait();
      image_.layout(desc.layout);
    }

    if (desc.sampler) {
      sampler_.emplace(device_).update(*desc.sampler);
    } else {
      sampler_.reset();
    }
    desc_ = desc;
  } catch (...) {
    destroy();
    throw;
  }
}

void Texture2D::upload(const std::vector<uint8_t> &pixels,
                       std::optional<VkImageLayout> layout) {
  if (!hasImage() || image_.mipLevels() != 1 ||
      desc_.image.samples != VK_SAMPLE_COUNT_1_BIT ||
      image_.aspects() != VK_IMAGE_ASPECT_COLOR_BIT ||
      !(image_.usage() & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
    VULKGRAPH_RES_ERROR(
        "Texture2D upload requires a single-mip transfer destination");
  }

  unsigned channels{};
  switch (format()) {
  case VK_FORMAT_R8_UNORM:
  case VK_FORMAT_R8_SRGB:
    channels = 1;
    break;
  case VK_FORMAT_R8G8_UNORM:
  case VK_FORMAT_R8G8_SRGB:
    channels = 2;
    break;
  case VK_FORMAT_R8G8B8_UNORM:
  case VK_FORMAT_R8G8B8_SRGB:
    channels = 3;
    break;
  case VK_FORMAT_R8G8B8A8_UNORM:
  case VK_FORMAT_R8G8B8A8_SRGB:
    channels = 4;
    break;
  default:
    VULKGRAPH_RES_ERROR(
        "Texture2D upload requires an 8-bit UNORM or sRGB format");
  }
  const auto texels = uint64_t{width()} * height();
  if (texels > std::numeric_limits<size_t>::max() / channels ||
      pixels.size() != texels * channels) {
    VULKGRAPH_RES_ERROR("Texture2D pixel size does not match the image");
  }

  constexpr auto transferLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  const auto source = image_.layout();
  const auto target = layout.value_or(
      source == VK_IMAGE_LAYOUT_UNDEFINED ? transferLayout : source);
  if (target == VK_IMAGE_LAYOUT_UNDEFINED) {
    VULKGRAPH_RES_ERROR("Texture2D upload requires a defined target layout");
  }

  Buffer staging(device_);
  staging.update(pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  staging.write(pixels.data(), pixels.size());

  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  barrier(commands.buffer(), source, transferLayout);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {width(), height(), 1};
  vkCmdCopyBufferToImage(commands.buffer(), staging.buffer(), image_.image(),
                         transferLayout, 1, &copy);

  if (target != transferLayout) {
    barrier(commands.buffer(), transferLayout, target);
  }
  commands.end();
  commands.submitAndWait();
  image_.layout(target);
}

void Texture2D::barrier(VkCommandBuffer commands, VkImageLayout source,
                        VkImageLayout target) const {
  VkImageUsageFlags usage = 0;
  VkAccessFlags access = 0;
  VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  switch (target) {
  case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
    usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    access = VK_ACCESS_TRANSFER_WRITE_BIT;
    stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    break;
  case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
    usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    access = VK_ACCESS_TRANSFER_READ_BIT;
    stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    break;
  case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
    usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    access = VK_ACCESS_SHADER_READ_BIT;
    break;
  case VK_IMAGE_LAYOUT_GENERAL:
    usage = VK_IMAGE_USAGE_STORAGE_BIT;
    access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    break;
  case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
    usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
             VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    break;
  case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
    usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    access = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
             VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    stage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    break;
  case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
    usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    access =
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    break;
  default:
    VULKGRAPH_RES_ERROR("Unsupported Texture2D layout: {}",
                        static_cast<int>(target));
  }
  if ((image_.usage() & usage) == 0) {
    VULKGRAPH_RES_ERROR("Texture2D usage does not support layout {}",
                        static_cast<int>(target));
  }
  const auto queue = command_pool_.queueRole();
  if (queue == core::CommandQueueRole::Transfer &&
      stage != VK_PIPELINE_STAGE_TRANSFER_BIT) {
    VULKGRAPH_RES_ERROR(
        "Texture2D shader or attachment layout requires a graphics "
        "or compute queue");
  }
  if ((usage == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT ||
       usage == VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
      queue != core::CommandQueueRole::Graphics) {
    VULKGRAPH_RES_ERROR(
        "Texture2D attachment layout requires a graphics queue");
  }

  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.dstAccessMask = access;
  barrier.oldLayout = source;
  barrier.newLayout = target;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image_.image();
  barrier.subresourceRange = {image_.aspects(), 0, image_.mipLevels(), 0, 1};

  VkPipelineStageFlags sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  if (source == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
    sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  } else if (source != VK_IMAGE_LAYOUT_UNDEFINED) {
    sourceStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    barrier.srcAccessMask =
        VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  }
  vkCmdPipelineBarrier(commands, sourceStage, stage, 0, 0, nullptr, 0, nullptr,
                       1, &barrier);
}

void Texture2D::destroy() noexcept {
  sampler_.reset();
  Texture::destroy();
}

} // namespace vulkgraph::res
