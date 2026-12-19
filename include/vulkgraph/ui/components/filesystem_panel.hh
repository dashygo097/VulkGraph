#pragma once

#include "vulkgraph/ui/components/ui_component.hh"
#include "vulkgraph/util/io/filesystem.hh"
#include <array>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace vulkgraph::ui {

class FileSystemPanel final : public UiComponent {
public:
  explicit FileSystemPanel(const util::FileSystem &fs);

private:
  using Entries = std::vector<util::DirectoryEntry>;

  void render() override;
  [[nodiscard]] auto read(std::string_view directory,
                          std::error_code &error) const -> Entries;
  [[nodiscard]] auto open(int root, const std::filesystem::path &directory)
      -> bool;
  void navigate(int root, const std::filesystem::path &directory);
  void navigation();
  void entries();
  void grid(std::optional<std::filesystem::path> &destination);
  void icon(size_t index, std::optional<std::filesystem::path> &destination);
  void tree(const std::filesystem::path &directory, const Entries &entries,
            std::optional<std::filesystem::path> &destination);
  void actions(const std::filesystem::path &path, bool folder,
               std::optional<std::filesystem::path> &destination);

  // dependencies
  const util::FileSystem &fs_;

  // components
  ImGuiTextFilter filter_{};
  Entries entries_{};
  std::map<std::filesystem::path, std::pair<Entries, std::error_code>>
      branches_{};
  std::vector<std::pair<int, std::filesystem::path>> history_{};
  std::filesystem::path directory_{};
  std::filesystem::path selected_{};
  std::string error_{};
  std::array<char, 256> folder_name_{};
  std::string folder_error_{};
  size_t history_index_{0};
  int root_{0};
  int view_{0};
  bool reset_scroll_{false};
};

} // namespace vulkgraph::ui
