// Interpolates local TRS first: child offsets follow their parent's rotation arc.
// The same hierarchy produces draw, camera and light poses at the presentation time.
#include "scene_rendering.hpp"
#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/quaternion.hpp>
#include <somnium/core/profile.hpp>
#include <somnium/scene/animation.hpp>

namespace somnium::runtime {
void SceneFrame::reserve(SceneCapacity capacity) {
    worlds.reserve(capacity.entities);
    draws.reserve(capacity.draws);
    if (pose.size() < capacity.topology) {
        pose.resize(capacity.topology);
        targetPose.resize(capacity.topology);
        jointWorlds.resize(capacity.topology);
    }
}
Result<void> extractScene(const scene::World& world, float alpha, gpu::FrameSize extent,
                          std::span<const ModelDraws> models, SceneFrame& frame,
                          const SceneView* view) {
    SOMNIUM_PROFILE_SCOPE("runtime.extract_scene");
    if (!std::isfinite(alpha) || alpha < 0 || alpha > 1 || !extent.drawable())
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid scene alpha or extent"});
    auto valid = world.validate();
    if (!valid)
        return valid;
    if (world.activeCamera == entt::null && !view)
        return tl::unexpected(Error{ErrorCode::InvalidState, "Scene has no active camera"});
    if (frame.worlds.capacity() < world.size())
        return tl::unexpected(Error{ErrorCode::InvalidState, "Scene entity scratch not reserved"});
    frame.worlds.clear();
    frame.draws.clear();
    frame.paletteCount = 0;
    frame.uniforms = {};
    frame.uniforms.ambient = world.settings.ambient;
    frame.clearColor = world.settings.clearColor;
    const auto& registry = world.registry();
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        const auto& transform = registry.get<Transform>(entity);
        auto rotation = transform.current.rotation;
        if (glm::dot(transform.previous.rotation, rotation) < 0)
            rotation = -rotation;
        const Trs local{glm::mix(transform.previous.position, transform.current.position, alpha),
                        glm::normalize(glm::slerp(transform.previous.rotation, rotation, alpha)),
                        glm::mix(transform.previous.scale, transform.current.scale, alpha)};
        const auto parent = registry.get<Hierarchy>(entity).parent;
        const auto pose =
            (parent == entt::null ? glm::mat4(1) : frame.worlds[world.orderIndex(parent)]) *
            scene::localMatrix(local);
        frame.worlds.push_back(pose);
        if (entity == world.activeCamera) {
            const auto& camera = registry.get<Camera>(entity);
            frame.uniforms.view = glm::inverse(pose);
            frame.uniforms.projection = glm::perspectiveRH_ZO(camera.verticalFov,
                                                              static_cast<float>(extent.width) /
                                                                  static_cast<float>(extent.height),
                                                              camera.nearPlane, camera.farPlane);
        }
        if (const auto* light = registry.try_get<DirectionalLight>(entity))
            frame.uniforms.lightDirection = glm::normalize(glm::mat3(pose) * light->direction);
        if (const auto* mesh = registry.try_get<MeshRenderer>(entity)) {
            const auto found = std::ranges::find(models, mesh->model, &ModelDraws::handle);
            if (found == models.end())
                return tl::unexpected(
                    Error{ErrorCode::InvalidHandle,
                          "Scene model has not been prepared: " + std::string(*world.id(entity))});
            if (found->draws.size() > frame.draws.capacity() - frame.draws.size())
                return tl::unexpected(
                    Error{ErrorCode::InvalidState, "Scene draw scratch not reserved"});
            if (!found->skins.empty() && found->skins.size() != found->draws.size())
                return tl::unexpected(
                    Error{ErrorCode::InvalidState, "Model skin bindings differ from draws"});
            const auto firstPalette = frame.paletteCount;
            std::array<std::uint32_t, core::kMaxFramePalettes> paletteSkins{};
            std::size_t paletteSkinsCount = 0;
            for (std::size_t drawIndex = 0; drawIndex < found->draws.size(); ++drawIndex) {
                const auto& draw = found->draws[drawIndex];
                std::span<const renderer::SkinMatrix> palette;
                const auto skinIndex =
                    found->skins.empty() ? core::kInvalidHandleIndex : found->skins[drawIndex];
                if (skinIndex != core::kInvalidHandleIndex) {
                    // Borrow only for extraction; World retains the model by its typed handle.
                    auto cpu = world.modelData(mesh->model);
                    if (!cpu)
                        return tl::unexpected(cpu.error());
                    const auto& model = cpu->get();
                    if (skinIndex >= model.skins.size() ||
                        model.topology.size() > frame.pose.size())
                        return tl::unexpected(
                            Error{ErrorCode::InvalidState, "Skin topology scratch not prepared"});
                    const auto jointCount = model.skins[skinIndex].joints.size();
                    if (!jointCount || jointCount > core::kMaxSkinJoints)
                        return tl::unexpected(
                            Error{ErrorCode::InvalidState, "Invalid prepared skin joint count"});
                    // At most 64 unique skins per frame; reuse a palette across material draws.
                    const auto known = std::span(paletteSkins).first(paletteSkinsCount);
                    const auto existing = std::find(known.begin(), known.end(), skinIndex);
                    if (existing != known.end()) {
                        palette =
                            std::span(frame.palettes[firstPalette + static_cast<std::size_t>(
                                                                        existing - known.begin())])
                                .first(jointCount);
                    } else {
                        if (frame.paletteCount >= core::kMaxFramePalettes)
                            return tl::unexpected(Error{ErrorCode::CapacityExceeded,
                                                        "Frame exceeds 64 skin palettes"});
                        const auto count = model.topology.size();
                        auto sampledPose = std::span(frame.pose).first(count);
                        Result<void> sampled;
                        if (const auto* player = registry.try_get<AnimationPlayer>(entity))
                            sampled =
                                scene::sampleAnimation(model, *player, alpha, sampledPose,
                                                       std::span(frame.targetPose).first(count));
                        else
                            sampled = scene::sampleClip(model, core::kInvalidHandleIndex, 0, false,
                                                        sampledPose);
                        if (!sampled)
                            return sampled;
                        std::array<glm::mat4, core::kMaxSkinJoints> matrices;
                        auto built = scene::buildPalette(model, skinIndex, sampledPose,
                                                         std::span(frame.jointWorlds).first(count),
                                                         std::span(matrices).first(jointCount));
                        if (!built)
                            return built;
                        auto& packed = frame.palettes[frame.paletteCount++];
                        paletteSkins[paletteSkinsCount++] = skinIndex;
                        for (std::size_t joint = 0; joint < jointCount; ++joint)
                            packed[joint] = renderer::packSkinMatrix(matrices[joint]);
                        palette = std::span(packed).first(jointCount);
                    }
                }
                frame.draws.push_back({draw.mesh, draw.material, pose * draw.world, palette});
            }
        }
    }
    if (view) {
        frame.uniforms.view = glm::inverse(scene::localMatrix(view->pose));
        frame.uniforms.projection = glm::perspectiveRH_ZO(
            view->lens.verticalFov,
            static_cast<float>(extent.width) / static_cast<float>(extent.height),
            view->lens.nearPlane, view->lens.farPlane);
    }
    return {};
}
Result<void> SceneRendering::prepare(const scene::World& world) {
    SOMNIUM_PROFILE_SCOPE("runtime.prepare_scene");
    for (auto& entry : m_cache)
        entry.used = false;
    std::size_t count = 0, topology = 0;
    const auto traversal = world.traverse();
    for (auto entity : traversal) {
        const auto* mesh = world.registry().try_get<MeshRenderer>(entity);
        if (!mesh)
            continue;
        auto found = std::ranges::find(m_cache, mesh->model, &Entry::handle);
        if (found == m_cache.end()) {
            const auto cpu = m_models.get(mesh->model);
            if (!cpu)
                return tl::unexpected(cpu.error());
            auto model = ModelRendering::create(m_renderer, cpu->get());
            if (!model)
                return tl::unexpected(model.error());
            m_cache.push_back({mesh->model, std::move(*model), true});
            found = std::prev(m_cache.end());
        }
        found->used = true;
        count += found->model->draws().size();
        auto cpu = m_models.get(mesh->model);
        if (!cpu)
            return tl::unexpected(cpu.error());
        topology = std::max(topology, cpu->get().topology.size());
    }
    std::erase_if(m_cache, [](const Entry& entry) { return !entry.used; });
    m_bindings.clear();
    for (const auto& entry : m_cache)
        m_bindings.push_back({entry.handle, entry.model->draws(), entry.model->skins()});
    m_frame.reserve({.entities = world.size(), .draws = count, .topology = topology});
    m_renderer.reserveDraws(count);
    return {};
}
} // namespace somnium::runtime
