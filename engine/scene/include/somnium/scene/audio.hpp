// Advances authored sound clocks independently of the output device and render rate.
// Application gain and mute deliberately have no representation in World.
#pragma once
#include <somnium/scene/world.hpp>

namespace somnium::scene {
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> validateAudio(const World& world);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> advanceAudio(World& world, double seconds);
} // namespace somnium::scene
