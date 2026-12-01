// Borrows the scene and fixed-step input; gameplay has no renderer dependency.
// The caller owns World and all services for the entire gameplay lifecycle.
#pragma once
#include <cstdint>
#include <somnium/input/input.hpp>
#include <somnium/runtime/audio_commands.hpp>
#include <somnium/runtime/game_commands.hpp>
#include <somnium/scene/world.hpp>
#include <somnium/ui/context.hpp>

namespace somnium::runtime {
struct StartContext {
    const input::Configuration& mapping;
    std::uint64_t tick = 0;
    AudioCommands* audio = nullptr;
};
struct FixedUpdate {
    double seconds;
    std::uint64_t tick;
    const input::State& inputs;
    AudioCommands* audio = nullptr;
    core::Extent2D extent{core::kUiReferenceWidth, core::kUiReferenceHeight};
};
class Gameplay {
  public:
    virtual ~Gameplay() = default;
    // A failed start may be followed by stop for partial initialization cleanup.
    [[nodiscard]] virtual Result<void> start(scene::World& world, const StartContext& context) = 0;
    // Application ticks continue while simulation is paused; input.step uses that clock.
    [[nodiscard]] virtual Result<void>
    applicationUpdate(scene::World& world, const FixedUpdate& update, GameCommands& commands) = 0;
    [[nodiscard]] virtual Result<ServiceState> serviceState(const scene::World& world) const = 0;
    // Called on the prepared candidate before publication; reason belongs solely to the game.
    [[nodiscard]] virtual Result<void> afterRestart(scene::World& world, std::uint32_t reason,
                                                    GameCommands& commands) = 0;
    [[nodiscard]] virtual Result<void> fixedUpdate(scene::World& world,
                                                   const FixedUpdate& update) = 0;
    // Pure extraction of game-owned UI state; no simulation or widget state is advanced here.
    [[nodiscard]] virtual Result<void> emitInterface(const scene::World& world,
                                                     ui::Context& context) const = 0;
    virtual void stop(scene::World& world) = 0;
};
} // namespace somnium::runtime
