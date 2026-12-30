#pragma once

#include "vulkgraph/pipe/descriptors/set.hh"
#include <map>
#include <vector>

namespace vulkgraph::pipe {

class DescriptorSets {
public:
  explicit DescriptorSets(const std::vector<DescriptorSetLayout> &layouts)
      : layouts_(layouts) {}
  ~DescriptorSets() = default;

  DescriptorSets(const DescriptorSets &) = delete;
  auto operator=(const DescriptorSets &) -> DescriptorSets & = delete;
  DescriptorSets(DescriptorSets &&) noexcept = default;

  void add(VkCommandBuffer commands, DescriptorSet set);
  void clear() noexcept { sets_.clear(); }
  [[nodiscard]] auto empty() const noexcept -> bool { return sets_.empty(); }
  [[nodiscard]] auto layouts() const noexcept
      -> const std::vector<DescriptorSetLayout> & {
    return layouts_;
  }
  [[nodiscard]] auto at(uint32_t set,
                        VkCommandBuffer commands = VK_NULL_HANDLE) const
      -> const DescriptorSet &;

private:
  // dependencies
  const std::vector<DescriptorSetLayout> &layouts_;

  // components
  std::map<VkCommandBuffer, std::vector<DescriptorSet>> sets_{};
};

} // namespace vulkgraph::pipe
