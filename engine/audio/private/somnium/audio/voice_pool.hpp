// Separates fixed-step voice identity and clocks from the asynchronous output device.
// Inactive slots can be reused immediately; output owners purge their old generation.
#pragma once
#include <array>
#include <somnium/audio/device.hpp>

namespace somnium::audio::detail {
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> validateSource(const Source& source);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> validateListener(const Listener& listener);
class VoicePool final {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Voice> play(const VoiceState& state);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> stop(Voice voice);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> update(Voice voice, const Source& source);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> advance(double seconds,
                                                          bool gameplayPaused = false);
    [[nodiscard]] SOMNIUM_ENGINE_API bool contains(Voice voice) const;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<VoiceState> state(Voice voice) const;
    [[nodiscard]] SOMNIUM_ENGINE_API std::uint32_t active() const;

  private:
    struct Slot {
        VoiceState state;
        std::uint32_t generation = core::kFirstGeneration;
        bool active = false;
        bool retired = false;
    };
    static void retire(Slot& slot);
    std::array<Slot, core::kMaxAudioVoices> m_slots{};
};
} // namespace somnium::audio::detail
