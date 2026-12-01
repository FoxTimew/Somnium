// Keeps scene data in flat components without renderer or platform dependencies.
// Only local TRS and logical identities persist; worlds and history are derived.
#pragma once
#include <entt/entity/entity.hpp>
#include <glm/gtc/quaternion.hpp>
#include <somnium/assets/model.hpp>
#include <somnium/assets/sound.hpp>

namespace somnium {
struct PersistentId {
    // EnTT's trait avoids moving strings (and allocating MSVC debug proxies) on destruction.
    static constexpr bool in_place_delete = true;
    std::string value;
};
struct Name {
    static constexpr bool in_place_delete = true;
    std::string value;
};
struct Trs {
    glm::vec3 position{0};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 scale{1};
};
struct Transform {
    Trs previous, current;
    glm::mat4 world{1};
};
struct Hierarchy {
    entt::entity parent = entt::null;
    entt::entity firstChild = entt::null, lastChild = entt::null;
    entt::entity previousSibling = entt::null, nextSibling = entt::null;
};
struct MeshRenderer {
    assets::AssetHandle<assets::Model> model;
};
struct AnimationPlayer {
    std::uint32_t clip = 0;
    std::uint32_t targetClip = core::kInvalidHandleIndex;
    double previousTime = 0, time = 0;
    double previousTargetTime = 0, targetTime = 0;
    double previousFade = 0, fade = 0, fadeDuration = 0;
    float speed = 1;
    bool loop = true;
};
struct Camera {
    float verticalFov = 1.0471975512F;
    float nearPlane = .1F, farPlane = 100.F;
};
struct AudioSource {
    assets::SoundHandle sound{};
    float gain = 1;
    float minDistance = 1, maxDistance = 20;
    double time = 0;
    bool spatial = true, loop = false, playing = true;
};
struct AudioListener {
    bool enabled = true;
};
struct DirectionalLight {
    glm::vec3 direction{0, 0, 1};
};
struct SceneSettings {
    float ambient = 0;
    std::array<float, 4> clearColor{0, 0, 0, 1};
};
} // namespace somnium
