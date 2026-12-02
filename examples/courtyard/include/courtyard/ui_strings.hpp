// Collects every authored game-interface string for charset validation in CI.
// Text is precomposed Latin UTF-8; runtime never replaces a missing glyph.
#pragma once
#include <array>
#include <courtyard/generation.hpp>
#include <cstdint>
#include <string_view>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
enum class UiText : std::uint8_t {
    Title,
    Invitation,
    Play,
    ConfirmHint,
    Quit,
    Pause,
    Resume,
    Restart,
    BackToTitle,
    Finished,
    Replay,
    Objective,
    HaveKey,
    NoKey,
    Pickup,
    OpenDoor,
    Locked,
    Unlock,
    FindExit,
    GameHint,
    PauseHint,
    Elapsed,
    DynamicDigits,
    Count
};
inline constexpr auto kUiStrings =
    std::to_array<std::string_view>({"SOMNIUM",
                                     "Explorez la cour",
                                     "Jouer",
                                     "Entrée / A : confirmer",
                                     "Quitter",
                                     "Pause",
                                     "Reprendre",
                                     "Recommencer",
                                     "Titre",
                                     "Sortie atteinte",
                                     "Rejouer",
                                     "Trouvez la clé, puis rejoignez la sortie.",
                                     "Clé : acquise",
                                     "Clé : à trouver",
                                     "E / A : ramasser la clé",
                                     "E / A : ouvrir la porte",
                                     "Porte verrouillée : trouvez la clé",
                                     "E / A : déverrouiller la porte",
                                     "Rejoignez la sortie verte",
                                     "WASD / stick : déplacement  |  Échap / Start : pause",
                                     "Scène et ambiance suspendues",
                                     "Temps : ",
                                     "0123456789:"});
static_assert(kUiStrings.size() == static_cast<std::size_t>(UiText::Count));
[[nodiscard]] constexpr std::string_view uiText(UiText id) {
    return kUiStrings[static_cast<std::size_t>(id)];
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
