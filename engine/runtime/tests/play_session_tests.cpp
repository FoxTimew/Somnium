// Exercises the production service transaction with deterministic CPU-only game state.
// Failure injection belongs to this test consumer, never to the engine implementation.
#include "play_session.hpp"
#include <doctest/doctest.h>
#include <somnium/runtime/fixed_step.hpp>
#include <utility>

namespace {
using namespace somnium;
using namespace somnium::runtime;
auto rejected(const char* message) {
    return tl::unexpected(Error{ErrorCode::InvalidState, message});
}
struct Game final : Gameplay {
    enum class Request : std::uint8_t {
        None,
        Capture,
        Restart,
        Quit,
        Conflict
    } request = Request::None;
    bool failStart = false, failAfter = false;
    std::uint64_t tick = 0, applications = 0;
    bool running = false;
    static entt::entity entity(const scene::World& world) {
        return *world.find("state");
    }
    static bool paused(const scene::World& world) {
        return world.registry().get<Name>(entity(world)).value == "paused";
    }
    Result<void> start(scene::World&, const StartContext& context) override {
        if (failStart) {
            failStart = false;
            return rejected("Injected candidate start failure");
        }
        CHECK_FALSE(running);
        tick = context.tick;
        running = true;
        return {};
    }
    Result<void> applicationUpdate(scene::World&, const FixedUpdate& update,
                                   GameCommands& commands) override {
        CHECK(update.tick == update.inputs.step);
        ++applications;
        const auto next = std::exchange(request, Request::None);
        switch (next) {
        case Request::Capture:
            return commands.captureInitial();
        case Request::Restart:
            return commands.restart();
        case Request::Quit:
            return commands.quit();
        case Request::Conflict:
            (void)commands.pause(true);
            (void)commands.pause(false);
            return {};
        case Request::None:
            return {};
        }
        return rejected("Invalid test command");
    }
    Result<ServiceState> serviceState(const scene::World& world) const override {
        return ServiceState{paused(world), input::ContextId{paused(world) ? 0U : 1U}};
    }
    Result<void> afterRestart(scene::World& world, std::uint32_t, GameCommands& commands) override {
        if (failAfter)
            return rejected("Injected afterRestart failure");
        return commands.pause(paused(world));
    }
    Result<void> fixedUpdate(scene::World& world, const FixedUpdate& update) override {
        CHECK(running);
        CHECK(update.tick == tick++);
        auto transform = world.registry().get<Transform>(entity(world)).current;
        transform.position.x += 1;
        return world.setLocal(entity(world), transform);
    }
    Result<void> emitInterface(const scene::World&, ui::Context&) const override {
        return rejected("No UI atlas in service transaction fixture");
    }
    void stop(scene::World&) override {
        running = false;
    }
};
struct Fixture {
    scene::CodecRegistry codecs;
    std::unique_ptr<scene::World> world = std::make_unique<scene::World>();
    Game game;
    std::unique_ptr<input::Input> input;
    std::unique_ptr<PlaySession> play;
    std::uint64_t appTick = 0;
    bool failResources = false;
    unsigned commits = 0, discards = 0;
    Fixture() {
        REQUIRE(scene::registerBuiltinCodecs(codecs));
        auto entity = world->create("state");
        REQUIRE(entity);
        world->registry().get<Name>(*entity).value = "running";
        auto mapping = input::Configuration::parse(R"({"version":2,"actions":[],"axes":[],
            "contexts":[{"name":"Menu","actions":[],"axes":[]},
                        {"name":"Game","actions":[],"axes":[]}]})");
        REQUIRE(mapping);
        input = std::make_unique<input::Input>(std::move(*mapping));
        REQUIRE(game.start(*world, {input->configuration()}));
        play = std::make_unique<PlaySession>(
            world, game, codecs, *input, nullptr, nullptr, nullptr,
            RestartResources{[&](const scene::World&) -> Result<void> {
                                 return failResources
                                            ? Result<void>{rejected("Injected resource failure")}
                                            : Result<void>{};
                             },
                             [&] { ++commits; }, [&] { ++discards; }});
        REQUIRE(play->reset(0));
    }
    Result<void> step() {
        auto state = input->advance(appTick);
        REQUIRE(state);
        return play->step({core::kFixedStepSeconds, appTick++, *state});
    }
    scene::WorldSnapshot snapshot() const {
        auto saved = scene::snapshot(*world, codecs);
        REQUIRE(saved);
        return *saved;
    }
    void pause(bool paused) {
        world->registry().get<Name>(Game::entity(*world)).value = paused ? "paused" : "running";
    }
};
} // namespace
TEST_CASE("Application clock continues through pause without simulation catch-up") {
    Fixture fixture;
    REQUIRE(fixture.step());
    fixture.pause(true);
    REQUIRE(fixture.step());
    const auto frozen = fixture.snapshot();
    for (unsigned index = 0; index < 120; ++index)
        REQUIRE(fixture.step());
    CHECK(fixture.play->simulationTick() == 1);
    CHECK(fixture.game.applications == 122);
    CHECK(fixture.snapshot().canonical == frozen.canonical);
    CHECK(fixture.snapshot().temporal == frozen.temporal);
    fixture.pause(false);
    REQUIRE(fixture.step());
    CHECK(fixture.play->simulationTick() == 2);
    CHECK(
        fixture.world->registry().get<Transform>(Game::entity(*fixture.world)).current.position.x ==
        2);
}
TEST_CASE("Pause at either end of a catch-up batch advances only its running simulation steps") {
    for (unsigned pauseAt : {0U, 7U}) {
        Fixture fixture;
        FixedStep accumulator;
        auto batch = accumulator.advance(core::kFixedStepSeconds * 8);
        REQUIRE(batch);
        REQUIRE(batch->steps == 8);
        for (unsigned index = 0; index < batch->steps; ++index) {
            if (index == pauseAt)
                fixture.pause(true);
            REQUIRE(fixture.step());
        }
        CHECK(fixture.play->simulationTick() == pauseAt);
        CHECK(fixture.game.applications == 8);
        fixture.pause(false);
        REQUIRE(fixture.step());
        CHECK(fixture.play->simulationTick() == pauseAt + 1);
    }
}
TEST_CASE("Capture and restart boundaries run no simulation and retain an immutable departure") {
    Fixture fixture;
    fixture.game.request = Game::Request::Capture;
    REQUIRE(fixture.step());
    const auto initial = fixture.snapshot();
    REQUIRE(fixture.play->initial());
    CHECK(fixture.play->simulationTick() == 0);
    for (unsigned index = 0; index < 8; ++index)
        REQUIRE(fixture.step());
    fixture.game.request = Game::Request::Restart;
    REQUIRE(fixture.step());
    CHECK(fixture.snapshot().canonical == initial.canonical);
    CHECK(fixture.snapshot().temporal == initial.temporal);
    CHECK(fixture.play->simulationTick() == 0);
    CHECK(fixture.commits == 1);
    REQUIRE(fixture.step());
    CHECK(fixture.play->simulationTick() == 1);
    CHECK(fixture.play->initial()->canonical == initial.canonical);
    GameCommands capture;
    REQUIRE(capture.captureInitial());
    CHECK_FALSE(fixture.play->apply(capture));
}
TEST_CASE("Restart failures keep World identity, temporal state and simulation clock") {
    for (unsigned failure = 0; failure < 4; ++failure) {
        Fixture fixture;
        fixture.game.request = Game::Request::Capture;
        REQUIRE(fixture.step());
        REQUIRE(fixture.step());
        const auto before = fixture.snapshot();
        const auto* address = fixture.world.get();
        if (failure == 0)
            fixture.game.failStart = true;
        if (failure == 1)
            fixture.game.failAfter = true;
        if (failure == 2)
            fixture.failResources = true;
        if (failure == 3)
            fixture.play->initial()->canonical = "invalid scene";
        fixture.game.request = Game::Request::Restart;
        CHECK_FALSE(fixture.step());
        CHECK(fixture.world.get() == address);
        CHECK(fixture.snapshot().canonical == before.canonical);
        CHECK(fixture.snapshot().temporal == before.temporal);
        CHECK(fixture.play->simulationTick() == 1);
        CHECK(fixture.commits == 0);
        CHECK(fixture.game.running);
        REQUIRE(fixture.step());
        CHECK(fixture.play->simulationTick() == 2);
    }
}
TEST_CASE("Contradictory batches publish nothing; quitting skips simulation") {
    Fixture fixture;
    fixture.game.request = Game::Request::Conflict;
    const auto before = fixture.snapshot();
    CHECK_FALSE(fixture.step());
    CHECK_FALSE(fixture.play->paused());
    CHECK(fixture.snapshot().canonical == before.canonical);
    fixture.game.request = Game::Request::Quit;
    REQUIRE(fixture.step());
    CHECK(fixture.play->quits());
    CHECK(fixture.play->simulationTick() == 0);
}
