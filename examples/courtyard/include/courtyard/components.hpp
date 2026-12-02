// Defines game-owned collision, door and third-person camera state.
// References use scene entities in memory and persistent IDs in the game codecs.
#pragma once
#include <courtyard/generation.hpp>
#include <courtyard/orbit_camera.hpp>
#include <somnium/assets/font.hpp>
#include <somnium/assets/sound.hpp>
#include <somnium/ui/interaction.hpp>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
struct CollisionBounds {
    glm::vec3 minimum, maximum;
};
struct AabbCollider {
    glm::vec3 center{0};
    glm::vec3 halfExtent{.5F};
};
struct SoundCue {
    assets::SoundHandle sound{}; // Empty means disabled, including migrated silent scenes.
    float gain = 1, minDistance = 2, maxDistance = 24;
};
enum class Screen : std::uint8_t { Title, Playing, Paused, Finished };
struct GameSession {
    assets::FontHandle font{};
    Screen screen = Screen::Title;
    ui::ControlState controls{1};
    std::uint64_t elapsedSteps = 0;
    bool keyOwned = false;
    SoundCue navigationSound, activationSound, refusalSound;
};
struct KeyPickup {
    AabbCollider trigger{{0, 0, 0}, {1, 1, 1}};
    entt::entity visual = entt::null;
    bool collected = false;
    SoundCue pickupSound;
};
struct LockedDoor {
    bool requiresKey = true;
};
struct ExitTrigger {
    AabbCollider trigger{{0, 0, 0}, {1, 1, 1}};
    entt::entity door = entt::null;
};
struct Character {
#if defined(COURTYARD_TEST_LAYOUT_V2)
    std::array<std::uint64_t, 3> generationPadding{};
#endif
    float speed = 3.F;
    float walkReferenceSpeed = 3.F; // Metres per second represented by the authored walk cycle.
    entt::entity visual = entt::null;
    float turnRadiansPerSecond = glm::radians(540.F);
    float animationFadeSeconds = .2F;
    float firstFootstepPhase = .25F;
    SoundCue footstep;
};
enum class DoorState : std::uint8_t { Closed, Opening, Open };
struct Door {
    entt::entity pivot = entt::null;
    float reach = 2.2F, duration = 1.F, progress = 0;
    DoorState state = DoorState::Closed;
    glm::quat closedRotation{1, 0, 0, 0};
    bool posed = false;
    SoundCue openingSound;
};
struct FollowCamera {
    entt::entity target = entt::null;
    glm::vec3 offset{0, 1.1F, 0};
    OrbitState orbit{.25F, .45F, 10.F};
    OrbitState resetOrbit{.25F, .45F, 10.F};
    bool posed = false;
};
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
