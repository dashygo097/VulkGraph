#include "vulkgraph/resource/textures/texture2d.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/buffer.hh"
#include "vulkgraph/util/import/image_loader.hh"
#include <array>

namespace vulkgraph::res {

Texture2D::Texture2D(const core::Device &device,
                     const core::CommandPool &commandPool)
    : Texture(device), device_(device), command_pool_(commandPool) {}

void Texture2D::update(const Texture2DDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_RES_ERROR("Texture2DDesc is invalid");
  }
  desc_ = desc;
  create();
}

void Texture2D::create() {
  if (!desc_.isValid() || desc_.image.type != VK_IMAGE_TYPE_2D ||
      desc_.image.depth != 1 || desc_.image.arrayLayers != 1 ||
      desc_.image.defaultViewType != VK_IMAGE_VIEW_TYPE_2D) {
    VULKGRAPH_RES_ERROR("Texture2D requires a valid single-layer 2D image");
  }
  const auto view = desc_.useDefaultView
                        ? std::optional<ImageViewDesc>{}
                        : std::optional<ImageViewDesc>{desc_.view};
  if (desc_.filePath.empty()) {
    auto &image = Texture::create(desc_.image, view);
    if (desc_.layout != VK_IMAGE_LAYOUT_UNDEFINED) {
      auto commands = command_pool_.allocate();
      commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
      barrier(image, commands.buffer(), VK_IMAGE_LAYOUT_UNDEFINED,
              desc_.layout);
      commands.end();
      commands.submitAndWait();
      image.layout(desc_.layout);
    }
  } else {
    upload(view);
  }

  if (desc_.createSampler) {
    sampler_.emplace(device_).update(desc_.sampler);
  } else {
    sampler_.reset();
  }
}

void Texture2D::upload(const std::optional<ImageViewDesc> &view) {
  auto imageDesc = desc_.image;
  if (imageDesc.mipLevels != 1 || imageDesc.samples != VK_SAMPLE_COUNT_1_BIT ||
      imageDesc.aspectMask != VK_IMAGE_ASPECT_COLOR_BIT) {
    VULKGRAPH_RES_ERROR("Texture2D files require a single-mip color image");
  }
  const auto data = util::ImageLoader::load(desc_.filePath, desc_.forceRgba);
  constexpr std::array unorm{VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM,
                             VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
  constexpr std::array srgb{VK_FORMAT_R8_SRGB, VK_FORMAT_R8G8_SRGB,
                            VK_FORMAT_R8G8B8_SRGB, VK_FORMAT_R8G8B8A8_SRGB};
  if (data.channels == 0 || data.channels > unorm.size() ||
      (imageDesc.format != unorm[data.channels - 1] &&
       imageDesc.format != srgb[data.channels - 1])) {
    VULKGRAPH_RES_ERROR(
        "Texture2D pixel channels do not match the image format");
  }
  imageDesc.width = data.width;
  imageDesc.height = data.height;
  imageDesc.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;

  Buffer staging(device_);
  staging.update(data.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  staging.write(data.pixels.data(), data.pixels.size());

  auto &image = Texture::create(imageDesc, view);
  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
  constexpr auto transferLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barrier(image, commands.buffer(), VK_IMAGE_LAYOUT_UNDEFINED, transferLayout);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {data.width, data.height, 1};
  vkCmdCopyBufferToImage(commands.buffer(), staging.buffer(), image.image(),
                         transferLayout, 1, &copy);

  const auto target =
      desc_.layout == VK_IMAGE_LAYOUT_UNDEFINED ? transferLayout : desc_.layout;
  if (target != transferLayout) {
    barrier(image, commands.buffer(), transferLayout, target);
  }
  commands.end();
  commands.submitAndWait();
  image.layout(target);
}

void Texture2D::barrier(const Image &image, VkCommandBuffer commands,
                        VkImageLayout source, VkImageLayout target) const {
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
  if ((image.usage() & usage) == 0) {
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
  barrier.image = image.image();
  barrier.subresourceRange = {image.aspects(), 0, image.mipLevels(), 0, 1};

  VkPipelineStageFlags sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  if (source == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
    sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  }
  vkCmdPipelineBarrier(commands, sourceStage, stage, 0, 0, nullptr, 0, nullptr,
                       1, &barrier);
}

void Texture2D::destroy() noexcept {
  sampler_.reset();
  Texture::destroy();
}

} // namespace vulkgraph::res
