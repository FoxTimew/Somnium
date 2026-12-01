// Replays the shipped level and controls through production game services without a window.
// Real CPU assets, emitted glyphs and sound decisions prove the entire objective and restart.
#include "allocation_probe.hpp"
#include "gameplay_fixture.hpp"
#include "play_session.hpp"
#include <somnium/game/ui_strings.hpp>
#include <somnium/platform/input_replay.hpp>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include "iteration_session.hpp"
#include "scene_editor.hpp"
#endif

namespace {
using namespace somnium;
using namespace somnium::game;
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view path) const override {
        const auto location =
            path.starts_with("fonts/noto/")
                ? std::string(SOMNIUM_FONT_PRODUCTS) + "/" + std::string(path.substr(11))
                : std::string(SOMNIUM_GAME_ASSETS) + "/" + std::string(path);
        std::ifstream stream(location, std::ios::binary);
        if (!stream)
            return tl::unexpected(Error{ErrorCode::NotFound, location});
        const std::vector<char> data{std::istreambuf_iterator<char>(stream), {}};
        const auto bytes = std::as_bytes(std::span(data));
        return core::Bytes{bytes.begin(), bytes.end()};
    }
};
struct Resources final : ui::Resources {
    const scene::World& world;
    explicit Resources(const scene::World& value) : world(value) {}
    Result<ui::FontView> font(assets::FontHandle handle, std::uint32_t scale) const override {
        auto value = world.fontData(handle);
        if (!value)
            return tl::unexpected(value.error());
        return ui::FontView{value->get().scales[scale - 1], {scale, 1}};
    }
    Result<ui::ImageView> image(assets::AssetHandle<assets::Image>) const override {
        return tl::unexpected(Error{ErrorCode::NotFound, "Playable has no interface image"});
    }
    core::UiImageId solid() const override {
        return {0, 1};
    }
};
struct Playable {
    Reader reader;
    assets::ModelLoader modelLoader;
    assets::SoundLoader soundLoader;
    assets::FontLoader fontLoader;
    assets::AssetManager<assets::Model> models{reader, modelLoader};
    assets::AssetManager<assets::Sound> sounds{reader, soundLoader};
    assets::AssetManager<assets::Font> fonts{reader, fontLoader};
    scene::AssetContext assets{models, &sounds, &fonts};
    somnium::testing::AudioRecorder audio{sounds};
    scene::CodecRegistry codecs;
    std::unique_ptr<scene::World> world;
    input::Configuration mapping;
    std::unique_ptr<input::Input> inputs;
    SandboxGame game;
    std::unique_ptr<runtime::PlaySession> play;
    core::QuadList quads;
    std::uint64_t tick = 0;
    explicit Playable(core::Extent2D extent = {1280, 720}) {
        REQUIRE(scene::registerBuiltinCodecs(codecs));
        REQUIRE(registerCodecs(codecs));
        auto loaded = scene::load(reader, "scenes/playable.json", codecs, &assets);
        INFO((loaded ? "loaded" : loaded.error().message));
        REQUIRE(loaded);
        world = std::move(*loaded);
        auto configured = input::Configuration::parse(
            game::testing::read(SOMNIUM_GAME_ASSETS "/input/playable.json"));
        REQUIRE(configured);
        mapping = std::move(*configured);
        inputs = std::make_unique<input::Input>(mapping);
        auto started = game.start(*world, {mapping, 0, &audio});
        INFO((started ? "started" : started.error().message));
        REQUIRE(started);
        play =
            std::make_unique<runtime::PlaySession>(world, game, codecs, *inputs, &assets, &audio);
        REQUIRE(play->reset(0));
        quads.extent = extent;
        quads.quads.reserve(core::kMaxUiQuads);
    }
    ~Playable() {
        game.stop(*world);
    }
    template <typename T> T& get(std::string_view id) {
        const auto entity = world->find(id);
        REQUIRE(entity);
        return world->registry().get<T>(*entity);
    }
    GameSession& session() {
        return get<GameSession>("game-session");
    }
    Result<void> emit() {
        quads.quads.clear();
        Resources resources(*world);
        ui::Context context(quads, resources);
        return game.emitInterface(*world, context);
    }
    Result<void> step(std::span<const core::InputEvent> events) {
        auto queued = inputs->enqueue(events);
        if (!queued)
            return queued;
        auto state = inputs->advance(tick);
        if (!state)
            return tl::unexpected(state.error());
        audio.tick = tick;
        audio.collecting = true;
        auto stepped = play->step({core::kFixedStepSeconds, tick, *state, &audio, quads.extent});
        audio.collecting = false;
        ++tick;
        return stepped ? emit() : stepped;
    }
    void contains(UiText text) {
        // Compare atlas source rectangles in order, independently of placement and color.
        core::QuadList expected;
        expected.extent = quads.extent;
        expected.quads.reserve(core::kMaxUiQuads);
        Resources resources(*world);
        ui::Context context(expected, resources);
        REQUIRE(context.label({0, 0, 1920, 100}, session().font, uiText(text)));
        REQUIRE_FALSE(expected.quads.empty());
        CHECK(std::search(quads.quads.begin(), quads.quads.end(), expected.quads.begin(),
                          expected.quads.end(), [](const auto& a, const auto& b) {
                              return a.image == b.image && a.source == b.source;
                          }) != quads.quads.end());
    }
    void initialEqualsCurrent() {
        REQUIRE(play->initial());
        auto current = scene::snapshot(*world, codecs);
        REQUIRE(current);
        CHECK(current->canonical == play->initial()->canonical);
        CHECK(current->temporal == play->initial()->temporal);
        CHECK(play->simulationTick() == 0);
    }
};
} // namespace

