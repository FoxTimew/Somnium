// Exercises actual game generations, assets and neutral replay without a window or GPU.
// The host imports only runtime; layout and behavior assertions use codecs and descriptors.
#include "audio_recorder.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <somnium/core/profile.hpp>
#include <somnium/core/sha256.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/input_replay.hpp>
#include <somnium/runtime/reloadable_game.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/audio.hpp>
#include <thread>

namespace {
using namespace somnium;
void check(bool value, const char* message) {
    if (!value) {
        std::fprintf(stderr, "Module proof failed: %s\n", message);
        std::exit(1);
    }
}
template <typename Type> Type must(Result<Type> value) {
    if (!value) {
        std::fprintf(stderr, "Module proof failed: %s\n", value.error().message.c_str());
        std::exit(1);
    }
    return std::move(*value);
}
void must(Result<void> value) {
    if (!value) {
        std::fprintf(stderr, "Module proof failed: %s\n", value.error().message.c_str());
        std::exit(1);
    }
}
struct CountingLoader final : assets::Loader<assets::Model> {
    mutable std::size_t loads = 0;
    assets::ModelLoader loader;
    Result<assets::Model> load(const core::ByteReader& reader,
                               std::string_view path) const override {
        ++loads;
        return loader.load(reader, path);
    }
};
runtime::ModuleStorage character(const runtime::ReloadableGame& game) {
    for (const auto& storage : game.storages())
        if (storage.codec == "game.Character")
            return storage;
    check(false, "Character storage was not declared");
    std::exit(1);
}
void equal(const scene::WorldSnapshot& before, const scene::World& world,
           const runtime::ReloadableGame& game) {
    auto after = must(scene::snapshot(world, game.codecs()));
    check(before.canonical == after.canonical, "canonical state changed across exchange");
    check(before.temporal == after.temporal, "interpolation history changed across exchange");
}
glm::vec3 position(const scene::World& world) {
    return world.registry().get<Transform>(must(world.find("character"))).current.position;
}
float doorProgress(const scene::World& world, const runtime::ReloadableGame& game) {
    const auto* codec = game.codecs().find("game.Door");
    check(codec != nullptr, "Door codec disappeared");
    float progress = 0;
    for (auto entity : world.traverse())
        if (codec->contains(world, entity)) {
            auto data = must(codec->serialize(world, entity));
            progress = std::max(progress, must(scene::readNumber(data, "progress")));
        }
    return progress;
}
} // namespace
int main(int argc, char** argv) {
    using namespace somnium;
    if (argc < 4 || argc > 5) {
        std::fputs("Usage: module-proof <module-root> <asset-root> <report.json> [--tracy]\n",
                   stderr);
        return 2;
    }
    bool tracy = false;
    if (argc == 5) {
        check(std::string_view(argv[4]) == "--tracy", "unknown argument");
#if defined(SOMNIUM_ENABLE_PROFILING)
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!tracy::GetProfiler().IsConnected() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        check(tracy::GetProfiler().IsConnected(), "Tracy collector did not connect");
        tracy = true;
#else
        check(false, "Tracy proof requires iteration-profiling");
#endif
    }
    auto game = must(runtime::ReloadableGame::create({argv[1]}));
    const std::array<std::string_view, 2> roots{SOMNIUM_BUILT_ASSETS, argv[2]};
    auto reader = must(platform::FileReader::createOrdered(roots));
    CountingLoader loader;
    assets::AssetManager<assets::Model> models(reader, loader);
    assets::SoundLoader soundLoader;
    assets::AssetManager<assets::Sound> sounds(reader, soundLoader);
    assets::FontLoader fontLoader;
    assets::AssetManager<assets::Font> fonts(reader, fontLoader);
    testing::AudioRecorder audio(sounds);
    scene::AssetContext assets{models, &sounds, &fonts};
    auto world = must(scene::load(reader, "scenes/courtyard.json", game->codecs(), &assets));
    input::Input inputs(must(input::Configuration::load(reader, "input/courtyard.json")));
    auto replay = must(platform::InputReplay::load(reader, "replays/courtyard.json"));
    must(game->start(*world, {inputs.configuration(), 0, &audio}));
    const auto initial = must(scene::snapshot(*world, game->codecs()));
    auto restartInitial = initial;
    std::vector<assets::AssetHandle<assets::Model>> handles;
    for (auto entity : world->traverse())
        if (const auto* mesh = world->registry().try_get<MeshRenderer>(entity))
            handles.push_back(mesh->model);
    const auto originalLoads = loader.loads;
    const auto v1 = character(*game);
    std::uint64_t tick = 0;
    auto step = [&] {
        must(inputs.enqueue(must(replay.next(tick))));
        auto state = must(inputs.advance(tick));
        world->beginStep();
        audio.tick = tick;
        audio.collecting = true;
        must(game->fixedUpdate(*world, {1. / 60., tick, state, &audio}));
        audio.collecting = false;
        must(scene::advanceAnimations(*world, 1. / 60.));
        must(scene::advanceAudio(*world, 1. / 60.));
        must(world->propagate());
        ++tick;
        SOMNIUM_PROFILE_FRAME();
    };
    while (tick < 300)
        step();
    // Exchange in the middle of a real two-clip fade, with distinct interpolation clocks.
    const auto visual = must(world->find("character-visual"));
    auto& animation = world->registry().get<AnimationPlayer>(visual);
    must(scene::advanceAnimation(animation, animation.fadeDuration));
    world->beginStep();
    const auto model = must(world->modelData(world->registry().get<MeshRenderer>(visual).model));
    const auto idle = must(assets::findClip(model.get(), "idle"));
    const auto walk = must(assets::findClip(model.get(), "walk"));
    const auto targetClip = animation.clip == idle ? walk : idle;
    must(scene::transitionAnimation(animation, targetClip, .2));
    must(scene::advanceAnimation(animation, .1));
    check(animation.targetClip == targetClip && animation.fade == .1 && animation.previousFade == 0,
          "module proof must exchange a partial animation fade");
    const auto before = must(scene::snapshot(*world, game->codecs()));
    const auto progress = doorProgress(*world, *game);
    check(progress > 0 && progress < 1, "replay must exchange a partially open door");
    const scene::WorldSnapshot* preserved[] = {&initial, &before};
    must(game->replace(world, {inputs.configuration(), tick, &audio}, true, &assets, preserved,
                       "v2.json", &restartInitial));
    equal(before, *world, *game);
    {
        auto restoredInitial = must(scene::restore(restartInitial, game->codecs(), &assets));
        equal(initial, *restoredInitial, *game);
        check(position(*restoredInitial) != position(*world),
              "module exchange recaptured current progression as the initial game");
    }
    const auto v2 = character(*game);
    std::printf("GAME_TYPES v1=%u/%zu v2=%u/%zu\n", v1.id, v1.size, v2.id, v2.size);
    check(v1.id != v2.id && v1.size != v2.size, "v2 must change type identity and layout");
    check(loader.loads == originalLoads, "kept model assets were loaded again");
    for (auto handle : handles)
        check(bool(models.get(handle)), "asset handle changed across exchange");
    while (tick < 340)
        step();
    check(doorProgress(*world, *game) == 1.F, "door progress did not continue to fully open");
    const auto start = position(*world);
    step();
    const float distance = glm::length(position(*world) - start);
    check(std::abs(distance - .1F) < .00002F, "v2 movement constant was not applied");
    scene::Json failures = scene::Json::array();
    auto reject = [&](std::string_view manifest, ErrorCode code) {
        const auto initialBefore = restartInitial;
        const auto state = must(scene::snapshot(*world, game->codecs()));
        const auto inputBefore = inputs.state();
        const auto axes = std::vector<float>(inputBefore.axes.begin(), inputBefore.axes.end());
        auto result = game->replace(world, {inputs.configuration(), tick, &audio}, true, &assets,
                                    preserved, manifest, &restartInitial);
        check(!result && result.error().code == code, "candidate failure category was unexpected");
        check(game->usable(), "old gameplay was not resumed");
        equal(state, *world, *game);
        check(restartInitial.canonical == initialBefore.canonical &&
                  restartInitial.temporal == initialBefore.temporal,
              "failed module exchange changed the initial game snapshot");
        check(inputs.state().step == inputBefore.step &&
                  std::equal(axes.begin(), axes.end(), inputs.state().axes.begin()),
              "input state changed during rejection");
        failures.push_back({{"publication", manifest}, {"diagnostic", result.error().message}});
    };
    reject("bad_abi.json", ErrorCode::RestartRequired);
    reject("missing.json", ErrorCode::NotFound);
    reject("missing_symbol.json", ErrorCode::Io);
    reject("bad_start.json", ErrorCode::InvalidState);
    reject("bad_codec.json", ErrorCode::InvalidArgument);
    // Missing source assets are reported by the platform loader as Io.
    const auto badAssetState = must(scene::snapshot(*world, game->codecs()));
    auto badAsset = game->replace(world, {inputs.configuration(), tick, &audio}, true, &assets,
                                  preserved, "bad_asset.json");
    check(!badAsset && game->usable(), "missing candidate asset did not roll back");
    equal(badAssetState, *world, *game);
    failures.push_back(
        {{"publication", "bad_asset.json"}, {"diagnostic", badAsset.error().message}});
    // A malformed binary has a valid digest, so rejection exercises the native loader.
    const std::string invalidBytes = "This is not a shared library.\n";
    const std::filesystem::path moduleRoot(argv[1]);
    {
        std::ofstream file(moduleRoot / "invalid.bin", std::ios::binary);
        file << invalidBytes;
    }
    const auto digest = core::sha256(std::as_bytes(std::span(invalidBytes)));
    {
        std::ofstream file(moduleRoot / "invalid.json");
        file << scene::Json{{"version", 1},
                            {"binary", {{"path", "invalid.bin"}, {"sha256", digest}}}}
                    .dump();
    }
    reject("invalid.json", ErrorCode::Io);
    const auto loadsAfterFailure = loader.loads;
    for (unsigned cycle = 0; cycle < 8; ++cycle) {
        const auto state = must(scene::snapshot(*world, game->codecs()));
        must(game->replace(world, {inputs.configuration(), tick, &audio}, true, &assets, preserved,
                           "v2.json"));
        equal(state, *world, *game);
        step();
    }
    check(loader.loads == loadsAfterFailure, "reload cycles reloaded live models");
    while (tick < 401)
        step();
    check(inputs.state().axis(must(inputs.configuration().axis("MoveZ"))) == 0,
          "the replay release was lost or replayed");
    game->stop(*world);
    auto editing = must(scene::snapshot(*world, game->codecs()));
    must(game->replace(world, {inputs.configuration(), tick, &audio}, false, &assets, preserved,
                       "v2.json"));
    equal(editing, *world, *game);
    // Reconstruct the title through the real module's codec, then exchange an armed click.
    // No game type crosses the host boundary; only persistent IDs and serialized fields do.
    world = must(scene::load(reader, "scenes/title.json", game->codecs(), &assets));
    input::Input titleInputs(must(input::Configuration::load(reader, "input/title.json")));
    must(game->start(*world, {titleInputs.configuration(), 0, &audio}));
    core::InputEvent pointer;
    pointer.kind = core::InputEventKind::PointerPosition;
    pointer.pointer = {480, 350, {960, 540}, true};
    core::InputEvent click;
    click.kind = core::InputEventKind::MouseButton;
    click.mouseButton = core::MouseButton::Left;
    click.down = true;
    const std::array events{pointer, click};
    must(titleInputs.enqueue(events));
    auto titleState = must(titleInputs.advance(0));
    runtime::GameCommands titleCommands;
    must(game->applicationUpdate(*world, {1. / 60., 0, titleState, &audio}, titleCommands));
    const auto sessionData = [&] {
        const auto* codec = game->codecs().find("game.GameSession");
        check(codec != nullptr, "GameSession codec disappeared");
        return must(codec->serialize(*world, must(world->find("game-session"))));
    };
    check(sessionData()["controls"]["armed"] == 1, "title click was not armed");
    check(world->requestedFonts().size() == 1, "title font request is missing");
    const auto fontHandle = world->requestedFonts().front();
    const auto titleBefore = must(scene::snapshot(*world, game->codecs()));
    const scene::WorldSnapshot* titlePreserved[] = {&titleBefore};
    must(game->replace(world, {titleInputs.configuration(), 0, &audio}, true, &assets,
                       titlePreserved, "v2.json"));
    equal(titleBefore, *world, *game);
    check(world->requestedFonts().front() == fontHandle && bool(fonts.get(fontHandle)),
          "module exchange did not retain the title font lease");
    must(titleInputs.requestContext(must(game->serviceState(*world)).context, true));
    click.down = false;
    click.step = 1;
    must(titleInputs.enqueue(std::span(&click, 1)));
    titleState = must(titleInputs.advance(1));
    titleCommands = {};
    must(game->applicationUpdate(*world, {1. / 60., 1, titleState, &audio}, titleCommands));
    check(sessionData()["screen"] == "title" && sessionData()["controls"]["armed"] == 0,
          "module projection did not neutralize the previously armed click");
    for (std::uint64_t appStep = 2; appStep <= 3; ++appStep) {
        click.step = appStep;
        click.down = appStep == 2;
        must(titleInputs.enqueue(std::span(&click, 1)));
        titleState = must(titleInputs.advance(appStep));
        titleCommands = {};
        must(game->applicationUpdate(*world, {1. / 60., appStep, titleState, &audio},
                                     titleCommands));
    }
    check(titleCommands.capturesInitial(), "title confirmation did not capture the departure");
    check(sessionData()["screen"] == "playing", "fresh click failed after module neutralization");
    game->stop(*world);
    // The real playable progress has internal references and a removed key visual.
    // Exchange it while paused, through codecs only; the host never includes game structs.
    world = must(scene::load(reader, "scenes/playable.json", game->codecs(), &assets));
    input::Input playableInputs(must(input::Configuration::load(reader, "input/playable.json")));
    must(game->start(*world, {playableInputs.configuration(), 0, &audio}));
    auto playableInitial = must(scene::snapshot(*world, game->codecs()));
    auto progressData = scene::Json::parse(playableInitial.canonical);
    for (auto& entity : progressData["entities"]) {
        if (entity["id"] == "game-session") {
            auto& data = entity["components"]["game.GameSession"]["data"];
            data["screen"] = "paused";
            data["elapsedSteps"] = 922;
            data["keyOwned"] = true;
        }
        if (entity["id"] == "key") {
            auto& data = entity["components"]["game.KeyPickup"]["data"];
            data["collected"] = true;
            data["visual"] = "";
        }
    }
    std::erase_if(progressData["entities"].get_ref<scene::Json::array_t&>(),
                  [](const auto& entity) { return entity["id"] == "key-visual"; });
    game->stop(*world);
    world = must(scene::deserialize(progressData.dump(), game->codecs(), &assets));
    must(game->start(*world, {playableInputs.configuration(), 922, &audio}));
    const auto playableBefore = must(scene::snapshot(*world, game->codecs()));
    const scene::WorldSnapshot* playablePreserved[] = {&playableBefore};
    must(game->replace(world, {playableInputs.configuration(), 922, &audio}, true, &assets,
                       playablePreserved, "v2.json", &playableInitial));
    equal(playableBefore, *world, *game);
    check(must(game->serviceState(*world)).paused, "playable pause was lost during exchange");
    game->stop(*world);
    world = must(scene::restore(editing, game->codecs(), &assets));
    check(!fonts.state(fontHandle), "title font request leaked after scene unload");
    must(game->start(*world, {inputs.configuration(), tick, &audio}));
    while (game->imageCount() < 64)
        reject("missing_symbol.json", ErrorCode::Io);
    reject("v2.json", ErrorCode::RestartRequired);
    step();
    game->stop(*world);
    const auto final = must(scene::snapshot(*world, game->codecs()));
    const auto imageCount = game->imageCount(), bytes = game->retainedBytes();
    world.reset();
    for (auto handle : handles)
        check(!models.state(handle), "scene asset request leaked after unload");
    scene::Json report{{"version", 1},
                       {"status", "validated"},
                       {"ticks", tick},
                       {"v1_character_size", v1.size},
                       {"v2_character_size", v2.size},
                       {"v1_type", v1.id},
                       {"v2_type", v2.id},
                       {"partial_door", progress},
                       {"animation_fade_preserved", true},
                       {"title_click_and_font_lease_preserved", true},
                       {"title_click_neutralized_on_module_projection", true},
                       {"initial_game_snapshot_migrated_without_progression", true},
                       {"playable_progress_and_references_preserved", true},
                       {"v2_step_distance", distance},
                       {"cycles", 8},
                       {"retained_images", imageCount},
                       {"retained_file_bytes", bytes},
                       {"asset_requests_balanced", true},
                       {"groups_contexts_signals", "validated"},
                       {"tracy_connected", tracy},
                       {"rejections", failures},
                       {"final_canonical", final.canonical}};
    std::ofstream output(argv[3], std::ios::binary);
    output << report.dump(2) << '\n';
    output.close();
    check(bool(output), "could not write module proof report");
    std::printf("MODULE_RELOAD_VALIDATED ticks=%llu images=%zu v1=%zu v2=%zu tracy=%d\n",
                static_cast<unsigned long long>(tick), imageCount, v1.size, v2.size, tracy);
    if (tracy)
        std::this_thread::sleep_for(std::chrono::seconds(1));
    return 0;
}
