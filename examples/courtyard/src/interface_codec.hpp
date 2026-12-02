// Registers the game's persistent screen and immediate-UI control state.
// Font paths pass through World leases like all other authored asset references.
#pragma once
#include <courtyard/codecs.hpp>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
[[nodiscard]] scene::ComponentCodec interfaceCodec();
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