TEST_CASE("Complete playable keyboard and gamepad replays preserve objective, pause and restart") {
    for (auto extent : {core::Extent2D{1280, 720}, core::Extent2D{1920, 1080}})
        for (const auto* recording : {"playable-keyboard.json", "playable-gamepad.json"}) {
            INFO(recording);
            Playable fixture(extent);
            auto replay =
                platform::InputReplay::load(fixture.reader, std::string("replays/") + recording);
            REQUIRE(replay);
            scene::WorldSnapshot paused;
            std::uint64_t pauseTick = 0, finishedSteps = 0;
            std::size_t steadyAllocations = 0, pickupSounds = 0;
            for (std::uint64_t step = 0; step <= 1121; ++step) {
                INFO(step);
                auto events = replay->next(step);
                REQUIRE(events);
                // Snapshot/restart and first use are cold boundaries; ordinary updates and pickup
                // are hot.
                const bool measure = step >= 20 && step < 1080;
                if (measure)
                    somnium::testing::beginAllocationProbe();
                auto advanced = fixture.step(*events);
                if (measure) {
                    const auto allocations = somnium::testing::endAllocationProbe();
                    CHECK(allocations == 0);
                    steadyAllocations += allocations;
                }
                INFO((advanced ? "advanced" : advanced.error().message));
                REQUIRE(advanced);
                if (step == 0) {
                    CHECK(fixture.session().screen == Screen::Title);
                    fixture.contains(UiText::Title);
                    fixture.contains(UiText::Play);
                    fixture.contains(UiText::Quit);
                }
                if (step == 5)
                    fixture.initialEqualsCurrent();
                if (step == 205 || step == 210) {
                    CHECK(fixture.get<Door>("door-east").state == DoorState::Closed);
                    CHECK_FALSE(fixture.session().keyOwned);
                    fixture.contains(UiText::Locked);
                }
                if (step == 255)
                    CHECK(fixture.get<Transform>("character").current.position.z ==
                          doctest::Approx(-1.5F));
                if (step == 535)
                    fixture.contains(UiText::Pickup);
                if (step == 540) {
                    CHECK(fixture.session().keyOwned);
                    CHECK(fixture.get<KeyPickup>("key").collected);
                    CHECK_FALSE(fixture.world->find("key-visual"));
                    fixture.contains(UiText::HaveKey);
                }
                if (step == 551) {
                    CHECK(fixture.session().screen == Screen::Paused);
                    fixture.contains(UiText::Pause);
                    fixture.contains(UiText::Resume);
                    fixture.contains(UiText::Restart);
                    fixture.contains(UiText::BackToTitle);
                    paused = *scene::snapshot(*fixture.world, fixture.codecs);
                    pauseTick = fixture.play->simulationTick();
                }
                if (step > 551 && step < 664) {
                    const auto frozen = scene::snapshot(*fixture.world, fixture.codecs);
                    REQUIRE(frozen);
                    CHECK(frozen->canonical == paused.canonical);
                    CHECK(frozen->temporal == paused.temporal);
                    CHECK(fixture.play->simulationTick() == pauseTick);
                }
                if (step == 666)
                    CHECK(fixture.session().screen == Screen::Playing);
                if (step == 895)
                    fixture.contains(UiText::Unlock);
                if (step == 1080) {
                    CHECK(fixture.session().screen == Screen::Finished);
                    CHECK(fixture.get<Door>("door-east").state == DoorState::Open);
                    CHECK(fixture.session().keyOwned);
                    fixture.contains(UiText::Finished);
                    fixture.contains(UiText::Replay);
                    fixture.contains(UiText::Elapsed);
                    finishedSteps = fixture.session().elapsedSteps;
                    CHECK(finishedSteps == fixture.play->simulationTick());
                    CHECK(finishedSteps == 922);
                }
                if (step == 1085)
                    CHECK(fixture.session().elapsedSteps == finishedSteps);
                if (step == 1090 || step == 1105)
                    fixture.initialEqualsCurrent();
                if (step == 1101 || step == 1116) {
                    CHECK(fixture.session().screen == Screen::Title);
                    CHECK_FALSE(fixture.session().keyOwned);
                    CHECK(fixture.world->find("key-visual"));
                    fixture.contains(UiText::Play);
                }
            }
            CHECK(fixture.play->quits());
            CHECK(steadyAllocations == 0);
            bool refusal = false, pausedNavigation = false;
            for (const auto& event : fixture.audio.events) {
                if (event.tick == 210) {
                    refusal = event.ordinal == 2 && event.usage == core::AudioUsage::Interface;
                    CHECK_FALSE(event.spatial);
                }
                if (event.tick == 540 && std::string_view(event.emitter.data()) == "key") {
                    ++pickupSounds;
                    CHECK(event.usage == core::AudioUsage::Gameplay);
                    CHECK(event.spatial);
                }
                if (event.tick >= 545 && event.tick < 665) {
                    CHECK(event.usage == core::AudioUsage::Interface);
                    pausedNavigation |= event.ordinal == 0;
                }
            }
            CHECK(refusal);
            CHECK(pausedNavigation);
            CHECK(pickupSounds == 1);
        }
}

