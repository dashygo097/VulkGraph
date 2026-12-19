#pragma once

#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/buffers/uniform_buffer.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/material.hh"
#include "vulkgraph/scene/prefab.hh"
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
                        uint32_t framesInFlight = 1);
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

  auto loadTexture(std::string_view path, const std::filesystem::path &file)
      -> res::Texture2D &;
  auto createCubemap(std::string_view path, const res::CubemapDesc &desc)
      -> res::Cubemap &;

  auto createPrefab(std::string_view path, const Prefab &prefab) -> Prefab &;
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

  [[nodiscard]] auto cubemap(std::string_view path) const
      -> const res::Cubemap & {
    return get<res::Cubemap>(path);
  }

  [[nodiscard]] auto material(std::string_view path) const -> const Material & {
    return get<Material>(path);
  }

  [[nodiscard]] auto prefab(std::string_view path) const -> const Prefab &;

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

  [[nodiscard]] auto paths() const -> std::vector<std::string>;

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
  using Owner = std::unique_ptr<void, void (*)(void *)>;

  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;
  const uint32_t frames_in_flight_;

  // components
  std::map<std::string, std::pair<std::type_index, Owner>, std::less<>>
      resources_{};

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
    Owner owner{resource.release(),
                [](void *data) -> void { delete static_cast<T *>(data); }};
    if (!resources_.try_emplace(std::string(key), typeid(T), std::move(owner))
             .second) {
      VULKGRAPH_SCENE_ERROR("Resource '{}' already exists", key);
    }
    return value;
  }

  void validate(std::string_view path) const;
  [[nodiscard]] static auto qualify(std::string_view directory,
                                    std::string_view path) -> std::string;
};

} // namespace vulkgraph::scene
