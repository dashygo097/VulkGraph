#include "vulkgraph/ui/components/filesystem_panel.hh"
#include "../icons.hh"
#include "panel_text.hh"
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
  std::sort(entries.begin(), entries.end(),
            [](const auto &left, const auto &right) {
              const bool leftFolder = left.type == Type::directory;
              const bool rightFolder = right.type == Type::directory;
              return leftFolder == rightFolder ? left.name < right.name
                                              : leftFolder;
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
  ImGui::BeginDisabled(history_index_ == 0);
  if (ImGui::Button(icons::back)) {
    const auto &[root, directory] = history_[history_index_ - 1];
    if (open(root, directory)) {
      --history_index_;
    }
  }
  ImGui::SetItemTooltip("Back");
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(history_index_ + 1 >= history_.size());
  if (ImGui::Button(icons::forward)) {
    const auto &[root, directory] = history_[history_index_ + 1];
    if (open(root, directory)) {
      ++history_index_;
    }
  }
  ImGui::SetItemTooltip("Forward");
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(directory_.empty());
  if (ImGui::Button(icons::up)) {
    navigate(root_, directory_.parent_path());
  }
  ImGui::SetItemTooltip("Parent folder");
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button(icons::refresh)) {
    if (history_.empty()) {
      navigate(root_, directory_);
    } else {
      static_cast<void>(open(root_, directory_));
    }
  }
  ImGui::SetItemTooltip("Refresh");
  ImGui::SameLine();
  ImGui::BeginDisabled(history_.empty());
  if (ImGui::Button(icons::newFolder)) {
    folder_name_.fill('\0');
    folder_error_.clear();
    ImGui::OpenPopup("New folder");
  }
  ImGui::SetItemTooltip("New folder");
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
        folder_error_ = error ? error.message()
                              : "A folder with this name already exists.";
      }
    }
    if (!folder_error_.empty()) {
      panelMessage(folder_error_, ImGuiCol_Text);
    }
    ImGui::EndPopup();
  }

  int root = root_;
  const float controlWidth =
      (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
  ImGui::SetNextItemWidth(controlWidth);
  if (ImGui::Combo("##filesystem_root", &root, "App\0User\0")) {
    navigate(root, {});
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(controlWidth);
  reset_scroll_ |= ImGui::Combo("##filesystem_view", &view_, "Tree\0Icons\0");

  const auto &style = ImGui::GetStyle();
  const auto padding = style.FramePadding;
  const auto textColor = style.Colors[ImGuiCol_Text];
  const float gap = style.ItemInnerSpacing.x * 0.5f;
  const ImVec2 crumbPadding{gap, padding.y};
  const auto rootLabel =
      std::string(icons::folder) + (root_ == 0 ? " Application" : " User");
  const float separatorWidth =
      ImGui::CalcTextSize(icons::chevronRight).x + gap * 2.0f;
  float pathWidth = padding.x * 2.0f + ImGui::CalcTextSize(rootLabel.c_str()).x;
  for (const auto &part : directory_) {
    pathWidth += ImGui::CalcTextSize(part.string().c_str()).x +
                 separatorWidth + crumbPadding.x * 2.0f;
  }
  const bool overflow = pathWidth > ImGui::GetContentRegionAvail().x;
  const float pathHeight =
      ImGui::GetFrameHeight() + padding.y * 2.0f +
      (overflow ? style.ScrollbarSize : 0.0f);
  std::optional<std::filesystem::path> destination;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, style.FrameRounding);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, style.Colors[ImGuiCol_FrameBg]);
  if (ImGui::BeginChild("##filesystem_path", {0.0f, pathHeight},
                        ImGuiChildFlags_AlwaysUseWindowPadding,
                        overflow ? ImGuiWindowFlags_HorizontalScrollbar
                                 : ImGuiWindowFlags_NoScrollbar)) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, crumbPadding);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
    ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
    if (directory_.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, textColor);
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(rootLabel.c_str());
      ImGui::PopStyleColor();
    } else if (ImGui::Button(rootLabel.c_str())) {
      destination = std::filesystem::path{};
    }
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
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label.c_str());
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
    if (overflow && (reset_scroll_ || ImGui::IsWindowAppearing())) {
      ImGui::SetScrollHereX(1.0f);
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
      tree(directory_, entries_, destination);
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

void FileSystemPanel::grid(
    std::optional<std::filesystem::path> &destination) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float em = ImGui::GetFontSize();
  std::vector<size_t> visible;
  visible.reserve(entries_.size());
  for (size_t index = 0; index < entries_.size(); ++index) {
    if (filter_.PassFilter(entries_[index].name.c_str())) {
      visible.push_back(index);
    }
  }
  const int columns =
      std::clamp(static_cast<int>(width / (em * 6.0f)), 1, 16);
  const int count = static_cast<int>(visible.size());
  if (visible.empty()) {
    panelMessage(entries_.empty() ? "This folder is empty."
                                  : "No matching files or folders.");
  } else if (ImGui::BeginTable("##icons", columns,
                               ImGuiTableFlags_SizingStretchSame)) {
    ImGuiListClipper clipper;
    clipper.Begin((count + columns - 1) / columns);
    while (clipper.Step()) {
      for (int row = clipper.DisplayStart; row < clipper.DisplayEnd;
           ++row) {
        ImGui::TableNextRow();
        for (int column = 0;
             column < columns && row * columns + column < count; ++column) {
          ImGui::TableSetColumnIndex(column);
          icon(visible[row * columns + column], destination);
        }
      }
    }
    ImGui::EndTable();
  }
}

