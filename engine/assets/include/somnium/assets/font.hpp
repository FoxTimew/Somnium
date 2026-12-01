// Describes baked coverage and integer metrics, independently of a rasterizer or GPU.
// Borrow these immutable products only while their typed asset handle is retained.
#pragma once
#include <array>
#include <somnium/assets/manager.hpp>
#include <somnium/core/conventions.hpp>
#include <somnium/core/export.hpp>

namespace somnium::assets {
struct FontGlyph {
    std::uint32_t codepoint = 0;
    std::int32_t x = 0, y = 0, width = 0, height = 0;
    std::int32_t bearingX = 0, bearingY = 0, advance = 0;
};
struct FontKerning {
    std::uint32_t left = 0, right = 0;
    std::int32_t adjustment = 0;
};
struct FontScale {
    std::uint32_t width = 0, height = 0;
    std::int32_t ascent = 0, lineHeight = 0;
    core::Bytes coverage;
    std::vector<FontGlyph> glyphs;
    std::vector<FontKerning> pairs;
    [[nodiscard]] SOMNIUM_ENGINE_API const FontGlyph* glyph(std::uint32_t codepoint) const;
    [[nodiscard]] SOMNIUM_ENGINE_API std::int32_t kerning(std::uint32_t left,
                                                          std::uint32_t right) const;
};
struct Font {
    std::uint32_t basePixels = 0;
    std::array<FontScale, core::kMaxUiScale> scales;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> validateText(std::string_view text) const;
};
using FontHandle = AssetHandle<Font>;
// Consumes exactly one validated UTF-8 scalar; failure does not consume any input.
[[nodiscard]] SOMNIUM_ENGINE_API Result<std::uint32_t> nextFontCodepoint(std::string_view& text);
class SOMNIUM_ENGINE_TYPE FontLoader final : public Loader<Font> {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Font> load(const core::ByteReader& reader,
                                                       std::string_view path) const override;
};
} // namespace somnium::assets
