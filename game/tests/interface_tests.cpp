// Drives the real game title with CPU input and baked font products, without a device/window.
// Persistence proofs keep click/repeat state and asset ownership across World reconstruction.
#include "gameplay_fixture.hpp"
#include "play_session.hpp"
#include <algorithm>
#include <limits>
#include <somnium/game/ui_strings.hpp>

namespace {
using namespace somnium;
using namespace somnium::game;
struct FontReader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view path) const override {
        if (!path.starts_with("fonts/noto/"))
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing interface font fixture"});
        std::ifstream input(std::string(SOMNIUM_FONT_PRODUCTS) + "/" + std::string(path.substr(11)),
                            std::ios::binary);
        if (!input)
            return tl::unexpected(Error{ErrorCode::Io, "Cannot read interface font fixture"});
        const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
        const auto bytes = std::as_bytes(std::span(data));
        return core::Bytes{bytes.begin(), bytes.end()};
    }
};
struct Resources final : ui::Resources {
    assets::FontHandle handle;
    const assets::Font& value;
    Resources(assets::FontHandle id, const assets::Font& font) : handle(id), value(font) {}
    Result<ui::FontView> font(assets::FontHandle id, std::uint32_t scale) const override {
        if (id != handle || scale < 1 || scale > 4)
            return tl::unexpected(Error{ErrorCode::InvalidHandle, "Invalid CPU font binding"});
        return ui::FontView{value.scales[scale - 1], {scale, 1}};
    }
    Result<ui::ImageView> image(assets::AssetHandle<assets::Image>) const override {
        return tl::unexpected(Error{ErrorCode::InvalidHandle, "Title has no image asset"});
    }
    core::UiImageId solid() const override {
        return {0, 1};
    }
};
struct Fixture {
    FontReader reader;
    assets::FontLoader loader;
    assets::AssetManager<assets::Font> fonts{reader, loader};
    game::testing::Fixture gameplay{true};
    std::unique_ptr<input::Input> inputs;
    std::unique_ptr<runtime::PlaySession> play;
    Fixture() {
        gameplay.game.stop(*gameplay.world);
        gameplay.assets.fonts = &fonts;
        auto font = gameplay.world->requestFont("fonts/noto/font.json");
        auto entity = gameplay.world->create("session");
        REQUIRE(font);
        REQUIRE(entity);
        gameplay.world->registry().emplace<GameSession>(*entity, *font);
        auto mapping = input::Configuration::parse(game::testing::read(SOMNIUM_TITLE_MAPPING));
        REQUIRE(mapping);
        gameplay.mapping = std::move(*mapping);
        inputs = std::make_unique<input::Input>(gameplay.mapping);
        REQUIRE(gameplay.game.start(*gameplay.world, {gameplay.mapping, 0, &gameplay.audio}));
        play =
            std::make_unique<runtime::PlaySession>(gameplay.world, gameplay.game, gameplay.codecs,
                                                   *inputs, &gameplay.assets, &gameplay.audio);
        REQUIRE(play->reset(0));
    }
    GameSession& session() {
        return gameplay.get<GameSession>("session");
    }
    void step(std::initializer_list<core::InputEvent> events = {},
              core::Extent2D extent = {960, 540}) {
        std::vector<core::InputEvent> queued(events);
        for (auto& event : queued)
            event.step = gameplay.tick;
        REQUIRE(inputs->enqueue(queued));
        auto state = inputs->advance(gameplay.tick);
        REQUIRE(state);
        REQUIRE(
            play->step({core::kFixedStepSeconds, gameplay.tick, *state, &gameplay.audio, extent}));
        REQUIRE(gameplay.world->propagate());
        ++gameplay.tick;
    }
    core::QuadList emit(core::Extent2D extent = {960, 540}) {
        const auto font = gameplay.world->fontData(session().font);
        REQUIRE(font);
        Resources resources(session().font, font->get());
        core::QuadList list;
        list.extent = extent;
        list.quads.reserve(core::kMaxUiQuads);
        ui::Context context(list, resources);
        REQUIRE(gameplay.game.emitInterface(*gameplay.world, context));
        return list;
    }
};
core::InputEvent key(core::Key code, bool down = true) {
    core::InputEvent event;
    event.kind = core::InputEventKind::Key;
    event.key = code;
    event.down = down;
    return event;
}
core::InputEvent pointer(float x, float y, core::Extent2D extent = {960, 540}) {
    core::InputEvent event;
    event.kind = core::InputEventKind::PointerPosition;
    event.pointer = {x, y, extent, true};
    return event;
}
core::InputEvent click(bool down) {
    core::InputEvent event;
    event.kind = core::InputEventKind::MouseButton;
    event.mouseButton = core::MouseButton::Left;
    event.down = down;
    return event;
}
} // namespace
TEST_CASE("Every authored game UI string belongs to the declared charset") {
    const auto charset = scene::Json::parse(game::testing::read(SOMNIUM_GAME_CHARSET));
    const auto declared = charset.at("codepoints").get<std::vector<std::uint32_t>>();
    Fixture fixture;
    const auto font = fixture.gameplay.world->fontData(fixture.session().font);
    REQUIRE(font);
    for (auto text : kUiStrings) {
        INFO(text);
        CHECK(font->get().validateText(text));
        while (!text.empty()) {
            const auto code = assets::nextFontCodepoint(text);
            REQUIRE(code);
            CHECK(std::ranges::find(declared, *code) != declared.end());
        }
    }
}
TEST_CASE("Title uses native font scale and real-extent anchors without mutating World") {
    Fixture fixture;
    const auto before = scene::serialize(*fixture.gameplay.world, fixture.gameplay.codecs);
    REQUIRE(before);
    for (auto extent :
         {core::Extent2D{960, 540}, core::Extent2D{1280, 720}, core::Extent2D{1920, 1080}}) {
        const auto list = fixture.emit(extent);
        REQUIRE(list.quads.size() > 25);
        CHECK(
            (list.quads.front().destination == core::PixelRect{0, 0, static_cast<int>(extent.width),
                                                               static_cast<int>(extent.height)}));
        const auto scale = ui::Layout(extent).scale();
        for (const auto& quad : list.quads)
            if (quad.image.index != 0) {
                CHECK(quad.image.index == scale);
                CHECK(quad.destination.width == quad.source.width);
                CHECK(quad.destination.height == quad.source.height);
            }
        const auto after = scene::serialize(*fixture.gameplay.world, fixture.gameplay.codecs);
        REQUIRE(after);
        CHECK(*after == *before);
    }
}
TEST_CASE("Title confirmation consumes its step and game movement starts on the next step") {
    Fixture fixture;
    const auto original = fixture.gameplay.position();
    fixture.step({key(core::Key::W), key(core::Key::Return)});
    CHECK(fixture.session().screen == Screen::Playing);
    CHECK(fixture.gameplay.position() == original);
    CHECK(fixture.emit().quads.size() > 25);
    fixture.step();
    CHECK(glm::length(fixture.gameplay.position() - original) ==
          doctest::Approx(.05).epsilon(.0001));
}
TEST_CASE("Paused application steps freeze complete animation history without completing a fade") {
    Fixture fixture;
    fixture.step({key(core::Key::Return)});
    fixture.step({key(core::Key::Return, false)});
    auto& animation = fixture.gameplay.get<AnimationPlayer>("character-visual");
    animation.targetClip = fixture.gameplay.clip("walk");
    animation.targetTime = .3;
    animation.fade = animation.fadeDuration = .2;
    fixture.session().screen = Screen::Title;
    fixture.step();
    REQUIRE(fixture.play->paused());
    CHECK(animation.targetClip == fixture.gameplay.clip("walk"));
    CHECK(animation.previousTargetTime == .3);
    CHECK(animation.previousFade == .2);
    const auto frozen = *scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs);
    const auto tick = fixture.play->simulationTick();
    for (unsigned index = 0; index < 120; ++index)
        fixture.step();
    const auto after = *scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs);
    CHECK(after.canonical == frozen.canonical);
    CHECK(after.temporal == frozen.temporal);
    CHECK(fixture.play->simulationTick() == tick);
    fixture.session().screen = Screen::Playing;
    fixture.step();
    CHECK(fixture.play->simulationTick() == tick + 1);
    CHECK(animation.clip == fixture.gameplay.clip("walk"));
    CHECK(animation.targetClip == fixture.gameplay.clip("idle"));
}
TEST_CASE("Title click survives a snapshot at a non-reference extent") {
    Fixture fixture;
    fixture.step({pointer(640, 440, {1280, 720}), click(true)}, {1280, 720});
    REQUIRE(fixture.session().controls.armed == 1);
    auto saved = scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs);
    REQUIRE(saved);
    const auto handle = fixture.session().font;
    fixture.gameplay.game.stop(*fixture.gameplay.world);
    auto restored = scene::restore(*saved, fixture.gameplay.codecs, &fixture.gameplay.assets);
    REQUIRE(restored);
    fixture.gameplay.world = std::move(*restored);
    REQUIRE(fixture.gameplay.game.start(
        *fixture.gameplay.world,
        {fixture.gameplay.mapping, fixture.play->simulationTick(), &fixture.gameplay.audio}));
    CHECK(fixture.session().font == handle);
    CHECK(fixture.session().controls.armed == 1);
    CHECK(scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs)->canonical ==
          saved->canonical);
    fixture.step({click(false)}, {1280, 720});
    CHECK(fixture.session().screen == Screen::Playing);
}
TEST_CASE("Title focus loss cancels a held click and gamepad confirmation uses ordered edges") {
    Fixture fixture;
    fixture.step({pointer(480, 350), click(true)});
    REQUIRE(fixture.session().controls.armed == 1);
    core::InputEvent focus;
    focus.kind = core::InputEventKind::FocusLost;
    fixture.step({focus, click(false)});
    CHECK(fixture.session().screen == Screen::Title);
    CHECK(fixture.session().controls.armed == 0);
    core::InputEvent added;
    added.kind = core::InputEventKind::GamepadConnected;
    added.device = 1;
    auto button = added;
    button.kind = core::InputEventKind::GamepadButton;
    button.gamepadButton = core::GamepadButton::South;
    button.down = true;
    fixture.step({added, button});
    CHECK(fixture.session().screen == Screen::Playing);
}
TEST_CASE("Session codecs preserve full-width cancellation and repetition; failed font is "
          "transactional") {
    Fixture fixture;
    auto& controls = fixture.session().controls;
    controls = {1, 1, std::numeric_limits<std::uint64_t>::max(), -1, 17};
    const auto handle = fixture.session().font;
    auto saved = scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs);
    REQUIRE(saved);
    auto restored = scene::restore(*saved, fixture.gameplay.codecs, &fixture.gameplay.assets);
    REQUIRE(restored);
    auto again = scene::snapshot(**restored, fixture.gameplay.codecs);
    REQUIRE(again);
    CHECK(again->canonical == saved->canonical);
    CHECK(again->temporal == saved->temporal);
    auto corrupt = *saved;
    auto data = scene::Json::parse(corrupt.canonical);
    for (auto& entity : data["entities"])
        if (entity["id"] == "session")
            entity["components"]["game.GameSession"]["data"]["font"] = "missing-font.json";
    corrupt.canonical = data.dump();
    CHECK_FALSE(scene::restore(corrupt, fixture.gameplay.codecs, &fixture.gameplay.assets));
    CHECK(fixture.fonts.get(handle));
    CHECK(scene::snapshot(*fixture.gameplay.world, fixture.gameplay.codecs)->canonical ==
          saved->canonical);
    restored->reset();
    fixture.gameplay.game.stop(*fixture.gameplay.world);
    fixture.gameplay.world = std::make_unique<scene::World>(&fixture.gameplay.assets);
    CHECK_FALSE(fixture.fonts.state(handle));
}
