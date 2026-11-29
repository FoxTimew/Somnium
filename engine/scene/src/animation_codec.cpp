// Persists unwrapped animation clocks without float truncation and captures interpolation history.
// References are clip indices within MeshRenderer's logical model, never GPU or runtime handles.
#include "animation_codec.hpp"

namespace somnium::scene {
namespace {
Json writePlayer(const AnimationPlayer& player) {
    return {{"clip", player.clip},   {"targetClip", player.targetClip},
            {"time", player.time},   {"targetTime", player.targetTime},
            {"fade", player.fade},   {"fadeDuration", player.fadeDuration},
            {"speed", player.speed}, {"loop", player.loop}};
}
Result<Json> write(const World& world, entt::entity entity) {
    return writePlayer(world.registry().get<AnimationPlayer>(entity));
}
Result<void> read(World& world, entt::entity entity, const Json& data, DeserializeContext&) {
    auto fields = requireFields(data, {"clip", "targetClip", "time", "targetTime", "fade",
                                       "fadeDuration", "speed", "loop"});
    if (!fields)
        return fields;
    auto clip = readUnsigned(data, "clip");
    auto targetClip = readUnsigned(data, "targetClip");
    auto time = readDouble(data, "time");
    auto targetTime = readDouble(data, "targetTime");
    auto fade = readDouble(data, "fade");
    auto duration = readDouble(data, "fadeDuration");
    auto speed = readNumber(data, "speed");
    auto loop = readBoolean(data, "loop");
    if (!clip)
        return tl::unexpected(clip.error());
    if (!targetClip)
        return tl::unexpected(targetClip.error());
    if (!time)
        return tl::unexpected(time.error());
    if (!targetTime)
        return tl::unexpected(targetTime.error());
    if (!fade)
        return tl::unexpected(fade.error());
    if (!duration)
        return tl::unexpected(duration.error());
    if (!speed)
        return tl::unexpected(speed.error());
    if (!loop)
        return tl::unexpected(loop.error());
    AnimationPlayer player;
    player.clip = *clip;
    player.targetClip = *targetClip;
    player.time = player.previousTime = *time;
    player.targetTime = player.previousTargetTime = *targetTime;
    player.fade = player.previousFade = *fade;
    player.fadeDuration = *duration;
    player.speed = *speed;
    player.loop = *loop;
    world.registry().emplace<AnimationPlayer>(entity, player);
    // World::validate runs after every codec and reference has been resolved.
    return {};
}
Result<Json> capture(const World& world, entt::entity entity) {
    const auto& player = world.registry().get<AnimationPlayer>(entity);
    return Json{{"time", player.previousTime},
                {"targetTime", player.previousTargetTime},
                {"fade", player.previousFade}};
}
Result<void> restoreHistory(World& world, entt::entity entity, const Json& data) {
    auto fields = requireFields(data, {"time", "targetTime", "fade"});
    if (!fields)
        return fields;
    auto time = readDouble(data, "time");
    auto target = readDouble(data, "targetTime");
    auto fade = readDouble(data, "fade");
    if (!time)
        return tl::unexpected(time.error());
    if (!target)
        return tl::unexpected(target.error());
    if (!fade)
        return tl::unexpected(fade.error());
    auto& player = world.registry().get<AnimationPlayer>(entity);
    player.previousTime = *time;
    player.previousTargetTime = *target;
    player.previousFade = *fade;
    return {};
}
} // namespace
Result<void> registerAnimationCodec(CodecRegistry& codecs) {
    ComponentCodec codec{"somnium.AnimationPlayer",
                         1,
                         [](const World& world, entt::entity entity) {
                             return world.registry().all_of<AnimationPlayer>(entity);
                         },
                         write,
                         read,
                         {},
                         capture,
                         restoreHistory};
#if defined(SOMNIUM_ENABLE_ITERATION)
    codec.editor.initial = writePlayer({});
#endif
    return codecs.add(std::move(codec));
}
} // namespace somnium::scene
