// Exercises a project through Gameplay and codecs, without knowing its components.
// This CPU host proves consumption and ABI; it is not the future editor/player.
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <somnium/runtime/game_module.hpp>
#include <string_view>
#include <utility>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include <somnium/runtime/reloadable_game.hpp>
#else
somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration);
#endif

namespace {
using namespace somnium;
template <class T> T checked(Result<T> result) {
    if (!result) {
        std::cerr << result.error().message << '\n';
        std::exit(1);
    }
    return std::move(*result);
}
void checked(Result<void> result) {
    if (!result) {
        std::cerr << result.error().message << '\n';
        std::exit(1);
    }
}
void require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
class SolidResources final : public ui::Resources {
    Result<ui::FontView> font(assets::FontHandle, std::uint32_t) const override {
        return tl::unexpected(Error{ErrorCode::NotFound, "CPU spike contains no font"});
    }
    Result<ui::ImageView> image(assets::AssetHandle<assets::Image>) const override {
        return tl::unexpected(Error{ErrorCode::NotFound, "CPU spike contains no image"});
    }
    core::UiImageId solid() const override {
        return {0, 1};
    }
};
} // namespace
int main(int argc, char** argv) {
    using namespace somnium;
#if defined(SOMNIUM_ENABLE_ITERATION)
    require(argc == 2, "Expected module publication root");
    auto game = checked(runtime::ReloadableGame::create({argv[1], "game.json"}));
    const auto& codecs = game->codecs();
#else
    runtime::ModuleRegistration registration;
    require(argc == 1, "Shipping spike takes no arguments");
    static_cast<void>(argv);
    checked(scene::registerBuiltinCodecs(registration.codecs));
    std::unique_ptr<runtime::Gameplay> game(checked(createProject(registration)));
    const auto& codecs = registration.codecs;
#endif
    auto world = std::make_unique<scene::World>();
    checked(world->create("counter"));
    auto mapping = checked(input::Configuration::parse(R"({"version":2,"actions":[],"axes":[],
      "contexts":[{"name":"Run","actions":[],"axes":[]}]})"));
    input::Input input(mapping);
    checked(game->start(*world, {mapping}));
    for (std::uint64_t tick = 0; tick != 60; ++tick) {
        auto state = checked(input.advance(tick));
        runtime::FixedUpdate update{core::kFixedStepSeconds, tick, state};
        runtime::GameCommands commands;
        checked(game->applicationUpdate(*world, update, commands));
        checked(commands.validate(mapping, checked(game->serviceState(*world))));
        world->beginStep();
        checked(game->fixedUpdate(*world, update));
        checked(world->propagate());
    }
    const auto* codec = codecs.find("project.Counter");
    require(codec != nullptr, "Project codec not registered");
    auto component = checked(codec->serialize(*world, checked(world->find("counter"))));
    require(checked(scene::readUnsigned(component, "value")) == 60, "60 fixed steps failed");
    const auto saved = checked(scene::snapshot(*world, codecs));
    world = checked(scene::restore(saved, codecs));
    require(checked(scene::snapshot(*world, codecs)).canonical == saved.canonical,
            "Project codec snapshot round trip failed");
    auto state = checked(input.advance(60));
    checked(game->fixedUpdate(*world, {core::kFixedStepSeconds, 60, state}));
    core::QuadList output{{core::kUiReferenceWidth, core::kUiReferenceHeight}, {}};
    output.quads.reserve(1);
    SolidResources resources;
    ui::Context context(output, resources);
    checked(game->emitInterface(*world, context));
    require(output.quads.size() == 1 && output.quads[0].destination.width == 61,
            "Game interface did not reflect the restored component");
    runtime::GameCommands commands;
    checked(game->afterRestart(*world, 7, commands));
    checked(commands.validate(mapping, checked(game->serviceState(*world))));
    game->stop(*world);
    component = checked(codec->serialize(*world, checked(world->find("counter"))));
    require(checked(scene::readUnsigned(component, "value")) == 7 &&
                !checked(scene::readBoolean(component, "running")),
            "Restart/stop contract failed");
    std::cout << scene::Json{{"fixed_steps", 60},
                             {"restored_quad_width", 61},
                             {"final_component", component},
                             {"snapshot_roundtrip", true}}
                     .dump()
              << '\n';
    // World and game codecs are destroyed while the generation is still loaded.
    world.reset();
}
