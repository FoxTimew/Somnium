// Registers the game's key, lock and exit data without extending the engine schema.
// References use the shared second pass, including subtree duplication remapping.
#pragma once
#include <somnium/game/generation.hpp>
#include <somnium/scene/serialization.hpp>
namespace somnium::game::SOMNIUM_GAME_GENERATION {
[[nodiscard]] Result<void> registerObjectiveCodecs(scene::CodecRegistry& codecs);
}
