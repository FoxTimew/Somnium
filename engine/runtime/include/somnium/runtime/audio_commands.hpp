// Offers gameplay bounded one-shot requests without exposing a device or SDL type.
// Emitters use persistent scene identities; ordinals distinguish events within one tick.
#pragma once
#include <somnium/assets/sound.hpp>
#include <somnium/core/audio_usage.hpp>

namespace somnium::runtime {
struct SoundEvent {
    assets::SoundHandle sound{};
    std::string_view emitter;
    std::uint32_t ordinal = 0;
    float gain = 1, minDistance = 1, maxDistance = 20;
    bool spatial = true;
    core::AudioUsage usage = core::AudioUsage::Gameplay;
};
class AudioCommands {
  public:
    virtual ~AudioCommands() = default;
    [[nodiscard]] virtual Result<void> prepareSound(assets::SoundHandle sound) = 0;
    [[nodiscard]] virtual Result<void> playOneShot(const SoundEvent& event) = 0;
};
} // namespace somnium::runtime
