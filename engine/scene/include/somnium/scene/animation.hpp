// Provides allocation-free skeletal sampling and two-clip transitions, without gameplay policy.
// Callers own scratch storage; clocks remain unwrapped until pose sampling.
#pragma once
#include <somnium/scene/components.hpp>

namespace somnium::scene {
class World;
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> sampleClip(const assets::Model& model,
                                                         std::uint32_t clip, double time, bool loop,
                                                         std::span<assets::JointPose> pose);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> blendPoses(std::span<const assets::JointPose> source,
                                                         std::span<const assets::JointPose> target,
                                                         float alpha,
                                                         std::span<assets::JointPose> output);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> buildPalette(const assets::Model& model,
                                                           std::uint32_t skin,
                                                           std::span<const assets::JointPose> pose,
                                                           std::span<glm::mat4> worlds,
                                                           std::span<glm::mat4> palette);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> validateAnimation(const AnimationPlayer& player,
                                                                const assets::Model& model);
SOMNIUM_ENGINE_API void beginAnimationStep(AnimationPlayer& player);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> advanceAnimation(AnimationPlayer& player,
                                                               double seconds);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void>
transitionAnimation(AnimationPlayer& player, std::uint32_t clip, double duration);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void>
sampleAnimation(const assets::Model& model, const AnimationPlayer& player, float alpha,
                std::span<assets::JointPose> pose, std::span<assets::JointPose> target);
[[nodiscard]] SOMNIUM_ENGINE_API Result<void> advanceAnimations(World& world, double seconds);
} // namespace somnium::scene
