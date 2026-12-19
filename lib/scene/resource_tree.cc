#include "vulkgraph/scene/resource_tree.hh"
#include "vulkgraph/scene/prefab.hh"

namespace vulkgraph::scene {

ResourceTree::ResourceTree(const core::Device &device,
                           const core::CommandPool &commandPool,
                           uint32_t framesInFlight)
    : device_(device), command_pool_(commandPool),
      frames_in_flight_(framesInFlight) {
  if (frames_in_flight_ == 0) {
    VULKGRAPH_SCENE_ERROR("Resource tree requires at least one frame slot");
  }
}

auto ResourceTree::loadTexture(std::string_view path,
                               const std::filesystem::path &file)
    -> res::Texture2D & {
  const auto key = qualify(directory<res::Texture2D>(), path);
  validate(key);
  auto texture = std::make_unique<res::Texture2D>(device_, command_pool_);
  texture->update(res::Texture2DDesc::textureFile(file.string()));
  return store(key, std::move(texture));
}

auto ResourceTree::createCubemap(std::string_view path,
                                 const res::CubemapDesc &desc)
    -> res::Cubemap & {
  const auto key = qualify(directory<res::Cubemap>(), path);
  validate(key);
  auto cubemap = std::make_unique<res::Cubemap>(device_, command_pool_);
  cubemap->update(desc);
  return store(key, std::move(cubemap));
}

auto ResourceTree::createPrefab(std::string_view path, const Prefab &prefab)
    -> Prefab & {
  const auto key = qualify(directory<Prefab>(), path);
  validate(key);
  if (!prefab.isValid()) {
    VULKGRAPH_SCENE_ERROR("Invalid prefab '{}'", prefab.name);
  }
  return store(key, std::make_unique<Prefab>(prefab));
}

auto ResourceTree::prefab(std::string_view path) const -> const Prefab & {
  return get<Prefab>(path);
}

auto ResourceTree::qualify(std::string_view directory, std::string_view path)
    -> std::string {
  if (path.empty() || path.front() == '/') {
    return std::string(path);
  }
  std::string key(directory);
  key.append(path);
  return key;
}

auto ResourceTree::paths() const -> std::vector<std::string> {
  std::vector<std::string> result;
  result.reserve(resources_.size());
  for (const auto &entry : resources_) {
    result.push_back(entry.first);
  }
  return result;
}

void ResourceTree::validate(std::string_view path) const {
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
      std::string_view(child->first).substr(0, directory.size()) == directory) {
    VULKGRAPH_SCENE_ERROR("Resource path '{}' is already a directory", path);
  }
  if (resources_.find(path) != resources_.end()) {
    VULKGRAPH_SCENE_ERROR("Resource '{}' already exists", path);
  }
}

} // namespace vulkgraph::scene
