// Registers the courtyard's stable codecs and generation-owned storage through the game API.
// The engine supplies the module ABI adapter; this factory contains only project policy.
#include <somnium/game/codecs.hpp>
#include <somnium/game/sandbox_game.hpp>
#include <somnium/runtime/game_module.hpp>
#if defined(SOMNIUM_MODULE_PROOF)
#include "../tests/module_fixture.hpp"
#endif

namespace {
template <class Type>
void storage(somnium::runtime::ModuleRegistration& registration, std::string name) {
    registration.storages.push_back(
        {std::move(name), entt::type_hash<Type>::value(), sizeof(Type), alignof(Type)});
}
} // namespace
somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration) {
    auto registered = somnium::game::registerCodecs(registration.codecs);
    if (!registered)
        return tl::unexpected(registered.error());
    storage<somnium::game::AabbCollider>(registration, "game.AabbCollider");
    storage<somnium::game::Character>(registration, "game.Character");
    storage<somnium::game::Door>(registration, "game.Door");
    storage<somnium::game::FollowCamera>(registration, "game.FollowCamera");
    storage<somnium::game::GameSession>(registration, "game.GameSession");
    storage<somnium::game::KeyPickup>(registration, "game.KeyPickup");
    storage<somnium::game::LockedDoor>(registration, "game.LockedDoor");
    storage<somnium::game::ExitTrigger>(registration, "game.ExitTrigger");
#if defined(SOMNIUM_MODULE_PROOF)
    return somnium::game::proof::create(registration);
#else
    return new somnium::game::SandboxGame;
#endif
}
