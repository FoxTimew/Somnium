// Looks up sorted baked metrics without allocating in successful text emission.
// UTF-8 validation precedes decoding, so malformed input never becomes a glyph ID.
#include <algorithm>
#include <somnium/assets/font.hpp>
#include <tuple>

namespace somnium::assets {
const FontGlyph* FontScale::glyph(std::uint32_t codepoint) const {
    const auto found =
        std::lower_bound(glyphs.begin(), glyphs.end(), codepoint,
                         [](const FontGlyph& value, auto code) { return value.codepoint < code; });
    return found != glyphs.end() && found->codepoint == codepoint ? &*found : nullptr;
}
std::int32_t FontScale::kerning(std::uint32_t left, std::uint32_t right) const {
    const auto key = std::pair(left, right);
    const auto found =
        std::lower_bound(pairs.begin(), pairs.end(), key, [](const FontKerning& value, auto pair) {
            return std::pair(value.left, value.right) < pair;
        });
    return found != pairs.end() && found->left == left && found->right == right ? found->adjustment
                                                                                : 0;
}
Result<std::uint32_t> nextFontCodepoint(std::string_view& text) {
    const auto invalid = [] {
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Font text: malformed UTF-8"});
    };
    if (text.empty())
        return invalid();
    const auto first = static_cast<unsigned char>(text.front());
    const std::size_t count = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    if (count > text.size() || !core::validUtf8(text.substr(0, count)))
        return invalid();
    std::uint32_t code = first & (count == 1 ? 0x7fU : (0x7fU >> count));
    for (std::size_t i = 1; i < count; ++i)
        code = (code << 6) | (static_cast<unsigned char>(text[i]) & 0x3fU);
    text.remove_prefix(count);
    return code;
}
Result<void> Font::validateText(std::string_view text) const {
    while (!text.empty()) {
        auto code = nextFontCodepoint(text);
        if (!code)
            return tl::unexpected(code.error());
        if (!scales.front().glyph(*code))
            return tl::unexpected(
                Error{ErrorCode::InvalidArgument,
                      "Font text: undeclared codepoint " + std::to_string(*code)});
    }
    return {};
}
} // namespace somnium::assets
