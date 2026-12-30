#include "vulkgraph/ui/components/filesystem_panel.hh"
#include "panel_text.hh"
#include "vulkgraph/ui/icons.hh"
#include <algorithm>
#include <cfloat>
#include <spdlog/fmt/fmt.h>

namespace vulkgraph::ui {

FileSystemPanel::FileSystemPanel(const util::FileSystem &fs)
    : UiComponent("File System"), fs_(fs) {
  navigate(0, {});
}

auto FileSystemPanel::read(std::string_view directory,
                           std::error_code &error) const -> Entries {
  using Type = std::filesystem::file_type;
  auto entries = fs_.list(directory, error);
  std::sort(
      entries.begin(), entries.end(), [](const auto &left, const auto &right) {
        const bool leftFolder = left.type == Type::directory;
        const bool rightFolder = right.type == Type::directory;
        return leftFolder == rightFolder ? left.name < right.name : leftFolder;
      });
  return entries;
}

auto FileSystemPanel::open(int root, const std::filesystem::path &directory)
    -> bool {
  const std::string prefix = root == 0 ? "app://" : "user://";
  const auto relative = directory.empty() ? "." : directory.generic_string();
  std::error_code error;
  auto entries = read(prefix + relative, error);
  if (error) {
    error_ = error.message();
    return false;
  }

  const bool directoryChanged = root_ != root || directory_ != directory;
  if (directoryChanged) {
    selected_.clear();
  } else if (!selected_.empty()) {
    (void)fs_.tryResolve(prefix + selected_.generic_string(), error);
    if (error) {
      selected_.clear();
    }
  }
  root_ = root;
  directory_ = directory;
  entries_ = std::move(entries);
  branches_.clear();
  reset_scroll_ |= directoryChanged;
  error_.clear();
  return true;
}

void FileSystemPanel::navigate(int root,
                               const std::filesystem::path &directory) {
  if (!history_.empty() && root == root_ && directory == directory_) {
    return;
  }
  if (!open(root, directory)) {
    return;
  }
  if (!history_.empty()) {
    history_.resize(history_index_ + 1);
  }
  history_.emplace_back(root_, directory_);
  history_index_ = history_.size() - 1;
}

void FileSystemPanel::navigation() {
  const auto &style = ImGui::GetStyle();
  const float height = ImGui::GetFrameHeight();
  const float spacing = style.ItemInnerSpacing.x;
  const float width =
      std::clamp((ImGui::GetContentRegionAvail().x - spacing * 4.0f) / 5.0f,
                 ImGui::GetFontSize(), height);
  const ImVec2 buttonSize{width, height};

  ImGui::BeginDisabled(history_index_ == 0);
  if (panelIconButton(icons::back, "Back", buttonSize)) {
    const auto &[root, directory] = history_[history_index_ - 1];
    if (open(root, directory)) {
      --history_index_;
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, spacing);
  ImGui::BeginDisabled(history_index_ + 1 >= history_.size());
  if (panelIconButton(icons::forward, "Forward", buttonSize)) {
    const auto &[root, directory] = history_[history_index_ + 1];
    if (open(root, directory)) {
      ++history_index_;
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, spacing);
  ImGui::BeginDisabled(directory_.empty());
  if (panelIconButton(icons::up, "Parent folder", buttonSize)) {
    navigate(root_, directory_.parent_path());
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, spacing);
  if (panelIconButton(icons::refresh, "Refresh", buttonSize)) {
    if (history_.empty()) {
      navigate(root_, directory_);
    } else {
      static_cast<void>(open(root_, directory_));
    }
  }
  ImGui::SameLine(0.0f, spacing);
  ImGui::BeginDisabled(history_.empty());
  if (panelIconButton(icons::newFolder, "New folder", buttonSize)) {
    folder_name_.fill('\0');
    folder_error_.clear();
    ImGui::OpenPopup("New folder");
  }
  ImGui::EndDisabled();

  if (ImGui::BeginPopup("New folder")) {
    if (ImGui::IsWindowAppearing()) {
      ImGui::SetKeyboardFocusHere();
    }
    const bool entered = ImGui::InputTextWithHint(
        "##folder_name", "Folder name", folder_name_.data(),
        folder_name_.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("Create") || entered) {
      const std::filesystem::path name(folder_name_.data());
      const std::string prefix = root_ == 0 ? "app://" : "user://";
      const auto relative =
          directory_.empty() ? "." : directory_.generic_string();
      std::error_code error;
      if (fs_.createDirectory(prefix + relative, name, error)) {
        if (open(root_, directory_)) {
          selected_ = directory_ / name;
        }
        ImGui::CloseCurrentPopup();
      } else if (error == std::errc::invalid_argument) {
        folder_error_ = "Enter a single folder name.";
      } else {
        folder_error_ =
            error ? error.message() : "A folder with this name already exists.";
      }
    }
    if (!folder_error_.empty()) {
      panelMessage(folder_error_, ImGuiCol_Text);
    }
    ImGui::EndPopup();
  }

  int root = root_;
  const float controlWidth =
      (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) *
      0.5f;
  ImGui::SetNextItemWidth(controlWidth);
  if (panelCombo("##filesystem_root", root, {"App", "User"})) {
    navigate(root, {});
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(controlWidth);
  reset_scroll_ |= panelCombo("##filesystem_view", view_, {"Tree", "Icons"});

  const auto padding = style.FramePadding;
  const auto textColor = style.Colors[ImGuiCol_Text];
  const float gap = style.ItemInnerSpacing.x * 0.5f;
  const ImVec2 crumbPadding{gap, padding.y};
  const auto rootLabel =
      std::string(icons::folder) + (root_ == 0 ? " Application" : " User");
  const float separatorWidth =
      ImGui::CalcTextSize(icons::chevronRight).x + gap * 2.0f;
  float pathWidth = padding.x * 2.0f + crumbPadding.x * 2.0f +
                    ImGui::CalcTextSize(rootLabel.c_str()).x;
  for (const auto &part : directory_) {
    pathWidth += ImGui::CalcTextSize(part.string().c_str()).x + separatorWidth +
                 crumbPadding.x * 2.0f;
  }
  const bool overflow = pathWidth > ImGui::GetContentRegionAvail().x;
  const float pathHeight = ImGui::GetFrameHeight() + padding.y * 2.0f;
  std::optional<std::filesystem::path> destination;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, style.FrameRounding);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, style.Colors[ImGuiCol_FrameBg]);
  if (ImGui::BeginChild("##filesystem_path", {0.0f, pathHeight},
                        ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoScrollbar)) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, crumbPadding);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
    ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
    if (overflow && !directory_.empty()) {
      if (ImGui::Button("…##parents")) {
        ImGui::OpenPopup("##parent_folders");
      }
      ImGui::SetItemTooltip("Parent folders");
      ImGui::SameLine(0.0f, gap);
      ImGui::AlignTextToFramePadding();
      panelText(directory_.filename().string());
      ImGui::SetItemTooltip("%s", directory_.generic_string().c_str());

      if (ImGui::BeginPopup("##parent_folders")) {
        if (ImGui::MenuItem(rootLabel.c_str())) {
          destination = std::filesystem::path{};
        }
        std::filesystem::path crumb;
        for (const auto &part : directory_) {
          crumb /= part;
          if (crumb == directory_) {
            break;
          }
          const auto key = crumb.generic_string();
          ImGui::PushID(key.c_str());
          if (ImGui::MenuItem(part.string().c_str())) {
            destination = crumb;
          }
          ImGui::PopID();
        }
        ImGui::EndPopup();
      }
    } else if (directory_.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, textColor);
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + crumbPadding.x);
      ImGui::AlignTextToFramePadding();
      panelText(rootLabel);
      ImGui::PopStyleColor();
    } else if (ImGui::Button(rootLabel.c_str())) {
      destination = std::filesystem::path{};
    }
    if (!overflow) {
      std::filesystem::path crumb;
      for (const auto &part : directory_) {
        crumb /= part;
        const auto label = part.string();
        ImGui::SameLine(0.0f, gap);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(icons::chevronRight);
        ImGui::SameLine(0.0f, gap);
        if (crumb == directory_) {
          ImGui::PushStyleColor(ImGuiCol_Text, textColor);
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + crumbPadding.x);
          ImGui::AlignTextToFramePadding();
          panelText(label);
          ImGui::PopStyleColor();
        } else {
          const auto key = crumb.generic_string();
          ImGui::PushID(key.c_str());
          if (ImGui::Button(label.c_str())) {
            destination = crumb;
          }
          ImGui::PopID();
        }
      }
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
  if (destination) {
    navigate(root_, *destination);
  }
}

