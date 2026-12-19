#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/buffer.hh"
#include "vulkgraph/util/import/image_loader.hh"
#include <limits>

namespace vulkgraph::res {

Cubemap::Cubemap(const core::Device &device,
                 const core::CommandPool &commandPool)
    : Texture(device), device_(device), command_pool_(commandPool) {}

void Cubemap::update(const CubemapDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_RES_ERROR("CubemapDesc is invalid");
  }
  desc_ = desc;
  create();
}

void Cubemap::create() {
  const auto target = desc_.layout == VK_IMAGE_LAYOUT_UNDEFINED
                          ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
                          : desc_.layout;
  if (target != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
      target != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
    VULKGRAPH_RES_ERROR("Cubemap requires SHADER_READ_ONLY_OPTIMAL or "
                        "TRANSFER_DST_OPTIMAL layout");
  }
  if (target == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
      command_pool_.queueRole() == core::CommandQueueRole::Transfer) {
    VULKGRAPH_RES_ERROR(
        "Cubemap shader layout requires a graphics or compute queue");
  }

  std::array<util::ImageData, 6> faces{};
  for (size_t face = 0; face < faces.size(); ++face) {
    faces[face] =
        util::ImageLoader::load(desc_.facePaths[face], desc_.forceRgba);
    const auto &data = faces[face];
    if (data.width != data.height || data.width != faces.front().width ||
        data.height != faces.front().height ||
        data.channels != faces.front().channels) {
      VULKGRAPH_RES_ERROR(
          "Cubemap face '{}' must be square with matching dimensions "
          "and channels",
          desc_.facePaths[face]);
    }
  }
  const auto &first = faces.front();
  constexpr std::array unorm{VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM,
                             VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
  constexpr std::array srgb{VK_FORMAT_R8_SRGB, VK_FORMAT_R8G8_SRGB,
                            VK_FORMAT_R8G8B8_SRGB, VK_FORMAT_R8G8B8A8_SRGB};
  if (first.channels == 0 || first.channels > unorm.size() ||
      (desc_.format != unorm[first.channels - 1] &&
       desc_.format != srgb[first.channels - 1])) {
    VULKGRAPH_RES_ERROR("Cubemap pixel channels do not match the image format");
  }
  if (first.pixels.size() >
      std::numeric_limits<VkDeviceSize>::max() / faces.size()) {
    VULKGRAPH_RES_ERROR("Cubemap data exceeds the supported upload size");
  }
  const VkDeviceSize faceBytes = first.pixels.size();
  Buffer staging(device_);
  staging.update(faceBytes * faces.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 true);
  for (size_t face = 0; face < faces.size(); ++face) {
    staging.write(faces[face].pixels.data(), faceBytes, faceBytes * face);
  }

  auto imageDesc =
      ImageDesc::sampled2D(first.width, first.height, desc_.format);
  imageDesc.arrayLayers = static_cast<uint32_t>(faces.size());
  imageDesc.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  imageDesc.defaultViewType = VK_IMAGE_VIEW_TYPE_CUBE;
  auto &image = Texture::create(imageDesc);
  upload(image, staging, target);
  if (desc_.createSampler) {
    sampler_.emplace(device_).update(desc_.sampler);
  } else {
    sampler_.reset();
  }
}

void Cubemap::upload(Image &image, const Buffer &staging,
                     VkImageLayout target) {
  auto commands = command_pool_.allocate();
  commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image.image();
  barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0,
                              image.arrayLayers()};
  vkCmdPipelineBarrier(commands.buffer(), VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0,
                           image.arrayLayers()};
  copy.imageExtent = {image.width(), image.height(), 1};
  vkCmdCopyBufferToImage(commands.buffer(), staging.buffer(), image.image(),
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

  if (target == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = target;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands.buffer(), VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
  }
  commands.end();
  commands.submitAndWait();
  image.layout(target);
}

void Cubemap::destroy() noexcept {
  sampler_.reset();
  Texture::destroy();
}

} // namespace vulkgraph::res
