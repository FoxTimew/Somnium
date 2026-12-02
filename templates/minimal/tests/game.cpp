// Checks the project codec without borrowing engine internals or another game's fixtures.
// Both source consumers and their IDE presets execute this same CPU test.
#include <balise/game.hpp>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <iterator>

TEST_CASE("Pulse persists without renderer or platform") {
    somnium::scene::CodecRegistry codecs;
    REQUIRE(somnium::scene::registerBuiltinCodecs(codecs));
    REQUIRE(balise::registerCodecs(codecs));
    somnium::scene::World world;
    auto entity = world.create("beacon");
    REQUIRE(entity);
    world.registry().emplace<balise::Pulse>(*entity, 3.F, .25F, .75, false);
    auto serialized = somnium::scene::serialize(world, codecs);
    REQUIRE(serialized);
    auto copy = somnium::scene::deserialize(*serialized, codecs);
    REQUIRE(copy);
    auto found = (*copy)->find("beacon");
    REQUIRE(found);
    const auto& pulse = (*copy)->registry().get<balise::Pulse>(*found);
    CHECK(pulse.period == 3.F);
    CHECK(pulse.amplitude == .25F);
    CHECK(pulse.elapsed == .75);
    CHECK_FALSE(pulse.active);
}
TEST_CASE("Project scene and mapping drive a bounded pulse") {
    const auto read = [](std::string_view relative) {
        const auto root = std::filesystem::path(std::u8string_view(u8"" SOMNIUM_PROJECT_ROOT));
        std::ifstream stream(root / std::string(relative), std::ios::binary);
        REQUIRE(stream.good());
        return std::string(std::istreambuf_iterator<char>(stream), {});
    };
    auto mapping = somnium::input::Configuration::parse(read("assets/input/beacon.json"));
    REQUIRE(mapping);
    somnium::scene::CodecRegistry codecs;
    REQUIRE(somnium::scene::registerBuiltinCodecs(codecs));
    REQUIRE(balise::registerCodecs(codecs));
    auto world = somnium::scene::deserialize(read("assets/scenes/beacon.json"), codecs);
    REQUIRE(world);
    balise::Game game;
    REQUIRE(game.start(**world, {*mapping}));
    const auto beacon = (*world)->find("beacon");
    REQUIRE(beacon);
    somnium::input::Input input(std::move(*mapping));
    for (std::uint64_t tick = 0; tick < 300; ++tick) {
        auto state = input.advance(tick);
        REQUIRE(state);
        REQUIRE(game.fixedUpdate(**world, {1.0 / 60, tick, *state}));
        const auto& pulse = (*world)->registry().get<balise::Pulse>(*beacon);
        CHECK(pulse.elapsed >= 0);
        CHECK(pulse.elapsed < pulse.period);
    }
    const auto beforeStop = somnium::scene::snapshot(**world, codecs);
    REQUIRE(beforeStop);
    game.stop(**world);
    const auto afterStop = somnium::scene::snapshot(**world, codecs);
    REQUIRE(afterStop);
    CHECK(afterStop->canonical == beforeStop->canonical);
    CHECK(afterStop->temporal == beforeStop->temporal);
}
