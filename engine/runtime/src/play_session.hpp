// Applies game-owned service state at application boundaries, independently of simulation time.
// Restarts prepare a candidate World and resources while the previous scene remains owned.
#pragma once
#include <somnium/runtime/gameplay.hpp>
#include <somnium/scene/serialization.hpp>

namespace somnium::runtime {
class SceneAudio;
struct RestartResources {
    std::function<Result<void>(const scene::World&)> prepare;
    std::function<void()> commit;
    std::function<void()> discard;
};
class SOMNIUM_ENGINE_TYPE PlaySession final {
  public:
    PlaySession(std::unique_ptr<scene::World>& world, Gameplay& game,
                const scene::CodecRegistry& codecs, input::Input& input,
                scene::AssetContext* assets = nullptr, AudioCommands* commands = nullptr,
                SceneAudio* output = nullptr, RestartResources resources = {})
        : m_world(world), m_game(game), m_codecs(codecs), m_input(input), m_assets(assets),
          m_commands(commands), m_output(output), m_resources(std::move(resources)) {}
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> reset(std::uint64_t simulationTick);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> reproject(bool neutralize = true);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> step(const FixedUpdate& update);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> apply(const GameCommands& commands);
    [[nodiscard]] bool paused() const {
        return m_paused;
    }
    [[nodiscard]] bool quits() const {
        return m_quit;
    }
    [[nodiscard]] std::uint64_t simulationTick() const {
        return m_tick;
    }
    [[nodiscard]] scene::WorldSnapshot* initial() {
        return m_initial ? &*m_initial : nullptr;
    }

  private:
    [[nodiscard]] Result<void> project(ServiceState state, bool neutralize);
    [[nodiscard]] Result<void> restart(std::uint32_t reason);
    std::unique_ptr<scene::World>& m_world;
    Gameplay& m_game;
    const scene::CodecRegistry& m_codecs;
    input::Input& m_input;
    scene::AssetContext* m_assets;
    AudioCommands* m_commands;
    SceneAudio* m_output;
    RestartResources m_resources;
    std::optional<scene::WorldSnapshot> m_initial;
    std::uint64_t m_tick = 0;
    bool m_paused = false, m_quit = false, m_boundary = false;
};
} // namespace somnium::runtime
