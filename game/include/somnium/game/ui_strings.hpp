// Collects every authored game-interface string for charset validation in CI.
// Text is precomposed Latin UTF-8; runtime never replaces a missing glyph.
#pragma once
#include <array>
#include <cstdint>
#include <somnium/game/generation.hpp>
#include <string_view>

namespace somnium::game::SOMNIUM_GAME_GENERATION {
enum class UiText : std::uint8_t { Title, Invitation, Play, ConfirmHint };
inline constexpr std::array<std::string_view, 4> kUiStrings{"SOMNIUM", "Explorez la cour", "Jouer",
                                                            "Entrée / A : jouer"};
[[nodiscard]] constexpr std::string_view uiText(UiText id) {
    return kUiStrings[static_cast<std::size_t>(id)];
}
} // namespace somnium::game::SOMNIUM_GAME_GENERATION
