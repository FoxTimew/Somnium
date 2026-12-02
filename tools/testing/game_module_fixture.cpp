// Supplies an engine-owned, autonomous consumer for module and audio transaction tests.
// Distinct generation namespaces/layouts force real storage reconstruction at exchange.
#include <array>
#include <cstring>
#include <entt/signal/sigh.hpp>
#include <somnium/core/assert.hpp>
#include <somnium/runtime/game_module.hpp>
#include <somnium/runtime/module_abi.hpp>

namespace somnium::runtime::fixture::SOMNIUM_FIXTURE_GENERATION {
struct Counter {
#if SOMNIUM_FIXTURE_VARIANT != 0
    std::array<std::uint64_t, 4> changedLayout{};
#endif
    std::uint32_t value = 0;
    bool running = false;
};
struct Audit {
    entt::scoped_connection signal;
    unsigned updates = 0;
    void changed(entt::registry&, entt::entity) {
        ++updates;
    }
};
Result<entt::entity> counter(const scene::World& world) {
    auto entity = world.find("counter");
    if (!entity)
        return tl::unexpected(entity.error());
    if (!world.registry().all_of<Counter>(*entity))
        return tl::unexpected(Error{ErrorCode::InvalidState, "Fixture counter is absent"});
    return *entity;
}
class Game final : public Gameplay {
  public:
    Result<void> start(scene::World& world, const StartContext&) override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        world.registry().get<Counter>(*entity).running = true;
        auto& registry = world.registry();
        SOMNIUM_VERIFY(!registry.ctx().contains<Audit>());
        auto& audit = registry.ctx().emplace<Audit>();
        audit.signal = registry.on_update<Transform>().connect<&Audit::changed>(audit);
        SOMNIUM_VERIFY(registry.group<Counter>(entt::get<Transform>).size() == 1);
#if SOMNIUM_FIXTURE_VARIANT == 2
        ++world.registry().get<Counter>(*entity).value;
        return tl::unexpected(
            Error{ErrorCode::InvalidState, "Fixture start rejected after mutation"});
#else
        return {};
#endif
    }
    Result<void> applicationUpdate(scene::World& world, const FixedUpdate&,
                                   GameCommands& commands) override {
        if (auto entity = counter(world); !entity)
            return tl::unexpected(entity.error());
        return commands.context({0});
    }
    Result<ServiceState> serviceState(const scene::World& world) const override {
        if (auto entity = counter(world); !entity)
            return tl::unexpected(entity.error());
        return ServiceState{false, {0}};
    }
    Result<void> afterRestart(scene::World& world, std::uint32_t reason,
                              GameCommands& commands) override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        world.registry().get<Counter>(*entity).value = reason;
        return commands.pause(false);
    }
    Result<void> fixedUpdate(scene::World& world, const FixedUpdate& update) override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        auto& value = world.registry().get<Counter>(*entity);
        if (!value.running || update.seconds <= 0)
            return tl::unexpected(Error{ErrorCode::InvalidState, "Fixture counter is stopped"});
        auto& registry = world.registry();
        SOMNIUM_VERIFY(registry.ctx().contains<Audit>());
        SOMNIUM_VERIFY(registry.group_if_exists<Counter>(entt::get<Transform>).size() == 1);
        const auto before = registry.ctx().get<Audit>().updates;
        registry.patch<Transform>(*entity);
        SOMNIUM_VERIFY(registry.ctx().get<Audit>().updates == before + 1);
        value.value += SOMNIUM_FIXTURE_VARIANT == 0 ? 1 : 2;
        return {};
    }
    Result<void> emitInterface(const scene::World& world, ui::Context& context) const override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        const auto value = world.registry().get<Counter>(*entity).value;
        return context.panel({0, 0, static_cast<std::int32_t>(value % 100 + 1), 10}, {1, 0, 0, 1});
    }
    void stop(scene::World& world) override {
        if (auto entity = counter(world))
            world.registry().get<Counter>(*entity).running = false;
    }
};
Result<Gameplay*> create(ModuleRegistration& registration) {
    scene::ComponentCodec codec;
    codec.name = "fixture.Counter";
    codec.contains = [](const scene::World& world, entt::entity entity) {
        return world.registry().all_of<Counter>(entity);
    };
    codec.serialize = [](const scene::World& world, entt::entity entity) -> Result<scene::Json> {
        const auto& value = world.registry().get<Counter>(entity);
        return scene::Json{{"value", value.value}, {"running", value.running}};
    };
    codec.deserialize = [](scene::World& world, entt::entity entity, const scene::Json& data,
                           scene::DeserializeContext&) -> Result<void> {
        auto fields = scene::requireFields(data, {"value", "running"});
        if (!fields)
            return fields;
        auto value = scene::readUnsigned(data, "value");
        auto running = scene::readBoolean(data, "running");
        if (!value)
            return tl::unexpected(value.error());
        if (!running)
            return tl::unexpected(running.error());
        auto& state = world.registry().emplace<Counter>(entity);
        state.value = *value;
        state.running = *running;
        return {};
    };
#if SOMNIUM_FIXTURE_VARIANT == 3 || SOMNIUM_FIXTURE_VARIANT == 4
    codec.deserialize = [](scene::World&, entt::entity, const scene::Json&,
                           scene::DeserializeContext& context) -> Result<void> {
#if SOMNIUM_FIXTURE_VARIANT == 4
        auto missing = context.requestModel("missing-module-proof.glb");
        if (!missing)
            return tl::unexpected(missing.error());
#else
        (void)context;
#endif
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Fixture codec rejected"});
    };
#endif
    auto added = registration.codecs.add(std::move(codec));
    if (!added)
        return tl::unexpected(added.error());
    registration.storages.push_back(
        {"fixture.Counter", entt::type_hash<Counter>::value(), sizeof(Counter), alignof(Counter)});
    registration.detach = [](scene::World& world) { world.registry().ctx().erase<Audit>(); };
    return new Game;
}
void destroy(Gameplay* game) {
    delete game;
}
} // namespace somnium::runtime::fixture::SOMNIUM_FIXTURE_GENERATION

#if defined(_WIN32)
#define SOMNIUM_FIXTURE_EXPORT __declspec(dllexport)
#else
#define SOMNIUM_FIXTURE_EXPORT __attribute__((visibility("default")))
#endif
extern "C" SOMNIUM_FIXTURE_EXPORT bool somniumGameQuery(std::uint32_t version, std::size_t apiSize,
                                                        const char* fingerprint,
                                                        somnium::runtime::GameModuleApi* output) {
    using namespace somnium::runtime;
    if (version != kGameModuleVersion + static_cast<std::uint32_t>(SOMNIUM_FIXTURE_VARIANT == 5) ||
        apiSize != sizeof(GameModuleApi) || !fingerprint || !output ||
        std::strcmp(fingerprint, compiledModuleAbi().c_str()) != 0)
        return false;
    *output = {fixture::SOMNIUM_FIXTURE_GENERATION::create,
               fixture::SOMNIUM_FIXTURE_GENERATION::destroy};
    return true;
}
