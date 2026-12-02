// Persists screen, selection, click arming and repetition without derived quad identities.
// Exact integer cancellation epochs survive snapshots and module replacement.
#include "interface_codec.hpp"
#include "sound_cue.hpp"
#include <algorithm>
#include <courtyard/components.hpp>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
namespace {
using namespace scene;
constexpr std::array<std::string_view, 4> kScreenNames{"title", "playing", "paused", "finished"};
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
Result<void> validate(const GameSession& value) {
    if (value.screen > Screen::Finished || value.controls.selected > 4 ||
        value.controls.armed > 4 || value.controls.repeatDirection < -1 ||
        value.controls.repeatDirection > 1 ||
        value.controls.repeatSteps > core::kUiRepeatDelaySteps + core::kUiRepeatIntervalSteps)
        return invalid("Invalid screen or menu control state");
    return {};
}
Json controlData(const ui::ControlState& value) {
    return {{"selected", value.selected},
            {"armed", value.armed},
            {"cancellation", value.armedCancellation},
            {"repeatDirection", value.repeatDirection},
            {"repeatSteps", value.repeatSteps}};
}
Result<Json> writeSession(const World& world, entt::entity entity) {
    const auto& value = world.registry().get<GameSession>(entity);
    auto valid = validate(value);
    if (!valid)
        return tl::unexpected(valid.error());
    auto font = world.fontPath(value.font);
    if (!font)
        return tl::unexpected(font.error());
    auto navigation = writeCue(world, value.navigationSound),
         activation = writeCue(world, value.activationSound),
         refusal = writeCue(world, value.refusalSound);
    if (!navigation)
        return tl::unexpected(navigation.error());
    if (!activation)
        return tl::unexpected(activation.error());
    if (!refusal)
        return tl::unexpected(refusal.error());
    return Json{{"screen", kScreenNames[static_cast<std::size_t>(value.screen)]},
                {"font", std::string(*font)},
                {"controls", controlData(value.controls)},
                {"elapsedSteps", value.elapsedSteps},
                {"keyOwned", value.keyOwned},
                {"navigationSound", std::move(*navigation)},
                {"activationSound", std::move(*activation)},
                {"refusalSound", std::move(*refusal)}};
}
Result<void> readSession(World& world, entt::entity entity, const Json& data,
                         DeserializeContext& context) {
    auto fields = requireFields(data, {"screen", "font", "controls", "elapsedSteps", "keyOwned",
                                       "navigationSound", "activationSound", "refusalSound"});
    if (!fields)
        return fields;
    auto screen = readString(data, "screen"), font = readString(data, "font");
    if (!screen)
        return tl::unexpected(screen.error());
    if (!font)
        return tl::unexpected(font.error());
    const auto screenIndex = std::find(kScreenNames.begin(), kScreenNames.end(), *screen);
    if (screenIndex == kScreenNames.end())
        return invalid("GameSession.screen requires title, playing, paused or finished");
    auto elapsed = readUnsigned64(data, "elapsedSteps");
    auto key = readBoolean(data, "keyOwned");
    if (!elapsed)
        return tl::unexpected(elapsed.error());
    if (!key)
        return tl::unexpected(key.error());
    const auto& controls = data["controls"];
    fields = requireFields(controls,
                           {"selected", "armed", "cancellation", "repeatDirection", "repeatSteps"});
    if (!fields)
        return fields;
    auto selected = readUnsigned(controls, "selected"), armed = readUnsigned(controls, "armed"),
         steps = readUnsigned(controls, "repeatSteps");
    auto cancellation = readUnsigned64(controls, "cancellation");
    auto direction = readNumber(controls, "repeatDirection");
    if (!selected)
        return tl::unexpected(selected.error());
    if (!armed)
        return tl::unexpected(armed.error());
    if (!steps)
        return tl::unexpected(steps.error());
    if (!cancellation)
        return tl::unexpected(cancellation.error());
    if (!direction)
        return tl::unexpected(direction.error());
    if (*direction != -1 && *direction != 0 && *direction != 1)
        return invalid("repeatDirection requires -1, 0 or 1");
    GameSession value;
    value.screen = static_cast<Screen>(screenIndex - kScreenNames.begin());
    value.controls = {*selected, *armed, *cancellation, static_cast<std::int32_t>(*direction),
                      *steps};
    value.elapsedSteps = *elapsed;
    value.keyOwned = *key;
    auto valid = validate(value);
    if (!valid)
        return valid;
    auto requested = context.requestFont(*font);
    if (!requested)
        return tl::unexpected(requested.error());
    value.font = *requested;
    auto navigation = readCue(world, data["navigationSound"], context),
         activation = readCue(world, data["activationSound"], context),
         refusal = readCue(world, data["refusalSound"], context);
    if (!navigation)
        return tl::unexpected(navigation.error());
    if (!activation)
        return tl::unexpected(activation.error());
    if (!refusal)
        return tl::unexpected(refusal.error());
    value.navigationSound = *navigation;
    value.activationSound = *activation;
    value.refusalSound = *refusal;
    world.registry().emplace<GameSession>(entity, value);
    return {};
}
Result<Json> migrateSession(std::uint32_t version, const Json& data) {
    if (version != 1)
        return invalid("Unsupported GameSession version");
    auto fields = requireFields(data, {"screen", "font", "controls"});
    if (!fields)
        return tl::unexpected(fields.error());
    auto migrated = data;
    migrated["elapsedSteps"] = 0;
    migrated["keyOwned"] = false;
    for (auto name : {"navigationSound", "activationSound", "refusalSound"})
        migrated[name] = cueData({});
    return migrated;
}
} // namespace
scene::ComponentCodec interfaceCodec() {
    scene::ComponentCodec codec{"game.GameSession",
                                2,
                                [](const World& world, entt::entity entity) {
                                    return world.registry().all_of<GameSession>(entity);
                                },
                                writeSession,
                                readSession,
                                migrateSession};
#if defined(SOMNIUM_ENABLE_ITERATION)
    codec.editor.initial = {{"screen", "title"},
                            {"font", "fonts/noto/font.json"},
                            {"controls", controlData(GameSession{}.controls)},
                            {"elapsedSteps", 0},
                            {"keyOwned", false},
                            {"navigationSound", cueData({})},
                            {"activationSound", cueData({})},
                            {"refusalSound", cueData({})}};
#endif
    return codec;
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
