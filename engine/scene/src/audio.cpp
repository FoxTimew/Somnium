// Validates source data and advances unwrapped clocks at deterministic simulation steps.
// A first validation pass keeps an invalid step from partially advancing the scene.
#include <cmath>
#include <somnium/scene/audio.hpp>

namespace somnium::scene {
namespace {
Error invalid(std::string message) {
    return {ErrorCode::InvalidArgument, std::move(message)};
}
Result<void> validSource(const World& world, const AudioSource& source) {
    auto data = world.soundData(source.sound);
    if (!data)
        return tl::unexpected(data.error());
    const auto& sound = data->get();
    if (!std::isfinite(source.gain) || source.gain < 0 || source.gain > core::kMaxAudioGain ||
        !std::isfinite(source.minDistance) || !std::isfinite(source.maxDistance) ||
        source.minDistance < 0 || source.maxDistance <= source.minDistance ||
        !std::isfinite(source.time) || source.time < 0 || sound.duration() <= 0 ||
        (source.spatial && sound.channels != 1) ||
        (!source.loop &&
         (source.time > sound.duration() || (source.playing && source.time >= sound.duration()))))
        return tl::unexpected(
            invalid("Invalid AudioSource gain, distances, clock or mono spatial sound"));
    return {};
}
} // namespace
Result<void> validateAudio(const World& world) {
    unsigned listeners = 0;
    bool spatial = false;
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        if (const auto* listener = world.registry().try_get<AudioListener>(entity))
            listeners += listener->enabled ? 1U : 0U;
        if (const auto* source = world.registry().try_get<AudioSource>(entity)) {
            auto valid = validSource(world, *source);
            if (!valid)
                return tl::unexpected(invalid(world.registry().get<PersistentId>(entity).value +
                                              ": " + valid.error().message));
            spatial = spatial || (source->spatial && source->playing);
        }
    }
    if (listeners > 1 || (spatial && listeners == 0))
        return tl::unexpected(
            invalid("Spatial playback requires exactly one enabled AudioListener"));
    return {};
}
Result<void> advanceAudio(World& world, double seconds) {
    if (!std::isfinite(seconds) || seconds < 0)
        return tl::unexpected(invalid("Invalid audio fixed-step delta"));
    auto valid = validateAudio(world);
    if (!valid)
        return valid;
    if (seconds == 0)
        return {};
    const auto traversal = world.traverse();
    for (auto entity : traversal)
        if (const auto* source = world.registry().try_get<AudioSource>(entity))
            if (source->playing && !std::isfinite(source->time + seconds))
                return tl::unexpected(invalid("AudioSource clock overflow"));
    for (auto entity : traversal) {
        auto* source = world.registry().try_get<AudioSource>(entity);
        if (!source || !source->playing)
            continue;
        source->time += seconds;
        const double duration = world.soundData(source->sound)->get().duration();
        if (!source->loop && duration - source->time <= core::kAudioClockToleranceSeconds) {
            source->time = duration;
            source->playing = false;
        }
    }
    return {};
}
} // namespace somnium::scene
