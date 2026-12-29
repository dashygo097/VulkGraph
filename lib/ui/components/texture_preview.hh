#pragma once

#include "vulkgraph/core/device.hh"
#include "vulkgraph/pipe/descriptors/pool.hh"
#include "vulkgraph/pipe/descriptors/set.hh"
#include "vulkgraph/pipe/graphics_pipeline.hh"
#include "vulkgraph/pipe/pipeline_layout.hh"
#include "vulkgraph/res/buffer.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/image.hh"
#include "vulkgraph/res/image_view.hh"
#include "vulkgraph/res/sampler.hh"
#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/ui/selection.hh"
#include <array>
#include <cstdint>
#include <imgui.h>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace vulkgraph::ui {

class TexturePreview final {
public:
  TexturePreview(const core::Device &device, pipe::PipelineCache &pipelineCache,
                 VkFormat colorFormat,
                 uint32_t framesInFlight, const scene::ResourceTree &resources,
                 const Selection &selection);
  ~TexturePreview();

  TexturePreview(const TexturePreview &) = delete;
  auto operator=(const TexturePreview &) -> TexturePreview & = delete;

  void beginFrame(uint32_t frameIndex);
  void record(VkCommandBuffer commandBuffer);
  void render();
  void draw(const pipe::Attachment &attachment, ImVec2 position, ImVec2 size,
            bool flip = false, ImVec2 depthRange = {0.0f, 1.0f});

  [[nodiscard]] static auto canPreview(const pipe::Attachment &attachment)
      -> bool;

private:
  static constexpr uint32_t assetSlots = 2;
  static constexpr uint32_t attachmentSlots = 3;
  static constexpr uint32_t slotsPerFrame = assetSlots + attachmentSlots;

  struct Image {
    res::ImageDesc image{};
    res::ImageViewDesc view{};
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
    VkFormatFeatureFlags features{0};
    bool cubemap{false};
  };

  // Matches the fragment shader's std140 block.
  struct alignas(16) DisplayUBO {
    int32_t channel{0};
    int32_t depth{0};
    int32_t toneMap{0};
    int32_t encodeSrgb{0};
    float exposure{0.0f};
    float depthMin{0.0f};
    float depthMax{1.0f};
    float padding{0.0f};
  };

  struct Probe {
    Selection selection{};
    res::ImageViewDesc view{};
    VkImageView originalView{VK_NULL_HANDLE};
    uint32_t x{0};
    uint32_t y{0};
  };

  struct Frame {
    explicit Frame(const core::Device &device);

    // Thumbnail and popup never overwrite one another's device state.
    std::array<res::ImageView, assetSlots> views;
    std::array<res::UniformBuffer, assetSlots> parameters;
    std::array<res::UniformBuffer, attachmentSlots> attachments;
    res::Buffer readback;
    std::optional<Probe> probe{};
    bool stale{true};
  };

  struct Draw {
    std::reference_wrapper<const pipe::GraphicsPipeline> pipeline;
    VkPipelineLayout layout;
    std::reference_wrapper<const pipe::DescriptorSet> images;
    std::reference_wrapper<const pipe::DescriptorSet> parameters;
  };

  // dependencies
  const core::Device &device_;
  const scene::ResourceTree &resources_;
  const Selection &selection_;

  // components
  const VkFormat color_format_;
  std::vector<pipe::DescriptorSetLayout> set_layouts_{};
  pipe::PipelineLayout layout_;
  pipe::DescriptorPool descriptor_pool_;
  std::vector<std::vector<pipe::DescriptorSet>> descriptor_sets_{};
  res::Sampler nearest_sampler_;
  res::Sampler linear_sampler_;
  pipe::GraphicsPipeline pipeline_;
  std::vector<std::unique_ptr<Frame>> frames_{};
  // Stable addresses for ImGui's callbacks; populated only during construction.
  std::vector<Draw> draws_{};

  // states
  Selection inspected_{};
  VkImageView inspected_view_{VK_NULL_HANDLE};
  uint32_t frame_index_{0};
  uint32_t next_attachment_{0};
  int mip_{0};
  int layer_{0};
  int channel_{0};
  float exposure_{0.0f};
  float depth_min_{0.0f};
  float depth_max_{1.0f};
  float zoom_{1.0f};
  ImVec2 pan_{};
  bool fit_{true};
  bool linear_{true};
  bool tone_map_{true};
  bool srgb_{false};
  bool flip_y_{false};
  std::optional<Probe> requested_probe_{};
  std::optional<Probe> completed_probe_{};
  std::optional<std::array<float, 4>> texel_{};

  // helpers
  [[nodiscard]] auto image() const -> std::optional<Image>;
  [[nodiscard]] auto originalView() const -> VkImageView;
  [[nodiscard]] auto validate(const Image &image) const -> std::string_view;
  void controls(const Image &image, bool enlarged);
  void draw(const Image &image, ImVec2 available, bool interactive);
  [[nodiscard]] auto sample(uint32_t index, VkDescriptorImageInfo image) const
      -> VkDescriptorSet;
  static void bind(const ImDrawList *, const ImDrawCmd *command);
};

} // namespace vulkgraph::ui