TEST_CASE(
    "Playable codecs restore references and reject malformed objective data transactionally") {
    Playable fixture;
    const auto saved = scene::snapshot(*fixture.world, fixture.codecs);
    REQUIRE(saved);
    auto restored = scene::restore(*saved, fixture.codecs, &fixture.assets);
    REQUIRE(restored);
    CHECK(scene::snapshot(**restored, fixture.codecs)->canonical == saved->canonical);
    CHECK((*restored)->registry().get<ExitTrigger>(*(*restored)->find("exit")).door ==
          *(*restored)->find("door-east"));
    CHECK((*restored)->registry().get<KeyPickup>(*(*restored)->find("key")).visual ==
          *(*restored)->find("key-visual"));
    for (const auto* failure : {"reference", "volume", "unknown"}) {
        auto data = scene::Json::parse(saved->canonical);
        for (auto& entity : data["entities"])
            if (entity["id"] == "key") {
                auto& key = entity["components"]["game.KeyPickup"]["data"];
                if (std::string_view(failure) == "reference")
                    key["visual"] = "missing";
                else if (std::string_view(failure) == "volume")
                    key["trigger"]["halfExtent"][0] = 0;
                else
                    key["unexpected"] = true;
            }
        CHECK_FALSE(scene::deserialize(data.dump(), fixture.codecs, &fixture.assets));
        CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == saved->canonical);
    }
}

