// Registers the game's versioned components through the public scene codec table.
// The common checked readers and deferred entity resolver are the only decoding path.
#pragma once
#include <courtyard/generation.hpp>
#include <somnium/scene/serialization.hpp>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
[[nodiscard]] Result<void> registerCodecs(scene::CodecRegistry& codecs);
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
