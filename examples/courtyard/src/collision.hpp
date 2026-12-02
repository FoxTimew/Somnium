// Supplies only the sandbox's axis-aligned collision proxy and swept movement.
// It is game code, independent of rendering, platform and any physics engine.
#pragma once
#include <courtyard/components.hpp>
#include <courtyard/generation.hpp>
namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION::detail {
using Bounds = CollisionBounds;
[[nodiscard]] Result<Bounds> bounds(const scene::World& world, entt::entity entity);
[[nodiscard]] Result<Bounds> bounds(const scene::World& world, entt::entity entity,
                                    const AabbCollider& volume);
[[nodiscard]] bool intersects(const Bounds& a, const Bounds& b);
[[nodiscard]] Result<glm::vec3> move(Bounds character, glm::vec3 displacement,
                                     std::span<const Bounds> obstacles);
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION::detail
