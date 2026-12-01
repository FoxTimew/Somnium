// Persists screen, selection, click arming and repetition without derived quad identities.
// Exact integer cancellation epochs survive snapshots and module replacement.
#include "interface_codec.hpp"
#include <somnium/game/components.hpp>

namespace somnium::game::SOMNIUM_GAME_GENERATION {
namespace {
using namespace scene;
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
Result<void> validate(const GameSession& value) {
    if (value.screen > Screen::Playing || value.controls.selected > 1 || value.controls.armed > 1 ||
        value.controls.repeatDirection < -1 || value.controls.repeatDirection > 1 ||
        value.controls.repeatSteps > core::kUiRepeatDelaySteps + core::kUiRepeatIntervalSteps)
        return invalid("Invalid screen or title control state");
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
    return Json{{"screen", value.screen == Screen::Title ? "title" : "playing"},
                {"font", std::string(*font)},
                {"controls", controlData(value.controls)}};
}
Result<void> readSession(World& world, entt::entity entity, const Json& data,
                         DeserializeContext& context) {
    auto fields = requireFields(data, {"screen", "font", "controls"});
    if (!fields)
        return fields;
    auto screen = readString(data, "screen"), font = readString(data, "font");
    if (!screen)
        return tl::unexpected(screen.error());
    if (!font)
        return tl::unexpected(font.error());
    if (*screen != "title" && *screen != "playing")
        return invalid("GameSession.screen requires title or playing");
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
    GameSession value{
        {},
        *screen == "title" ? Screen::Title : Screen::Playing,
        {*selected, *armed, *cancellation, static_cast<std::int32_t>(*direction), *steps}};
    auto valid = validate(value);
    if (!valid)
        return valid;
    auto requested = context.requestFont(*font);
    if (!requested)
        return tl::unexpected(requested.error());
    value.font = *requested;
    world.registry().emplace<GameSession>(entity, value);
    return {};
}
} // namespace
scene::ComponentCodec interfaceCodec() {
    scene::ComponentCodec codec{"game.GameSession", 1,
                                [](const World& world, entt::entity entity) {
                                    return world.registry().all_of<GameSession>(entity);
                                },
                                writeSession, readSession};
#if defined(SOMNIUM_ENABLE_ITERATION)
    codec.editor.initial = {{"screen", "title"},
                            {"font", "fonts/noto/font.json"},
                            {"controls", controlData(GameSession{}.controls)}};
#endif
    return codec;
}
} // namespace somnium::game::SOMNIUM_GAME_GENERATION
