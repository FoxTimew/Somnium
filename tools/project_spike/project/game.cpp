// Defines a project-owned component, codec and fixed-step gameplay.
// Only the documented game-facing engine contracts cross this boundary.
#include <cstdint>
#include <somnium/runtime/game_module.hpp>
#include <utility>

namespace somnium::counter_project {
struct Counter {
    std::uint32_t value = 0;
    bool running = false;
};
using namespace somnium;
Result<entt::entity> counter(const scene::World& world) {
    auto entity = world.find("counter");
    if (!entity)
        return tl::unexpected(entity.error());
    if (!world.registry().all_of<Counter>(*entity))
        return tl::unexpected(Error{ErrorCode::InvalidState, "Counter component missing"});
    return *entity;
}
class Game final : public runtime::Gameplay {
  public:
    Result<void> start(scene::World& world, const runtime::StartContext& context) override {
        if (!context.mapping.context("Run"))
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Run context missing"});
        auto entity = world.find("counter");
        if (!entity)
            return tl::unexpected(entity.error());
        if (!world.registry().all_of<Counter>(*entity))
            world.registry().emplace<Counter>(*entity);
        world.registry().get<Counter>(*entity).running = true;
        return {};
    }
    Result<void> applicationUpdate(scene::World& world, const runtime::FixedUpdate&,
                                   runtime::GameCommands& commands) override {
        if (auto entity = counter(world); !entity)
            return tl::unexpected(entity.error());
        return commands.context({0});
    }
    Result<runtime::ServiceState> serviceState(const scene::World& world) const override {
        if (auto entity = counter(world); !entity)
            return tl::unexpected(entity.error());
        return runtime::ServiceState{false, {0}};
    }
    Result<void> afterRestart(scene::World& world, std::uint32_t reason,
                              runtime::GameCommands& commands) override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        world.registry().get<Counter>(*entity).value = reason;
        return commands.pause(false);
    }
    Result<void> fixedUpdate(scene::World& world, const runtime::FixedUpdate& update) override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        auto& value = world.registry().get<Counter>(*entity);
        if (!value.running || update.seconds <= 0)
            return tl::unexpected(Error{ErrorCode::InvalidState, "Counter is not advancing"});
        ++value.value;
        return {};
    }
    Result<void> emitInterface(const scene::World& world, ui::Context& context) const override {
        auto entity = counter(world);
        if (!entity)
            return tl::unexpected(entity.error());
        const auto value = world.registry().get<Counter>(*entity).value;
        return context.panel({0, 0, static_cast<std::int32_t>(value), 10}, {1, 0, 0, 1});
    }
    void stop(scene::World& world) override {
        if (auto entity = counter(world))
            world.registry().get<Counter>(*entity).running = false;
    }
};
} // namespace somnium::counter_project

somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration) {
    using namespace somnium;
    using counter_project::Counter;
    scene::ComponentCodec codec;
    codec.name = "project.Counter";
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
            return tl::unexpected(fields.error());
        auto value = scene::readUnsigned(data, "value");
        auto running = scene::readBoolean(data, "running");
        if (!value)
            return tl::unexpected(value.error());
        if (!running)
            return tl::unexpected(running.error());
        world.registry().emplace<Counter>(entity, *value, *running);
        return {};
    };
    auto added = registration.codecs.add(std::move(codec));
    if (!added)
        return tl::unexpected(added.error());
    registration.storages.push_back(
        {"project.Counter", entt::type_hash<Counter>::value(), sizeof(Counter), alignof(Counter)});
    return new counter_project::Game;
}