TEST_CASE("Pause Restart restores departure; exit requires a key and an open door") {
    Playable fixture;
    auto replay = platform::InputReplay::load(fixture.reader, "replays/playable-keyboard.json");
    REQUIRE(replay);
    for (std::uint64_t step = 0; step <= 552; ++step)
        REQUIRE(fixture.step(*replay->next(step)));
    REQUIRE(fixture.session().keyOwned);
    REQUIRE(fixture.session().screen == Screen::Paused);
    for (const auto code : {core::Key::Down, core::Key::Return}) {
        core::InputEvent event;
        event.kind = core::InputEventKind::Key;
        event.key = code;
        event.down = true;
        event.step = fixture.tick;
        REQUIRE(fixture.step(std::span(&event, 1)));
        if (code == core::Key::Return)
            fixture.initialEqualsCurrent();
        event.down = false;
        event.step = fixture.tick;
        REQUIRE(fixture.step(std::span(&event, 1)));
    }
    auto pose = fixture.get<Transform>("character").current;
    pose.position = {5, 0, -6.5F};
    REQUIRE(fixture.world->teleport(*fixture.world->find("character"), pose));
    REQUIRE(fixture.step({}));
    CHECK(fixture.session().screen == Screen::Playing);
    const auto visual = fixture.get<KeyPickup>("key").visual;
    REQUIRE(fixture.world->destroy(visual));
    fixture.get<KeyPickup>("key").visual = entt::null;
    fixture.get<KeyPickup>("key").collected = true;
    fixture.session().keyOwned = true;
    REQUIRE(fixture.step({}));
    CHECK(fixture.session().screen == Screen::Playing);
    fixture.get<Door>("door-east").state = DoorState::Open;
    fixture.get<Door>("door-east").progress = 1;
    REQUIRE(fixture.step({}));
    CHECK(fixture.session().screen == Screen::Finished);
}

#if defined(SOMNIUM_ENABLE_ITERATION)
TEST_CASE("Playable session edits and references survive editor Play Stop and undo restore") {
    Playable fixture;
    fixture.game.stop(*fixture.world);
    auto data = fixture.codecs.find("game.GameSession")
                    ->serialize(*fixture.world, *fixture.world->find("game-session"));
    REQUIRE(data);
    (*data)["screen"] = "paused";
    (*data)["elapsedSteps"] = 123;
    (*data)["navigationSound"]["gain"] = .25;
    auto edited = runtime::editWorld(
        *fixture.world, fixture.codecs,
        {{"op", "set"}, {"id", "game-session"}, {"component", "game.GameSession"}, {"data", *data}},
        &fixture.assets);
    REQUIRE(edited);
    const auto before = edited->before;
    fixture.world = std::move(edited->world);
    const auto saved = scene::snapshot(*fixture.world, fixture.codecs);
    REQUIRE(saved);
    auto fromDisk = scene::deserialize(saved->canonical, fixture.codecs, &fixture.assets);
    REQUIRE(fromDisk);
    const auto canonical = scene::serialize(**fromDisk, fixture.codecs);
    REQUIRE(canonical);
    CHECK(*canonical == saved->canonical);
    runtime::IterationSession modes(fixture.world, fixture.game, fixture.codecs, fixture.mapping,
                                    &fixture.assets, &fixture.audio);
    REQUIRE(modes.play(0));
    fixture.session().elapsedSteps = 999;
    fixture.session().screen = Screen::Finished;
    REQUIRE(modes.stop());
    CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == saved->canonical);
    auto undone = scene::restore(before, fixture.codecs, &fixture.assets);
    REQUIRE(undone);
    CHECK((*undone)->registry().get<GameSession>(*(*undone)->find("game-session")).screen ==
          Screen::Title);
}
#endif
