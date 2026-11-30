// Computes deterministic button interaction from ordered action edges and pointer snapshots.
// ControlState is caller-owned scene data, never retained by the UI subsystem.
#pragma once
#include <somnium/input/input.hpp>
#include <somnium/ui/layout.hpp>

namespace somnium::ui {
using ButtonId = std::uint32_t; // Zero means no button; declared IDs are stable game values.
struct Button {
    ButtonId id;
    core::PixelRect rect;
    std::uint32_t order;
};
struct Controls {
    input::ActionId previous, next, activate, click;
};
struct ControlState {
    ButtonId selected = 0, armed = 0;
    std::uint64_t armedCancellation = 0;
    std::int32_t repeatDirection = 0;
    std::uint32_t repeatSteps = 0;
};
struct Interaction {
    std::array<ButtonId, core::kMaxUiButtons> activated{};
    std::uint32_t count = 0;
    ButtonId hovered = 0;
};
[[nodiscard]] SOMNIUM_ENGINE_API Result<Interaction>
interact(std::span<const Button> buttons, ControlState& state, const input::State& input,
         Controls controls, core::Extent2D framebuffer);
} // namespace somnium::ui
