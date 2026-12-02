// Persists game-owned objective volumes and references through checked field readers.
// Collected keys retain their trigger identity while their removed visual becomes null.
#include "objective_codecs.hpp"
#include "sound_cue.hpp"

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
namespace {
using namespace scene;
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
Json volumeData(const AabbCollider& volume) {
    return {{"center", {volume.center.x, volume.center.y, volume.center.z}},
            {"halfExtent", {volume.halfExtent.x, volume.halfExtent.y, volume.halfExtent.z}}};
}
Result<AabbCollider> readVolume(const Json& data) {
    auto fields = requireFields(data, {"center", "halfExtent"});
    if (!fields)
        return tl::unexpected(fields.error());
    auto center = readVector3(data, "center"), half = readVector3(data, "halfExtent");
    if (!center)
        return tl::unexpected(center.error());
    if (!half)
        return tl::unexpected(half.error());
    if (half->x <= 0 || half->y <= 0 || half->z <= 0)
        return invalid("Trigger halfExtent must be positive");
    return AabbCollider{*center, *half};
}
Result<Json> writeKey(const World& world, entt::entity entity) {
    const auto& value = world.registry().get<KeyPickup>(entity);
    auto cue = writeCue(world, value.pickupSound);
    if (!cue)
        return tl::unexpected(cue.error());
    std::string visual;
    if (value.visual != entt::null) {
        auto id = world.id(value.visual);
        if (!id)
            return tl::unexpected(id.error());
        visual = *id;
    }
    if (value.collected != visual.empty())
        return invalid("KeyPickup collected state disagrees with its visual");
    return Json{{"trigger", volumeData(value.trigger)},
                {"visual", visual},
                {"collected", value.collected},
                {"pickupSound", std::move(*cue)}};
}
Result<void> readKey(World& world, entt::entity entity, const Json& data,
                     DeserializeContext& context) {
    auto fields = requireFields(data, {"trigger", "visual", "collected", "pickupSound"});
    if (!fields)
        return fields;
    auto volume = readVolume(data["trigger"]);
    auto visual = readString(data, "visual");
    auto collected = readBoolean(data, "collected");
    if (!volume)
        return tl::unexpected(volume.error());
    if (!visual)
        return tl::unexpected(visual.error());
    if (!collected)
        return tl::unexpected(collected.error());
    if (*collected != visual->empty())
        return invalid("KeyPickup requires a visual exactly while uncollected");
    auto cue = readCue(world, data["pickupSound"], context);
    if (!cue)
        return tl::unexpected(cue.error());
    world.registry().emplace<KeyPickup>(entity, *volume, entt::null, *collected, *cue);
    if (!visual->empty())
        context.deferEntity(
            entity, "game.KeyPickup/visual", std::move(*visual),
            [](World& target, entt::entity owner, entt::entity resolved) -> Result<void> {
                target.registry().get<KeyPickup>(owner).visual = resolved;
                return {};
            });
    return {};
}
Result<Json> writeLock(const World& world, entt::entity entity) {
    return Json{{"requiresKey", world.registry().get<LockedDoor>(entity).requiresKey}};
}
Result<void> readLock(World& world, entt::entity entity, const Json& data, DeserializeContext&) {
    auto fields = requireFields(data, {"requiresKey"});
    if (!fields)
        return fields;
    auto required = readBoolean(data, "requiresKey");
    if (!required)
        return tl::unexpected(required.error());
    world.registry().emplace<LockedDoor>(entity, *required);
    return {};
}
Result<Json> writeExit(const World& world, entt::entity entity) {
    const auto& value = world.registry().get<ExitTrigger>(entity);
    auto door = world.id(value.door);
    if (!door)
        return tl::unexpected(door.error());
    return Json{{"trigger", volumeData(value.trigger)}, {"door", std::string(*door)}};
}
Result<void> readExit(World& world, entt::entity entity, const Json& data,
                      DeserializeContext& context) {
    auto fields = requireFields(data, {"trigger", "door"});
    if (!fields)
        return fields;
    auto volume = readVolume(data["trigger"]);
    auto door = readString(data, "door");
    if (!volume)
        return tl::unexpected(volume.error());
    if (!door)
        return tl::unexpected(door.error());
    if (door->empty())
        return invalid("ExitTrigger requires a door reference");
    world.registry().emplace<ExitTrigger>(entity, *volume, entt::null);
    context.deferEntity(
        entity, "game.ExitTrigger/door", std::move(*door),
        [](World& target, entt::entity owner, entt::entity resolved) -> Result<void> {
            target.registry().get<ExitTrigger>(owner).door = resolved;
            return {};
        });
    return {};
}
template <typename T> bool contains(const World& world, entt::entity entity) {
    return world.registry().all_of<T>(entity);
}
} // namespace
Result<void> registerObjectiveCodecs(scene::CodecRegistry& codecs) {
    for (auto codec :
         {scene::ComponentCodec{"game.KeyPickup", 1, contains<KeyPickup>, writeKey, readKey},
          scene::ComponentCodec{"game.LockedDoor", 1, contains<LockedDoor>, writeLock, readLock},
          scene::ComponentCodec{"game.ExitTrigger", 1, contains<ExitTrigger>, writeExit,
                                readExit}}) {
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (codec.name == "game.KeyPickup")
            codec.editor.initial = {{"trigger", volumeData(KeyPickup{}.trigger)},
                                    {"visual", ""},
                                    {"collected", true},
                                    {"pickupSound", cueData({})}};
        else if (codec.name == "game.LockedDoor")
            codec.editor.initial = {{"requiresKey", true}};
        else
            codec.editor.initial = {{"trigger", volumeData(ExitTrigger{}.trigger)}, {"door", ""}};
#endif
        auto registered = codecs.add(std::move(codec));
        if (!registered)
            return registered;
    }
    return {};
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
