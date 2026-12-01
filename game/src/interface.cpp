// Describes the title from serialized game state and advances its controls at fixed steps.
// Emission is const and also works while the editor has not started gameplay.
#include <somnium/game/sandbox_game.hpp>
#include <somnium/game/ui_strings.hpp>

namespace somnium::game::SOMNIUM_GAME_GENERATION {
namespace {
constexpr ui::ButtonId kPlay = 1;
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
Result<core::PixelRect> playRect(ui::Layout layout) {
    return layout.place(ui::Anchor::Center, {0, 80, 280, 64});
}
Result<const GameSession*> session(const scene::World& world) {
    const GameSession* result = nullptr;
    for (auto entity : world.traverse()) {
        if (const auto* value = world.registry().try_get<GameSession>(entity)) {
            if (result)
                return invalid("Exactly one game.GameSession is supported");
            result = value;
        }
    }
    return result;
}
} // namespace
Result<void> SandboxGame::prepareInterface(const scene::World& world,
                                           const input::Configuration& mapping) {
    m_session.clear();
    m_menuContext = m_gameContext = input::ContextId{0};
    if (mapping.contexts().size() > 1) {
        auto menu = mapping.context("Menu"), game = mapping.context("Game");
        if (!menu)
            return tl::unexpected(menu.error());
        if (!game)
            return tl::unexpected(game.error());
        m_menuContext = *menu;
        m_gameContext = *game;
    }
    auto value = session(world);
    if (!value)
        return tl::unexpected(value.error());
    if (!*value)
        return {};
    if ((*value)->screen > Screen::Playing)
        return invalid("Unknown game screen");
    auto font = world.fontData((*value)->font);
    if (!font)
        return tl::unexpected(font.error());
    for (auto text : kUiStrings) {
        auto valid = font->get().validateText(text);
        if (!valid)
            return valid;
    }
    for (auto entity : world.traverse())
        if (world.registry().all_of<GameSession>(entity))
            m_session = *world.id(entity);
    auto previous = mapping.action("UiPrevious"), next = mapping.action("UiNext"),
         activate = mapping.action("Interact"), click = mapping.action("UiClick");
    if (!previous)
        return tl::unexpected(previous.error());
    if (!next)
        return tl::unexpected(next.error());
    if (!activate)
        return tl::unexpected(activate.error());
    if (!click)
        return tl::unexpected(click.error());
    m_uiControls = {*previous, *next, *activate, *click};
    return {};
}
Result<runtime::ServiceState> SandboxGame::serviceState(const scene::World& world) const {
    auto value = session(world);
    if (!value)
        return tl::unexpected(value.error());
    const bool paused = *value && (*value)->screen != Screen::Playing;
    return runtime::ServiceState{paused, paused ? m_menuContext : m_gameContext};
}
Result<void> SandboxGame::applicationUpdate(scene::World& world, const runtime::FixedUpdate& update,
                                            runtime::GameCommands& commands) {
    if (!m_running || update.tick != update.inputs.step)
        return invalid("Invalid application lifecycle or input tick");
    auto before = serviceState(world);
    if (!before)
        return tl::unexpected(before.error());
    auto updated = updateInterface(world, update);
    if (!updated)
        return tl::unexpected(updated.error());
    auto after = serviceState(world);
    if (!after)
        return tl::unexpected(after.error());
    if (before->paused && !after->paused)
        return commands.captureInitial();
    return {};
}
Result<void> SandboxGame::afterRestart(scene::World& world, std::uint32_t reason,
                                       runtime::GameCommands& commands) {
    if (reason != 0)
        return invalid("Unknown restart reason");
    auto state = serviceState(world);
    if (!state)
        return tl::unexpected(state.error());
    auto paused = commands.pause(state->paused);
    return paused ? commands.context(state->context) : paused;
}
Result<bool> SandboxGame::updateInterface(scene::World& world, const runtime::FixedUpdate& update) {
    if (m_session.empty())
        return false;
    auto entity = world.find(m_session);
    if (!entity)
        return tl::unexpected(entity.error());
    auto* value = world.registry().try_get<GameSession>(*entity);
    if (!value)
        return invalid("Game session was removed during gameplay");
    if (value->screen == Screen::Playing)
        return false;
    auto rectangle = playRect(ui::Layout(update.extent));
    if (!rectangle)
        return tl::unexpected(rectangle.error());
    const std::array buttons{ui::Button{kPlay, *rectangle, 0}};
    auto interaction =
        ui::interact(buttons, value->controls, update.inputs, m_uiControls, update.extent);
    if (!interaction)
        return tl::unexpected(interaction.error());
    for (std::uint32_t index = 0; index < interaction->count; ++index)
        if (interaction->activated[index] == kPlay)
            value->screen = Screen::Playing;
    // The confirmation edge belongs to the title, never to a nearby door in this step.
    return true;
}
Result<void> SandboxGame::emitInterface(const scene::World& world, ui::Context& context) const {
    auto value = session(world);
    if (!value)
        return tl::unexpected(value.error());
    if (!*value || (*value)->screen == Screen::Playing)
        return {};
    if ((*value)->screen != Screen::Title)
        return invalid("Unknown game screen");
    const auto layout = context.layout();
    const auto extent = layout.extent();
    auto emitted = context.panel(
        {0, 0, static_cast<std::int32_t>(extent.width), static_cast<std::int32_t>(extent.height)},
        {0, 0, 0, .35F});
    if (!emitted)
        return emitted;
    auto panel = layout.place(ui::Anchor::Center, {0, 0, 520, 320});
    if (!panel)
        return tl::unexpected(panel.error());
    emitted = context.panel(*panel, {.008F, .014F, .025F, .96F});
    if (!emitted)
        return emitted;
    auto accent = layout.place(ui::Anchor::Center, {0, -136, 64, 3});
    if (!accent)
        return tl::unexpected(accent.error());
    emitted = context.panel(*accent, {.85F, .55F, .22F, 1});
    if (!emitted)
        return emitted;
    auto labels = layout.place(ui::Anchor::Center, {0, -45, 460, 120});
    if (!labels)
        return tl::unexpected(labels.error());
    constexpr std::array texts{UiText::Title, UiText::Invitation};
    for (std::uint32_t index = 0; index < texts.size(); ++index) {
        auto row = layout.stack(*labels, {460, 60}, index, 0);
        if (!row)
            return tl::unexpected(row.error());
        emitted = context.label(*row, (*value)->font, uiText(texts[index]),
                                index == 0 ? core::UiColor{1, .9F, .7F, 1}
                                           : core::UiColor{.55F, .65F, .8F, 1},
                                ui::TextAlign::Center);
        if (!emitted)
            return emitted;
    }
    auto button = playRect(layout);
    if (!button)
        return tl::unexpected(button.error());
    const auto& controls = (*value)->controls;
    const core::UiColor color = controls.armed == kPlay      ? core::UiColor{.4F, .24F, .08F, 1}
                                : controls.selected == kPlay ? core::UiColor{.85F, .55F, .22F, 1}
                                                             : core::UiColor{.2F, .28F, .4F, 1};
    emitted = context.button(*button, (*value)->font, uiText(UiText::Play),
                             {color, {.01F, .015F, .025F, 1}});
    if (!emitted)
        return emitted;
    auto hint = layout.place(ui::Anchor::BottomCenter, {0, 24, 480, 48});
    if (!hint)
        return tl::unexpected(hint.error());
    return context.label(*hint, (*value)->font, uiText(UiText::ConfirmHint), {1, 1, 1, 1},
                         ui::TextAlign::Center);
}
} // namespace somnium::game::SOMNIUM_GAME_GENERATION
