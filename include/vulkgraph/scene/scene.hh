#pragma once

#include "vulkgraph/core/command/pool.hh"
#include "vulkgraph/core/device.hh"
#include "vulkgraph/logger.hh"
#include "vulkgraph/resource/buffers/uniform_buffer.hh"
#include "vulkgraph/resource/textures/cubemap.hh"
#include "vulkgraph/resource/textures/texture2d.hh"
#include "vulkgraph/scene/geometry/mesh.hh"
#include "vulkgraph/scene/geometry/vertex_import.hh"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vulkgraph::scene {

class Scene {
public:
  explicit Scene(const core::Device &device,
                 const core::CommandPool &commandPool,
                 uint32_t framesInFlight = 2);
  ~Scene();

  Scene(const Scene &) = delete;
  auto operator=(const Scene &) -> Scene & = delete;

  // Uniform buffer management
  template <typename UBOType>
  auto createUniformBuffer(std::string name, const UBOType &initial)
      -> std::vector<res::UniformBuffer> & {
    validateNewResource(uniform_buffers_, name, "uniform buffer");

    std::vector<res::UniformBuffer> buffers;
    buffers.reserve(frames_in_flight_);
    for (uint32_t frame = 0; frame < frames_in_flight_; ++frame) {
      buffers.emplace_back(device_, sizeof(UBOType));
      buffers.back().update(initial);
    }

    return uniform_buffers_.emplace(std::move(name), std::move(buffers))
        .first->second;
  }

  [[nodiscard]] auto uniformBuffer(std::string_view name)
      -> std::vector<res::UniformBuffer> &;

  [[nodiscard]] auto uniformBuffer(std::string_view name) const
      -> const std::vector<res::UniformBuffer> &;

  [[nodiscard]] auto findUniformBuffer(std::string_view name)
      -> std::optional<std::reference_wrapper<std::vector<res::UniformBuffer>>>;

  [[nodiscard]] auto findUniformBuffer(std::string_view name) const
      -> std::optional<
          std::reference_wrapper<const std::vector<res::UniformBuffer>>>;

  void destroyUniformBuffer(std::string_view name);

  // Mesh management
  template <typename VBOType>
  auto createMesh(std::string name, const std::vector<VBOType> &vertices,
                  const std::vector<uint16_t> &indices) -> Mesh<VBOType> & {
    validateNewResource(meshes_, name, "mesh");

    auto mesh = std::make_unique<Mesh<VBOType>>(device_, command_pool_);
    mesh->load(vertices, indices);

    auto &result = *mesh;
    meshes_.emplace(std::move(name), std::move(mesh));
    return result;
  }

  template <typename VBOType>
  auto loadMesh(std::string name, const std::filesystem::path &path,
                const VertexImportDesc &desc = VBOType::vertexImportDesc())
      -> Mesh<VBOType> & {
    validateNewResource(meshes_, name, "mesh");

    auto mesh = std::make_unique<Mesh<VBOType>>(device_, command_pool_);
    mesh->load(path, desc);

    auto &result = *mesh;
    meshes_.emplace(std::move(name), std::move(mesh));
    return result;
  }

  template <typename VBOType>
  [[nodiscard]] auto mesh(std::string_view name) -> Mesh<VBOType> & {
    try {
      return dynamic_cast<Mesh<VBOType> &>(mesh(name));
    } catch (const std::bad_cast &) {
      VULKGRAPH_SCENE_ERROR("Mesh '{}' has a different vertex type", name);
    }
  }

  template <typename VBOType>
  [[nodiscard]] auto mesh(std::string_view name) const
      -> const Mesh<VBOType> & {
    try {
      return dynamic_cast<const Mesh<VBOType> &>(mesh(name));
    } catch (const std::bad_cast &) {
      VULKGRAPH_SCENE_ERROR("Mesh '{}' has a different vertex type", name);
    }
  }

  [[nodiscard]] auto mesh(std::string_view name) -> IMesh &;

  [[nodiscard]] auto mesh(std::string_view name) const -> const IMesh &;

  [[nodiscard]] auto findMesh(std::string_view name)
      -> std::optional<std::reference_wrapper<IMesh>>;

  [[nodiscard]] auto findMesh(std::string_view name) const
      -> std::optional<std::reference_wrapper<const IMesh>>;

  void destroyMesh(std::string_view name);

  [[nodiscard]] auto hasMesh(std::string_view name) const -> bool;

  [[nodiscard]] auto meshCount() const noexcept -> size_t;

