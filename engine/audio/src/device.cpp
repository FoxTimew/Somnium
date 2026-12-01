// Feeds precreated SDL streams from bounded main-thread voice state and prepared PCM.
// SDL alone owns conversion to the hardware format, mixing and its output thread.
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <somnium/audio/native.hpp>
#include <somnium/audio/voice_pool.hpp>
#include <somnium/core/assert.hpp>

namespace somnium::audio {
namespace {
constexpr SDL_AudioSpec kMixSpec{SDL_AUDIO_F32, 2, static_cast<int>(core::kAudioSampleRate)};
using Block = std::array<float, static_cast<std::size_t>(core::kAudioBlockFrames) * 2>;
Error nativeError(const char* operation) {
    return {ErrorCode::Platform, std::string(operation) + ": " + SDL_GetError()};
}
Error invalid(const char* message) {
    return {ErrorCode::InvalidArgument, message};
}
struct Prepared {
    assets::SoundHandle sound;
    std::vector<float> pcm;
    double duration = 0;
    bool mono = false;
    [[nodiscard]] std::size_t frames() const {
        return pcm.size() / 2;
    }
};
struct Output {
    Voice voice;
    assets::SoundHandle sound;
    std::size_t prepared = 0;
    std::size_t cursor = 0;
    Source source;
    bool loop = false;
    bool primed = false;
    bool flushed = false;
    core::AudioUsage usage = core::AudioUsage::Gameplay;
};
std::size_t frameAt(const Prepared& sound, double time, bool loop) {
    const double local = loop ? std::fmod(time, sound.duration) : std::min(time, sound.duration);
    return std::min(sound.frames(), static_cast<std::size_t>(local * core::kAudioSampleRate));
}
Result<void> warm(SDL_AudioStream* stream) {
    Block silence{}, discarded{};
    for (int round = 0; round < 8; ++round) {
        for (int block = 0; block < 3; ++block)
            if (!SDL_PutAudioStreamData(stream, silence.data(), static_cast<int>(sizeof(silence))))
                return tl::unexpected(nativeError("Warm audio queue"));
        if (!SDL_FlushAudioStream(stream))
            return tl::unexpected(nativeError("Warm audio flush"));
        for (;;) {
            const int count = SDL_GetAudioStreamData(stream, discarded.data(),
                                                     static_cast<int>(sizeof(discarded)));
            if (count < 0)
                return tl::unexpected(nativeError("Warm audio conversion"));
            if (count == 0)
                break;
        }
        if (!SDL_ClearAudioStream(stream))
            return tl::unexpected(nativeError("Warm audio clear"));
    }
    return {};
}
} // namespace
struct Device::Impl {
    explicit Impl(SoundManager& manager) : sounds(manager) {}
    ~Impl() {
        for (auto* stream : streams)
            if (stream)
                SDL_DestroyAudioStream(stream);
        if (native)
            SDL_CloseAudioDevice(native);
        for (const auto& output : outputs)
            if (output.sound)
                (void)sounds.release(output.sound);
        if (initialized)
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    SoundManager& sounds;
    detail::VoicePool voices;
    std::array<Prepared, core::kMaxPreparedSounds> prepared{};
    std::array<Output, core::kMaxAudioVoices> outputs{};
    std::array<SDL_AudioStream*, core::kMaxAudioVoices> streams{};
    std::array<bool, core::kMaxAudioVoices> bound{};
    Block block{};
    SDL_AudioDeviceID native = 0;
    DeviceInfo info;
    Settings settings;
    Statistics statistics;
    bool initialized = false;
    bool paused = true;
    bool gameplayPaused = false;
    [[nodiscard]] Result<void> bind(std::size_t index, bool wanted) {
        if (!native || wanted == bound[index])
            return {};
        if (wanted) {
            if (!SDL_BindAudioStreams(native, &streams[index], 1))
                return tl::unexpected(nativeError("Bind audio voice"));
        } else {
            SDL_UnbindAudioStreams(&streams[index], 1);
        }
        bound[index] = wanted;
        return {};
    }
    [[nodiscard]] Result<void> clear(std::size_t index) {
        if (!SDL_ClearAudioStream(streams[index]))
            return tl::unexpected(nativeError("Clear audio voice"));
        if (outputs[index].sound) {
            auto released = sounds.release(outputs[index].sound);
            if (!released)
                return released;
        }
        outputs[index] = {};
        return {};
    }
};
Device::Device(std::unique_ptr<Impl> implementation) : m_impl(std::move(implementation)) {}
Device::~Device() = default;
Result<std::unique_ptr<Device>> detail::Access::create(SoundManager& sounds, bool offline) {
    auto impl = std::make_unique<Device::Impl>(sounds);
    SDL_AudioSpec actual = kMixSpec;
    if (!offline) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
            return tl::unexpected(nativeError("Initialize audio"));
        impl->initialized = true;
        impl->native = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &kMixSpec);
        if (!impl->native)
            return tl::unexpected(nativeError("Open audio device"));
        if (!SDL_PauseAudioDevice(impl->native))
            return tl::unexpected(nativeError("Pause new audio device"));
        int frames = 0;
        if (!SDL_GetAudioDeviceFormat(impl->native, &actual, &frames))
            return tl::unexpected(nativeError("Read audio device format"));
        const auto* name = SDL_GetAudioDeviceName(impl->native);
        const auto* driver = SDL_GetCurrentAudioDriver();
        if (!name || !driver || actual.freq <= 0 || actual.channels <= 0 || frames <= 0)
            return tl::unexpected(nativeError("Read audio device identity"));
        impl->info = {driver, name, static_cast<std::uint32_t>(actual.freq),
                      static_cast<std::uint32_t>(actual.channels),
                      static_cast<std::uint32_t>(frames)};
    }
    for (auto& stream : impl->streams) {
        stream = SDL_CreateAudioStream(&kMixSpec, &actual);
        if (!stream)
            return tl::unexpected(nativeError("Create audio voice stream"));
        auto warmed = warm(stream);
        if (!warmed)
            return tl::unexpected(warmed.error());
    }
    if (!offline && !SDL_BindAudioStreams(impl->native, impl->streams.data(),
                                          static_cast<int>(impl->streams.size())))
        return tl::unexpected(nativeError("Bind audio voices"));
    impl->bound.fill(!offline);
    return std::unique_ptr<Device>(new Device(std::move(impl)));
}
Result<std::unique_ptr<Device>> Device::create(SoundManager& sounds, Settings settings) {
    auto device = detail::Access::create(sounds, false);
    if (!device)
        return device;
    auto configured = (*device)->setSettings(settings);
    if (!configured)
        return tl::unexpected(configured.error());
    return device;
}
Result<void> Device::prepare(assets::SoundHandle handle) {
    auto borrowed = m_impl->sounds.get(handle);
    if (!borrowed)
        return tl::unexpected(borrowed.error());
    for (const auto& prepared : m_impl->prepared)
        if (prepared.sound == handle)
            return {}; // Immutable data was already checked and converted at a cold boundary.
    const auto& sound = borrowed->get();
    if ((sound.channels != 1 && sound.channels != 2) || sound.sampleRate == 0 ||
        sound.sampleRate > static_cast<std::uint32_t>(std::numeric_limits<int>::max()) ||
        sound.frames() == 0 || sound.samples.size() % sound.channels != 0 ||
        sound.samples.size() > core::kMaxResourceBytes / sizeof(float) ||
        !std::all_of(sound.samples.begin(), sound.samples.end(),
                     [](float sample) { return std::isfinite(sample); }))
        return tl::unexpected(invalid("Invalid PCM source for audio preparation"));
    Prepared* available = nullptr;
    std::uint64_t used = 0;
    for (auto& entry : m_impl->prepared) {
        if (entry.sound && !m_impl->sounds.state(entry.sound))
            entry = {};
        if (!entry.sound && !available)
            available = &entry;
        used += entry.pcm.size() * sizeof(float);
    }
    if (!available)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "Prepared audio cache exceeds 64 sounds"});
    const auto frames = (static_cast<std::uint64_t>(sound.frames()) * core::kAudioSampleRate +
                         sound.sampleRate - 1) /
                        sound.sampleRate;
    if (frames > (core::kMaxResourceBytes - used) / (2 * sizeof(float)))
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "Prepared audio PCM exceeds 256 MiB"});
    const SDL_AudioSpec source{SDL_AUDIO_F32, static_cast<int>(sound.channels),
                               static_cast<int>(sound.sampleRate)};
    Uint8* converted = nullptr;
    int bytes = 0;
    if (!SDL_ConvertAudioSamples(&source, reinterpret_cast<const Uint8*>(sound.samples.data()),
                                 static_cast<int>(sound.samples.size() * sizeof(float)), &kMixSpec,
                                 &converted, &bytes))
        return tl::unexpected(nativeError("Convert prepared audio"));
    const std::unique_ptr<Uint8, decltype(&SDL_free)> owner(converted, SDL_free);
    if (bytes <= 0 || bytes % static_cast<int>(2 * sizeof(float)) != 0 ||
        static_cast<std::uint64_t>(bytes) > core::kMaxResourceBytes - used)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "Invalid or oversized converted audio PCM"});
    Prepared prepared;
    prepared.sound = handle;
    prepared.duration = sound.duration();
    prepared.mono = sound.channels == 1;
    const auto* samples = reinterpret_cast<const float*>(converted);
    prepared.pcm.assign(samples, samples + static_cast<std::size_t>(bytes) / sizeof(float));
    *available = std::move(prepared);
    return {};
}
Result<Voice> Device::play(const Playback& playback) {
    const auto found =
        std::find_if(m_impl->prepared.begin(), m_impl->prepared.end(),
                     [&](const Prepared& value) { return value.sound == playback.sound; });
    if (found == m_impl->prepared.end() || !m_impl->sounds.get(playback.sound))
        return tl::unexpected(
            Error{ErrorCode::InvalidState, "Sound must be Ready and prepared before play"});
    if (playback.source.spatial && !found->mono)
        return tl::unexpected(invalid("Spatial audio requires a mono source"));
    auto voice = m_impl->voices.play({playback, found->duration});
    if (!voice)
        return voice;
    // Retain first: the previous generation may be the sole owner of this same sound.
    auto retained = m_impl->sounds.acquire(playback.sound);
    if (!retained) {
        (void)m_impl->voices.stop(*voice);
        return tl::unexpected(retained.error());
    }
    auto cleared = m_impl->clear(voice->index);
    if (!cleared || !SDL_SetAudioStreamGain(m_impl->streams[voice->index], playback.source.gain)) {
        (void)m_impl->voices.stop(*voice);
        (void)m_impl->sounds.release(playback.sound);
        return tl::unexpected(cleared ? nativeError("Set audio source gain") : cleared.error());
    }
    auto bound = m_impl->bind(voice->index, !m_impl->gameplayPaused ||
                                                playback.usage == core::AudioUsage::Interface);
    if (!bound) {
        (void)m_impl->voices.stop(*voice);
        (void)m_impl->sounds.release(playback.sound);
        return tl::unexpected(bound.error());
    }
    m_impl->outputs[voice->index] = {*voice,
                                     playback.sound,
                                     static_cast<std::size_t>(found - m_impl->prepared.begin()),
                                     frameAt(*found, playback.time, playback.loop),
                                     playback.source,
                                     playback.loop,
                                     false,
                                     false,
                                     playback.usage};
    ++m_impl->statistics.started;
    return *voice;
}
Result<void> Device::update(Voice voice, const Source& source) {
    if (!contains(voice))
        return tl::unexpected(Error{ErrorCode::InvalidHandle, "Stale audio voice"});
    auto valid = detail::validateSource(source);
    if (!valid)
        return valid;
    auto& output = m_impl->outputs[voice.index];
    if (source.spatial && !m_impl->prepared[output.prepared].mono)
        return tl::unexpected(invalid("Spatial audio requires a mono source"));
    if (!SDL_SetAudioStreamGain(m_impl->streams[voice.index], source.gain))
        return tl::unexpected(nativeError("Update audio gain"));
    output.source = source;
    return m_impl->voices.update(voice, source);
}
Result<VoiceState> Device::state(Voice voice) const {
    return m_impl->voices.state(voice);
}
bool Device::contains(Voice voice) const {
    return m_impl->voices.contains(voice);
}
Result<void> Device::stop(Voice voice) {
    auto stopped = m_impl->voices.stop(voice);
    return stopped ? m_impl->clear(voice.index) : stopped;
}
Result<void> Device::stopAll() {
    for (std::size_t index = 0; index < m_impl->outputs.size(); ++index) {
        const auto voice = m_impl->outputs[index].voice;
        if (contains(voice))
            (void)m_impl->voices.stop(voice);
        auto cleared = m_impl->clear(index);
        if (!cleared)
            return cleared;
    }
    return {};
}
Result<void> Device::advance(double seconds, bool advanceGameplay) {
    return m_impl->voices.advance(seconds, m_impl->gameplayPaused || !advanceGameplay);
}
Result<void> Device::refill(const Listener& listener) {
    return fill(listener, core::kAudioBlockFrames * core::kAudioQueueBlocks, false);
}
Result<void> Device::prefill(const Listener& listener, std::uint32_t frames) {
    if (frames < core::kAudioBlockFrames * core::kAudioQueueBlocks ||
        frames > core::kAudioPrefillLimitFrames)
        return tl::unexpected(
            invalid("Audio prefill must be between the normal queue and two seconds"));
    // Grow every active queue one block per round, so the last voice cannot starve
    // while a transition queue is being built for the first voice.
    auto target = core::kAudioBlockFrames * core::kAudioQueueBlocks;
    for (;;) {
        auto filled = fill(listener, target, true);
        if (!filled || target == frames)
            return filled;
        target = std::min(frames, target + core::kAudioBlockFrames);
    }
}
Result<void> Device::fill(const Listener& listener, std::uint32_t target, bool activeOnly) {
    auto valid = detail::validateListener(listener);
    if (!valid)
        return valid;
    for (std::size_t index = 0; index < m_impl->outputs.size(); ++index) {
        auto& output = m_impl->outputs[index];
        if (!output.voice || (activeOnly && !contains(output.voice)) ||
            (m_impl->gameplayPaused && output.usage == core::AudioUsage::Gameplay))
            continue;
        auto* stream = m_impl->streams[index];
        const int queuedBytes = SDL_GetAudioStreamQueued(stream);
        const int available = SDL_GetAudioStreamAvailable(stream);
        if (queuedBytes < 0 || available < 0)
            return tl::unexpected(nativeError("Read audio queue"));
        auto& sound = m_impl->prepared[output.prepared];
        bool more = output.loop || output.cursor < sound.frames();
        if (!more && queuedBytes == 0 && available == 0 && !contains(output.voice)) {
            auto cleared = m_impl->clear(index);
            if (!cleared)
                return cleared;
            continue;
        }
        if (more && output.primed && queuedBytes == 0 && available == 0 && !m_impl->paused) {
            ++m_impl->statistics.underruns;
            const auto state = m_impl->voices.state(output.voice);
            if (state)
                output.cursor = frameAt(sound, state->playback.time, output.loop);
            more = output.loop || output.cursor < sound.frames();
        }
        auto gains = spatialGains(output.source, listener);
        if (!gains)
            return tl::unexpected(gains.error());
        auto queued =
            static_cast<std::uint32_t>(queuedBytes) / static_cast<std::uint32_t>(2 * sizeof(float));
        while (queued < target && more) {
            const auto count = std::min(core::kAudioBlockFrames, target - queued);
            std::uint32_t written = 0;
            for (; written < count; ++written) {
                if (output.cursor == sound.frames()) {
                    if (!output.loop)
                        break;
                    output.cursor = 0;
                }
                const auto sample = static_cast<std::size_t>(written) * 2;
                m_impl->block[sample] = sound.pcm[output.cursor * 2] * gains->left;
                m_impl->block[sample + 1] = sound.pcm[output.cursor * 2 + 1] * gains->right;
                ++output.cursor;
            }
            more = output.loop || output.cursor < sound.frames();
            if (written &&
                !SDL_PutAudioStreamData(
                    stream, m_impl->block.data(),
                    static_cast<int>(static_cast<std::size_t>(written) * 2 * sizeof(float))))
                return tl::unexpected(nativeError("Queue audio block"));
            if (written) {
                ++m_impl->statistics.blocks;
                output.primed = true;
            }
            queued += written;
            if (!more && !output.flushed) {
                if (!SDL_FlushAudioStream(stream))
                    return tl::unexpected(nativeError("Flush audio one-shot"));
                output.flushed = true;
            }
        }
    }
    return {};
}
Result<void> Device::setPaused(bool paused) {
    if (m_impl->native &&
        !(paused ? SDL_PauseAudioDevice(m_impl->native) : SDL_ResumeAudioDevice(m_impl->native)))
        return tl::unexpected(nativeError("Change audio pause state"));
    m_impl->paused = paused;
    return {};
}
bool Device::paused() const {
    return m_impl->paused;
}
Result<void> Device::setGameplayPaused(bool paused) {
    if (paused == m_impl->gameplayPaused)
        return {};
    std::array<SDL_AudioStream*, core::kMaxAudioVoices> streams{};
    std::array<std::size_t, core::kMaxAudioVoices> indices{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < m_impl->streams.size(); ++i) {
        if (paused ? m_impl->bound[i] && m_impl->outputs[i].usage == core::AudioUsage::Gameplay
                   : !m_impl->bound[i]) {
            streams[count] = m_impl->streams[i];
            indices[count++] = i;
        }
    }
    if (m_impl->native && count) {
        if (paused) {
            SDL_UnbindAudioStreams(streams.data(), static_cast<int>(count));
        } else if (!SDL_BindAudioStreams(m_impl->native, streams.data(), static_cast<int>(count))) {
            // SDL guarantees all-or-none binding; the paused state and queues remain intact.
            return tl::unexpected(nativeError("Resume gameplay audio"));
        }
        for (std::size_t i = 0; i < count; ++i)
            m_impl->bound[indices[i]] = !paused;
    }
    m_impl->gameplayPaused = paused;
    return {};
}
bool Device::gameplayPaused() const {
    return m_impl->gameplayPaused;
}
Result<void> Device::setSettings(Settings settings) {
    if (!std::isfinite(settings.gain) || settings.gain < 0 || settings.gain > core::kMaxAudioGain)
        return tl::unexpected(invalid("Audio master gain must be finite in [0,4]"));
    if (m_impl->native &&
        !SDL_SetAudioDeviceGain(m_impl->native, settings.muted ? 0 : settings.gain))
        return tl::unexpected(nativeError("Set audio master gain"));
    m_impl->settings = settings;
    return {};
}
Settings Device::settings() const {
    return m_impl->settings;
}
Statistics Device::statistics() const {
    auto result = m_impl->statistics;
    result.active = m_impl->voices.active();
    result.draining = static_cast<std::uint32_t>(
        std::count_if(m_impl->outputs.begin(), m_impl->outputs.end(), [&](const Output& output) {
            return output.voice && !contains(output.voice);
        }));
    return result;
}
const DeviceInfo& Device::info() const {
    return m_impl->info;
}
std::uint32_t detail::Access::native(const Device& device) {
    return device.m_impl->native;
}
std::uint32_t detail::Access::exchangeBindingDevice(Device& device, std::uint32_t id) {
    const auto previous = device.m_impl->native;
    device.m_impl->native = id;
    return previous;
}
Result<std::size_t> detail::Access::readVoice(Device& device, Voice voice,
                                              std::span<float> samples) {
    if (voice.index >= core::kMaxAudioVoices ||
        device.m_impl->outputs[voice.index].voice != voice || device.m_impl->native ||
        samples.size_bytes() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return tl::unexpected(
            invalid("Offline read requires an unbound matching voice and bounded span"));
    const auto bytes = SDL_GetAudioStreamData(device.m_impl->streams[voice.index], samples.data(),
                                              static_cast<int>(samples.size_bytes()));
    if (bytes < 0)
        return tl::unexpected(nativeError("Read offline voice"));
    return static_cast<std::size_t>(bytes) / sizeof(float);
}
Result<std::uint32_t> detail::Access::queuedFrames(const Device& device, Voice voice) {
    if (voice.index >= core::kMaxAudioVoices || device.m_impl->outputs[voice.index].voice != voice)
        return tl::unexpected(Error{ErrorCode::InvalidHandle, "Stale audio output"});
    const int bytes = SDL_GetAudioStreamQueued(device.m_impl->streams[voice.index]);
    if (bytes < 0)
        return tl::unexpected(nativeError("Read queued audio frames"));
    return static_cast<std::uint32_t>(bytes) / static_cast<std::uint32_t>(2 * sizeof(float));
}
} // namespace somnium::audio
