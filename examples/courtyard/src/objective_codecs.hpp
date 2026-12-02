// Registers the game's key, lock and exit data without extending the engine schema.
// References use the shared second pass, including subtree duplication remapping.
#pragma once
#include <courtyard/generation.hpp>
#include <somnium/scene/serialization.hpp>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
[[nodiscard]] Result<void> registerObjectiveCodecs(scene::CodecRegistry& codecs);
}
