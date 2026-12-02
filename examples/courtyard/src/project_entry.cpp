// Registers the courtyard's stable codecs and generation-owned storage through the game API.
// The engine supplies the module ABI adapter; this factory contains only project policy.
#include <courtyard/codecs.hpp>
#include <courtyard/sandbox_game.hpp>
#include <somnium/runtime/game_module.hpp>
#if defined(COURTYARD_TEST_PROOF)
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
    auto registered = somnium::courtyard::registerCodecs(registration.codecs);
    if (!registered)
        return tl::unexpected(registered.error());
    storage<somnium::courtyard::AabbCollider>(registration, "game.AabbCollider");
    storage<somnium::courtyard::Character>(registration, "game.Character");
    storage<somnium::courtyard::Door>(registration, "game.Door");
    storage<somnium::courtyard::FollowCamera>(registration, "game.FollowCamera");
    storage<somnium::courtyard::GameSession>(registration, "game.GameSession");
    storage<somnium::courtyard::KeyPickup>(registration, "game.KeyPickup");
    storage<somnium::courtyard::LockedDoor>(registration, "game.LockedDoor");
    storage<somnium::courtyard::ExitTrigger>(registration, "game.ExitTrigger");
#if defined(COURTYARD_TEST_PROOF)
    return somnium::courtyard::proof::create(registration);
#else
    return new somnium::courtyard::SandboxGame;
#endif
}
