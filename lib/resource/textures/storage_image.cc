#include "vulkgraph/resource/textures/storage_image.hh"
#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/logger.hh"

namespace vulkgraph::res {

StorageImage::StorageImage(const core::Device &device,
                           const core::CommandPool &commandPool)
    : Texture(device), command_pool_(commandPool) {}

void StorageImage::update(const StorageImageDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_RES_ERROR(
        "StorageImage requires a valid 2D storage image descriptor");
  }
  auto &image = Texture::create(desc.image);
  if (desc.layout != VK_IMAGE_LAYOUT_UNDEFINED) {
    transition(image, desc.layout);
  }
}

void StorageImage::transition(Image &image, VkImageLayout target) {
  VkImageUsageFlags usage = 0;
  VkAccessFlags access = 0;
  VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  switch (target) {
  case VK_IMAGE_LAYOUT_GENERAL:
    usage = VK_IMAGE_USAGE_STORAGE_BIT;
    access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    break;
  case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
    usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    access = VK_ACCESS_TRANSFER_READ_BIT;
    stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    break;
  case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
    usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    access = VK_ACCESS_TRANSFER_WRITE_BIT;
    stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    break;
  case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
    usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    access = VK_ACCESS_SHADER_READ_BIT;
    break;
  case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
    usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
             VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    break;
  default:
    VULKGRAPH_RES_ERROR("Unsupported StorageImage layout: {}",
                        static_cast<int>(target));
  }
  if ((image.usage() & usage) == 0) {
    VULKGRAPH_RES_ERROR("StorageImage usage does not support layout {}",
                        static_cast<int>(target));
  }
  const auto queue = command_pool_.queueRole();
  if (queue == core::CommandQueueRole::Transfer &&
      stage != VK_PIPELINE_STAGE_TRANSFER_BIT) {
    VULKGRAPH_RES_ERROR("StorageImage shader or attachment layout requires a "
                        "graphics or compute queue");
  }
  if (usage == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT &&
      queue != core::CommandQueueRole::Graphics) {
    VULKGRAPH_RES_ERROR(
        "StorageImage attachment layout requires a graphics queue");
  }

  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.dstAccessMask = access;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = target;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image.image();
  barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(commands.buffer(), VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       stage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
  commands.end();
  commands.submitAndWait();
  image.layout(target);
}

} // namespace vulkgraph::res
