// Exercises context boundaries with physical events, independently of a window or game.
// Every switch keeps future events and requires a real return to neutral for held sources.
#include <doctest/doctest.h>
#include <somnium/input/input.hpp>
using namespace somnium;
using core::InputEvent;
using core::InputEventKind;
namespace {
constexpr auto kMapping = R"({"version":2,
"actions":[{"name":"fire"},{"name":"choose"},{"name":"drag"}],
"axes":[{"name":"move","mode":"rate"},{"name":"navigate","mode":"rate"},
        {"name":"look","mode":"delta"},{"name":"zoom","mode":"delta"}],
"contexts":[{"name":"Game","actions":[
  {"name":"fire","bindings":[{"source":"key","control":"F24"},
    {"source":"mouseButton","control":"Left"},{"source":"gamepadButton","control":"South"}]},
  {"name":"drag","bindings":[{"source":"mouseButton","control":"Right"}]}],
  "axes":[{"name":"move","bindings":[{"source":"gamepadAxis","control":"LeftX","deadzone":0.1},
    {"source":"gamepadAxis","control":"RightTrigger","deadzone":0.1}]},
    {"name":"look","bindings":[{"source":"mouseX","held":"drag"}]},
    {"name":"zoom","bindings":[{"source":"wheelY"}]}]},
 {"name":"Menu","actions":[
  {"name":"choose","bindings":[{"source":"key","control":"F24"},
    {"source":"key","control":"Q"},{"source":"mouseButton","control":"Left"},
    {"source":"gamepadButton","control":"South"}]},
  {"name":"drag","bindings":[{"source":"mouseButton","control":"Right"}]}],
  "axes":[{"name":"navigate","bindings":[{"source":"gamepadAxis","control":"LeftX","deadzone":0.2},
    {"source":"gamepadAxis","control":"RightTrigger","deadzone":0.2}]},
    {"name":"look","bindings":[{"source":"mouseX","held":"drag"}]},
    {"name":"zoom","bindings":[{"source":"wheelY"}]}]}]})";
