// Shares the game's authored sound-cue codec and bounded playback helpers.
// Interface sounds use the existing voice usage, never a separate mixer or bus.
#pragma once
#include <courtyard/components.hpp>
#include <somnium/scene/serialization.hpp>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
[[nodiscard]] scene::Json cueData(const SoundCue& cue, std::string_view path = {});
[[nodiscard]] Result<scene::Json> writeCue(const scene::World& world, const SoundCue& cue);
[[nodiscard]] Result<SoundCue> readCue(const scene::World& world, const scene::Json& data,
                                       scene::DeserializeContext& context);
[[nodiscard]] Result<void> prepareCue(const scene::World& world, const SoundCue& cue,
                                      runtime::AudioCommands* audio);
[[nodiscard]] Result<void> emitCue(const SoundCue& cue, std::string_view emitter,
                                   std::uint32_t ordinal, runtime::AudioCommands* audio,
                                   core::AudioUsage usage = core::AudioUsage::Gameplay);
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
