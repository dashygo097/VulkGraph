#pragma once

#include "vulkgraph/util/serialization/snapshot.hh"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>

struct ImFont;
struct ImFontAtlas;

namespace vulkgraph::ui {

enum class FontFamily : uint8_t {
  ImGui,
  Inter,
  PlexMono,
};

struct FontDesc {
  FontFamily body{FontFamily::Inter};
  FontFamily editor{FontFamily::PlexMono};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return (body == FontFamily::ImGui || body == FontFamily::Inter ||
            body == FontFamily::PlexMono) &&
           (editor == FontFamily::ImGui || editor == FontFamily::PlexMono);
  }
};

struct FontSnapshot : util::Snapshot<FontSnapshot> {
  FontFamily body{FontFamily::Inter};
  FontFamily editor{FontFamily::PlexMono};

  [[nodiscard]] auto isValid() const noexcept -> bool {
    return FontDesc{body, editor}.isValid();
  }
};

class Font {
public:
  void create(ImFontAtlas &atlas);
  void destroy() noexcept;
  void update(const FontDesc &desc);
  void restore(const FontSnapshot &snapshot);
  [[nodiscard]] auto snapshot() const noexcept -> FontSnapshot;

  [[nodiscard]] auto body() const -> ImFont &;
  [[nodiscard]] auto editor() const -> ImFont &;

private:
  // components
  std::array<std::optional<std::reference_wrapper<ImFont>>, 3> faces_{};

  // state
  FontFamily body_{FontFamily::Inter};
  FontFamily editor_{FontFamily::PlexMono};
};

} // namespace vulkgraph::ui

VULKGRAPH_SNAPSHOT_FIELDS(vulkgraph::ui::FontSnapshot,
                          VULKGRAPH_SNAPSHOT_FIELD(body),
                          VULKGRAPH_SNAPSHOT_FIELD(editor));
