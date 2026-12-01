// Lays out validated UTF-8 with integer advances and emits native atlas pixels.
// Failure restores the original list size; successful emission never grows its storage.
#include <algorithm>
#include <somnium/ui/context.hpp>

namespace somnium::ui {
namespace {
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
auto exhausted() {
    return tl::unexpected(Error{ErrorCode::CapacityExceeded, "UI quad capacity exceeded"});
}
} // namespace
Result<TextSize> measure(const assets::FontScale& font, std::string_view text) {
    if (font.lineHeight <= 0 || font.lineHeight > core::kMaxUiCoordinate)
        return invalid("Invalid font line height");
    std::int64_t pen = 0, left = 0, right = 0, top = 0, bottom = font.lineHeight;
    std::uint32_t previous = 0, characters = 0, quads = 0;
    while (!text.empty()) {
        if (++characters > core::kMaxUiQuads)
            return exhausted();
        auto code = assets::nextFontCodepoint(text);
        if (!code)
            return tl::unexpected(code.error());
        const auto* glyph = font.glyph(*code);
        if (!glyph)
            return invalid("UI text contains an undeclared glyph: " + std::to_string(*code));
        pen += font.kerning(previous, *code);
        if (glyph->width > 0 && glyph->height > 0) {
            left = std::min(left, pen + glyph->bearingX);
            right = std::max(right, pen + glyph->bearingX + glyph->width);
            top = std::min(top, static_cast<std::int64_t>(font.ascent) + glyph->bearingY);
            bottom = std::max(bottom, static_cast<std::int64_t>(font.ascent) + glyph->bearingY +
                                          glyph->height);
            ++quads;
        }
        pen += glyph->advance;
        right = std::max(right, pen);
        if (pen < 0 || pen > core::kMaxUiCoordinate || right - left > core::kMaxUiCoordinate ||
            bottom - top > core::kMaxUiCoordinate)
            return invalid("UI text exceeds pixel bounds");
        previous = *code;
    }
    return TextSize{static_cast<std::int32_t>(right - left),
                    static_cast<std::int32_t>(bottom - top), static_cast<std::int32_t>(left),
                    static_cast<std::int32_t>(top), quads};
}
Result<void> Context::append(const core::Quad& quad) {
    if (!core::validScreenExtent(m_output.extent) || !core::validPixelRect(quad.destination) ||
        !core::validPixelRect(quad.source) || quad.source.x < 0 || quad.source.y < 0 ||
        !quad.image || !core::validUiColor(quad.color))
        return invalid("Invalid UI quad");
    if (quad.destination.width == 0 || quad.destination.height == 0)
        return {};
    if (quad.source.width == 0 || quad.source.height == 0)
        return invalid("Nonempty UI quad requires source pixels");
    if (m_output.quads.size() >=
        std::min<std::size_t>(m_output.quads.capacity(), core::kMaxUiQuads))
        return exhausted();
    m_output.quads.push_back(quad);
    return {};
}
Result<void> Context::panel(core::PixelRect rect, core::UiColor color) {
    return append({rect, {0, 0, 1, 1}, m_resources.solid(), color});
}
Result<void> Context::image(core::PixelRect rect, assets::AssetHandle<assets::Image> handle,
                            core::UiColor tint) {
    auto view = m_resources.image(handle);
    if (!view)
        return tl::unexpected(view.error());
    if (!core::validScreenExtent(view->extent))
        return invalid("Invalid UI image extent");
    return append({rect,
                   {0, 0, static_cast<std::int32_t>(view->extent.width),
                    static_cast<std::int32_t>(view->extent.height)},
                   view->image,
                   tint});
}
Result<void> Context::label(core::PixelRect rect, assets::FontHandle handle, std::string_view text,
                            core::UiColor color, TextAlign align) {
    if (!core::validScreenExtent(m_output.extent) || !core::validPixelRect(rect) ||
        !core::validUiColor(color) || align > TextAlign::Right)
        return invalid("Invalid UI label bounds, color or alignment");
    auto view = m_resources.font(handle, layout().scale());
    if (!view)
        return tl::unexpected(view.error());
    const auto& font = view->metrics;
    auto size = measure(font, text);
    if (!size)
        return tl::unexpected(size.error());
    if (size->width > rect.width || size->height > rect.height)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "UI label does not fit its rectangle"});
    if (m_output.quads.size() + size->quads >
        std::min<std::size_t>(m_output.quads.capacity(), core::kMaxUiQuads))
        return exhausted();
    const auto start = m_output.quads.size();
    const auto spare = rect.width - size->width;
    auto pen = rect.x - size->left +
               (align == TextAlign::Right    ? spare
                : align == TextAlign::Center ? spare / 2
                                             : 0);
    const auto baseline = rect.y + (rect.height - size->height) / 2 - size->top + font.ascent;
    std::uint32_t previous = 0;
    while (!text.empty()) {
        const auto code = *assets::nextFontCodepoint(text); // Preflight verified every scalar.
        const auto& glyph = *font.glyph(code);
        pen += font.kerning(previous, code);
        auto emitted =
            append({{pen + glyph.bearingX, baseline + glyph.bearingY, glyph.width, glyph.height},
                    {glyph.x, glyph.y, glyph.width, glyph.height},
                    view->image,
                    color});
        if (!emitted) {
            m_output.quads.resize(start);
            return emitted;
        }
        pen += glyph.advance;
        previous = code;
    }
    return {};
}
Result<void> Context::button(core::PixelRect rect, assets::FontHandle font, std::string_view text,
                             ButtonPaint paint) {
    const auto start = m_output.quads.size();
    auto result = panel(rect, paint.background);
    if (result)
        result = label(rect, font, text, paint.foreground, TextAlign::Center);
    if (!result)
        m_output.quads.resize(start);
    return result;
}
} // namespace somnium::ui
