#include "vulkgraph/ui/font.hh"
#include "vulkgraph/logger.hh"
#include <imgui.h>

namespace vulkgraph::ui {

namespace {

// FIXME: hardcoded paths
#include "../../3rdparty/fonts/IBM-Plex/plex_mono_regular.inc"
#include "../../3rdparty/fonts/Inter/inter_regular.inc"
#include "../../3rdparty/fonts/lucide/lucide_subset.inc"

} // namespace

void Font::create(ImFontAtlas &atlas) {
  static constexpr ImWchar iconRange[]{0xe000, 0xe5ff, 0};
  ImFontConfig text{};
  text.GlyphExcludeRanges = iconRange;
  const std::array fonts{
      atlas.AddFontDefaultVector(&text),
      atlas.AddFontFromMemoryCompressedTTF(interRegular_compressed_data,
                                           interRegular_compressed_size, 0.0f,
                                           &text),
      atlas.AddFontFromMemoryCompressedTTF(plexMonoRegular_compressed_data,
                                           plexMonoRegular_compressed_size,
                                           0.0f, &text),
  };
  for (size_t index = 0; index < fonts.size(); ++index) {
    if (!fonts[index]) {
      VULKGRAPH_UI_ERROR("Failed to load UI font {}", index);
    }
    ImFontConfig icons{};
    icons.MergeMode = true;
    icons.DstFont = fonts[index];
    icons.ExtraSizeScale = 0.9f;
    icons.GlyphOffset.y = 1.0f;
    if (!atlas.AddFontFromMemoryCompressedTTF(lucideSubset_compressed_data,
                                              lucideSubset_compressed_size,
                                              16.0f, &icons)) {
      VULKGRAPH_UI_ERROR("Failed to merge UI icon font");
    }
    faces_[index] = *fonts[index];
  }
}

void Font::destroy() noexcept { faces_ = {}; }

void Font::update(const FontDesc &desc) {
  if (!desc.isValid()) {
    VULKGRAPH_UI_ERROR("Invalid UI font descriptor");
  }
  body_ = desc.body;
  editor_ = desc.editor;
}

void Font::restore(const FontSnapshot &snapshot) {
  update({snapshot.body, snapshot.editor});
}

auto Font::snapshot() const noexcept -> FontSnapshot {
  return {.body = body_, .editor = editor_};
}

auto Font::body() const -> ImFont & {
  return faces_[static_cast<size_t>(body_)].value().get();
}

auto Font::editor() const -> ImFont & {
  return faces_[static_cast<size_t>(editor_)].value().get();
}

} // namespace vulkgraph::ui
