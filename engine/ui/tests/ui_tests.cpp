// Exercises real native font products and deterministic UI decisions without any device.
// Analytic pixel rendering and the complete gameplay allocation probe are separate proofs.
#include <doctest/doctest.h>
#include <fstream>
#include <iterator>
#include <limits>
#include <somnium/ui/context.hpp>
#include <somnium/ui/interaction.hpp>

namespace {
using namespace somnium;
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view path) const override {
        std::ifstream input(std::string(SOMNIUM_FONT_PRODUCTS) + "/" + std::string(path),
                            std::ios::binary);
        if (!input)
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing baked font fixture"});
        const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
        const auto bytes = std::as_bytes(std::span(data));
        return core::Bytes(bytes.begin(), bytes.end());
    }
};
struct Resources final : ui::Resources {
    assets::Font value;
    Resources() {
        Reader reader;
        auto loaded = assets::FontLoader{}.load(reader, "font.json");
        REQUIRE(loaded);
        value = std::move(*loaded);
    }
    Result<ui::FontView> font(assets::FontHandle handle, std::uint32_t scale) const override {
        if (handle != assets::FontHandle{0, 1} || scale == 0 || scale > core::kMaxUiScale)
            return tl::unexpected(Error{ErrorCode::InvalidHandle, "Invalid font fixture handle"});
        return ui::FontView{value.scales[scale - 1], {scale, 1}};
    }
    Result<ui::ImageView> image(assets::AssetHandle<assets::Image> handle) const override {
        if (handle != assets::AssetHandle<assets::Image>{0, 1})
            return tl::unexpected(Error{ErrorCode::InvalidHandle, "Invalid image fixture handle"});
        return ui::ImageView{{5, 1}, {8, 8}};
    }
    core::UiImageId solid() const override {
        return {0, 1};
    }
};
constexpr assets::FontHandle kFont{0, 1};
constexpr auto kMapping = R"({"version":1,"actions":[
    {"name":"previous","bindings":[{"source":"key","control":"Up"},{"source":"gamepadButton","control":"Up"}]},
    {"name":"next","bindings":[{"source":"key","control":"Down"},{"source":"gamepadButton","control":"Down"}]},
    {"name":"activate","bindings":[{"source":"key","control":"Return"},{"source":"gamepadButton","control":"South"}]},
    {"name":"click","bindings":[{"source":"mouseButton","control":"Left"}]}],"axes":[]})";
input::Configuration configuration() {
    auto result = input::Configuration::parse(kMapping);
    REQUIRE(result);
    return *result;
}
constexpr ui::Controls kControls{{0}, {1}, {2}, {3}};
constexpr std::array kButtons{ui::Button{1, {10, 10, 100, 40}, 10},
                              ui::Button{2, {10, 60, 100, 40}, 20},
                              ui::Button{3, {10, 110, 100, 40}, 30}};
core::InputEvent pointer(float x, float y, core::Extent2D extent = {960, 540}) {
    return {.kind = core::InputEventKind::PointerPosition, .pointer = {x, y, extent, true}};
}
core::InputEvent click(bool down) {
    return {.kind = core::InputEventKind::MouseButton,
            .mouseButton = core::MouseButton::Left,
            .down = down};
}
} // namespace

