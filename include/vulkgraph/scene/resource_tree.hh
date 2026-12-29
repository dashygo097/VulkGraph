#pragma once

#include "vulkgraph/logger.hh"
#include "vulkgraph/res/buffers/uniform_buffer.hh"
#include "vulkgraph/res/textures/cubemap.hh"
#include "vulkgraph/res/textures/texture_2d.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/material.hh"
#include "vulkgraph/scene/prefab.hh"
#include "vulkgraph/util/import/gltf.hh"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

namespace vulkgraph::scene {

class ResourceTree {
public:
  explicit ResourceTree(const core::Device &device,
                        const core::CommandPool &commandPool,
                        uint32_t framesInFlight)
      : device_(device), command_pool_(commandPool),
        frames_in_flight_(framesInFlight) {
    if (frames_in_flight_ == 0) {
      VULKGRAPH_SCENE_ERROR("Resource tree requires at least one frame slot");
    }
  }
  ~ResourceTree() = default;

  ResourceTree(const ResourceTree &) = delete;
  auto operator=(const ResourceTree &) -> ResourceTree & = delete;

  template <typename T, typename... Args>
  auto create(std::string_view path, Args &&...args) -> T & {
    const auto key = qualify(directory<T>(), path);
    validate(key);
    return store(key, std::make_unique<T>(std::forward<Args>(args)...));
  }

  template <typename VBO>
  auto loadMesh(std::string_view path, const std::filesystem::path &file,
                const VertexImportDesc &layout = VBO::vertexImportDesc())
      -> Mesh & {
    const auto key = qualify(directory<Mesh>(), path);
    validate(key);
    auto mesh = std::make_unique<Mesh>(device_, command_pool_);
    mesh->load<VBO>(file, layout);
    return store(key, std::move(mesh));
  }

  template <typename VBO, typename Index = uint16_t>
  auto createMesh(std::string_view path, const std::vector<VBO> &vertices,
                  const std::vector<Index> &indices) -> Mesh & {
    const auto key = qualify(directory<Mesh>(), path);
    validate(key);
    auto mesh = std::make_unique<Mesh>(device_, command_pool_);
    mesh->update(vertices, indices);
    return store(key, std::move(mesh));
  }

  template <typename VBO>
  auto loadGltf(std::string_view path, const std::filesystem::path &file,
                const VertexImportDesc &layout = VBO::vertexImportDesc())
      -> Prefab & {
    const auto key = qualify(directory<Prefab>(), path);
    validate(key);

    const auto directoryName = directory<Prefab>();
    if (std::string_view{key}.substr(0, directoryName.size()) !=
        directoryName) {
      VULKGRAPH_SCENE_ERROR("glTF asset path '{}' must be inside {}", key,
                            directoryName);
    }

    const auto name = key.substr(directoryName.size());
    VertexImporter importer;
    importer.update(layout);

    const auto asset = util::GltfLoader::load(file);
    ResourceTree imported(device_, command_pool_, frames_in_flight_);
    std::vector<std::vector<std::string>> meshes(asset.meshes.size());

    for (size_t mesh = 0; mesh < asset.meshes.size(); ++mesh) {
      for (const auto &primitive : asset.meshes[mesh]) {
        const auto relative = name + '/' + std::to_string(mesh) + '/' +
                              std::to_string(meshes[mesh].size());
        auto meshPath = qualify(directory<Mesh>(), relative);
        validate(meshPath);
        imported.createMesh(meshPath, importer.pack<VBO>(primitive.vertices),
                            primitive.indices);
        meshes[mesh].push_back(std::move(meshPath));
      }
    }

    auto &prefab = imported.createGltf(key, name, asset, meshes);
    for (const auto &entry : imported.resources_) {
      validate(entry.first);
    }

    resources_.merge(imported.resources_);
    return prefab;
  }

  auto loadTexture(std::string_view path, const std::filesystem::path &file)
      -> res::Texture2D &;