void FileSystemPanel::render() {
  navigation();

  ImGui::SetNextItemWidth(-1.0f);
  if (ImGui::InputTextWithHint("##filesystem_filter",
                               view_ == 0 ? "Filter files in open folders..."
                                          : "Filter this folder...",
                               filter_.InputBuf, sizeof(filter_.InputBuf))) {
    filter_.Build();
  }
  if (!error_.empty()) {
    panelMessage(error_);
  }
  entries();
}

void FileSystemPanel::entries() {
  std::optional<std::filesystem::path> destination;
  if (std::exchange(reset_scroll_, false)) {
    ImGui::SetNextWindowScroll({0.0f, 0.0f});
  }
  if (ImGui::BeginChild("##filesystem_entries")) {
    ImGui::PushID(root_);
    if (view_ == 0) {
      ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,
                          ImGui::GetFontSize() * treeIndentScale);
      tree(directory_, entries_, destination);
      ImGui::PopStyleVar();
    } else {
      grid(destination);
    }
    ImGui::PopID();
  }
  ImGui::EndChild();
  if (destination) {
    navigate(root_, *destination);
  }
}

void FileSystemPanel::grid(std::optional<std::filesystem::path> &destination) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float em = ImGui::GetFontSize();
  std::vector<size_t> visible;
  visible.reserve(entries_.size());
  for (size_t index = 0; index < entries_.size(); ++index) {
    if (filter_.PassFilter(entries_[index].name.c_str())) {
      visible.push_back(index);
    }
  }
  const int columns = std::clamp(static_cast<int>(width / (em * 6.0f)), 1, 16);
  const int count = static_cast<int>(visible.size());
  if (visible.empty()) {
    panelMessage(entries_.empty() ? "This folder is empty."
                                  : "No matching files or folders.");
  } else if (ImGui::BeginTable("##icons", columns,
                               ImGuiTableFlags_SizingStretchSame)) {
    ImGuiListClipper clipper;
    clipper.Begin((count + columns - 1) / columns);
    while (clipper.Step()) {
      for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
        ImGui::TableNextRow();
        for (int column = 0; column < columns && row * columns + column < count;
             ++column) {
          ImGui::TableSetColumnIndex(column);
          icon(visible[row * columns + column], destination);
        }
      }
    }
    ImGui::EndTable();
  }
}

