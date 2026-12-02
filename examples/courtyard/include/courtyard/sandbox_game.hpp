// Implements the complete reference game through World and compiled input identifiers.
// Rendering content and camera behavior remain outside runtime.
#pragma once
#include <courtyard/components.hpp>
#include <courtyard/generation.hpp>
#include <memory_resource>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
class SandboxGame final : public runtime::Gameplay {
  public:
    [[nodiscard]] Result<void> start(scene::World& world,
                                     const runtime::StartContext& context) override;
    [[nodiscard]] Result<void> fixedUpdate(scene::World& world,
                                           const runtime::FixedUpdate& update) override;
    [[nodiscard]] Result<void> applicationUpdate(scene::World& world,
                                                 const runtime::FixedUpdate& update,
                                                 runtime::GameCommands& commands) override;
    [[nodiscard]] Result<runtime::ServiceState>
    serviceState(const scene::World& world) const override;
    [[nodiscard]] Result<void> afterRestart(scene::World& world, std::uint32_t reason,
                                            runtime::GameCommands& commands) override;
    [[nodiscard]] Result<void> emitInterface(const scene::World& world,
                                             ui::Context& context) const override;
    void stop(scene::World& world) override;

  private:
    [[nodiscard]] Result<void> prepareInterface(const scene::World& world,
                                                const input::Configuration& mapping);
    [[nodiscard]] Result<void> updateInterface(scene::World& world,
                                               const runtime::FixedUpdate& update,
                                               runtime::GameCommands& commands);
    [[nodiscard]] Result<void> prepareObjectives(scene::World& world,
                                                 runtime::AudioCommands* audio);
    [[nodiscard]] Result<entt::entity> interactionTarget(const scene::World& world) const;
    [[nodiscard]] Result<void> interactWithTarget(scene::World& world,
                                                  const runtime::FixedUpdate& update);
    [[nodiscard]] Result<void> finishObjective(scene::World& world);
    void updateOrbit(scene::World& world, const runtime::FixedUpdate& update);
    [[nodiscard]] Result<void> updateDoors(scene::World& world, const runtime::FixedUpdate& update);
    [[nodiscard]] Result<void> moveCharacter(scene::World& world,
                                             const runtime::FixedUpdate& update);
    [[nodiscard]] Result<void> follow(scene::World& world, const runtime::FixedUpdate& update);
    [[nodiscard]] Result<void> footsteps(const Character& character,
                                         const AnimationPlayer& animation,
                                         const runtime::FixedUpdate& update);
    std::pmr::vector<std::string> m_colliders, m_doors;
    // Scratch is reserved once from the loaded scene; no per-tick container allocation.
    std::pmr::vector<CollisionBounds> m_blocks;
    std::string m_character, m_camera;
    std::string m_session;
    std::string m_key, m_exit;
    ui::Controls m_uiControls;
    input::ContextId m_menuContext{0}, m_gameContext{0};
    OrbitControls m_orbit;
    input::ActionId m_interact;
    std::optional<input::ActionId> m_pause;
    input::AxisId m_moveX, m_moveZ;
    std::uint32_t m_idleClip = core::kInvalidHandleIndex, m_walkClip = core::kInvalidHandleIndex;
    double m_walkDuration = 0;
    std::uint64_t m_tick = 0;
    bool m_running = false;
};
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
