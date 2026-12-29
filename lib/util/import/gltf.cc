#include "vulkgraph/util/import/gltf.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/util/import/image.hh"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <memory>
#include <numeric>
#include <tiny_gltf_v3.h>
#include <tinygltf_json_c.h>

namespace vulkgraph::util {
namespace {

auto string(tg3_str value) -> std::string_view {
  return value.len ? std::string_view{value.data, value.len}
                   : std::string_view{};
}

auto integer(const uint8_t *bytes, uint32_t width) -> uint32_t {
  uint32_t value{};
  for (uint32_t i = 0; i < width; ++i) {
    value |= uint32_t{bytes[i]} << (i * 8U);
  }
  return value;
}

class Accessor {
public:
  Accessor(const tg3_model &model, int32_t index)
      : info_(model.accessors[index]),
        width_(static_cast<uint32_t>(tg3_component_size(info_.component_type))),
        components_(static_cast<uint32_t>(tg3_num_components(info_.type))) {
    if (info_.count == 0 ||
        info_.count > std::numeric_limits<uint32_t>::max() || width_ == 0 ||
        width_ > 4 || components_ == 0 || components_ > 4) {
      VULKGRAPH_UTIL_ERROR("Unsupported glTF accessor {}", index);
    }
    if (info_.buffer_view >= 0) {
      const auto &view = model.buffer_views[info_.buffer_view];
      base_ = model.buffers[view.buffer].data.data + view.byte_offset +
              info_.byte_offset;
      stride_ = view.byte_stride ? view.byte_stride : width_ * components_;
    }
    if (info_.sparse.is_sparse) {
      const auto &indices = info_.sparse.indices;
      const auto &values = info_.sparse.values;
      const auto &indexView = model.buffer_views[indices.buffer_view];
      const auto &valueView = model.buffer_views[values.buffer_view];
      const auto *indexBytes = model.buffers[indexView.buffer].data.data +
                               indexView.byte_offset + indices.byte_offset;
      sparse_values_ = model.buffers[valueView.buffer].data.data +
                       valueView.byte_offset + values.byte_offset;
      const auto indexWidth = tg3_component_size(indices.component_type);
      for (int32_t i = 0; i < info_.sparse.count; ++i) {
        const auto value = integer(
            indexBytes + static_cast<size_t>(i) * indexWidth, indexWidth);
        if (value >= info_.count ||
            (!sparse_indices_.empty() && value <= sparse_indices_.back())) {
          VULKGRAPH_UTIL_ERROR("Invalid sparse glTF accessor {} indices",
                               index);
        }
        sparse_indices_.push_back(value);
      }
    }
  }

  [[nodiscard]] auto size() const -> uint32_t {
    return static_cast<uint32_t>(info_.count);
  }
  [[nodiscard]] auto components() const -> uint32_t { return components_; }

  [[nodiscard]] auto index(uint32_t i) const -> uint32_t {
    if (components_ != 1 || info_.normalized ||
        (info_.component_type != TG3_COMPONENT_TYPE_UNSIGNED_BYTE &&
         info_.component_type != TG3_COMPONENT_TYPE_UNSIGNED_SHORT &&
         info_.component_type != TG3_COMPONENT_TYPE_UNSIGNED_INT)) {
      VULKGRAPH_UTIL_ERROR("glTF indices must be unsigned scalar integers");
    }
    const auto *bytes = element(i);
    return bytes ? integer(bytes, width_) : 0;
  }

