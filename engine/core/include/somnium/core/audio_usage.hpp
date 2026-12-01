// Classifies voice lifetime without exposing the audio device to gameplay.
// Both usages share the same bounded pool; only gameplay follows simulation pause.
#pragma once
#include <cstdint>
namespace somnium::core {
enum class AudioUsage : std::uint8_t { Gameplay, Interface };
} // namespace somnium::core
