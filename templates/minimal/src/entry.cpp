// Registers only project-owned state; the engine supplies the checked ABI adapter.
// The same factory is linked statically by the player and dynamically by iteration.
#include <balise/game.hpp>

somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration) {
    auto added = balise::registerCodecs(registration.codecs);
    if (!added)
        return tl::unexpected(added.error());
    registration.storages.push_back({"balise.Pulse", entt::type_hash<balise::Pulse>::value(),
                                     sizeof(balise::Pulse), alignof(balise::Pulse)});
    return new balise::Game;
}