  [[nodiscard]] auto vertex(uint32_t i) const -> glm::vec4 {
    glm::vec4 result{0.0f};
    const auto *bytes = element(i);
    if (!bytes) {
      return result;
    }
    for (uint32_t c = 0; c < components_; ++c) {
      const auto bits = integer(bytes + c * width_, width_);
      if (info_.component_type == TG3_COMPONENT_TYPE_FLOAT) {
        std::memcpy(&result[c], &bits, sizeof(bits));
      } else if (info_.component_type == TG3_COMPONENT_TYPE_UNSIGNED_BYTE ||
                 info_.component_type == TG3_COMPONENT_TYPE_UNSIGNED_SHORT) {
        result[c] = static_cast<float>(bits);
        if (info_.normalized) {
          result[c] /= width_ == 1 ? 255.0f : 65535.0f;
        }
      } else {
        VULKGRAPH_UTIL_ERROR("Unsupported glTF vertex component type {}",
                             info_.component_type);
      }
      if (!std::isfinite(result[c])) {
        VULKGRAPH_UTIL_ERROR("glTF vertex attribute is not finite");
      }
    }
    return result;
  }

private:
  [[nodiscard]] auto element(uint32_t i) const -> const uint8_t * {
    const auto sparse =
        std::lower_bound(sparse_indices_.begin(), sparse_indices_.end(), i);
    if (sparse != sparse_indices_.end() && *sparse == i) {
      return sparse_values_ +
             (sparse - sparse_indices_.begin()) * width_ * components_;
    }
    return base_ ? base_ + size_t{i} * stride_ : nullptr;
  }

