// Demonstrates serialized gameplay, named input and an immediate interface.
// The pulse is deliberately independent of renderer, platform and engine-private APIs.
#include <balise/game.hpp>
#include <cmath>
#include <numbers>

namespace balise::SOMNIUM_PROJECT_GENERATION {
using namespace somnium;
namespace {
Result<entt::entity> entity(const scene::World& world) {
    auto found = world.find("beacon");
    if (!found)
        return tl::unexpected(found.error());
    if (!world.registry().all_of<Pulse>(*found))
        return tl::unexpected(Error{ErrorCode::InvalidState, "beacon requires balise.Pulse"});
    return *found;
}
} // namespace
Result<void> registerCodecs(scene::CodecRegistry& codecs) {
    scene::ComponentCodec codec;
    codec.name = "balise.Pulse";
    codec.contains = [](const scene::World& world, entt::entity value) {
        return world.registry().all_of<Pulse>(value);
    };
    codec.serialize = [](const scene::World& world, entt::entity value) -> Result<scene::Json> {
        const auto& pulse = world.registry().get<Pulse>(value);
        return scene::Json{{"period", pulse.period},
                           {"amplitude", pulse.amplitude},
                           {"elapsed", pulse.elapsed},
                           {"active", pulse.active}};
    };
    codec.deserialize = [](scene::World& world, entt::entity value, const scene::Json& data,
                           scene::DeserializeContext&) -> Result<void> {
        auto fields = scene::requireFields(data, {"period", "amplitude", "elapsed", "active"});
        if (!fields)
            return fields;
        auto period = scene::readNumber(data, "period");
        auto amplitude = scene::readNumber(data, "amplitude");
        auto elapsed = scene::readDouble(data, "elapsed");
        auto active = scene::readBoolean(data, "active");
        if (!period)
            return tl::unexpected(period.error());
        if (!amplitude)
            return tl::unexpected(amplitude.error());
        if (!elapsed)
            return tl::unexpected(elapsed.error());
        if (!active)
            return tl::unexpected(active.error());
        if (*period < .1F || *period > 60 || *amplitude < 0 || *amplitude > 1 || *elapsed < 0)
            return tl::unexpected(
                Error{ErrorCode::InvalidArgument, "balise.Pulse values outside their bounds"});
        world.registry().emplace<Pulse>(value, *period, *amplitude, *elapsed, *active);
        return {};
    };
#if defined(SOMNIUM_ENABLE_ITERATION)
    codec.editor.initial = {{"period", 2}, {"amplitude", .5}, {"elapsed", 0}, {"active", true}};
#endif
    return codecs.add(std::move(codec));
}
Result<void> Game::start(scene::World& world, const runtime::StartContext& context) {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    auto pulse = context.mapping.action("Pulse");
    auto mode = context.mapping.context("Beacon");
    if (!pulse)
        return tl::unexpected(pulse.error());
    if (!mode)
        return tl::unexpected(mode.error());
    m_pulse = *pulse;
    m_context = *mode;
    return {};
}
Result<void> Game::applicationUpdate(scene::World& world, const runtime::FixedUpdate& update,
                                     runtime::GameCommands& commands) {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    if (update.inputs.action(m_pulse).pressed) {
        auto& pulse = world.registry().get<Pulse>(*found);
        pulse.active = !pulse.active;
    }
    return commands.context(m_context);
}
Result<runtime::ServiceState> Game::serviceState(const scene::World& world) const {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    return runtime::ServiceState{false, m_context};
}
Result<void> Game::afterRestart(scene::World& world, std::uint32_t,
                                runtime::GameCommands& commands) {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    world.registry().get<Pulse>(*found).elapsed = 0;
    return commands.pause(false);
}
Result<void> Game::fixedUpdate(scene::World& world, const runtime::FixedUpdate& update) {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    auto& pulse = world.registry().get<Pulse>(*found);
    if (pulse.active)
        pulse.elapsed = std::fmod(pulse.elapsed + update.seconds, pulse.period);
    return {};
}
Result<void> Game::emitInterface(const scene::World& world, ui::Context& context) const {
    auto found = entity(world);
    if (!found)
        return tl::unexpected(found.error());
    const auto& pulse = world.registry().get<Pulse>(*found);
    const auto brightness = static_cast<float>(.5 + .5 * std::sin(pulse.elapsed / pulse.period * 2 *
                                                                  std::numbers::pi)) *
                            pulse.amplitude;
    auto rectangle = context.layout().place(ui::Anchor::Center, {0, 0, 160, 160});
    if (!rectangle)
        return tl::unexpected(rectangle.error());
    return context.panel(*rectangle, {.1F, .3F + .7F * brightness, .8F, 1});
}
void Game::stop(scene::World& world) {
    if (auto found = entity(world))
        world.registry().get<Pulse>(*found).elapsed = 0;
}
} // namespace balise::SOMNIUM_PROJECT_GENERATION
