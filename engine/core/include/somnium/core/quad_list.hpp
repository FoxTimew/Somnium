// Carries ordered screen geometry and neutral image identities to the renderer.
// No asset pointer, widget state or graphics resource escapes into this value list.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <somnium/core/handle.hpp>
#include <somnium/core/screen.hpp>

namespace somnium::core {
using UiImageId = Handle<struct UiImageTag>;
using UiColor = std::array<float, 4>;
struct Quad {
    PixelRect destination, source;
    UiImageId image;
    UiColor color{1, 1, 1, 1}; // Linear, straight alpha; premultiplied once by the shader.
};
struct QuadList {
    Extent2D extent;
    std::pmr::vector<Quad> quads;
};
[[nodiscard]] inline bool validUiColor(const UiColor& color) {
    return std::ranges::all_of(color, [](float channel) {
        return std::isfinite(channel) && channel >= 0 && channel <= 1;
    });
}
} // namespace somnium::core