  const tg3_accessor &info_;
  uint32_t width_;
  uint32_t components_;
  uint32_t stride_{};
  const uint8_t *base_{};
  const uint8_t *sparse_values_{};
  std::vector<uint32_t> sparse_indices_;
};

auto primitive(const tg3_model &model, const tg3_primitive &source)
    -> GltfPrimitive {
  if (source.targets_count || (source.mode != TG3_MODE_TRIANGLES &&
                               source.mode != TG3_MODE_TRIANGLE_STRIP &&
                               source.mode != TG3_MODE_TRIANGLE_FAN)) {
    VULKGRAPH_UTIL_ERROR("glTF import requires static triangle geometry");
  }
  GltfPrimitive result;
  result.material = source.material;
  const auto *attributes = source.attributes;
  if (!source.attributes_count) {
    VULKGRAPH_UTIL_ERROR("glTF primitive is missing POSITION");
  }
  const auto *end = attributes + source.attributes_count;
  const auto *position =
      std::find_if(attributes, end, [](const auto &attribute) -> bool {
        return string(attribute.key) == "POSITION";
      });
  if (position == end) {
    VULKGRAPH_UTIL_ERROR("glTF primitive is missing POSITION");
  }
  result.vertices.resize(Accessor{model, position->value}.size());
  bool normals = false;
  for (auto attribute = attributes; attribute != end; ++attribute) {
    const auto name = string(attribute->key);
    if (name != "POSITION" && name != "NORMAL" && name != "TEXCOORD_0" &&
        name != "COLOR_0") {
      continue;
    }
    const Accessor values(model, attribute->value);
    const uint32_t components = name == "TEXCOORD_0" ? 2U : 3U;
    if (values.size() != result.vertices.size() ||
        (values.components() != components &&
         !(name == "COLOR_0" && values.components() == 4))) {
      VULKGRAPH_UTIL_ERROR("Invalid glTF vertex attribute '{}'", name);
    }
    for (uint32_t i = 0; i < values.size(); ++i) {
      const auto value = values.vertex(i);
      auto &vertex = result.vertices[i];
      if (name == "POSITION") {
        vertex.pos = glm::vec3{value};
      } else if (name == "NORMAL") {
        vertex.normal = glm::vec3{value};
      } else if (name == "TEXCOORD_0") {
        vertex.texCoord = glm::vec2{value};
      } else {
        vertex.color = glm::vec3{value};
      }
    }
    normals |= name == "NORMAL";
  }

  std::vector<uint32_t> indices;
  if (source.indices >= 0) {
    const Accessor values(model, source.indices);
    indices.reserve(values.size());
    for (uint32_t i = 0; i < values.size(); ++i) {
      const auto index = values.index(i);
      if (index >= result.vertices.size()) {
        VULKGRAPH_UTIL_ERROR(
            "glTF primitive index {} is outside its vertex array", index);
      }
      indices.push_back(index);
    }
  } else {
    indices.resize(result.vertices.size());
    std::iota(indices.begin(), indices.end(), 0U);
  }
  if (indices.size() < 3 ||
      (source.mode == TG3_MODE_TRIANGLES && indices.size() % 3 != 0)) {
    VULKGRAPH_UTIL_ERROR("Invalid glTF triangle index count {}",
                         indices.size());
  }
  if (source.mode == TG3_MODE_TRIANGLES) {
    result.indices = std::move(indices);
  } else {
    for (size_t i = 2; i < indices.size(); ++i) {
      if (source.mode == TG3_MODE_TRIANGLE_FAN) {
        result.indices.insert(result.indices.end(),
                              {indices[0], indices[i - 1], indices[i]});
      } else {
        const auto first = i - 2;
        result.indices.insert(result.indices.end(),
                              {indices[first + (i % 2)],
                               indices[first + (1 - i % 2)], indices[i]});
      }
    }
  }
  if (result.indices.size() > std::numeric_limits<uint32_t>::max()) {
    VULKGRAPH_UTIL_ERROR("glTF primitive exceeds the draw index limit");
  }
  if (!normals) {
    std::vector<VertexData> flat;
    flat.reserve(result.indices.size());
    for (size_t i = 0; i < result.indices.size(); i += 3) {
      auto a = result.vertices[result.indices[i]];
      auto b = result.vertices[result.indices[i + 1]];
      auto c = result.vertices[result.indices[i + 2]];
      const auto cross = glm::cross(b.pos - a.pos, c.pos - a.pos);
      const auto normal =
          glm::dot(cross, cross) > 0.0f ? glm::normalize(cross) : glm::vec3{};
      a.normal = b.normal = c.normal = normal;
      flat.insert(flat.end(), {a, b, c});
    }
    result.vertices = std::move(flat);
    std::iota(result.indices.begin(), result.indices.end(), 0U);
  }
  return result;
}

auto image(const tg3_model &model, const tg3_image &source,
           const std::filesystem::path &path) -> ImageData {
  if (source.buffer_view >= 0) {
    const auto &view = model.buffer_views[source.buffer_view];
    const auto *bytes = reinterpret_cast<const std::byte *>(
        model.buffers[view.buffer].data.data);
    if (!view.byte_length) {
      VULKGRAPH_UTIL_ERROR("Empty glTF image in '{}'", path.string());
    }
    return ImageLoader::decode(
        {bytes + view.byte_offset, bytes + view.byte_offset + view.byte_length},
        true, path.string());
  }
  const auto uri = string(source.uri);
  if (uri.substr(0, 5) == "data:") {
    const auto comma = uri.find(',');
    if (comma == uri.npos || comma < 7 ||
        uri.substr(comma - 7, 7) != ";base64") {
      VULKGRAPH_UTIL_ERROR("Unsupported glTF image data URI in '{}'",
                           path.string());
    }
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto encoded = uri.substr(comma + 1);
    if (encoded.empty() || encoded.size() % 4 != 0) {
      VULKGRAPH_UTIL_ERROR("Invalid glTF image data URI in '{}'",
                           path.string());
    }
    std::vector<std::byte> decoded;
    decoded.reserve(encoded.size() / 4 * 3);
    for (size_t offset = 0; offset < encoded.size(); offset += 4) {
      uint32_t value{};
      unsigned padding{};
      for (size_t index = 0; index < 4; ++index) {
        const auto character = encoded[offset + index];
        value <<= 6U;
        if (character == '=' && offset + 4 == encoded.size() && index >= 2) {
          ++padding;
          continue;
        }
        const auto digit = alphabet.find(character);
        if (padding || digit == alphabet.npos) {
          VULKGRAPH_UTIL_ERROR("Invalid glTF image data URI in '{}'",
                               path.string());
        }
        value |= static_cast<uint32_t>(digit);
      }
      for (unsigned index = 0; index < 3 - padding; ++index) {
        decoded.push_back(
            static_cast<std::byte>((value >> (16 - index * 8)) & 0xff));
      }
    }
    return ImageLoader::decode(decoded, true, path.string());
  }

  std::string filename;
  constexpr std::string_view hex = "0123456789abcdefABCDEF";
  for (size_t i = 0; i < uri.size(); ++i) {
    char character = uri[i];
    if (character == '%') {
      if (i + 2 >= uri.size()) {
        VULKGRAPH_UTIL_ERROR("Invalid glTF image URI '{}'", uri);
      }
      auto high = hex.find(uri[i + 1]);
      auto low = hex.find(uri[i + 2]);
      if (high == hex.npos || low == hex.npos) {
        VULKGRAPH_UTIL_ERROR("Invalid glTF image URI '{}'", uri);
      }
      high -= high >= 16 ? 6 : 0;
      low -= low >= 16 ? 6 : 0;
      character = static_cast<char>(high * 16 + low);
      i += 2;
    }
    if (character == '\0' || character == '\\' || character == ':' ||
        character == '?' || character == '#') {
      VULKGRAPH_UTIL_ERROR("Unsupported glTF image URI '{}'", uri);
    }
    filename += character;
  }
  std::error_code error;
  const auto absolute = std::filesystem::absolute(path, error);
  if (error) {
    VULKGRAPH_UTIL_ERROR("Cannot resolve glTF file '{}': {}", path.string(),
                         error.message());
  }
  const auto directory = absolute.parent_path();
  const auto root = std::filesystem::canonical(directory, error);
  if (error) {
    VULKGRAPH_UTIL_ERROR("Cannot resolve glTF directory '{}': {}",
                         directory.string(), error.message());
  }
  const auto candidate =
      std::filesystem::weakly_canonical(root / filename, error);
  if (error) {
    VULKGRAPH_UTIL_ERROR("Cannot resolve glTF image '{}': {}", uri,
                         error.message());
  }
  const auto relative = candidate.lexically_relative(root);
  if (filename.empty() || std::filesystem::path{filename}.is_absolute() ||
      relative.empty() || *relative.begin() == "..") {
    VULKGRAPH_UTIL_ERROR("Unsupported glTF image URI '{}'", uri);
  }
  return ImageLoader::load(candidate);
}

auto wrap(int32_t mode) -> GltfWrap {
  switch (mode) {
  case TG3_TEXTURE_WRAP_CLAMP_TO_EDGE:
    return GltfWrap::ClampToEdge;
  case TG3_TEXTURE_WRAP_MIRRORED_REPEAT:
    return GltfWrap::MirroredRepeat;
  default:
    return GltfWrap::Repeat;
  }
}

} // namespace

auto GltfLoader::load(const std::filesystem::path &path) -> GltfAsset {
  tg3_model model{};
  const std::unique_ptr<tg3_model, decltype(&tg3_model_free)> modelOwner(
      &model, &tg3_model_free);
  tg3_error_stack errors{};
  tg3_error_stack_init(&errors);
  const std::unique_ptr<tg3_error_stack, decltype(&tg3_error_stack_free)>
      errorOwner(&errors, &tg3_error_stack_free);
  tg3_parse_options options{};
  tg3_parse_options_init(&options);
  options.strictness = TG3_STRICT;
  options.store_original_json = 1;
  options.skip_extras_values = 1;
  const auto filename = path.string();
  if (filename.empty() ||
      filename.size() > std::numeric_limits<uint32_t>::max()) {
    VULKGRAPH_UTIL_ERROR("Invalid glTF path '{}'", filename);
  }
  const auto parsed =
      tg3_parse_file(&model, &errors, filename.c_str(),
                     static_cast<uint32_t>(filename.size()), &options);
  if (parsed != TG3_OK || tg3_errors_has_error(&errors)) {
    for (uint32_t i = 0; i < tg3_errors_count(&errors); ++i) {
      const auto &error = *tg3_errors_get(&errors, i);
      if (error.severity == TG3_SEVERITY_ERROR) {
        VULKGRAPH_UTIL_ERROR("glTF '{}' {}: {}", filename,
                             error.json_path ? error.json_path : "",
                             error.message);
      }
    }
    VULKGRAPH_UTIL_ERROR("Failed to parse glTF '{}' ({})", filename,
                         static_cast<int>(parsed));
  }
  if (string(model.asset.version) != "2.0") {
    VULKGRAPH_UTIL_ERROR("glTF '{}' uses unsupported version '{}'", filename,
                         string(model.asset.version));
  }
  if (model.extensions_required_count) {
    VULKGRAPH_UTIL_ERROR("glTF '{}' requires unsupported extension '{}'",
                         filename, string(model.extensions_required[0]));
  }

  GltfAsset asset;
  asset.name = path.stem().string();
  for (uint32_t i = 0; i < model.meshes_count; ++i) {
    const auto &mesh = model.meshes[i];
    auto &primitives = asset.meshes.emplace_back();
    primitives.reserve(mesh.primitives_count);
    for (uint32_t j = 0; j < mesh.primitives_count; ++j) {
      primitives.push_back(primitive(model, mesh.primitives[j]));
    }
  }
  for (uint32_t i = 0; i < model.images_count; ++i) {
    asset.images.push_back(image(model, model.images[i], path));
  }
  for (uint32_t i = 0; i < model.textures_count; ++i) {
    const auto &source = model.textures[i];
    if (source.source < 0) {
      VULKGRAPH_UTIL_ERROR("glTF texture {} has no core image source", i);
    }
    GltfTexture texture;
    texture.image = static_cast<uint32_t>(source.source);
    if (source.sampler >= 0) {
      const auto &sampler = model.samplers[source.sampler];
      texture.linearMin =
          sampler.min_filter != TG3_TEXTURE_FILTER_NEAREST &&
          sampler.min_filter != TG3_TEXTURE_FILTER_NEAREST_MIPMAP_NEAREST &&
          sampler.min_filter != TG3_TEXTURE_FILTER_NEAREST_MIPMAP_LINEAR;
      texture.linearMag = sampler.mag_filter != TG3_TEXTURE_FILTER_NEAREST;
      texture.wrapU = wrap(sampler.wrap_s);
      texture.wrapV = wrap(sampler.wrap_t);
    }
    asset.textures.push_back(texture);
  }
  for (uint32_t i = 0; i < model.materials_count; ++i) {
    const auto &source = model.materials[i];
    const auto &pbr = source.pbr_metallic_roughness;
    if ((pbr.base_color_texture.index >= 0 &&
         pbr.base_color_texture.tex_coord != 0) ||
        (pbr.metallic_roughness_texture.index >= 0 &&
         pbr.metallic_roughness_texture.tex_coord != 0) ||
        (source.normal_texture.index >= 0 &&
         source.normal_texture.tex_coord != 0) ||
        (source.occlusion_texture.index >= 0 &&
         source.occlusion_texture.tex_coord != 0) ||
        (source.emissive_texture.index >= 0 &&
         source.emissive_texture.tex_coord != 0)) {
      VULKGRAPH_UTIL_ERROR(
          "glTF material {} requires a UV set other than TEXCOORD_0", i);
    }
    GltfMaterial material;
    material.name = string(source.name);
    for (int channel = 0; channel < 4; ++channel) {
      material.baseColor[channel] =
          static_cast<float>(pbr.base_color_factor[channel]);
    }
    for (int channel = 0; channel < 3; ++channel) {
      material.emissive[channel] =
          static_cast<float>(source.emissive_factor[channel]);
    }
    material.metallic = static_cast<float>(pbr.metallic_factor);
    material.roughness = static_cast<float>(pbr.roughness_factor);
    material.normalScale = static_cast<float>(source.normal_texture.scale);
    material.occlusionStrength =
        static_cast<float>(source.occlusion_texture.strength);
    material.alphaCutoff = static_cast<float>(source.alpha_cutoff);
    material.alphaMode = string(source.alpha_mode);
    material.doubleSided = source.double_sided != 0;
    material.baseColorTexture = pbr.base_color_texture.index;
    material.metallicRoughnessTexture = pbr.metallic_roughness_texture.index;
    material.normalTexture = source.normal_texture.index;
    material.occlusionTexture = source.occlusion_texture.index;
    material.emissiveTexture = source.emissive_texture.index;
    asset.materials.push_back(std::move(material));
  }

  std::vector<bool> hasParent(model.nodes_count);
  for (uint32_t i = 0; i < model.nodes_count; ++i) {
    const auto &source = model.nodes[i];
    if (source.skin >= 0) {
      VULKGRAPH_UTIL_ERROR(
          "glTF node {} uses a skin; import requires static geometry", i);
    }
    auto &node = asset.nodes.emplace_back();
    node.name = source.name.len ? std::string{string(source.name)}
                                : "Node " + std::to_string(i);
    node.mesh = source.mesh;
    node.extrasJson = string(source.ext.extras_json);
    if (source.has_matrix) {
      for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
          node.transform[column][row] =
              static_cast<float>(source.matrix[column * 4 + row]);
        }
      }
    } else {
      const glm::vec3 translation{glm::dvec3{
          source.translation[0], source.translation[1], source.translation[2]}};
      const glm::vec3 scale{
          glm::dvec3{source.scale[0], source.scale[1], source.scale[2]}};
      const glm::quat rotation{static_cast<float>(source.rotation[3]),
                               static_cast<float>(source.rotation[0]),
                               static_cast<float>(source.rotation[1]),
                               static_cast<float>(source.rotation[2])};
      node.transform = glm::translate(glm::mat4{1.0f}, translation) *
                       glm::mat4_cast(rotation) *
                       glm::scale(glm::mat4{1.0f}, scale);
    }
    for (uint32_t j = 0; j < source.children_count; ++j) {
      const auto child = static_cast<uint32_t>(source.children[j]);
      if (hasParent[child]) {
        VULKGRAPH_UTIL_ERROR("glTF node {} has multiple parents", child);
      }
      hasParent[child] = true;
      node.children.push_back(child);
    }
  }
  if (model.scenes_count) {
    const auto &scene =
        model.scenes[model.default_scene >= 0 ? model.default_scene : 0];
    if (scene.name.len) {
      asset.name = string(scene.name);
    }
    for (uint32_t i = 0; i < scene.nodes_count; ++i) {
      asset.roots.push_back(static_cast<uint32_t>(scene.nodes[i]));
    }
  } else {
    for (uint32_t i = 0; i < model.nodes_count; ++i) {
      if (!hasParent[i]) {
        asset.roots.push_back(i);
      }
    }
  }
  std::vector<bool> visited(model.nodes_count);
  auto pending = asset.roots;
  while (!pending.empty()) {
    const auto index = pending.back();
    pending.pop_back();
    if (visited[index]) {
      VULKGRAPH_UTIL_ERROR("glTF scene contains a cycle or duplicate node {}",
                           index);
    }
    visited[index] = true;
    const auto &children = asset.nodes[index].children;
    pending.insert(pending.end(), children.begin(), children.end());
  }
  if (!model.scenes_count &&
      std::find(visited.begin(), visited.end(), false) != visited.end()) {
    VULKGRAPH_UTIL_ERROR("glTF node hierarchy contains a cycle");
  }
  return asset;
}

auto GltfLoader::extraBool(std::string_view json, std::string_view key,
                           std::string_view node) -> std::optional<bool> {
  if (json.empty()) {
    return std::nullopt;
  }
  tg3json_value extras{};
  const std::unique_ptr<tg3json_value, decltype(&tg3json_value_free)> owner(
      &extras, &tg3json_value_free);
  if (!tg3json_parse_n(json.data(), json.size(), 0, &extras, nullptr)) {
    VULKGRAPH_UTIL_ERROR("Invalid extras JSON on node '{}'", node);
  }
  const auto *value = tg3json_object_get_n(&extras, key.data(), key.size());
  if (!value) {
    return std::nullopt;
  }
  if (value->type != TG3JSON_BOOL) {
    VULKGRAPH_UTIL_ERROR("Node '{}' extra '{}' must be a boolean", node, key);
  }
  return value->u.boolean != 0;
}

} // namespace vulkgraph::util