  auto createCubemap(std::string_view path, const res::CubemapDesc &desc)
      -> res::Cubemap & {
    const auto key = qualify(directory<res::Cubemap>(), path);
    validate(key);
    auto cubemap = std::make_unique<res::Cubemap>(device_, command_pool_);
    cubemap->update(desc);
    return store(key, std::move(cubemap));
  }

  auto createPrefab(std::string_view path, Prefab prefab) -> Prefab & {
    const auto key = qualify(directory<Prefab>(), path);
    validate(key);
    if (!prefab.isValid()) {
      VULKGRAPH_SCENE_ERROR("Invalid prefab '{}'", prefab.name);
    }
    return store(key, std::make_unique<Prefab>(std::move(prefab)));
  }

  template <typename T>
  auto createUniformBuffer(std::string_view path, const T &initial = {})
      -> std::vector<res::UniformBuffer> & {
    const auto key =
        qualify(directory<std::vector<res::UniformBuffer>>(), path);
    validate(key);
    auto buffers = std::make_unique<std::vector<res::UniformBuffer>>();
    buffers->reserve(frames_in_flight_);
    for (uint32_t frame = 0; frame < frames_in_flight_; ++frame) {
      buffers->emplace_back(device_, sizeof(T));
      buffers->back().update(initial);
    }
    return store(key, std::move(buffers));
  }

  [[nodiscard]] auto mesh(std::string_view path) const -> const Mesh & {
    return get<Mesh>(path);
  }

  [[nodiscard]] auto texture(std::string_view path) const
      -> const res::Texture2D & {
    return get<res::Texture2D>(path);
  }

  [[nodiscard]] auto textureSource(std::string_view path) const
      -> std::string_view;

  [[nodiscard]] auto cubemap(std::string_view path) const
      -> const res::Cubemap & {
    return get<res::Cubemap>(path);
  }

  [[nodiscard]] auto material(std::string_view path) const -> const Material & {
    return get<Material>(path);
  }

  [[nodiscard]] auto prefab(std::string_view path) const -> const Prefab & {
    return get<Prefab>(path);
  }

  [[nodiscard]] auto uniform(std::string_view path)
      -> std::vector<res::UniformBuffer> & {
    return get<std::vector<res::UniformBuffer>>(path);
  }

  [[nodiscard]] auto uniform(std::string_view path) const
      -> const std::vector<res::UniformBuffer> & {
    return get<std::vector<res::UniformBuffer>>(path);
  }

  template <typename T>
  auto insert(std::string_view path, std::unique_ptr<T> resource) -> T & {
    static_assert(!std::is_const_v<T>);
    if (!resource) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' is empty", path);
    }
    const auto key = qualify(directory<T>(), path);
    validate(key);
    return store(key, std::move(resource));
  }

  template <typename T>
  [[nodiscard]] auto find(std::string_view path)
      -> std::optional<std::reference_wrapper<T>> {
    const auto entry = !path.empty() && path.front() == '/'
                           ? resources_.find(path)
                           : resources_.find(qualify(directory<T>(), path));
    if (entry != resources_.end() && entry->second.first == typeid(T)) {
      return *static_cast<T *>(entry->second.second.get());
    }
    return std::nullopt;
  }

  template <typename T>
  [[nodiscard]] auto find(std::string_view path) const
      -> std::optional<std::reference_wrapper<const T>> {
    const auto entry = !path.empty() && path.front() == '/'
                           ? resources_.find(path)
                           : resources_.find(qualify(directory<T>(), path));
    if (entry != resources_.end() && entry->second.first == typeid(T)) {
      return *static_cast<const T *>(entry->second.second.get());
    }
    return std::nullopt;
  }

