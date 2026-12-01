// Implements the complete reference game through World and compiled input identifiers.
// Rendering content and camera behavior remain outside runtime.
#pragma once
#include <memory_resource>
#include <somnium/game/components.hpp>
#include <somnium/game/generation.hpp>
namespace somnium::game::SOMNIUM_GAME_GENERATION {
class SandboxGame final : public runtime::Gameplay {
  public:
    [[nodiscard]] Result<void> start(scene::World& world,
                                     const runtime::StartContext& context) override;
    [[nodiscard]] Result<void> fixedUpdate(scene::World& world,
                                           const runtime::FixedUpdate& update) override;
    [[nodiscard]] Result<void> emitInterface(const scene::World& world,
                                             ui::Context& context) const override;
    void stop(scene::World& world) override;

  private:
    [[nodiscard]] Result<void> prepareInterface(const scene::World& world,
                                                const input::Configuration& mapping);
    [[nodiscard]] Result<bool> updateInterface(scene::World& world,
                                               const runtime::FixedUpdate& update);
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
    ui::Controls m_uiControls;
    OrbitControls m_orbit;
    input::ActionId m_interact;
    input::AxisId m_moveX, m_moveZ;
    std::uint32_t m_idleClip = core::kInvalidHandleIndex, m_walkClip = core::kInvalidHandleIndex;
    double m_walkDuration = 0;
    std::uint64_t m_tick = 0;
    bool m_running = false;
};
} // namespace somnium::game::SOMNIUM_GAME_GENERATION
