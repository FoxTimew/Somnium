// Exposes the real checked iteration ABI for the external project's factory.
// The provider owns this adapter; project code has no loader implementation.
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
#if defined(_WIN32)
#define SOMNIUM_SPIKE_EXPORT __declspec(dllexport)
#else
#define SOMNIUM_SPIKE_EXPORT __attribute__((visibility("default")))
#endif
extern "C" SOMNIUM_SPIKE_EXPORT bool somniumGameQuery(std::uint32_t version, std::size_t apiSize,
                                                      const char* fingerprint,
                                                      somnium::runtime::GameModuleApi* output) {
    if (version != somnium::runtime::kGameModuleVersion ||
        apiSize != sizeof(somnium::runtime::GameModuleApi) || !fingerprint || !output ||
        std::strcmp(fingerprint, somnium::runtime::compiledModuleAbi().c_str()) != 0)
        return false;
    *output = {createProject, destroy};
    return true;
}