  template <typename T> [[nodiscard]] auto get(std::string_view path) -> T & {
    const auto resource = find<T>(path);
    if (!resource) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' is missing or has the wrong type",
                            path);
    }
    return resource->get();
  }

  template <typename T>
  [[nodiscard]] auto get(std::string_view path) const -> const T & {
    const auto resource = find<T>(path);
    if (!resource) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' is missing or has the wrong type",
                            path);
    }
    return resource->get();
  }

  [[nodiscard]] auto paths() const -> std::vector<std::string> {
    std::vector<std::string> result;
    result.reserve(resources_.size());
    for (const auto &entry : resources_) {
      result.push_back(entry.first);
    }
    return result;
  }

  template <typename T>
  [[nodiscard]] auto paths() const -> std::vector<std::string> {
    std::vector<std::string> result;
    for (const auto &[path, resource] : resources_) {
      if (resource.first == typeid(T)) {
        result.push_back(path);
      }
    }
    return result;
  }

private:
  auto createGltf(std::string_view key, std::string_view name,
                  const util::GltfAsset &asset,
                  const std::vector<std::vector<std::string>> &meshes)
      -> Prefab &;

  using Owner = std::unique_ptr<void, void (*)(void *)>;

  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  const uint32_t frames_in_flight_;

  // components
  std::map<std::string, std::pair<std::type_index, Owner>, std::less<>>
      resources_{};
  std::map<std::string, std::string, std::less<>> texture_sources_{};

  template <typename T>
  [[nodiscard]] static constexpr auto directory() noexcept -> std::string_view {
    if constexpr (std::is_same_v<T, Mesh>) {
      return "/meshes/";
    } else if constexpr (std::is_same_v<T, res::Texture2D> ||
                         std::is_same_v<T, res::Cubemap>) {
      return "/textures/";
    } else if constexpr (std::is_same_v<T, Material>) {
      return "/materials/";
    } else if constexpr (std::is_same_v<T, Prefab>) {
      return "/prefabs/";
    } else if constexpr (std::is_same_v<T, res::UniformBuffer> ||
                         std::is_same_v<T, std::vector<res::UniformBuffer>>) {
      return "/buffers/";
    }
    return {};
  }

  template <typename T>
  auto store(std::string_view key, std::unique_ptr<T> resource) -> T & {
    auto &value = *resource;
    Owner owner{resource.release(), [](void *data) -> void {
                  std::default_delete<T>{}(static_cast<T *>(data));
                }};

    if (!resources_.try_emplace(std::string(key), typeid(T), std::move(owner))
             .second) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' already exists", key);
    }

    return value;
  }

  [[nodiscard]] static auto qualify(std::string_view directory,
                                    std::string_view path) -> std::string {
    if (path.empty() || path.front() == '/') {
      return std::string(path);
    }

    std::string key(directory);
    key.append(path);

    return key;
  }

  void validate(std::string_view path) const {
    if (path.size() < 2 || path.front() != '/' || path.back() == '/' ||
        path.find('\\') != std::string_view::npos ||
        path.find('\0') != std::string_view::npos) {
      VULKGRAPH_SCENE_ERROR("Invalid resource path '{}'", path);
    }

    size_t start = 1;
    while (start < path.size()) {
      const auto separator = path.find('/', start);
      const auto component = path.substr(start, separator - start);
      if (component.empty() || component == "." || component == "..") {
        VULKGRAPH_SCENE_ERROR("Invalid resource path '{}'", path);
      }
      if (separator == std::string_view::npos) {
        break;
      }
      if (resources_.find(path.substr(0, separator)) != resources_.end()) {
        VULKGRAPH_SCENE_ERROR("Resource '{}' has a resource as a parent", path);
      }
      start = separator + 1;
    }

    auto directory = std::string(path);
    directory += '/';

    const auto child = resources_.lower_bound(directory);
    if (child != resources_.end() &&
        std::string_view(child->first).substr(0, directory.size()) ==
            directory) {
      VULKGRAPH_SCENE_ERROR("Resource path '{}' is already a directory", path);
    }

    if (resources_.find(path) != resources_.end()) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' already exists", path);
    }
  }
};

} // namespace vulkgraph::scene
