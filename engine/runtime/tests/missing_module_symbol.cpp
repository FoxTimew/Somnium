// Builds a valid native image lacking the required game entry point.
// The loader must reject it explicitly before attempting any gameplay factory.
#if defined(_WIN32)
#define SOMNIUM_FIXTURE_EXPORT __declspec(dllexport)
#else
#define SOMNIUM_FIXTURE_EXPORT __attribute__((visibility("default")))
#endif
extern "C" SOMNIUM_FIXTURE_EXPORT int unrelatedFixtureSymbol() {
    return 17;
}
