// Keeps deterministic clip clocks in World and evaluates poses at presentation time.
// Reversing an active two-clip fade swaps its clocks and complements its weight exactly.
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <somnium/core/assert.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/world.hpp>

namespace somnium::scene {
namespace {
Error invalid(std::string message) {
    return {ErrorCode::InvalidArgument, std::move(message)};
}
glm::quat rotation(glm::vec4 value) {
    return {value.w, value.x, value.y, value.z};
}
glm::quat blendRotation(glm::quat from, glm::quat to, float alpha) {
    if (glm::dot(from, to) < 0)
        to = -to;
    return glm::normalize(glm::slerp(from, to, alpha));
}
bool nonnegative(double value) {
    return std::isfinite(value) && value >= 0;
}
bool clocks(const AnimationPlayer& player) {
    return nonnegative(player.previousTime) && nonnegative(player.time) &&
           nonnegative(player.previousTargetTime) && nonnegative(player.targetTime) &&
           nonnegative(player.previousFade) && nonnegative(player.fade) &&
           nonnegative(player.fadeDuration) && nonnegative(player.speed) &&
           player.previousFade <= player.fadeDuration && player.fade <= player.fadeDuration;
}
} // namespace
Result<void> sampleClip(const assets::Model& model, std::uint32_t clipIndex, double time, bool loop,
                        std::span<assets::JointPose> pose) {
    if (pose.size() != model.topology.size() || !nonnegative(time) ||
        (clipIndex != core::kInvalidHandleIndex && clipIndex >= model.clips.size()))
        return tl::unexpected(invalid("Invalid clip, time or pose scratch"));
    for (std::size_t i = 0; i < pose.size(); ++i)
        pose[i] = model.topology[i].bind;
    if (clipIndex == core::kInvalidHandleIndex)
        return {};
    const auto& clip = model.clips[clipIndex];
    time = clip.duration > 0
               ? (loop ? std::fmod(time, clip.duration) : std::min(time, clip.duration))
               : 0;
    for (const auto& channel : clip.channels) {
        SOMNIUM_ASSERT(channel.node < pose.size() && !channel.times.empty());
        const auto upper = std::upper_bound(channel.times.begin(), channel.times.end(), time);
        const auto from = upper == channel.times.begin()
                              ? 0U
                              : static_cast<std::size_t>(upper - channel.times.begin() - 1);
        const auto to = std::min(from + 1, channel.times.size() - 1);
        const float alpha = channel.interpolation == assets::Interpolation::Step || from == to ||
                                    time <= channel.times[from]
                                ? 0
                                : static_cast<float>((time - channel.times[from]) /
                                                     (channel.times[to] - channel.times[from]));
        auto& value = pose[channel.node];
        if (channel.path == assets::AnimationPath::Rotation)
            value.rotation =
                blendRotation(rotation(channel.values[from]), rotation(channel.values[to]), alpha);
        else {
            const auto interpolated =
                glm::mix(glm::vec3(channel.values[from]), glm::vec3(channel.values[to]), alpha);
            if (channel.path == assets::AnimationPath::Translation)
                value.translation = interpolated;
            else
                value.scale = interpolated;
        }
    }
    return {};
}
Result<void> blendPoses(std::span<const assets::JointPose> source,
                        std::span<const assets::JointPose> target, float alpha,
                        std::span<assets::JointPose> output) {
    if (source.size() != target.size() || output.size() != source.size() || !std::isfinite(alpha) ||
        alpha < 0 || alpha > 1)
        return tl::unexpected(invalid("Invalid pose blend spans or alpha"));
    for (std::size_t i = 0; i < output.size(); ++i)
        output[i] = {glm::mix(source[i].translation, target[i].translation, alpha),
                     blendRotation(source[i].rotation, target[i].rotation, alpha),
                     glm::mix(source[i].scale, target[i].scale, alpha)};
    return {};
}
Result<void> buildPalette(const assets::Model& model, std::uint32_t skin,
                          std::span<const assets::JointPose> pose, std::span<glm::mat4> worlds,
                          std::span<glm::mat4> palette) {
    if (skin >= model.skins.size() || pose.size() != model.topology.size() ||
        worlds.size() != pose.size() || palette.size() != model.skins[skin].joints.size() ||
        palette.size() > core::kMaxSkinJoints)
        return tl::unexpected(invalid("Invalid palette skin or scratch"));
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const auto& node = model.topology[i];
        const auto& value = pose[i];
        SOMNIUM_ASSERT(node.parent == core::kInvalidHandleIndex || node.parent < i);
        const auto local = node.fixedMatrix * glm::translate(glm::mat4(1), value.translation) *
                           glm::mat4_cast(value.rotation) * glm::scale(glm::mat4(1), value.scale);
        worlds[i] = node.parent == core::kInvalidHandleIndex ? local : worlds[node.parent] * local;
    }
    const auto& source = model.skins[skin];
    for (std::size_t i = 0; i < palette.size(); ++i)
        palette[i] = worlds[source.joints[i]] * source.inverseBind[i];
    return {};
}
Result<void> validateAnimation(const AnimationPlayer& player, const assets::Model& model) {
    if (!clocks(player) || model.skins.empty() || player.clip >= model.clips.size() ||
        (player.targetClip != core::kInvalidHandleIndex &&
         (player.targetClip >= model.clips.size() || player.targetClip == player.clip ||
          player.fadeDuration <= 0)))
        return tl::unexpected(invalid("Invalid AnimationPlayer clips, clocks or skin"));
    return {};
}
void beginAnimationStep(AnimationPlayer& player) {
    if (player.targetClip != core::kInvalidHandleIndex && player.fade >= player.fadeDuration) {
        player.clip = player.targetClip;
        player.time = player.targetTime;
        player.targetClip = core::kInvalidHandleIndex;
        player.targetTime = 0;
        player.fade = player.fadeDuration = 0;
    }
    player.previousTime = player.time;
    player.previousTargetTime = player.targetTime;
    player.previousFade = player.fade;
}
Result<void> advanceAnimation(AnimationPlayer& player, double seconds) {
    if (!clocks(player) || !nonnegative(seconds))
        return tl::unexpected(invalid("Invalid animation step"));
    auto next = player;
    next.time += seconds * player.speed;
    if (player.targetClip != core::kInvalidHandleIndex) {
        next.targetTime += seconds * player.speed;
        next.fade = std::min(next.fade + seconds, next.fadeDuration);
    }
    if (!clocks(next))
        return tl::unexpected(invalid("Animation clock overflow"));
    player = next;
    return {};
}
Result<void> transitionAnimation(AnimationPlayer& player, std::uint32_t clip, double duration) {
    if (!clocks(player) || !nonnegative(duration) || clip == core::kInvalidHandleIndex)
        return tl::unexpected(invalid("Invalid animation transition"));
    if (player.targetClip == clip ||
        (player.targetClip == core::kInvalidHandleIndex && player.clip == clip))
        return {};
    if (player.targetClip != core::kInvalidHandleIndex) {
        if (player.clip != clip)
            return tl::unexpected(invalid("Finish a two-clip fade before requesting a third clip"));
        std::swap(player.clip, player.targetClip);
        std::swap(player.time, player.targetTime);
        std::swap(player.previousTime, player.previousTargetTime);
        player.fade = player.fadeDuration - player.fade;
        player.previousFade = player.fadeDuration - player.previousFade;
    } else if (duration == 0) {
        player.clip = clip;
        player.time = player.previousTime = 0;
    } else {
        player.targetClip = clip;
        player.targetTime = player.previousTargetTime = 0;
        player.fadeDuration = duration;
        player.fade = player.previousFade = 0;
    }
    return {};
}
Result<void> sampleAnimation(const assets::Model& model, const AnimationPlayer& player, float alpha,
                             std::span<assets::JointPose> pose,
                             std::span<assets::JointPose> target) {
    auto valid = validateAnimation(player, model);
    if (!valid)
        return valid;
    if (!std::isfinite(alpha) || alpha < 0 || alpha > 1)
        return tl::unexpected(invalid("Invalid animation interpolation alpha"));
    auto sampled = sampleClip(
        model, player.clip, std::lerp(player.previousTime, player.time, alpha), player.loop, pose);
    if (!sampled || player.targetClip == core::kInvalidHandleIndex)
        return sampled;
    sampled = sampleClip(model, player.targetClip,
                         std::lerp(player.previousTargetTime, player.targetTime, alpha),
                         player.loop, target);
    if (!sampled)
        return sampled;
    return blendPoses(pose, target,
                      static_cast<float>(std::lerp(player.previousFade, player.fade, alpha) /
                                         player.fadeDuration),
                      pose);
}
Result<void> advanceAnimations(World& world, double seconds) {
    const auto traversal = world.traverse();
    for (auto entity : traversal)
        if (auto* player = world.registry().try_get<AnimationPlayer>(entity)) {
            auto advanced = advanceAnimation(*player, seconds);
            if (!advanced)
                return advanced;
        }
    return {};
}
} // namespace somnium::scene
