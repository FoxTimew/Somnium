// Registers the game's persistent screen and immediate-UI control state.
// Font paths pass through World leases like all other authored asset references.
#pragma once
#include <somnium/game/codecs.hpp>

namespace somnium::game::SOMNIUM_GAME_GENERATION {
[[nodiscard]] scene::ComponentCodec interfaceCodec();
} // namespace somnium::game::SOMNIUM_GAME_GENERATION
