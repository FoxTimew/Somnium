// Proves module transactions with an engine-owned consumer and synthetic CPU assets.
// Storage identities, callbacks, snapshots and leases must survive success and rollback.
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <somnium/core/sha256.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/runtime/reloadable_game.hpp>
#include <somnium/scene/animation.hpp>

namespace {
using namespace somnium;
void check(bool value, const char* message) {
    if (!value) {
        std::cerr << "Module fixture: " << message << '\n';
        std::exit(1);
    }
}
template <typename T> T must(Result<T> value) {
    if (!value) {
        std::cerr << "Module fixture: " << value.error().message << '\n';
        std::exit(1);
    }
    return std::move(*value);
}
void must(Result<void> value) {
    if (!value) {
        std::cerr << "Module fixture: " << value.error().message << '\n';
        std::exit(1);
    }
}
struct ModelLoader final : assets::Loader<assets::Model> {
    mutable unsigned loads = 0;
    Result<assets::Model> load(const core::ByteReader&, std::string_view path) const override {
        ++loads;
        if (path != "fixture.glb")
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing fixture asset"});
        assets::Model model;
        model.topology.resize(1);
        model.skins.push_back({{0}, {glm::mat4(1)}});
        model.clips = {{"first", 2, {}}, {"second", 1, {}}};
        return model;
    }
};
void equal(const scene::WorldSnapshot& before, const scene::World& world,
           const runtime::ReloadableGame& game) {
    const auto after = must(scene::snapshot(world, game.codecs()));
    check(before.canonical == after.canonical, "canonical state changed across exchange");
    check(before.temporal == after.temporal, "temporal state changed across exchange");
}
} // namespace
int main(int argc, char** argv) {
    using namespace somnium;
    if (argc != 4) {
        std::cerr << "Usage: module-fixture <module-root> <fixture-root> <report.json>\n";
        return 2;
    }
    auto game = must(runtime::ReloadableGame::create({argv[1]}));
    auto reader = must(platform::FileReader::create(argv[2]));
    ModelLoader loader;
    assets::AssetManager<assets::Model> models(reader, loader);
    scene::AssetContext assets{models};
    auto world = must(scene::load(reader, "scene.json", game->codecs(), &assets));
    auto mapping = must(input::Configuration::load(reader, "input.json"));
    const auto entity = must(world->find("counter"));
    const auto model = must(world->requestModel("fixture.glb"));
    world->registry().emplace<MeshRenderer>(entity, model);
    world->registry().emplace<AnimationPlayer>(entity);
    must(game->start(*world, {mapping, 0}));
    check(game->storages().size() == 1, "fixture storage was not registered");
    const auto originalType = game->storages().front();
    const auto initial = must(scene::snapshot(*world, game->codecs()));
    auto restartInitial = initial;
    std::uint64_t tick = 0;
    auto step = [&] {
        world->beginStep();
        must(game->fixedUpdate(*world, {core::kFixedStepSeconds, tick, {tick, {}, {}, {}}}));
        must(scene::advanceAnimations(*world, core::kFixedStepSeconds));
        must(world->propagate());
        ++tick;
    };
    auto value = [&] {
        const auto* codec = game->codecs().find("fixture.Counter");
        check(codec != nullptr, "counter codec disappeared");
        return must(scene::readUnsigned(
            must(codec->serialize(*world, must(world->find("counter")))), "value"));
    };
    for (unsigned index = 0; index != 10; ++index)
        step();
    auto& animation = world->registry().get<AnimationPlayer>(must(world->find("counter")));
    world->beginStep();
    must(scene::transitionAnimation(animation, 1, .2));
    must(scene::advanceAnimation(animation, .1));
    check(animation.fade == .1 && animation.previousFade == 0, "partial fade not prepared");
    const auto before = must(scene::snapshot(*world, game->codecs()));
    const scene::WorldSnapshot* preserved[] = {&initial, &before};
    must(game->replace(world, {mapping, tick}, true, &assets, preserved, "v2.json",
                       &restartInitial));
    equal(before, *world, *game);
    const auto changedType = game->storages().front();
    check(originalType.id != changedType.id && originalType.size != changedType.size,
          "generation must change storage identity and layout");
    equal(initial, *must(scene::restore(restartInitial, game->codecs(), &assets)), *game);
    check(restartInitial.canonical != before.canonical, "initial snapshot was recaptured");
    check(loader.loads == 1 && bool(models.get(model)), "live model lease was replaced");
    auto previous = value();
    step();
    check(value() == previous + 2, "new generation behavior was not applied");
    scene::Json failures = scene::Json::array();
    auto reject = [&](std::string_view publication, ErrorCode code) {
        const auto state = must(scene::snapshot(*world, game->codecs()));
        const auto keptInitial = restartInitial;
        auto result = game->replace(world, {mapping, tick}, true, &assets, preserved, publication,
                                    &restartInitial);
        if (result || result.error().code != code)
            std::cerr << publication << ": "
                      << (result ? "unexpected success" : result.error().message) << '\n'
                      << state.canonical << '\n'
                      << state.temporal << '\n';
        check(!result && result.error().code == code, "unexpected candidate failure category");
        check(game->usable(), "old gameplay was not resumed");
        equal(state, *world, *game);
        check(restartInitial.canonical == keptInitial.canonical &&
                  restartInitial.temporal == keptInitial.temporal,
              "rejected candidate changed the initial snapshot");
        failures.push_back({{"publication", publication}, {"diagnostic", result.error().message}});
        previous = value();
        step();
        check(value() == previous + 2, "rollback did not restore executable callbacks");
    };
    reject("bad_abi.json", ErrorCode::RestartRequired);
    reject("missing.json", ErrorCode::NotFound);
    reject("missing_symbol.json", ErrorCode::Io);
    reject("bad_start.json", ErrorCode::InvalidState);
    reject("bad_codec.json", ErrorCode::InvalidArgument);
    reject("bad_asset.json", ErrorCode::NotFound);
    const std::string invalidBytes = "This is not a shared library.\n";
    const std::filesystem::path moduleRoot(argv[1]);
    {
        std::ofstream file(moduleRoot / "invalid.bin", std::ios::binary);
        file << invalidBytes;
        check(bool(file), "cannot write malformed library fixture");
    }
    {
        std::ofstream file(moduleRoot / "invalid.json");
        file << scene::Json{{"version", 1},
                            {"binary",
                             {{"path", "invalid.bin"},
                              {"sha256", core::sha256(std::as_bytes(std::span(invalidBytes)))}}}}
                    .dump();
        check(bool(file), "cannot publish malformed library fixture");
    }
    reject("invalid.json", ErrorCode::Io);
    const auto loadsAfterFailure = loader.loads;
    for (unsigned cycle = 0; cycle != 8; ++cycle) {
        const auto state = must(scene::snapshot(*world, game->codecs()));
        must(game->replace(world, {mapping, tick}, true, &assets, preserved, "v2.json"));
        equal(state, *world, *game);
        step();
    }
    check(loader.loads == loadsAfterFailure, "repeated exchanges reloaded a live model");
    game->stop(*world);
    const auto editing = must(scene::snapshot(*world, game->codecs()));
    must(game->replace(world, {mapping, tick}, false, &assets, preserved, "v2.json"));
    equal(editing, *world, *game);
    must(game->start(*world, {mapping, tick}));
    while (game->imageCount() < 64)
        reject("missing_symbol.json", ErrorCode::Io);
    reject("v2.json", ErrorCode::RestartRequired);
    game->stop(*world);
    world.reset();
    check(!models.state(model), "scene model request leaked after unload");
    scene::Json report{{"status", "validated"},
                       {"ticks", tick},
                       {"v1_type", originalType.id},
                       {"v2_type", changedType.id},
                       {"v1_size", originalType.size},
                       {"v2_size", changedType.size},
                       {"retained_images", game->imageCount()},
                       {"groups_contexts_signals", "validated"},
                       {"animation_fade_preserved", true},
                       {"asset_requests_balanced", true},
                       {"rejections", failures}};
    std::ofstream output(argv[3], std::ios::binary);
    output << report.dump(2) << '\n';
    output.close();
    check(bool(output), "cannot write module fixture report");
    std::cout << "ENGINE_MODULE_TRANSACTIONS_VALIDATED\n";
}
