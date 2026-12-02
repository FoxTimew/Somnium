// Validates and serializes game sound cues through the shared scene readers.
// Playback uses stable emitter IDs and the same bounded service for menu and gameplay sounds.
#include "sound_cue.hpp"
#include <cmath>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
using namespace scene;
namespace {
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
} // namespace
Json cueData(const SoundCue& cue, std::string_view path) {
    return {{"sound", path},
            {"gain", cue.gain},
            {"minDistance", cue.minDistance},
            {"maxDistance", cue.maxDistance}};
}
Result<Json> writeCue(const World& world, const SoundCue& cue) {
    if (!cue.sound)
        return cueData(cue);
    auto path = world.soundPath(cue.sound);
    if (!path)
        return tl::unexpected(path.error());
    return cueData(cue, *path);
}
Result<SoundCue> readCue(const World& world, const Json& data, DeserializeContext& context) {
    auto fields = requireFields(data, {"sound", "gain", "minDistance", "maxDistance"});
    if (!fields)
        return tl::unexpected(fields.error());
    auto path = readString(data, "sound");
    auto gain = readNumber(data, "gain"), minimum = readNumber(data, "minDistance"),
         maximum = readNumber(data, "maxDistance");
    if (!path)
        return tl::unexpected(path.error());
    if (!gain)
        return tl::unexpected(gain.error());
    if (!minimum)
        return tl::unexpected(minimum.error());
    if (!maximum)
        return tl::unexpected(maximum.error());
    if (*gain < 0 || *gain > 4 || *minimum < 0 || *maximum <= *minimum)
        return invalid("Sound cue requires gain [0,4] and 0 <= minDistance < maxDistance");
    SoundCue cue{{}, *gain, *minimum, *maximum};
    if (!path->empty()) {
        auto sound = context.requestSound(*path);
        if (!sound)
            return tl::unexpected(sound.error());
        auto pcm = world.soundData(*sound);
        if (!pcm)
            return tl::unexpected(pcm.error());
        if (pcm->get().channels != 1)
            return invalid("Spatial gameplay sound cue requires mono PCM");
        cue.sound = *sound;
    }
    return cue;
}
Result<void> prepareCue(const scene::World& world, const SoundCue& cue,
                        runtime::AudioCommands* audio) {
    if (!std::isfinite(cue.gain) || cue.gain < 0 || cue.gain > 4 ||
        !std::isfinite(cue.minDistance) || !std::isfinite(cue.maxDistance) || cue.minDistance < 0 ||
        cue.maxDistance <= cue.minDistance)
        return invalid("Sound cue requires finite gain [0,4] and 0 <= minDistance < maxDistance");
    if (!cue.sound)
        return {};
    if (!audio)
        return invalid("Configured sound cue requires AudioCommands");
    auto sound = world.soundData(cue.sound);
    if (!sound)
        return tl::unexpected(sound.error());
    if (sound->get().channels != 1)
        return invalid("Spatial gameplay sound cue requires mono PCM");
    return audio->prepareSound(cue.sound);
}
Result<void> emitCue(const SoundCue& cue, std::string_view emitter, std::uint32_t ordinal,
                     runtime::AudioCommands* audio, core::AudioUsage usage) {
    if (!cue.sound)
        return {};
    if (!audio)
        return invalid("Configured sound cue requires AudioCommands during fixedUpdate");
    return audio->playOneShot({cue.sound, emitter, ordinal, cue.gain, cue.minDistance,
                               cue.maxDistance, usage == core::AudioUsage::Gameplay, usage});
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
