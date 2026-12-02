// Publishes a checked local ABI and generation-owned factories, never engine objects.
// Storage declarations let runtime retire every game pool before replacing its codecs.
#include "module_export.hpp"
#if defined(SOMNIUM_PROOF_ABI_MISMATCH)
#undef SOMNIUM_ENABLE_ITERATION
#endif
#include <cstring>
#include <somnium/runtime/game_module.hpp>
#include <somnium/runtime/module_abi.hpp>
somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration);
namespace {
void destroy(somnium::runtime::Gameplay* game) {
    delete game;
}
} // namespace
extern "C" SOMNIUM_GAME_EXPORT bool somniumGameQuery(std::uint32_t version, std::size_t apiSize,
                                                     const char* fingerprint,
                                                     somnium::runtime::GameModuleApi* output) {
    if (version != somnium::runtime::kGameModuleVersion ||
        apiSize != sizeof(somnium::runtime::GameModuleApi) || !fingerprint || !output ||
        std::strcmp(fingerprint, somnium::runtime::compiledModuleAbi().c_str()) != 0)
        return false;
    *output = {createProject, destroy};
    return true;
}
