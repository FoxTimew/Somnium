// Stores sound paths and deterministic cursors, never output handles or application settings.
// Sound requests belong to the candidate World, including rollback after a later codec fails.
#include "audio_codec.hpp"

namespace somnium::scene {
namespace {
Json sourceData(const AudioSource& source, std::string_view path) {
    return {{"sound", path},
            {"gain", source.gain},
            {"minDistance", source.minDistance},
            {"maxDistance", source.maxDistance},
            {"time", source.time},
            {"spatial", source.spatial},
            {"loop", source.loop},
            {"playing", source.playing}};
}
Result<Json> writeSource(const World& world, entt::entity entity) {
    const auto& source = world.registry().get<AudioSource>(entity);
    auto path = world.soundPath(source.sound);
    if (!path)
        return tl::unexpected(path.error());
    return sourceData(source, *path);
}
Result<void> readSource(World& world, entt::entity entity, const Json& data,
                        DeserializeContext& context) {
    auto fields = requireFields(data, {"sound", "gain", "minDistance", "maxDistance", "time",
                                       "spatial", "loop", "playing"});
    if (!fields)
        return fields;
    auto path = readString(data, "sound");
    auto gain = readNumber(data, "gain");
    auto minimum = readNumber(data, "minDistance");
    auto maximum = readNumber(data, "maxDistance");
    auto time = readDouble(data, "time");
    auto spatial = readBoolean(data, "spatial");
    auto loop = readBoolean(data, "loop");
    auto playing = readBoolean(data, "playing");
    if (!path)
        return tl::unexpected(path.error());
    if (!gain)
        return tl::unexpected(gain.error());
    if (!minimum)
        return tl::unexpected(minimum.error());
    if (!maximum)
        return tl::unexpected(maximum.error());
    if (!time)
        return tl::unexpected(time.error());
    if (!spatial)
        return tl::unexpected(spatial.error());
    if (!loop)
        return tl::unexpected(loop.error());
    if (!playing)
        return tl::unexpected(playing.error());
    auto sound = context.requestSound(*path);
    if (!sound)
        return tl::unexpected(sound.error());
    world.registry().emplace<AudioSource>(entity, *sound, *gain, *minimum, *maximum, *time,
                                          *spatial, *loop, *playing);
    return {};
}
Result<Json> writeListener(const World& world, entt::entity entity) {
    return Json{{"enabled", world.registry().get<AudioListener>(entity).enabled}};
}
Result<void> readListener(World& world, entt::entity entity, const Json& data,
                          DeserializeContext&) {
    auto fields = requireFields(data, {"enabled"});
    if (!fields)
        return fields;
    auto enabled = readBoolean(data, "enabled");
    if (!enabled)
        return tl::unexpected(enabled.error());
    world.registry().emplace<AudioListener>(entity, *enabled);
    return {};
}
} // namespace
Result<void> registerAudioCodecs(CodecRegistry& codecs) {
    ComponentCodec source{"somnium.AudioSource", 1,
                          [](const World& world, entt::entity entity) {
                              return world.registry().all_of<AudioSource>(entity);
                          },
                          writeSource, readSource};
    ComponentCodec listener{"somnium.AudioListener", 1,
                            [](const World& world, entt::entity entity) {
                                return world.registry().all_of<AudioListener>(entity);
                            },
                            writeListener, readListener};
#if defined(SOMNIUM_ENABLE_ITERATION)
    source.editor.initial = sourceData({}, "");
    listener.editor.initial = {{"enabled", true}};
#endif
    auto added = codecs.add(std::move(source));
    if (!added)
        return added;
    return codecs.add(std::move(listener));
}
} // namespace somnium::scene
