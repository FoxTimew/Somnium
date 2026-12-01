// Matches voices by persistent identity, source and clock, never by an EnTT value.
// A module exchange with unchanged World data leaves stream queues and generations intact.
#include "scene_audio.hpp"
#include <algorithm>
#include <cmath>
#include <somnium/scene/audio.hpp>

namespace somnium::runtime {
namespace {
Error invalid(std::string message) {
    return {ErrorCode::InvalidState, std::move(message)};
}
audio::Source parameters(const AudioSource& source, const Transform& transform) {
    return {glm::vec3(transform.world[3]), source.gain, source.minDistance, source.maxDistance,
            source.spatial};
}
} // namespace
Result<void> SceneAudio::prepareSound(assets::SoundHandle sound) {
    return m_device.prepare(sound);
}
Result<void> SceneAudio::prepare(const scene::World& world) {
    auto valid = scene::validateAudio(world);
    if (!valid)
        return valid;
    std::size_t length = 24; // World-generated IDs are "runtime:" plus sixteen hexadecimal digits.
    std::size_t active = 0;
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        length = std::max(length, world.registry().get<PersistentId>(entity).value.size());
        if (const auto* source = world.registry().try_get<AudioSource>(entity)) {
            active += source->playing ? 1U : 0U;
            auto prepared = prepareSound(source->sound);
            if (!prepared)
                return prepared;
        }
    }
    if (active > core::kMaxAudioVoices)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "Scene exceeds 32 playing audio sources"});
    for (auto& source : m_sources)
        source.id.reserve(length);
    for (auto& event : m_queue)
        event.emitter.reserve(length);
    return {};
}
Result<std::optional<audio::Listener>> SceneAudio::listener(const scene::World& world) const {
    std::optional<audio::Listener> result;
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        const auto* enabled = world.registry().try_get<AudioListener>(entity);
        if (!enabled || !enabled->enabled)
            continue;
        if (result)
            return tl::unexpected(invalid("Multiple enabled AudioListeners"));
        const auto& matrix = world.registry().get<Transform>(entity).world;
        const glm::vec3 direction(matrix[0]);
        const float length = glm::length(direction);
        if (!std::isfinite(length) || length <= 0)
            return tl::unexpected(invalid("AudioListener has a degenerate world right vector"));
        result = audio::Listener{glm::vec3(matrix[3]), direction / length};
    }
    return result;
}
Result<void> SceneAudio::start(const scene::World& world, bool gameplayPaused) {
    if (m_playing)
        return tl::unexpected(invalid("Scene audio is already playing"));
    auto prepared = prepare(world);
    if (!prepared)
        return prepared;
    auto silenced = m_device.setPaused(true);
    if (!silenced)
        return silenced;
    auto bound = m_device.setGameplayPaused(false);
    if (!bound)
        return bound;
    m_playing = true;
    auto synced = synchronize(world);
    if (!synced) {
        (void)stop();
        return synced;
    }
    auto filled = refill(world);
    if (!filled) {
        (void)stop();
        return filled;
    }
    auto resumed = m_device.setGameplayPaused(gameplayPaused);
    if (resumed)
        resumed = m_device.setPaused(false);
    if (!resumed)
        (void)stop();
    return resumed;
}
Result<void> SceneAudio::pauseGameplay(bool paused) {
    return m_device.setGameplayPaused(paused);
}
Result<void> SceneAudio::restart(const scene::World& world, bool gameplayPaused) {
    // Cold boundary: retain this application's menu sounds across the voice replacement.
    const auto pending = m_queue;
    const auto count = m_queued;
    const auto tick = m_tick;
    const bool collecting = m_collecting;
    auto stopped = stop();
    if (!stopped)
        return stopped;
    auto started = start(world, gameplayPaused);
    if (!started)
        return started;
    m_tick = tick;
    m_collecting = collecting;
    for (std::size_t index = 0; index < count; ++index)
        if (pending[index].usage == core::AudioUsage::Interface)
            m_queue[m_queued++] = pending[index];
    return {};
}
Result<void> SceneAudio::stop() {
    m_playing = m_collecting = false;
    m_tick.reset();
    m_queued = 0;
    m_spatialShots.fill({});
    for (auto& source : m_sources) {
        source.id.clear();
        source.voice = {};
    }
    auto paused = m_device.setPaused(true);
    auto stopped = m_device.stopAll();
    return paused ? stopped : paused;
}
Result<void> SceneAudio::beginTick(std::uint64_t tick) {
    if (!m_playing || m_collecting || (m_tick && tick <= *m_tick))
        return tl::unexpected(invalid("Audio events require a new playing fixed step"));
    m_tick = tick;
    m_queued = 0;
    m_collecting = true;
    return {};
}
void SceneAudio::cancelTick() {
    m_collecting = false;
    m_queued = 0;
}
Result<void> SceneAudio::playOneShot(const SoundEvent& event) {
    if (!m_collecting || event.emitter.empty())
        return tl::unexpected(
            invalid("One-shot requests are only valid during a gameplay fixed step"));
    if ((event.usage != core::AudioUsage::Gameplay && event.usage != core::AudioUsage::Interface) ||
        (event.usage == core::AudioUsage::Interface && event.spatial))
        return tl::unexpected(invalid("Interface sounds must be nonspatial with a valid usage"));
    if (m_device.gameplayPaused() && event.usage == core::AudioUsage::Gameplay)
        return tl::unexpected(invalid("Gameplay sounds cannot start during simulation pause"));
    auto data = m_sounds.get(event.sound);
    if (!data)
        return tl::unexpected(data.error());
    const audio::Source source{
        {0, 0, 0}, event.gain, event.minDistance, event.maxDistance, event.spatial};
    auto valid = audio::spatialGains(source, {});
    if (!valid)
        return tl::unexpected(valid.error());
    if (event.spatial && data->get().channels != 1)
        return tl::unexpected(invalid("Spatial one-shot requires a mono sound"));
    for (std::size_t i = 0; i < m_queued; ++i) {
        const auto& previous = m_queue[i];
        if (previous.emitter != event.emitter || previous.ordinal != event.ordinal)
            continue;
        if (previous.sound == event.sound && previous.source.gain == event.gain &&
            previous.source.minDistance == event.minDistance &&
            previous.source.maxDistance == event.maxDistance &&
            previous.source.spatial == event.spatial && previous.usage == event.usage)
            return {};
        return tl::unexpected(
            invalid("Conflicting sound events share a tick, emitter and ordinal"));
    }
    if (m_queued == m_queue.size())
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "Audio step exceeds 32 one-shot requests"});
    auto& queued = m_queue[m_queued];
    if (event.emitter.size() > queued.emitter.capacity())
        return tl::unexpected(invalid("Prepare audio after loading a longer persistent identity"));
    queued.emitter = event.emitter;
    queued.sound = event.sound;
    queued.ordinal = event.ordinal;
    queued.source = source;
    queued.usage = event.usage;
    ++m_queued;
    return {};
}
Result<void> SceneAudio::synchronize(const scene::World& world) {
    if (!m_playing)
        return {};
    // Retire removed/stopped sources before admitting replacements at full capacity.
    for (auto& tracked : m_sources) {
        if (tracked.id.empty())
            continue;
        auto entity = world.find(tracked.id);
        const auto* source = entity ? world.registry().try_get<AudioSource>(*entity) : nullptr;
        if (source && source->playing)
            continue;
        if (m_device.contains(tracked.voice)) {
            auto stopped = m_device.stop(tracked.voice);
            if (!stopped)
                return stopped;
        }
        tracked.id.clear();
        tracked.voice = {};
    }
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        const auto* source = world.registry().try_get<AudioSource>(entity);
        if (!source || !source->playing)
            continue;
        const auto& id = world.registry().get<PersistentId>(entity).value;
        auto found = std::find_if(m_sources.begin(), m_sources.end(),
                                  [&](const Tracked& value) { return value.id == id; });
        if (found == m_sources.end()) {
            found = std::find_if(m_sources.begin(), m_sources.end(),
                                 [](const Tracked& value) { return value.id.empty(); });
            if (found == m_sources.end())
                return tl::unexpected(
                    Error{ErrorCode::CapacityExceeded, "Audio source tracking is full"});
            if (id.size() > found->id.capacity())
                return tl::unexpected(
                    invalid("Prepare audio after loading a longer persistent identity"));
            found->id = id;
        }
        const auto params = parameters(*source, world.registry().get<Transform>(entity));
        auto state = m_device.state(found->voice);
        const bool matches =
            state && state->playback.sound == source->sound &&
            state->playback.loop == source->loop &&
            std::abs(state->playback.time - source->time) <= core::kAudioClockToleranceSeconds;
        if (!matches) {
            if (m_device.contains(found->voice)) {
                auto stopped = m_device.stop(found->voice);
                if (!stopped)
                    return stopped;
            }
            auto started = m_device.play({source->sound, params, source->time, source->loop});
            if (!started)
                return tl::unexpected(started.error());
            found->voice = *started;
            m_spatialShots[started->index] = {};
        } else {
            auto updated = m_device.update(found->voice, params);
            if (!updated)
                return updated;
        }
    }
    return {};
}
Result<void> SceneAudio::completeStep(const scene::World& world, double seconds, bool simulate) {
    if (!m_collecting)
        return tl::unexpected(invalid("No audio fixed step is collecting"));
    m_collecting = false;
    auto advanced = m_device.advance(seconds, simulate);
    if (!advanced)
        return advanced;
    auto synced = synchronize(world);
    if (!synced)
        return synced;
    for (std::size_t i = 0; i < m_queued; ++i) {
        auto& event = m_queue[i];
        auto entity = world.find(event.emitter);
        if (!entity)
            return tl::unexpected(entity.error());
        event.source.position = glm::vec3(world.registry().get<Transform>(*entity).world[3]);
        if (event.source.spatial) {
            auto heard = listener(world);
            if (!heard)
                return tl::unexpected(heard.error());
            if (!*heard)
                return tl::unexpected(
                    invalid("Spatial one-shot requires an enabled AudioListener"));
        }
        auto voice = m_device.play({event.sound, event.source, 0, false, event.usage});
        if (!voice)
            return tl::unexpected(voice.error());
        m_spatialShots[voice->index] = event.source.spatial ? *voice : audio::Voice{};
    }
    m_queued = 0;
    return {};
}
Result<void> SceneAudio::refill(const scene::World& world) {
    if (!m_playing)
        return {};
    auto heard = outputListener(world);
    return heard ? m_device.refill(*heard) : Result<void>{tl::unexpected(heard.error())};
}
Result<audio::Listener> SceneAudio::outputListener(const scene::World& world) const {
    // A listener is optional for scenes containing only non-spatial sources.
    auto heard = listener(world);
    if (!heard)
        return tl::unexpected(heard.error());
    if (!*heard) {
        const auto traversal = world.traverse();
        for (auto entity : traversal)
            if (const auto* source = world.registry().try_get<AudioSource>(entity))
                if (source->playing && source->spatial)
                    return tl::unexpected(
                        invalid("Spatial source requires an enabled AudioListener"));
        for (const auto voice : m_spatialShots)
            if (m_device.contains(voice))
                return tl::unexpected(
                    invalid("Spatial one-shot requires an enabled AudioListener"));
        return audio::Listener{};
    }
    return heard->value_or(audio::Listener{});
}
audio::Voice SceneAudio::sourceVoice(std::string_view id) const {
    for (const auto& source : m_sources)
        if (source.id == id)
            return source.voice;
    return {};
}
Result<void> SceneAudio::prefill(const scene::World& world, std::uint32_t frames) {
    if (!m_playing)
        return {};
    auto heard = outputListener(world);
    if (!heard)
        return tl::unexpected(heard.error());
    return m_device.prefill(*heard, frames);
}
} // namespace somnium::runtime