void FileSystemPanel::icon(size_t index,
                           std::optional<std::filesystem::path> &destination) {
  using Type = std::filesystem::file_type;
  const float em = ImGui::GetFontSize();
  const auto &entry = entries_[index];
  const auto &name = entry.name;
  const auto path = directory_ / name;
  const bool folder = entry.type == Type::directory;
  const char *icon = folder ? icons::folder : icons::file;
  const auto color =
      ImGui::GetColorU32(folder ? ImGuiCol_Text : ImGuiCol_TextDisabled);
  const auto &style = ImGui::GetStyle();
  const auto padding = style.FramePadding;
  const float gap = style.ItemInnerSpacing.y;
  const float iconSize = em * 1.7f;
  const ImVec2 tile{std::max(ImGui::GetContentRegionAvail().x, 1.0f),
                    padding.y * 2.0f + iconSize + gap + em};
  const auto pos = ImGui::GetCursorScreenPos();
  ImGui::PushID(name.c_str());
  if (ImGui::Selectable("##file", selected_ == path, 0, tile)) {
    selected_ = path;
  }
  if (ImGui::IsItemVisible()) {
    const ImVec2 end{pos.x + tile.x, pos.y + tile.y};
    auto *draw = ImGui::GetWindowDrawList();
    const auto glyph =
        ImGui::GetFont()->CalcTextSizeA(iconSize, FLT_MAX, 0.0f, icon);
    draw->PushClipRect(pos, end, true);
    draw->AddText(ImGui::GetFont(), iconSize,
                  {pos.x + (tile.x - glyph.x) * 0.5f, pos.y + padding.y}, color,
                  icon);

    const auto line = std::string_view(name).substr(0, name.find('\n'));
    const auto label =
        ImGui::CalcTextSize(line.data(), line.data() + line.size());
    const float right = end.x - padding.x;
    const ImVec2 text{pos.x + std::max(padding.x, (tile.x - label.x) * 0.5f),
                      rowTextY(pos.y + padding.y + iconSize + gap + em * 0.5f)};
    if (text.x < right) {
      ImGui::RenderTextEllipsis(draw, text, {right, end.y}, right, line.data(),
                                line.data() + line.size(), &label);
    }
    draw->PopClipRect();
    if (text.x + label.x > right || line.size() != name.size()) {
      ImGui::SetItemTooltip("%s", name.c_str());
    }
  }
  if (folder && ImGui::IsItemHovered() &&
      ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    destination = path;
  }
  actions(path, folder, destination);
  ImGui::PopID();
}

