// Implements the key, door lock and exit with game-owned AABB trigger volumes.
// Rendering and prompts query the same nearest interaction; no engine trigger system is added.
#include "collision.hpp"
#include "sound_cue.hpp"
#include <courtyard/sandbox_game.hpp>
#include <limits>

namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION {
namespace {
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, std::move(message)});
}
entt::entity characterEntity(const scene::World& world) {
    for (auto entity : world.traverse())
        if (world.registry().all_of<Character>(entity))
            return entity;
    return entt::null;
}
} // namespace
Result<void> SandboxGame::prepareObjectives(scene::World& world, runtime::AudioCommands* audio) {
    m_key.clear();
    m_exit.clear();
    auto& registry = world.registry();
    for (auto entity : world.traverse()) {
        if (const auto* session = registry.try_get<GameSession>(entity))
            for (const auto* cue :
                 {&session->navigationSound, &session->activationSound, &session->refusalSound}) {
                auto prepared = prepareCue(world, *cue, audio);
                if (!prepared)
                    return prepared;
            }
        if (registry.all_of<LockedDoor>(entity) &&
            (!registry.all_of<Door>(entity) || m_session.empty()))
            return invalid(std::string(*world.id(entity)) +
                           ": LockedDoor requires Door and GameSession");
        if (const auto* key = registry.try_get<KeyPickup>(entity)) {
            if (!m_key.empty())
                return invalid("This game supports exactly one key");
            m_key = *world.id(entity);
            auto bounds = detail::bounds(world, entity, key->trigger);
            if (!bounds)
                return tl::unexpected(bounds.error());
            if (!key->collected &&
                (!registry.valid(key->visual) || !registry.all_of<MeshRenderer>(key->visual) ||
                 registry.get<Hierarchy>(key->visual).parent != entity))
                return invalid(m_key + ": KeyPickup visual must be a direct child mesh");
            if (key->collected && key->visual != entt::null)
                return invalid(m_key + ": collected key must have no visual");
            auto prepared = prepareCue(world, key->pickupSound, audio);
            if (!prepared)
                return prepared;
        }
        if (const auto* exit = registry.try_get<ExitTrigger>(entity)) {
            if (!m_exit.empty())
                return invalid("This game supports exactly one exit");
            m_exit = *world.id(entity);
            auto bounds = detail::bounds(world, entity, exit->trigger);
            if (!bounds)
                return tl::unexpected(bounds.error());
            if (!registry.valid(exit->door) || !registry.all_of<Door>(exit->door))
                return invalid(m_exit + ": ExitTrigger must reference a Door");
        }
    }
    if (m_key.empty() != m_exit.empty() || (!m_key.empty() && m_session.empty()))
        return invalid("The playable objective requires one key, one exit and a GameSession");
    if (!m_key.empty()) {
        const auto& key = registry.get<KeyPickup>(*world.find(m_key));
        const auto& session = registry.get<GameSession>(*world.find(m_session));
        if (session.keyOwned != key.collected)
            return invalid("GameSession keyOwned disagrees with KeyPickup.collected");
    }
    return {};
}
Result<entt::entity> SandboxGame::interactionTarget(const scene::World& world) const {
    const auto& registry = world.registry();
    const auto character = characterEntity(world);
    if (character == entt::null)
        return invalid("Interaction requires a Character");
    auto body = detail::bounds(world, character);
    if (!body)
        return tl::unexpected(body.error());
    const auto position = registry.get<Transform>(character).current.position;
    entt::entity target = entt::null;
    float nearest = std::numeric_limits<float>::infinity();
    for (auto entity : world.traverse()) {
        const auto delta = registry.get<Transform>(entity).current.position - position;
        const auto distance = glm::dot(delta, delta);
        bool reachable = false;
        if (const auto* door = registry.try_get<Door>(entity))
            reachable = door->state == DoorState::Closed && distance <= door->reach * door->reach;
        if (const auto* key = registry.try_get<KeyPickup>(entity); key && !key->collected) {
            auto trigger = detail::bounds(world, entity, key->trigger);
            if (!trigger)
                return tl::unexpected(trigger.error());
            reachable = detail::intersects(*body, *trigger);
        }
        if (reachable && distance < nearest) {
            target = entity;
            nearest = distance;
        }
    }
    return target;
}
Result<void> SandboxGame::interactWithTarget(scene::World& world,
                                             const runtime::FixedUpdate& update) {
    if (!update.inputs.action(m_interact).pressed)
        return {};
    auto target = interactionTarget(world);
    if (!target)
        return tl::unexpected(target.error());
    if (*target == entt::null)
        return {};
    auto& registry = world.registry();
    auto* session =
        m_session.empty() ? nullptr : registry.try_get<GameSession>(*world.find(m_session));
    if (auto* key = registry.try_get<KeyPickup>(*target)) {
        if (!session)
            return invalid("Key pickup requires GameSession");
        auto sounded = emitCue(key->pickupSound, *world.id(*target), 0, update.audio);
        if (!sounded)
            return sounded;
        const auto visual = key->visual;
        auto removed = world.destroy(visual);
        if (!removed)
            return removed;
        // EnTT may compact pools on destruction: reacquire the game component afterward.
        auto& collected = registry.get<KeyPickup>(*target);
        collected.visual = entt::null;
        collected.collected = true;
        registry.get<GameSession>(*world.find(m_session)).keyOwned = true;
        return {};
    }
    if (const auto* lock = registry.try_get<LockedDoor>(*target);
        lock && lock->requiresKey && (!session || !session->keyOwned))
        return session ? emitCue(session->refusalSound, m_session, 2, update.audio,
                                 core::AudioUsage::Interface)
                       : Result<void>{};
    auto& door = registry.get<Door>(*target);
    auto sounded = emitCue(door.openingSound, *world.id(*target), 0, update.audio);
    if (!sounded)
        return sounded;
    door.state = DoorState::Opening;
    return {};
}
Result<void> SandboxGame::finishObjective(scene::World& world) {
    if (m_session.empty())
        return {};
    auto& registry = world.registry();
    auto& session = registry.get<GameSession>(*world.find(m_session));
    if (session.elapsedSteps == std::numeric_limits<std::uint64_t>::max())
        return invalid("Game elapsed step counter exhausted");
    ++session.elapsedSteps;
    if (m_exit.empty() || !session.keyOwned)
        return {};
    const auto exitEntity = *world.find(m_exit);
    const auto& exit = registry.get<ExitTrigger>(exitEntity);
    if (registry.get<Door>(exit.door).state != DoorState::Open)
        return {};
    auto body = detail::bounds(world, *world.find(m_character));
    auto trigger = detail::bounds(world, exitEntity, exit.trigger);
    if (!body)
        return tl::unexpected(body.error());
    if (!trigger)
        return tl::unexpected(trigger.error());
    if (detail::intersects(*body, *trigger)) {
        session.screen = Screen::Finished;
        session.controls = {1};
    }
    return {};
}
} // namespace somnium::courtyard::SOMNIUM_PROJECT_GENERATION