  [[nodiscard]] auto selectedMeshName() const noexcept -> const std::string &;

  void selectMesh(std::string name);

  void clearSelectedMesh();

  // Texture management
  auto createTexture(std::string name, res::Texture2DDesc desc)
      -> res::Texture2D &;

  auto loadTexture(std::string name, const std::filesystem::path &path)
      -> res::Texture2D &;

  [[nodiscard]] auto texture(std::string_view name) -> res::Texture2D &;

  [[nodiscard]] auto texture(std::string_view name) const
      -> const res::Texture2D &;

  [[nodiscard]] auto findTexture(std::string_view name)
      -> std::optional<std::reference_wrapper<res::Texture2D>>;

  [[nodiscard]] auto findTexture(std::string_view name) const
      -> std::optional<std::reference_wrapper<const res::Texture2D>>;

  auto createCubemap(std::string name, res::CubemapDesc desc) -> res::Cubemap &;

  auto createCubemap(std::string name,
                     const std::array<std::string, 6> &facePaths,
                     VkFormat format = VK_FORMAT_R8G8B8A8_SRGB)
      -> res::Cubemap &;

  [[nodiscard]] auto cubemap(std::string_view name) -> res::Cubemap &;

  [[nodiscard]] auto cubemap(std::string_view name) const
      -> const res::Cubemap &;

  [[nodiscard]] auto findCubemap(std::string_view name)
      -> std::optional<std::reference_wrapper<res::Cubemap>>;

  [[nodiscard]] auto findCubemap(std::string_view name) const
      -> std::optional<std::reference_wrapper<const res::Cubemap>>;

  void destroyTexture(std::string_view name);

  void destroyCubemap(std::string_view name);

  // Counts
  [[nodiscard]] auto uniformBufferCount() const noexcept -> size_t;

  [[nodiscard]] auto textureCount() const noexcept -> size_t;

  [[nodiscard]] auto cubemapCount() const noexcept -> size_t;

  // Names
  [[nodiscard]] auto listUniformBufferNames() const -> std::vector<std::string>;

  [[nodiscard]] auto listTextureNames() const -> std::vector<std::string>;

  [[nodiscard]] auto listCubemapNames() const -> std::vector<std::string>;

  [[nodiscard]] auto listMeshNames() const -> std::vector<std::string>;

private:
  template <typename ResourceType>
  using ResourceMap =
      std::unordered_map<std::string, std::unique_ptr<ResourceType>>;

  template <typename Resources>
  static void validateNewResource(const Resources &resources,
                                  std::string_view name,
                                  std::string_view kind) {
    if (name.empty()) {
      VULKGRAPH_SCENE_ERROR("Cannot create {} with an empty name", kind);
    }

    if (resources.find(std::string(name)) != resources.end()) {
      VULKGRAPH_SCENE_ERROR("{} resource already exists: {}", kind, name);
    }
  }

  template <typename ResourceType>
  [[nodiscard]] static auto findResource(ResourceMap<ResourceType> &resources,
                                         std::string_view name)
      -> std::optional<std::reference_wrapper<ResourceType>> {
    const auto it = resources.find(std::string(name));
    if (it == resources.end()) {
      return std::nullopt;
    }
    return *it->second;
  }

  template <typename ResourceType>
  [[nodiscard]] static auto
  findResource(const ResourceMap<ResourceType> &resources,
               std::string_view name)
      -> std::optional<std::reference_wrapper<const ResourceType>> {
    const auto it = resources.find(std::string(name));
    if (it == resources.end()) {
      return std::nullopt;
    }
    return *it->second;
  }

  template <typename ResourceType>
  [[nodiscard]] static auto listResourceNames(
      const std::unordered_map<std::string, ResourceType> &resourceMap)
      -> std::vector<std::string> {
    std::vector<std::string> names;
    names.reserve(resourceMap.size());

    for (const auto &[name, _] : resourceMap) {
      names.push_back(name);
    }

    return names;
  }

private:
  // dependencies
  const core::Device &device_;
  const core::CommandPool &command_pool_;

  // components
  const uint32_t frames_in_flight_;
  std::unordered_map<std::string, std::vector<res::UniformBuffer>>
      uniform_buffers_{};
  ResourceMap<res::Texture2D> textures_{};
  ResourceMap<res::Cubemap> cubemaps_{};
  ResourceMap<IMesh> meshes_{};
  std::string selected_mesh_name_{};
};

} // namespace vulkgraph::scene