void FileSystemPanel::tree(const std::filesystem::path &directory,
                           const Entries &entries,
                           std::optional<std::filesystem::path> &destination) {
  using Type = std::filesystem::file_type;
  bool visible = false;
  for (const auto &entry : entries) {
    const auto &name = entry.name;
    const bool folder = entry.type == Type::directory;
    if (!folder && !filter_.PassFilter(name.c_str())) {
      continue;
    }
    visible = true;
    const auto path = directory / name;
    const auto key = path.generic_string();
    ImGui::PushID(key.c_str());
    ImGuiTreeNodeFlags flags = 0;
    const bool branch = folder && !entry.symlink;
    if (!branch) {
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (selected_ == path) {
      flags |= ImGuiTreeNodeFlags_Selected;
    }
    std::string size;
    if (entry.size &&
        ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 12.0f &&
        ImGui::IsRectVisible({1.0f, ImGui::GetFrameHeight()})) {
      const auto bytes = *entry.size;
      if (bytes < 1024) {
        size = fmt::format("{} B", bytes);
      } else if (bytes < 1024 * 1024) {
        size = fmt::format("{:.1f} KiB", bytes / 1024.0);
      } else {
        size = fmt::format("{:.1f} MiB", bytes / (1024.0 * 1024.0));
      }
    }

    const bool expanded =
        treeRow("##entry", name, folder ? icons::folder : icons::file,
                ImGui::GetColorU32(ImGuiCol_TextDisabled), flags, size);
    if (ImGui::IsItemClicked() || ImGui::IsItemActivated()) {
      selected_ = path;
    }
    if (folder && ImGui::IsItemHovered() && !ImGui::IsItemToggledOpen() &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      destination = path;
    }
    actions(path, folder, destination);
    if (expanded && branch) {
      auto [cached, inserted] = branches_.try_emplace(path);
      auto &[children, error] = cached->second;
      if (inserted) {
        const std::string prefix = root_ == 0 ? "app://" : "user://";
        children = read(prefix + key, error);
      }
      if (error) {
        panelMessage(error.message());
      } else {
        tree(path, children, destination);
      }
      ImGui::TreePop();
    }
    ImGui::PopID();
  }
  if (!visible) {
    panelMessage(entries.empty() ? "This folder is empty."
                                 : "No matching files.");
  }
}

void FileSystemPanel::actions(
    const std::filesystem::path &path, bool folder,
    std::optional<std::filesystem::path> &destination) {
  if (!ImGui::BeginPopupContextItem("##file_actions")) {
    return;
  }
  selected_ = path;
  const auto name = path.filename().string();
  const auto relative = path.generic_string();
  const std::string prefix = root_ == 0 ? "app://" : "user://";
  const auto logical = prefix + relative;
  if (folder && ImGui::MenuItem("Open folder")) {
    destination = path;
  }
  if (ImGui::MenuItem("Copy name")) {
    ImGui::SetClipboardText(name.c_str());
  }
  if (ImGui::MenuItem("Copy logical path")) {
    ImGui::SetClipboardText(logical.c_str());
  }
  if (ImGui::MenuItem("Copy relative path")) {
    ImGui::SetClipboardText(relative.c_str());
  }
  if (ImGui::MenuItem("Copy full path")) {
    std::error_code error;
    if (const auto resolved = fs_.tryResolve(logical, error)) {
      ImGui::SetClipboardText(resolved->string().c_str());
    } else {
      error_ = error.message();
    }
  }
  ImGui::EndPopup();
}

} // namespace vulkgraph::ui
