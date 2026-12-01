// Computes integer pixel rectangles from explicit anchors and stack positions.
// The actual framebuffer extent anchors content; font coverage is never rescaled.
#pragma once
#include <somnium/core/export.hpp>
#include <somnium/core/result.hpp>
#include <somnium/core/screen.hpp>

namespace somnium::ui {
enum class Anchor : std::uint8_t {
    TopLeft,
    TopCenter,
    TopRight,
    CenterLeft,
    Center,
    CenterRight,
    BottomLeft,
    BottomCenter,
    BottomRight
};
enum class StackAxis : std::uint8_t { Horizontal, Vertical };
class Layout final {
  public:
    explicit Layout(core::Extent2D extent) : m_extent(extent) {}
    [[nodiscard]] std::uint32_t scale() const {
        return std::clamp(std::min(m_extent.width / core::kUiReferenceWidth,
                                   m_extent.height / core::kUiReferenceHeight),
                          1U, core::kMaxUiScale);
    }
    [[nodiscard]] core::Extent2D extent() const {
        return m_extent;
    }
    // Positive offsets point inward at right/bottom anchors, downward/rightward otherwise.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<core::PixelRect> place(Anchor anchor,
                                                                   core::PixelRect design) const;
    // Parent is already in pixels; child size and gap are in reference units.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<core::PixelRect>
    stack(core::PixelRect parent, core::Extent2D item, std::uint32_t index, std::uint32_t gap,
          StackAxis axis = StackAxis::Vertical) const;

  private:
    core::Extent2D m_extent;
};
[[nodiscard]] SOMNIUM_ENGINE_API bool contains(core::PixelRect rect, double x, double y);
} // namespace somnium::ui
