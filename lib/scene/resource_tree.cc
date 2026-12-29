#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/util/import/image.hh"
#include <array>

namespace vulkgraph::scene {
namespace {

auto addressMode(util::GltfWrap wrap) -> VkSamplerAddressMode {
  switch (wrap) {
  case util::GltfWrap::ClampToEdge:
    return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  case util::GltfWrap::MirroredRepeat:
    return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  case util::GltfWrap::Repeat:
    return VK_SAMPLER_ADDRESS_MODE_REPEAT;
  }
  VULKGRAPH_SCENE_ERROR("Invalid glTF sampler address mode");
}

} // namespace

auto ResourceTree::loadTexture(std::string_view path,
                               const std::filesystem::path &file)
    -> res::Texture2D & {
  const auto key = qualify(directory<res::Texture2D>(), path);
  validate(key);

  const auto data = util::ImageLoader::load(file);
  auto texture = std::make_unique<res::Texture2D>(device_, command_pool_);
  auto desc = res::Texture2DDesc::sampled2D(data.width, data.height,
                                            VK_FORMAT_R8G8B8A8_SRGB,
                                            res::SamplerDesc::linearRepeat());
  const auto layout = desc.layout;
  desc.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  texture->update(desc);
  texture->upload(data.pixels, layout);

  const auto source = texture_sources_.try_emplace(key, file.string()).first;
  try {
    return store(key, std::move(texture));
  } catch (...) {
    texture_sources_.erase(source);
    throw;
  }
}

auto ResourceTree::textureSource(std::string_view path) const
    -> std::string_view {
  const auto key = qualify(directory<res::Texture2D>(), path);
  const auto source = texture_sources_.find(key);
  return source == texture_sources_.end() ? std::string_view{}
                                          : std::string_view{source->second};
}

auto ResourceTree::createGltf(
    std::string_view key, std::string_view name, const util::GltfAsset &asset,
    const std::vector<std::vector<std::string>> &meshes) -> Prefab & {
  std::vector<std::array<std::string, 2>> textures(asset.textures.size());
  std::vector<std::string> materials;
  materials.reserve(asset.materials.size());
  for (const auto &source : asset.materials) {
    PbrMaterial material;
    material.baseColor = source.baseColor;
    material.emissive = source.emissive;
    material.metallic = source.metallic;
    material.roughness = source.roughness;
    material.normalScale = source.normalScale;
    material.occlusionStrength = source.occlusionStrength;
    material.alphaCutoff = source.alphaCutoff;
    material.doubleSided = source.doubleSided;
    if (source.alphaMode == "MASK") {
      material.alphaMode = MaterialAlphaMode::Mask;
    } else if (source.alphaMode == "BLEND") {
      material.alphaMode = MaterialAlphaMode::Blend;
    }
    const std::array slots{
        std::pair{source.baseColorTexture, &material.baseColorTexture},
        std::pair{source.emissiveTexture, &material.emissiveTexture},
        std::pair{source.metallicRoughnessTexture,
                  &material.metallicRoughnessTexture},
        std::pair{source.normalTexture, &material.normalTexture},
        std::pair{source.occlusionTexture, &material.occlusionTexture},
    };
    for (size_t slot = 0; slot < slots.size(); ++slot) {
      const auto [index, path] = slots[slot];
      if (index < 0) {
        continue;
      }
      const bool srgb = slot < 2;
      auto &texturePath = textures[index][srgb];
      if (texturePath.empty()) {
        texturePath = qualify(directory<res::Texture2D>(),
                              std::string{name} + '/' + std::to_string(index) +
                                  (srgb ? "-srgb" : "-linear"));
        const auto &texture = asset.textures[index];
        const auto &image = asset.images[texture.image];
        res::SamplerDesc sampler;
        sampler.minFilter =
            texture.linearMin ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        sampler.magFilter =
            texture.linearMag ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        sampler.addressModeU = addressMode(texture.wrapU);
        sampler.addressModeV = addressMode(texture.wrapV);
        sampler.maxLod = 0.0f;
        auto &resource =
            create<res::Texture2D>(texturePath, device_, command_pool_);
        auto desc = res::Texture2DDesc::sampled2D(
            image.width, image.height,
            srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, sampler);
        const auto layout = desc.layout;
        desc.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        resource.update(desc);
        resource.upload(image.pixels, layout);
      }
      *path = texturePath;
    }
    const auto relative =
        std::string{name} + '/' + std::to_string(materials.size());
    auto path = qualify(directory<Material>(), relative);
    create<Material>(path, std::move(material));
    materials.push_back(std::move(path));
  }
  const auto defaultMaterial =
      qualify(directory<Material>(), std::string{name} + "/default");

  Prefab prefab;
  prefab.name = asset.name.empty() ? std::string{name} : asset.name;
  prefab.children.resize(asset.roots.size());
  std::vector<std::pair<uint32_t, std::reference_wrapper<Prefab>>> pending;
  pending.reserve(asset.nodes.size());
  for (size_t root = 0; root < asset.roots.size(); ++root) {
    pending.emplace_back(asset.roots[root], std::ref(prefab.children[root]));
  }
  for (size_t i = 0; i < pending.size(); ++i) {
    const auto [index, target] = pending[i];
    const auto &source = asset.nodes[index];
    auto &node = target.get();
    node.name = source.name;
    node.model = source.transform;
    node.extrasJson = source.extrasJson;
    if (source.mesh >= 0) {
      const auto &primitives = asset.meshes[source.mesh];
      for (size_t j = 0; j < primitives.size(); ++j) {
        const auto material = primitives[j].material;
        if (material < 0 && !find<Material>(defaultMaterial)) {
          create<Material>(defaultMaterial, PbrMaterial{});
        }
        node.primitives.push_back(
            {meshes[source.mesh][j],
             material < 0 ? defaultMaterial : materials[material]});
      }
    }
    node.children.resize(source.children.size());
    for (size_t child = 0; child < source.children.size(); ++child) {
      pending.emplace_back(source.children[child],
                           std::ref(node.children[child]));
    }
  }
  return createPrefab(key, std::move(prefab));
}

} // namespace vulkgraph::scene
