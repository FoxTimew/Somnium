// Reconciles scene source identities with output voices across complete World exchanges.
// Bounded command storage keeps gameplay decisions separate from device consumption.
#pragma once
#include <array>
#include <optional>
#include <somnium/audio/device.hpp>
#include <somnium/runtime/audio_commands.hpp>
#include <somnium/scene/world.hpp>

namespace somnium::runtime {
class SOMNIUM_ENGINE_TYPE SceneAudio final : public AudioCommands {
  public:
    SceneAudio(audio::Device& device, audio::SoundManager& sounds)
        : m_device(device), m_sounds(sounds) {}
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prepareSound(assets::SoundHandle sound) override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> playOneShot(const SoundEvent& event) override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prepare(const scene::World& world);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> start(const scene::World& world,
                                                        bool gameplayPaused = false);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> restart(const scene::World& world,
                                                          bool gameplayPaused);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> pauseGameplay(bool paused);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> stop();
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> beginTick(std::uint64_t tick);
    SOMNIUM_ENGINE_API void cancelTick();
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void>
    completeStep(const scene::World& world, double seconds, bool simulate = true);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> synchronize(const scene::World& world);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> refill(const scene::World& world);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prefill(const scene::World& world,
                                                          std::uint32_t frames);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<std::optional<audio::Listener>>
    listener(const scene::World& world) const;
    [[nodiscard]] SOMNIUM_ENGINE_API audio::Voice sourceVoice(std::string_view id) const;
    [[nodiscard]] bool playing() const {
        return m_playing;
    }

  private:
    [[nodiscard]] Result<audio::Listener> outputListener(const scene::World& world) const;
    struct Tracked {
        std::string id;
        audio::Voice voice{};
    };
    struct Queued {
        std::string emitter;
        assets::SoundHandle sound{};
        std::uint32_t ordinal = 0;
        audio::Source source{};
        core::AudioUsage usage = core::AudioUsage::Gameplay;
    };
    audio::Device& m_device;
    audio::SoundManager& m_sounds;
    std::array<Tracked, core::kMaxAudioVoices> m_sources;
    std::array<Queued, core::kMaxAudioVoices> m_queue;
    std::array<audio::Voice, core::kMaxAudioVoices> m_spatialShots{};
    std::optional<std::uint64_t> m_tick;
    std::size_t m_queued = 0;
    bool m_collecting = false, m_playing = false;
};
} // namespace somnium::runtime
