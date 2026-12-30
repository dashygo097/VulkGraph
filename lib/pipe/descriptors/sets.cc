#include "vulkgraph/pipe/descriptors/sets.hh"
#include "vulkgraph/logger.hh"
#include <utility>

namespace vulkgraph::pipe {

void DescriptorSets::add(VkCommandBuffer commands, DescriptorSet set) {
  auto &sets = sets_[commands];
  if (sets.size() == layouts_.size()) {
    VULKGRAPH_PIPE_ERROR("Descriptor sets already allocated");
  }
  sets.push_back(std::move(set));
}

auto DescriptorSets::at(uint32_t set, VkCommandBuffer commands) const
    -> const DescriptorSet & {
  const auto entry = sets_.find(commands);
  if (entry == sets_.end() || set >= entry->second.size()) {
    VULKGRAPH_PIPE_ERROR("Descriptor set {} is not allocated", set);
  }
  return entry->second[set];
}

} // namespace vulkgraph::pipe
