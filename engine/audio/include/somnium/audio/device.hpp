// Owns bounded sound voices and the application audio settings on the main thread.
// Logical playback advances at fixed steps; the output queue never determines gameplay.
#pragma once
#include <glm/vec3.hpp>
#include <memory>
#include <somnium/assets/sound.hpp>
#include <somnium/core/audio_usage.hpp>
#include <somnium/core/export.hpp>
#include <string>

namespace somnium::audio {
namespace detail {
struct Access;
}
using Voice = Handle<struct VoiceTag>;
using SoundManager = assets::AssetManager<assets::Sound>;
struct Source {
    glm::vec3 position{0};
    float gain = 1;
    float minDistance = 1;
    float maxDistance = 20;
    bool spatial = false;
};
struct Listener {
    glm::vec3 position{0};
    glm::vec3 right{1, 0, 0};
};
struct Settings {
    float gain = 1;
    bool muted = false;
    friend bool operator==(const Settings&, const Settings&) = default;
};
struct Playback {
    assets::SoundHandle sound{};
    Source source{};
    double time = 0;
    bool loop = false;
    core::AudioUsage usage = core::AudioUsage::Gameplay;
};
struct VoiceState {
    Playback playback{};
    double duration = 0;
};
struct StereoGains {
    float left = 1;
    float right = 1;
};
// Source gain is applied separately by the stream; these are distance/pan gains only.
[[nodiscard]] SOMNIUM_ENGINE_API Result<StereoGains> spatialGains(const Source& source,
                                                                  const Listener& listener);
struct DeviceInfo {
    std::string driver;
    std::string name;
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
    std::uint32_t bufferFrames = 0;
};
struct Statistics {
    std::uint32_t active = 0;
    std::uint32_t draining = 0;
    std::uint64_t started = 0;
    std::uint64_t blocks = 0;
    std::uint64_t underruns = 0;
};
class Device final {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::unique_ptr<Device>>
    create(SoundManager& sounds, Settings settings = {});
    SOMNIUM_ENGINE_API ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    // Cold conversion, no asset lease or playback side effect; required before play.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prepare(assets::SoundHandle sound);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Voice> play(const Playback& playback);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> update(Voice voice, const Source& source);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<VoiceState> state(Voice voice) const;
    [[nodiscard]] SOMNIUM_ENGINE_API bool contains(Voice voice) const;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> stop(Voice voice);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> stopAll();
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> advance(double seconds,
                                                          bool advanceGameplay = true);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> refill(const Listener& listener);
    // Cold boundary only, at most two seconds; normal refill retains its two-block target.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prefill(const Listener& listener,
                                                          std::uint32_t frames);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> setPaused(bool paused);
    [[nodiscard]] SOMNIUM_ENGINE_API bool paused() const;
    // Atomically detaches/reattaches gameplay streams, preserving their queued samples.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> setGameplayPaused(bool paused);
    [[nodiscard]] SOMNIUM_ENGINE_API bool gameplayPaused() const;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> setSettings(Settings settings);
    [[nodiscard]] SOMNIUM_ENGINE_API Settings settings() const;
    [[nodiscard]] SOMNIUM_ENGINE_API Statistics statistics() const;
    [[nodiscard]] SOMNIUM_ENGINE_API const DeviceInfo& info() const;

  private:
    struct Impl;
    explicit Device(std::unique_ptr<Impl> implementation);
    [[nodiscard]] Result<void> fill(const Listener& listener, std::uint32_t frames,
                                    bool activeOnly);
    std::unique_ptr<Impl> m_impl;
    friend struct detail::Access;
};
} // namespace somnium::audio
