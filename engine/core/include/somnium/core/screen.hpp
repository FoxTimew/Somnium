// Shares pixel geometry across platform, input and rendering without native types.
// Pointer coordinates retain the logical extent at collection, including replay.
#pragma once
#include <cstdint>
#include <somnium/core/conventions.hpp>

namespace somnium::core {
struct Extent2D {
    std::uint32_t width = 0, height = 0;
    bool operator==(const Extent2D&) const = default;
};
struct PixelRect {
    std::int32_t x = 0, y = 0, width = 0, height = 0;
    bool operator==(const PixelRect&) const = default;
};
struct PointerPosition {
    float x = 0, y = 0;
    Extent2D extent;
    bool present = false;
    bool operator==(const PointerPosition&) const = default;
};
[[nodiscard]] inline bool validScreenExtent(Extent2D extent) {
    return extent.width != 0 && extent.height != 0 &&
           extent.width <= static_cast<std::uint32_t>(kMaxUiCoordinate) &&
           extent.height <= static_cast<std::uint32_t>(kMaxUiCoordinate);
}
[[nodiscard]] inline bool validPixelRect(PixelRect rect) {
    return rect.width >= 0 && rect.height >= 0 && rect.x >= -kMaxUiCoordinate &&
           rect.y >= -kMaxUiCoordinate && rect.x <= kMaxUiCoordinate &&
           rect.y <= kMaxUiCoordinate &&
           static_cast<std::int64_t>(rect.x) + rect.width <= kMaxUiCoordinate &&
           static_cast<std::int64_t>(rect.y) + rect.height <= kMaxUiCoordinate;
}
} // namespace somnium::core
