// Runs application ticks through pauses and commits restarts without exposing a partial World.
// Rendering preparation is injected so CPU tests exercise the same transaction without a GPU.
#include "play_session.hpp"
#include "scene_audio.hpp"
#include <cmath>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/audio.hpp>

namespace somnium::runtime {
namespace {
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidState, std::move(message)});
}
void freeze(scene::World& world) {
    for (auto entity : world.traverse()) {
        auto& transform = world.registry().get<Transform>(entity);
        transform.previous = transform.current;
        if (auto* player = world.registry().try_get<AnimationPlayer>(entity)) {
            player->previousTime = player->time;
            player->previousTargetTime = player->targetTime;
            player->previousFade = player->fade;
        }
    }
}
} // namespace
Result<void> PlaySession::reset(std::uint64_t simulationTick) {
    m_initial.reset();
    m_tick = simulationTick;
    m_quit = m_boundary = false;
    return reproject();
}
Result<void> PlaySession::project(ServiceState state, bool neutralize) {
    GameCommands validation;
    auto valid = validation.validate(m_input.configuration(), state);
    if (!valid)
        return valid;
    if (m_output) {
        auto paused = m_output->pauseGameplay(state.paused);
        if (!paused)
            return paused;
    }
    if (state.paused && !m_paused)
        freeze(*m_world);
    m_paused = state.paused;
    return m_input.requestContext(state.context, neutralize);
}
Result<void> PlaySession::reproject(bool neutralize) {
    auto state = m_game.serviceState(*m_world);
    return state ? project(*state, neutralize) : Result<void>{tl::unexpected(state.error())};
}
Result<void> PlaySession::restart(std::uint32_t reason) {
    if (!m_initial)
        return invalid("No initial game snapshot was captured");
    if (m_output) {
        auto filled = m_output->prefill(*m_world, core::kAudioScenePrefillFrames);
        if (!filled)
            return filled;
    }
    auto candidate = scene::restore(*m_initial, m_codecs, m_assets);
    if (!candidate)
        return tl::unexpected(candidate.error());
    m_game.stop(*m_world);
    auto prepared = m_game.start(**candidate, {m_input.configuration(), 0, m_commands});
    GameCommands after(true);
    if (prepared)
        prepared = m_game.afterRestart(**candidate, reason, after);
    auto state = prepared ? m_game.serviceState(**candidate)
                          : Result<ServiceState>{tl::unexpected(prepared.error())};
    if (prepared)
        prepared = state ? after.validate(m_input.configuration(), *state)
                         : Result<void>{tl::unexpected(state.error())};
    if (prepared && (after.capturesInitial() || after.restartReason() || after.quits()))
        prepared = invalid("afterRestart may only select pause and input context");
    if (prepared)
        prepared = (*candidate)->propagate();
    if (prepared && m_resources.prepare)
        prepared = m_resources.prepare(**candidate);
    if (prepared && m_output)
        prepared = m_output->prepare(**candidate);
    if (!prepared) {
        m_game.stop(**candidate);
        if (m_resources.discard)
            m_resources.discard();
        auto resumed = m_game.start(*m_world, {m_input.configuration(), m_tick, m_commands});
        if (!resumed)
            return invalid("Restart rollback failed: " + resumed.error().message +
                           "; candidate: " + prepared.error().message);
        return prepared;
    }
    // Native resume can fail atomically. Check it before publishing the candidate World.
    if (m_output) {
        auto paused = m_output->pauseGameplay(state->paused);
        if (!paused) {
            m_game.stop(**candidate);
            if (m_resources.discard)
                m_resources.discard();
            auto resumed = m_game.start(*m_world, {m_input.configuration(), m_tick, m_commands});
            return resumed ? paused : resumed;
        }
    }
    m_world.swap(*candidate);
    if (m_resources.commit)
        m_resources.commit();
    m_tick = 0;
    m_paused = state->paused;
    if (m_paused)
        freeze(*m_world);
    if (m_output) {
        auto restarted = m_output->restart(*m_world, m_paused);
        if (!restarted)
            return restarted;
    }
    return m_input.requestContext(state->context, true);
}
Result<void> PlaySession::apply(const GameCommands& commands) {
    auto state = m_game.serviceState(*m_world);
    if (!state)
        return tl::unexpected(state.error());
    auto valid = commands.validate(m_input.configuration(), *state);
    if (!valid)
        return valid;
    std::optional<scene::WorldSnapshot> captured;
    if (commands.capturesInitial()) {
        if (m_initial)
            return invalid("The initial game snapshot is immutable until a new editor Play");
        auto saved = scene::snapshot(*m_world, m_codecs);
        if (!saved)
            return tl::unexpected(saved.error());
        captured = std::move(*saved);
    }
    m_boundary =
        commands.capturesInitial() || commands.restartReason().has_value() || commands.quits();
    if (const auto reason = commands.restartReason()) {
        auto restarted = restart(*reason);
        if (!restarted)
            return restarted;
    } else {
        // Defer context publication until the simulation has also projected its final screen.
        if (m_output) {
            auto paused = m_output->pauseGameplay(state->paused);
            if (!paused)
                return paused;
        }
        if (state->paused && !m_paused)
            freeze(*m_world);
        m_paused = state->paused;
    }
    m_quit = commands.quits();
    if (captured)
        m_initial = std::move(*captured);
    return {};
}
Result<void> PlaySession::step(const FixedUpdate& update) {
    if (!std::isfinite(update.seconds) || update.seconds <= 0 || update.tick != update.inputs.step)
        return invalid("Invalid application duration or input tick");
    struct CancelPending {
        SceneAudio* output;
        ~CancelPending() {
            if (output)
                output->cancelTick();
        }
    } cancel{m_output};
    if (m_output) {
        auto collecting = m_output->beginTick(update.tick);
        if (!collecting)
            return collecting;
    }
    GameCommands commands(m_initial.has_value());
    auto updated = m_game.applicationUpdate(*m_world, update, commands);
    if (!updated)
        return updated;
    updated = apply(commands);
    if (!updated)
        return updated;
    const bool simulated = !m_paused && !m_boundary;
    if (simulated) {
        m_world->beginStep();
        updated = m_game.fixedUpdate(
            *m_world, {update.seconds, m_tick, update.inputs, update.audio, update.extent});
        if (updated)
            updated = scene::advanceAnimations(*m_world, update.seconds);
        if (updated)
            updated = scene::advanceAudio(*m_world, update.seconds);
        if (!updated)
            return updated;
        ++m_tick;
    }
    updated = m_world->propagate();
    if (!updated)
        return updated;
    // Complete the elapsed simulation interval before suspending its voices at an exit trigger.
    if (m_output) {
        updated = m_output->completeStep(*m_world, update.seconds, simulated);
        if (!updated)
            return updated;
    }
    return reproject(false);
}
} // namespace somnium::runtime
