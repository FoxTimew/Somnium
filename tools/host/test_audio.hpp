// Records neutral sound decisions for host integration tests without an output device.
// Bounded preallocated storage keeps allocation measurements meaningful after warm-up.
#pragma once
#include <algorithm>
#include <array>
#include <somnium/assets/manager.hpp>
#include <somnium/runtime/audio_commands.hpp>
#include <vector>

namespace somnium::host {
struct RecordedSound {
    std::uint64_t step = 0;
    std::array<char, 128> emitter{};
    std::uint32_t ordinal = 0;
    float gain = 0;
    bool spatial = false;
    core::AudioUsage usage = core::AudioUsage::Gameplay;
};
class Decisions final : public runtime::AudioCommands {
  public:
    explicit Decisions(assets::AssetManager<assets::Sound>& sounds) : m_sounds(sounds) {
        m_prepared.reserve(32);
        events.reserve(4096);
    }
    Result<void> prepareSound(assets::SoundHandle handle) override {
        auto value = m_sounds.get(handle);
        if (!value)
            return tl::unexpected(value.error());
        if (std::ranges::find(m_prepared, handle) == m_prepared.end())
            m_prepared.push_back(handle);
        return {};
    }
    Result<void> playOneShot(const runtime::SoundEvent& event) override {
        if (!collecting || std::ranges::find(m_prepared, event.sound) == m_prepared.end())
            return tl::unexpected(Error{ErrorCode::InvalidState, "Unprepared CPU sound decision"});
        if (events.size() == events.capacity() ||
            event.emitter.size() >= RecordedSound{}.emitter.size())
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "CPU sound report capacity exceeded"});
        RecordedSound value{step, {}, event.ordinal, event.gain, event.spatial, event.usage};
        std::copy(event.emitter.begin(), event.emitter.end(), value.emitter.begin());
        events.push_back(value);
        return {};
    }
    std::vector<RecordedSound> events;
    std::uint64_t step = 0;
    bool collecting = false;

  private:
    assets::AssetManager<assets::Sound>& m_sounds;
    std::vector<assets::SoundHandle> m_prepared;
};
} // namespace somnium::host
