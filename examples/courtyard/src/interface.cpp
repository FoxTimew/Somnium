// Describes title, HUD, pause and completion from serialized game state.
// Only application hooks change menu state; emission and contextual prompts are pure reads.
#include "sound_cue.hpp"
#include <algorithm>
#include <charconv>
#include <courtyard/sandbox_game.hpp>
#include <courtyard/ui_strings.hpp>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
namespace {
constexpr ui::ButtonId kPrimary = 1, kQuit = 2, kRestart = 3, kTitle = 4;
constexpr std::uint32_t kRestartPlaying = 0, kRestartTitle = 1;
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
struct Menu {
    std::array<ui::Button, 3> buttons{};
    std::array<UiText, 3> labels{};
    std::size_t count = 0;
};
Result<Menu> menu(Screen screen, ui::Layout layout) {
    Menu result;
    const auto append = [&](ui::ButtonId id, UiText text, int y) -> Result<void> {
        auto rect = layout.place(ui::Anchor::Center, {0, y, 320, 64});
        if (!rect)
            return tl::unexpected(rect.error());
        result.buttons[result.count] = {id, *rect, static_cast<std::uint32_t>(result.count)};
        result.labels[result.count++] = text;
        return {};
    };
    Result<void> added;
    switch (screen) {
    case Screen::Title:
        added = append(kPrimary, UiText::Play, 80);
        if (added)
            added = append(kQuit, UiText::Quit, 152);
        break;
    case Screen::Paused:
        added = append(kPrimary, UiText::Resume, -10);
        if (added)
            added = append(kRestart, UiText::Restart, 65);
        if (added)
            added = append(kTitle, UiText::BackToTitle, 140);
        break;
    case Screen::Finished:
        added = append(kPrimary, UiText::Replay, 30);
        if (added)
            added = append(kTitle, UiText::BackToTitle, 110);
        break;
    case Screen::Playing:
        break;
    default:
        return invalid("Unknown game screen");
    }
    if (!added)
        return tl::unexpected(added.error());
    return result;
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
Result<std::string_view> elapsedText(std::uint64_t steps, std::span<char> buffer) {
    const auto prefix = uiText(UiText::Elapsed);
    if (buffer.size() < prefix.size() + 32)
        return invalid("Elapsed text buffer is too small");
    auto* out = std::copy(prefix.begin(), prefix.end(), buffer.data());
    const auto seconds = static_cast<std::uint64_t>(
        static_cast<long double>(steps) * core::kFixedStepSeconds + .000001L);
    auto minutes = std::to_chars(out, buffer.data() + buffer.size(), seconds / 60);
    if (minutes.ec != std::errc{})
        return invalid("Elapsed time cannot be represented");
    out = minutes.ptr;
    *out++ = ':';
    *out++ = static_cast<char>('0' + (seconds % 60) / 10);
    *out++ = static_cast<char>('0' + seconds % 10);
    return std::string_view(buffer.data(), static_cast<std::size_t>(out - buffer.data()));
}
} // namespace
Result<void> SandboxGame::prepareInterface(const scene::World& world,
                                           const input::Configuration& mapping) {
    m_session.clear();
    m_pause.reset();
    m_menuContext = m_gameContext = input::ContextId{0};
    if (mapping.contexts().size() > 1) {
        auto menuContext = mapping.context("Menu"), gameContext = mapping.context("Game");
        if (!menuContext)
            return tl::unexpected(menuContext.error());
        if (!gameContext)
            return tl::unexpected(gameContext.error());
        m_menuContext = *menuContext;
        m_gameContext = *gameContext;
    }
    auto value = session(world);
    if (!value)
        return tl::unexpected(value.error());
    if (!*value)
        return {};
    if ((*value)->screen > Screen::Finished)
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
    auto pause = mapping.action("Pause");
    if (pause)
        m_pause = *pause;
    else if (mapping.contexts().size() > 1)
        return tl::unexpected(pause.error());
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
    return updateInterface(world, update, commands);
}
Result<void> SandboxGame::afterRestart(scene::World& world, std::uint32_t reason,
                                       runtime::GameCommands& commands) {
    if (reason != kRestartPlaying && reason != kRestartTitle)
        return invalid("Unknown restart reason");
    if (reason == kRestartTitle) {
        auto entity = world.find(m_session);
        if (!entity)
            return tl::unexpected(entity.error());
        auto& value = world.registry().get<GameSession>(*entity);
        value.screen = Screen::Title;
        value.controls = {kPrimary};
    }
    auto state = serviceState(world);
    if (!state)
        return tl::unexpected(state.error());
    auto paused = commands.pause(state->paused);
    return paused ? commands.context(state->context) : paused;
}
Result<void> SandboxGame::updateInterface(scene::World& world, const runtime::FixedUpdate& update,
                                          runtime::GameCommands& commands) {
    if (m_session.empty())
        return {};
    auto entity = world.find(m_session);
    if (!entity)
        return tl::unexpected(entity.error());
    auto* value = world.registry().try_get<GameSession>(*entity);
    if (!value)
        return invalid("Game session was removed during gameplay");
    const auto sound = [&](const SoundCue& cue, std::uint32_t ordinal) {
        return emitCue(cue, m_session, ordinal, update.audio, core::AudioUsage::Interface);
    };
    const auto resume = [&]() -> Result<void> {
        value->screen = Screen::Playing;
        value->controls = {kPrimary};
        // An authored paused/playing scene may start before its first simulation step.
        return commands.hasInitialSnapshot() ? Result<void>{} : commands.captureInitial();
    };
    if (m_pause && update.inputs.action(*m_pause).pressed &&
        (value->screen == Screen::Playing || value->screen == Screen::Paused)) {
        auto sounded = sound(value->activationSound, 1);
        if (!sounded)
            return sounded;
        if (value->screen == Screen::Paused)
            return resume();
        value->screen = Screen::Paused;
        value->controls = {kPrimary};
        return {};
    }
    if (value->screen == Screen::Playing)
        return commands.hasInitialSnapshot() ? Result<void>{} : commands.captureInitial();
    auto buttons = menu(value->screen, ui::Layout(update.extent));
    if (!buttons)
        return tl::unexpected(buttons.error());
    const auto selected = value->controls.selected;
    auto interaction = ui::interact(std::span(buttons->buttons).first(buttons->count),
                                    value->controls, update.inputs, m_uiControls, update.extent);
    if (!interaction)
        return tl::unexpected(interaction.error());
    if (interaction->count == 0) {
        if (selected != value->controls.selected)
            return sound(value->navigationSound, 0);
        return {};
    }
    // One screen transition per application boundary, even with multiple activation edges.
    auto sounded = sound(value->activationSound, 1);
    if (!sounded)
        return sounded;
    switch (interaction->activated[0]) {
    case kQuit:
        return commands.quit();
    case kTitle:
        if (commands.hasInitialSnapshot())
            return commands.restart(kRestartTitle);
        value->screen = Screen::Title;
        value->controls = {kPrimary};
        return {};
    case kRestart:
        return commands.hasInitialSnapshot() ? commands.restart(kRestartPlaying) : resume();
    case kPrimary:
        if (value->screen == Screen::Paused)
            return resume();
        if (commands.hasInitialSnapshot())
            return commands.restart(kRestartPlaying);
        if (value->screen == Screen::Finished)
            return invalid("A finished scene requires its initial snapshot to replay");
        value->elapsedSteps = 0;
        return resume();
    default:
        return invalid("Unknown menu command");
    }
}
Result<void> SandboxGame::emitInterface(const scene::World& world, ui::Context& context) const {
    auto found = session(world);
    if (!found)
        return tl::unexpected(found.error());
    if (!*found)
        return {};
    const auto& value = **found;
    const auto layout = context.layout();
    const auto label = [&](ui::Anchor anchor, core::PixelRect design, std::string_view text,
                           core::UiColor color = {1, 1, 1, 1},
                           ui::TextAlign align = ui::TextAlign::Center) -> Result<void> {
        auto rectangle = layout.place(anchor, design);
        return rectangle ? context.label(*rectangle, value.font, text, color, align)
                         : Result<void>{tl::unexpected(rectangle.error())};
    };
    std::array<char, 96> timeBuffer{};
    auto time = elapsedText(value.elapsedSteps, timeBuffer);
    if (!time)
        return tl::unexpected(time.error());
    if (value.screen == Screen::Playing) {
        auto inventory =
            label(ui::Anchor::TopLeft, {24, 20, 350, 48},
                  uiText(value.keyOwned ? UiText::HaveKey : UiText::NoKey),
                  value.keyOwned ? core::UiColor{1, .75F, .2F, 1} : core::UiColor{1, 1, 1, 1},
                  ui::TextAlign::Left);
        if (!inventory)
            return inventory;
        auto timer = label(ui::Anchor::TopRight, {24, 20, 350, 48}, *time, {1, 1, 1, 1},
                           ui::TextAlign::Right);
        if (!timer)
            return timer;
        auto target = interactionTarget(world);
        if (!target)
            return tl::unexpected(target.error());
        std::optional<UiText> prompt;
        if (*target != entt::null) {
            const auto& registry = world.registry();
            if (registry.all_of<KeyPickup>(*target))
                prompt = UiText::Pickup;
            else if (const auto* lock = registry.try_get<LockedDoor>(*target);
                     lock && lock->requiresKey)
                prompt = value.keyOwned ? UiText::Unlock : UiText::Locked;
            else
                prompt = UiText::OpenDoor;
        } else if (value.keyOwned)
            prompt = UiText::FindExit;
        if (prompt) {
            auto rectangle = layout.place(ui::Anchor::BottomCenter, {0, 76, 860, 56});
            if (!rectangle)
                return tl::unexpected(rectangle.error());
            auto panel = context.panel(*rectangle, {.008F, .014F, .025F, .9F});
            if (!panel)
                return panel;
            auto text = context.label(*rectangle, value.font, uiText(*prompt), {1, .9F, .7F, 1},
                                      ui::TextAlign::Center);
            if (!text)
                return text;
        }
        return label(ui::Anchor::BottomCenter, {0, 16, 920, 48}, uiText(UiText::GameHint));
    }
    auto buttons = menu(value.screen, layout);
    if (!buttons)
        return tl::unexpected(buttons.error());
    const auto extent = layout.extent();
    auto emitted = context.panel(
        {0, 0, static_cast<int>(extent.width), static_cast<int>(extent.height)}, {0, 0, 0, .35F});
    if (!emitted)
        return emitted;
    auto panel = layout.place(ui::Anchor::Center, {0, 0, 700, 430});
    if (!panel)
        return tl::unexpected(panel.error());
    emitted = context.panel(*panel, {.008F, .014F, .025F, .96F});
    if (!emitted)
        return emitted;
    const auto title = value.screen == Screen::Title    ? UiText::Title
                       : value.screen == Screen::Paused ? UiText::Pause
                                                        : UiText::Finished;
    emitted = label(ui::Anchor::Center, {0, value.screen == Screen::Title ? -75 : -150, 660, 56},
                    uiText(title), {1, .9F, .7F, 1});
    if (!emitted)
        return emitted;
    if (value.screen == Screen::Title) {
        emitted = label(ui::Anchor::Center, {0, -20, 660, 48}, uiText(UiText::Invitation),
                        {.55F, .65F, .8F, 1});
        if (emitted)
            emitted = label(ui::Anchor::TopCenter, {0, 14, 920, 48}, uiText(UiText::Objective));
    } else
        emitted = label(ui::Anchor::Center, {0, -85, 660, 48},
                        value.screen == Screen::Paused ? uiText(UiText::PauseHint) : *time);
    if (!emitted)
        return emitted;
    for (std::size_t index = 0; index < buttons->count; ++index) {
        const auto& button = buttons->buttons[index];
        const auto color = value.controls.armed == button.id ? core::UiColor{.4F, .24F, .08F, 1}
                           : value.controls.selected == button.id
                               ? core::UiColor{.85F, .55F, .22F, 1}
                               : core::UiColor{.2F, .28F, .4F, 1};
        emitted = context.button(button.rect, value.font, uiText(buttons->labels[index]),
                                 {color, {.01F, .015F, .025F, 1}});
        if (!emitted)
            return emitted;
    }
    return label(ui::Anchor::BottomCenter, {0, 8, 600, 40}, uiText(UiText::ConfirmHint));
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