void FileSystemPanel::icon(
    size_t index, std::optional<std::filesystem::path> &destination) {
  using Type = std::filesystem::file_type;
  const float em = ImGui::GetFontSize();
  const auto &entry = entries_[index];
  const auto &name = entry.name;
  const auto path = directory_ / name;
  const bool folder = entry.type == Type::directory;
  const char *icon = folder ? icons::folder : icons::file;
  const auto color = ImGui::GetColorU32(
      folder ? ImGuiCol_Text : ImGuiCol_TextDisabled);
  const ImVec2 tile{
      std::max(ImGui::GetContentRegionAvail().x, 1.0f), em * 3.4f};
  const auto pos = ImGui::GetCursorScreenPos();
  ImGui::PushID(name.c_str());
  if (ImGui::Selectable("##file", selected_ == path, 0, tile)) {
    selected_ = path;
  }
  if (ImGui::IsItemVisible()) {
    const auto padding = ImGui::GetStyle().FramePadding;
    const ImVec2 end{pos.x + tile.x, pos.y + tile.y};
    auto *draw = ImGui::GetWindowDrawList();
    const float iconSize = em * 1.7f;
    const auto glyph = ImGui::GetFont()->CalcTextSizeA(
        iconSize, FLT_MAX, 0.0f, icon);
    draw->PushClipRect(pos, end, true);
    draw->AddText(
        ImGui::GetFont(), iconSize,
        {pos.x + (tile.x - glyph.x) * 0.5f, pos.y + padding.y},
        color, icon);
    const auto label = ImGui::CalcTextSize(name.c_str());
    const ImVec2 text{
        pos.x + std::max(padding.x, (tile.x - label.x) * 0.5f),
        end.y - label.y - padding.y};
    if (text.x < end.x) {
      ImGui::RenderTextEllipsis(draw, text, end, end.x, name.c_str(),
                                name.c_str() + name.size(), &label);
    }
    draw->PopClipRect();
    if (label.x > tile.x - padding.x * 2.0f) {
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
  const auto &style = ImGui::GetStyle();
  const float em = ImGui::GetFontSize();
  const float gap = style.ItemInnerSpacing.x * 0.5f;
  const ImVec2 padding{gap, style.FramePadding.y};
  const float indent = std::clamp(ImGui::GetContentRegionAvail().x - em * 5.0f,
                                  0.0f, std::min(style.IndentSpacing, em * 0.8f));
  ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, indent);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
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
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth |
                              ImGuiTreeNodeFlags_FramePadding |
                              ImGuiTreeNodeFlags_OpenOnArrow |
                              ImGuiTreeNodeFlags_DrawLinesNone |
                              ImGuiTreeNodeFlags_NavLeftJumpsToParent;
    const bool branch = folder && !entry.symlink;
    if (!branch) {
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (selected_ == path) {
      flags |= ImGuiTreeNodeFlags_Selected;
    }
    const auto origin = ImGui::GetCursorScreenPos();
    const bool expanded = ImGui::TreeNodeEx("##entry", flags, "%s", " ") &&
                          branch;
    if (ImGui::IsItemClicked()) {
      selected_ = path;
    }
    if (folder && ImGui::IsItemHovered() && !ImGui::IsItemToggledOpen() &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      destination = path;
    }
    if (ImGui::IsItemVisible()) {
      auto *draw = ImGui::GetWindowDrawList();
      const auto end = ImGui::GetItemRectMax();
      const float right = end.x - style.FramePadding.x;
      const auto faded = ImGui::GetColorU32(ImGuiCol_TextDisabled);
      const char *icon = folder ? icons::folder : icons::file;

      float trailingWidth = 0.0f;
      if (entry.size && right - origin.x > em * 16.0f) {
        const auto bytes = *entry.size;
        const auto size =
            bytes < 1024
                ? fmt::format("{} B", bytes)
                : (bytes < 1024 * 1024
                       ? fmt::format("{:.1f} KiB", bytes / 1024.0)
                       : fmt::format("{:.1f} MiB", bytes / (1024.0 * 1024.0)));
        const float sizeWidth = ImGui::CalcTextSize(size.c_str()).x;
        draw->AddText({right - sizeWidth, origin.y + padding.y}, faded,
                      size.c_str());
        trailingWidth = sizeWidth + style.ItemSpacing.x;
      }
      treeLabel(name, icon, faded, origin, branch, trailingWidth);
    }
    actions(path, folder, destination);
    if (expanded) {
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
  ImGui::PopStyleVar(2);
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
