// Records the gameplay contract with CPU assets and no output device.
// Owning event identities permits exact comparisons across complete World reconstruction.
#pragma once
#include <algorithm>
#include <array>
#include <somnium/runtime/audio_commands.hpp>
#include <string_view>
#include <vector>

namespace somnium::testing {
struct SoundDecision {
    std::uint64_t tick;
    assets::SoundHandle sound;
    std::array<char, 64> emitter{};
    std::uint32_t ordinal;
    float gain, minDistance, maxDistance;
    bool spatial;
    core::AudioUsage usage;
    friend bool operator==(const SoundDecision&, const SoundDecision&) = default;
};
class AudioRecorder final : public runtime::AudioCommands {
  public:
    explicit AudioRecorder(assets::AssetManager<assets::Sound>& sounds) : m_sounds(sounds) {
        events.reserve(512);
        prepared.reserve(8);
    }
    Result<void> prepareSound(assets::SoundHandle sound) override {
        auto data = m_sounds.get(sound);
        if (!data)
            return tl::unexpected(data.error());
        if (std::find(prepared.begin(), prepared.end(), sound) == prepared.end())
            prepared.push_back(sound);
        return {};
    }
    Result<void> playOneShot(const runtime::SoundEvent& event) override {
        if (!collecting ||
            std::find(prepared.begin(), prepared.end(), event.sound) == prepared.end())
            return tl::unexpected(
                Error{ErrorCode::InvalidState, "Audio decision outside prepared fixed step"});
        if (events.size() == events.capacity())
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "CPU event recording capacity exceeded"});
        SoundDecision decision{tick,
                               event.sound,
                               {},
                               event.ordinal,
                               event.gain,
                               event.minDistance,
                               event.maxDistance,
                               event.spatial,
                               event.usage};
        if (event.emitter.size() >= decision.emitter.size())
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "CPU event identity is too long"});
        std::copy(event.emitter.begin(), event.emitter.end(), decision.emitter.begin());
        events.push_back(decision);
        return {};
    }
    std::vector<SoundDecision> events;
    std::vector<assets::SoundHandle> prepared;
    std::uint64_t tick = 0;
    bool collecting = false;

  private:
    assets::AssetManager<assets::Sound>& m_sounds;
};
} // namespace somnium::testing
