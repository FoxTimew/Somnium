// Checks layout arithmetic in wide integers before publishing shader-visible rectangles.
// Clipping uses the framebuffer; empty rectangles never participate in hit testing.
#include <cmath>
#include <somnium/ui/layout.hpp>

namespace somnium::ui {
namespace {
Result<core::PixelRect> rectangle(std::int64_t x, std::int64_t y, std::int64_t width,
                                  std::int64_t height) {
    const auto bound = core::kMaxUiCoordinate;
    if (x < -bound || y < -bound || x > bound || y > bound || width < 0 || height < 0 ||
        width > bound || height > bound || x + width > bound || y + height > bound)
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "UI rectangle exceeds pixel bounds"});
    return core::PixelRect{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y),
                           static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)};
}
} // namespace
Result<core::PixelRect> Layout::place(Anchor anchor, core::PixelRect design) const {
    if (!core::validScreenExtent(m_extent) || anchor > Anchor::BottomRight ||
        !core::validPixelRect(design))
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid UI layout or anchor"});
    const auto factor = static_cast<std::int64_t>(scale());
    const auto width = design.width * factor, height = design.height * factor;
    const auto horizontal = static_cast<unsigned>(anchor) % 3;
    const auto vertical = static_cast<unsigned>(anchor) / 3;
    const auto position = [](std::uint32_t extent, std::int64_t size, std::int64_t offset,
                             unsigned alignment) {
        if (alignment == 2)
            return static_cast<std::int64_t>(extent) - size - offset;
        return offset + (alignment == 1 ? (static_cast<std::int64_t>(extent) - size) / 2 : 0);
    };
    return rectangle(position(m_extent.width, width, design.x * factor, horizontal),
                     position(m_extent.height, height, design.y * factor, vertical), width, height);
}
Result<core::PixelRect> Layout::stack(core::PixelRect parent, core::Extent2D item,
                                      std::uint32_t index, std::uint32_t gap,
                                      StackAxis axis) const {
    if (!core::validScreenExtent(m_extent) || !core::validPixelRect(parent) ||
        item.width > static_cast<std::uint32_t>(core::kMaxUiCoordinate) ||
        item.height > static_cast<std::uint32_t>(core::kMaxUiCoordinate) ||
        gap > static_cast<std::uint32_t>(core::kMaxUiCoordinate) || index >= core::kMaxUiQuads ||
        axis > StackAxis::Vertical)
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid UI stack"});
    const auto factor = static_cast<std::int64_t>(scale());
    const auto width = item.width * factor, height = item.height * factor;
    const auto offset = ((axis == StackAxis::Vertical ? height : width) + gap * factor) * index;
    const auto x = parent.x + (axis == StackAxis::Horizontal ? offset : 0);
    const auto y = parent.y + (axis == StackAxis::Vertical ? offset : 0);
    if (x + width > static_cast<std::int64_t>(parent.x) + parent.width ||
        y + height > static_cast<std::int64_t>(parent.y) + parent.height)
        return tl::unexpected(Error{ErrorCode::CapacityExceeded, "UI stack exceeds its parent"});
    return rectangle(x, y, width, height);
}
bool contains(core::PixelRect rect, double x, double y) {
    return core::validPixelRect(rect) && rect.width != 0 && rect.height != 0 && std::isfinite(x) &&
           std::isfinite(y) && x >= rect.x && y >= rect.y &&
           x < static_cast<double>(rect.x) + rect.width &&
           y < static_cast<double>(rect.y) + rect.height;
}
} // namespace somnium::ui