TEST_CASE("Integer layout uses actual extents and explicit bounded stacks") {
    for (const auto& [extent, scale] : std::array{
             std::pair{core::Extent2D{960, 540}, 1U}, std::pair{core::Extent2D{1280, 720}, 1U},
             std::pair{core::Extent2D{1920, 1080}, 2U}, std::pair{core::Extent2D{2880, 1620}, 3U},
             std::pair{core::Extent2D{3840, 2160}, 4U},
             std::pair{core::Extent2D{7680, 4320}, 4U}}) {
        ui::Layout layout(extent);
        CHECK(layout.scale() == scale);
        auto corner = layout.place(ui::Anchor::BottomRight, {12, 16, 120, 80});
        REQUIRE(corner);
        CHECK(corner->x == static_cast<int>(extent.width - 132 * scale));
        CHECK(corner->y == static_cast<int>(extent.height - 96 * scale));
        auto center = layout.place(ui::Anchor::Center, {0, 0, 120, 80});
        REQUIRE(center);
        CHECK(center->x == static_cast<int>((extent.width - 120 * scale) / 2));
        auto second = layout.stack(*corner, {100, 20}, 1, 4);
        REQUIRE(second);
        CHECK(second->y == corner->y + static_cast<int>(24 * scale));
        CHECK_FALSE(layout.stack(*corner, {100, 40}, 2, 4));
    }
    CHECK(ui::contains({10, 20, 30, 40}, 10, 20));
    CHECK_FALSE(ui::contains({10, 20, 30, 40}, 40, 20));
    CHECK_FALSE(ui::contains({10, 20, 30, 40}, 10, 60));
    CHECK_FALSE(ui::contains({0, 0, 0, 40}, 0, 0));
    CHECK_FALSE(ui::Layout({0, 0}).place(ui::Anchor::TopLeft, {}));
    CHECK_FALSE(ui::Layout({960, 540}).place(ui::Anchor::TopLeft, {0, 0, -1, 10}));
    CHECK_FALSE(
        ui::Layout({3840, 2160}).place(ui::Anchor::TopLeft, {0, 0, core::kMaxUiCoordinate, 10}));
}
TEST_CASE("Text emits native glyph pixels, integer kerning and stable declaration order") {
    Resources resources;
    core::QuadList output;
    output.quads.reserve(core::kMaxUiQuads);
    for (std::uint32_t scale = 1; scale <= 4; ++scale) {
        output.extent = {core::kUiReferenceWidth * scale, core::kUiReferenceHeight * scale};
        output.quads.clear();
        ui::Context context(output, resources);
        const auto rect = *context.layout().place(ui::Anchor::TopLeft, {10, 10, 400, 60});
        REQUIRE(context.panel(rect, {0, 0, 1, 1}));
        REQUIRE(context.label(rect, kFont, "AV été œ", {1, 0, 0, 1}));
        REQUIRE(context.image({0, 0, 16, 16}, {0, 1}));
        REQUIRE(output.quads.size() == 8); // Spaces have advances but no ink.
        CHECK(output.quads.front().image == resources.solid());
        CHECK(output.quads.back().image == core::UiImageId{5, 1});
        for (std::size_t i = 1; i + 1 < output.quads.size(); ++i) {
            const auto& quad = output.quads[i];
            CHECK(quad.destination.width == quad.source.width);
            CHECK(quad.destination.height == quad.source.height);
            CHECK(quad.image == core::UiImageId{scale, 1});
        }
        const auto& font = resources.value.scales[scale - 1];
        const auto& a = *font.glyph('A');
        const auto& v = *font.glyph('V');
        CHECK(output.quads[2].destination.x - output.quads[1].destination.x ==
              a.advance + font.kerning('A', 'V') + v.bearingX - a.bearingX);
    }
}
TEST_CASE("Emission rejects invalid text and capacity without partial quads or hidden growth") {
    Resources resources;
    core::QuadList output;
    output.extent = {960, 540};
    output.quads.reserve(core::kMaxUiQuads);
    ui::Context context(output, resources);
    REQUIRE(context.panel({0, 0, 10, 10}, {1, 1, 1, 1}));
    const auto original = output.quads.front();
    for (auto text : {"missing \xe2\x82\xac", "\xc0\xaf", "e\xcc\x81", "line\nnext"}) {
        CHECK_FALSE(context.button({0, 0, 900, 60}, kFont, text, {{0, 0, 1, 1}}));
        CHECK(output.quads.size() == 1);
        CHECK(output.quads.front().destination == original.destination);
    }
    CHECK_FALSE(context.label({0, 0, 10, 40}, kFont, "Too long"));
    CHECK_FALSE(context.label({0, 0, 900, 40}, {0, 2}, "A"));
    CHECK_FALSE(context.panel({0, 0, 10, 10}, {1, 1, 1, std::numeric_limits<float>::quiet_NaN()}));
    CHECK_FALSE(context.label({0, 0, 900, 40}, kFont, std::string(core::kMaxUiQuads + 1, ' ')));
    const auto capacity = output.quads.capacity();
    output.quads.resize(core::kMaxUiQuads - 1, original);
    CHECK_FALSE(context.button({0, 0, 100, 60}, kFont, "A", {{0, 0, 1, 1}}));
    CHECK(output.quads.size() == core::kMaxUiQuads - 1);
    REQUIRE(context.panel({0, 0, 10, 10}, {1, 1, 1, 1}));
    CHECK_FALSE(context.panel({0, 0, 10, 10}, {1, 1, 1, 1}));
    CHECK(output.quads.capacity() == capacity);
    output.quads.clear();
    for (int repeat = 0; repeat < 100; ++repeat) {
        output.quads.clear();
        REQUIRE(context.label({0, 0, 500, 60}, kFont, "Été 12:34"));
        CHECK(output.quads.capacity() == capacity);
    }
}
TEST_CASE("Navigation wraps and repeats deterministically at 18 then every 6 steps") {
    input::Input input(configuration());
    ui::ControlState state;
    auto pressed =
        core::InputEvent{.kind = core::InputEventKind::Key, .key = core::Key::Down, .down = true};
    REQUIRE(input.enqueue(std::span(&pressed, 1)));
    for (std::uint64_t step = 0; step <= 24; ++step) {
        auto values = input.advance(step);
        REQUIRE(values);
        REQUIRE(ui::interact(kButtons, state, *values, kControls, {960, 540}));
        CHECK(state.selected == (step < 18 ? 2 : step < 24 ? 3 : 1));
    }
    // A snapshot stores all repetition and arming state; no widget instance is needed.
    const auto restored = state;
    auto copy = restored;
    auto values = input.advance(25);
    REQUIRE(values);
    REQUIRE(ui::interact(kButtons, state, *values, kControls, {960, 540}));
    REQUIRE(ui::interact(kButtons, copy, *values, kControls, {960, 540}));
    CHECK(state.selected == copy.selected);
    CHECK(state.repeatSteps == copy.repeatSteps);
}
TEST_CASE("Click snapshots preserve multiple positions and cancellation within a single step") {
    input::Input input(configuration());
    const std::array events{
        pointer(20, 20),  click(true), click(false),
        pointer(20, 70),  click(true), core::InputEvent{.kind = core::InputEventKind::FocusLost},
        pointer(20, 120), click(true), click(false)};
    REQUIRE(input.enqueue(events));
    auto values = input.advance(0);
    REQUIRE(values);
    REQUIRE(values->transitions.size() == 6);
    CHECK(values->transitions[0].pointer.position.y == 20);
    CHECK(values->transitions[3].pointer.cancellation == 1);
    ui::ControlState state;
    auto result = ui::interact(kButtons, state, *values, kControls, {960, 540});
    REQUIRE(result);
    REQUIRE(result->count == 2);
    CHECK(result->activated[0] == 1);
    CHECK(result->activated[1] == 3);
    CHECK(state.armed == 0);
    values = input.advance(1);
    REQUIRE(values);
    result = ui::interact(kButtons, state, *values, kControls, {960, 540});
    REQUIRE(result);
    CHECK(result->count == 0);
}
TEST_CASE("Hit testing uses framebuffer mapping, topmost declaration and release target") {
    const std::array buttons{ui::Button{1, {20, 20, 200, 80}, 1},
                             ui::Button{2, {40, 40, 80, 40}, 0},
                             ui::Button{3, {-100, 0, 20, 20}, 2}};
    input::Input input(configuration());
    const std::array events{pointer(30, 30), click(true), click(false)};
    REQUIRE(input.enqueue(events));
    auto values = input.advance(0);
    REQUIRE(values);
    ui::ControlState state;
    auto result = ui::interact(buttons, state, *values, kControls, {1920, 1080});
    REQUIRE(result);
    REQUIRE(result->count == 1);
    CHECK(result->activated[0] == 2);
    CHECK(result->hovered == 2);
    auto outside = pointer(110, 50); // Right/bottom boundary of button 1 after conversion.
    outside.step = 1;
    auto down = click(true), up = click(false);
    down.step = up.step = 1;
    const std::array leave{down, outside, up};
    REQUIRE(input.enqueue(leave));
    values = input.advance(1);
    REQUIRE(values);
    result = ui::interact(buttons, state, *values, kControls, {1920, 1080});
    REQUIRE(result);
    CHECK(result->count == 0);
    CHECK(state.armed == 0);
    auto duplicate = buttons;
    duplicate[1].id = duplicate[0].id;
    const auto selected = state.selected;
    CHECK_FALSE(ui::interact(duplicate, state, *values, kControls, {1920, 1080}));
    CHECK(state.selected == selected);
}
TEST_CASE("Mouse capture cancels arming without transferring a held button") {
    input::Input input(configuration());
    const std::array press{pointer(20, 20), click(true)};
    REQUIRE(input.enqueue(press));
    auto values = input.advance(0);
    REQUIRE(values);
    ui::ControlState state;
    REQUIRE(ui::interact(kButtons, state, *values, kControls, {960, 540}));
    CHECK(state.armed == 1);
    input.setCapture({false, true});
    values = input.advance(1);
    REQUIRE(values);
    auto result = ui::interact(kButtons, state, *values, kControls, {960, 540});
    REQUIRE(result);
    CHECK(result->count == 0);
    CHECK(state.armed == 0);
    input.setCapture({});
    values = input.advance(2);
    REQUIRE(values);
    CHECK_FALSE(values->action(kControls.click).held);
    CHECK_FALSE(values->pointer.position.present);
}
TEST_CASE("Gamepad edges navigate and activate in the same fixed step") {
    input::Input input(configuration());
    const std::array events{
        core::InputEvent{.kind = core::InputEventKind::GamepadConnected, .device = 12},
        core::InputEvent{.kind = core::InputEventKind::GamepadButton,
                         .device = 12,
                         .gamepadButton = core::GamepadButton::Up,
                         .down = true},
        core::InputEvent{.kind = core::InputEventKind::GamepadButton,
                         .device = 12,
                         .gamepadButton = core::GamepadButton::South,
                         .down = true}};
    REQUIRE(input.enqueue(events));
    auto values = input.advance(0);
    REQUIRE(values);
    ui::ControlState state;
    auto result = ui::interact(kButtons, state, *values, kControls, {960, 540});
    REQUIRE(result);
    REQUIRE(result->count == 1);
    CHECK(result->activated[0] == 3);
    CHECK(state.selected == 3);
}