input::Configuration configuration() {
    auto result = input::Configuration::parse(kMapping);
    REQUIRE(result);
    return *result;
}
std::string replaced(std::string text, std::string_view before, std::string_view after) {
    const auto at = text.find(before);
    REQUIRE(at != std::string::npos);
    text.replace(at, before.size(), after);
    return text;
}
struct CountedMemory final : std::pmr::memory_resource {
    std::size_t allocations = 0;
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        ++allocations;
        return std::pmr::new_delete_resource()->allocate(bytes, alignment);
    }
    void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override {
        std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
    }
    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }
};
} // namespace
TEST_CASE("Version one migration preserves IDs and bindings in one explicit context") {
    constexpr auto legacy = R"({"version":1,"actions":[
      {"name":"first","bindings":[{"source":"key","control":"A"}]},
      {"name":"second","bindings":[{"source":"key","control":"B"}]}],
      "axes":[{"name":"wheel","mode":"delta","bindings":[{"source":"wheelY"}]}]})";
    auto migrated = input::Configuration::migrateV1(legacy);
    REQUIRE(migrated);
    auto config = input::Configuration::parse(*migrated);
    REQUIRE(config);
    REQUIRE(config->contexts().size() == 1);
    CHECK(config->context("Default")->value == 0);
    CHECK(config->action("first")->value == 0);
    CHECK(config->action("second")->value == 1);
    CHECK(config->axis("wheel")->value == 0);
    input::Input input(*config);
    const std::array events{
        InputEvent{.kind = InputEventKind::Key, .key = core::Key::B, .down = true},
        InputEvent{.kind = InputEventKind::MouseWheel, .y = 3}};
    REQUIRE(input.enqueue(events));
    auto state = input.advance(0);
    REQUIRE(state);
    CHECK(state->action({1}).pressed);
    CHECK(state->axis({0}) == 3);
    CHECK_FALSE(input::Configuration::migrateV1(kMapping));
    CHECK_FALSE(input::Configuration::migrateV1(
        replaced(legacy, "\"version\":1", "\"version\":1,\"typo\":0")));
}
TEST_CASE("Sources can overlap only between contexts and held conditions stay local") {
    CHECK(input::Configuration::parse(kMapping));
    for (auto invalid :
         {replaced(kMapping, "\"name\":\"Menu\"", "\"name\":\"Game\""),
          replaced(kMapping, "\"control\":\"Q\"", "\"control\":\"F24\""),
          replaced(kMapping, "\"name\":\"fire\",\"bindings\"", "\"name\":\"unknown\",\"bindings\""),
          replaced(kMapping, "\"held\":\"drag\"", "\"held\":\"choose\""),
          replaced(kMapping, "\"deadzone\":0.1", "\"deadzone\":1"),
          replaced(kMapping, "\"name\":\"move\",\"mode\":\"rate\"",
                   "\"name\":\"fire\",\"mode\":\"rate\""),
          replaced(kMapping, "\"name\":\"Game\",\"actions\"",
                   "\"name\":\"Game\",\"typo\":0,\"actions\"")}) {
        CAPTURE(invalid);
        CHECK_FALSE(input::Configuration::parse(invalid));
    }
    auto overlapping = replaced(
        kMapping, "\"source\":\"gamepadAxis\",\"control\":\"RightTrigger\",\"deadzone\":0.1",
        "\"source\":\"gamepadAxis\",\"control\":\"LeftX\",\"slot\":2");
    CHECK_FALSE(input::Configuration::parse(overlapping));
    const auto config = configuration();
    CHECK_FALSE(config.context("absent"));
}
TEST_CASE("Context requests are atomic and take effect only at the next application step") {
    input::Input input(configuration());
    REQUIRE(input.advance(0));
    REQUIRE(input.requestContext({1}));
    CHECK(input.state().context.value == 0);
    CHECK_FALSE(input.requestContext({0}));
    CHECK_FALSE(input.requestContext({1}));
    CHECK(input.advance(1)->context.value == 0);
    REQUIRE(input.requestContext({1}));
    CHECK_FALSE(input.requestContext({99}));
    CHECK(input.advance(2)->context.value == 0);
    REQUIRE(input.requestContext({1}));
    REQUIRE(input.requestContext({1}));
    CHECK(input.advance(3)->context.value == 1);
    const auto cancel = input.state().pointer.cancellation;
    REQUIRE(input.requestContext({1}));
    CHECK(input.advance(4)->pointer.cancellation == cancel);
    REQUIRE(input.requestContext({1}, true));
    CHECK(input.advance(5)->pointer.cancellation == cancel + 1);
}
TEST_CASE("Keyboard mouse and gamepad buttons release once and require neutral before reuse") {
    for (auto kind :
         {InputEventKind::Key, InputEventKind::MouseButton, InputEventKind::GamepadButton}) {
        CAPTURE(kind);
        auto config = configuration();
        input::Input input(config);
        auto down = InputEvent{.kind = kind,
                               .device = 7,
                               .key = core::Key::F24,
                               .mouseButton = core::MouseButton::Left,
                               .gamepadButton = core::GamepadButton::South,
                               .down = true};
        const std::array initial{InputEvent{.kind = InputEventKind::GamepadConnected, .device = 7},
                                 down};
        REQUIRE(input.enqueue(initial));
        REQUIRE(input.advance(0));
        CHECK(input.state().action({0}).held);
        REQUIRE(input.requestContext({1}));
        REQUIRE(input.advance(1));
        CHECK(input.state().action({0}).released);
        CHECK_FALSE(input.state().action({1}).held);
        REQUIRE(input.state().transitions.size() == 1);
        CHECK_FALSE(input.state().transitions[0].down);
        down.step = 2;
        REQUIRE(input.enqueue(std::span(&down, 1))); // OS repeat cannot evade the barrier.
        REQUIRE(input.advance(2));
        CHECK(input.state().transitions.empty());
        auto up = down;
        up.step = down.step = 3;
        up.down = false;
        const std::array tap{up, down, up, down, up};
        REQUIRE(input.enqueue(tap));
        REQUIRE(input.advance(3));
        REQUIRE(input.state().transitions.size() == 4);
        CHECK(input.state().action({1}).pressed);
        CHECK(input.state().action({1}).released);
        CHECK_FALSE(input.state().action({1}).held);
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(input.state().transitions[i].action.value == 1);
            CHECK(input.state().transitions[i].down == (i % 2 == 0));
        }
        REQUIRE(input.advance(4));
        CHECK(input.state().transitions.empty());
    }
}
TEST_CASE("Unmapped physical buttons and all pad slots are tracked before activation") {
    input::Input input(configuration());
    const std::array held{
        InputEvent{.kind = InputEventKind::Key, .key = core::Key::Q, .down = true},
        InputEvent{.kind = InputEventKind::GamepadConnected, .device = 11},
        InputEvent{.kind = InputEventKind::GamepadConnected, .device = 12},
        InputEvent{.kind = InputEventKind::GamepadButton,
                   .device = 12,
                   .gamepadButton = core::GamepadButton::South,
                   .down = true}};
    REQUIRE(input.enqueue(held));
    REQUIRE(input.advance(0));
    REQUIRE(input.requestContext({1}));
    REQUIRE(input.advance(1));
    CHECK_FALSE(input.state().action({1}).held);
    const std::array disconnected{
        InputEvent{.kind = InputEventKind::GamepadDisconnected, .step = 2, .device = 12},
        InputEvent{.kind = InputEventKind::GamepadConnected, .step = 2, .device = 20},
        InputEvent{.kind = InputEventKind::GamepadButton,
                   .step = 2,
                   .device = 20,
                   .gamepadButton = core::GamepadButton::South,
                   .down = true}};
    REQUIRE(input.enqueue(disconnected));
    CHECK(input.advance(2)->action({1}).pressed);
}
TEST_CASE("Stick and trigger barriers use the new context deadzone and retain raw samples") {
    for (auto axis : {core::GamepadAxis::LeftX, core::GamepadAxis::RightTrigger}) {
        input::Input input(configuration());
        auto event = InputEvent{
            .kind = InputEventKind::GamepadAxis, .device = 5, .gamepadAxis = axis, .value = 24000};
        const std::array initial{InputEvent{.kind = InputEventKind::GamepadConnected, .device = 5},
                                 event};
        REQUIRE(input.enqueue(initial));
        CHECK(input.advance(0)->axis({0}) > 0);
        REQUIRE(input.requestContext({1}));
        CHECK(input.advance(1)->axis({1}) == 0);
        event.step = 2;
        event.value = 10000;
        REQUIRE(input.enqueue(std::span(&event, 1)));
        CHECK(input.advance(2)->axis({1}) == 0);
        event.step = 3;
        event.value = 6000; // Inside the new 0.2 deadzone, outside the old 0.1 zone.
        REQUIRE(input.enqueue(std::span(&event, 1)));
        CHECK(input.advance(3)->axis({1}) == 0);
        event.step = 4;
        event.value = 24000;
        REQUIRE(input.enqueue(std::span(&event, 1)));
        CHECK(input.advance(4)->axis({1}) == doctest::Approx((24000.F / 32767.F - 0.2F) / 0.8F));
        REQUIRE(input.requestContext({1}, true));
        CHECK(input.advance(5)->axis({1}) == 0);
    }
}
TEST_CASE("Context boundary discards prior deltas but preserves all future ordered impulses") {
    input::Input input(configuration());
    const std::array events{
        InputEvent{.kind = InputEventKind::MouseButton,
                   .mouseButton = core::MouseButton::Right,
                   .down = true},
        InputEvent{.kind = InputEventKind::MouseMotion, .x = 10},
        InputEvent{.kind = InputEventKind::MouseWheel, .y = 2},
        InputEvent{.kind = InputEventKind::MouseMotion, .step = 1, .x = 100},
        InputEvent{.kind = InputEventKind::MouseButton,
                   .step = 1,
                   .mouseButton = core::MouseButton::Right,
                   .down = false},
        InputEvent{.kind = InputEventKind::MouseButton,
                   .step = 1,
                   .mouseButton = core::MouseButton::Right,
                   .down = true},
        InputEvent{.kind = InputEventKind::MouseMotion, .step = 1, .x = 3},
        InputEvent{.kind = InputEventKind::MouseWheel, .step = 1, .y = 4},
        InputEvent{.kind = InputEventKind::Key, .step = 3, .key = core::Key::F24, .down = true},
        InputEvent{.kind = InputEventKind::Key, .step = 3, .key = core::Key::F24, .down = false}};
    REQUIRE(input.enqueue(events));
    REQUIRE(input.advance(0));
    CHECK(input.state().axis({2}) == 10);
    REQUIRE(input.requestContext({1}));
    REQUIRE(input.advance(1));
    CHECK(input.state().axis({2}) == 3);
    CHECK(input.state().axis({3}) == 4);
    REQUIRE(input.state().transitions.size() == 2); // outgoing release, genuine drag press
    REQUIRE(input.advance(2));
    CHECK(input.state().axis({2}) == 0);
    CHECK(input.state().axis({3}) == 0);
    REQUIRE(input.advance(3));
    REQUIRE(input.state().transitions.size() == 2);
    REQUIRE(input.advance(4));
    CHECK(input.state().transitions.empty());
}
TEST_CASE("Capture focus and context reprojection compose without resurrecting held actions") {
    input::Input input(configuration());
    const std::array first{
        InputEvent{.kind = InputEventKind::Key, .key = core::Key::F24, .down = true}};
    REQUIRE(input.enqueue(first));
    REQUIRE(input.advance(0));
    input.setCapture({true, true});
    REQUIRE(input.requestContext({1}));
    REQUIRE(input.advance(1));
    REQUIRE(input.state().transitions.size() == 1);
    input.setCapture({false, false});
    REQUIRE(input.advance(2));
    CHECK(input.state().transitions.empty());
    const std::array focus{
        InputEvent{.kind = InputEventKind::FocusLost, .step = 3},
        InputEvent{.kind = InputEventKind::Key, .step = 3, .key = core::Key::F24, .down = true}};
    REQUIRE(input.enqueue(focus));
    CHECK(input.advance(3)->action({1}).pressed);
    REQUIRE(input.requestContext({1}, true));
    CHECK(input.advance(4)->action({1}).released);
    CHECK(input.advance(5)->transitions.empty());
}
TEST_CASE("Repeated context switches allocate no step storage after construction") {
    CountedMemory memory;
    input::Input input(configuration(), &memory);
    const auto count = memory.allocations;
    for (std::uint64_t tick = 0; tick < 240; ++tick) {
        REQUIRE(input.requestContext({static_cast<std::uint32_t>(tick % 2)}));
        const std::array events{
            InputEvent{
                .kind = InputEventKind::Key, .step = tick, .key = core::Key::F24, .down = true},
            InputEvent{
                .kind = InputEventKind::Key, .step = tick, .key = core::Key::F24, .down = false}};
        REQUIRE(input.enqueue(events));
        REQUIRE(input.advance(tick));
        REQUIRE(input.state().transitions.size() == 2);
    }
    CHECK(memory.allocations == count);
}
