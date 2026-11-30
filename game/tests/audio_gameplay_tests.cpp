// Proves sound decisions and progressive facing from closed-form fixed-step movement.
// A CPU recorder captures the neutral service contract; no audio device is initialized.
#include "allocation_probe.hpp"
#include "gameplay_fixture.hpp"
#include <array>
#include <cmath>

namespace somnium::game {
namespace {
struct Audible : testing::Fixture {
    Audible() : Fixture(true, {{"idle", 2, {}}, {"walk", 1, {}}}, true, true) {
        get<FollowCamera>("camera").orbit.yaw = 0;
    }
};
void footstepsAt(const Audible& f, std::initializer_list<std::uint64_t> ticks) {
    REQUIRE(f.audio.events.size() == ticks.size());
    std::size_t index = 0;
    for (auto tick : ticks) {
        const auto& event = f.audio.events[index++];
        CHECK(event.tick == tick);
        CHECK(std::string_view(event.emitter.data()) == "character");
        CHECK(event.ordinal == 0);
        CHECK(event.spatial);
    }
}
} // namespace
TEST_CASE("Footsteps follow exact cycle contacts, authored cadence and phase") {
    Audible f;
    CHECK(f.audio.events.empty());
    CHECK(f.audio.prepared.size() == 2);
    f.axis("MoveX", 1);
    SUBCASE("One cycle per second") {
        f.step(8, .125);
        footstepsAt(f, {1, 5});
    }
    SUBCASE("Twice the cadence with unchanged travel speed") {
        f.get<Character>("character").walkReferenceSpeed = 1.5F;
        f.step(8, .125);
        footstepsAt(f, {0, 2, 4, 6});
    }
    SUBCASE("Authored phase moves the contact instants") {
        f.get<Character>("character").firstFootstepPhase = .125F;
        f.step(8, .125);
        footstepsAt(f, {0, 4});
    }
    CHECK(f.position().x == doctest::Approx(3));
    f.axis("MoveX", 0);
    const auto emitted = f.audio.events.size();
    f.step(8, .125);
    CHECK(f.audio.events.size() == emitted);
}
TEST_CASE("Wall contact is silent and sliding uses the resolved direction and speed") {
    Audible f;
    f.place({2, 0, -1.45F});
    f.axis("MoveZ", -1);
    const auto initial = f.get<Transform>("character-visual").current.rotation;
    f.step(8, .125);
    CHECK(f.audio.events.empty());
    CHECK(f.get<Transform>("character-visual").current.rotation == initial);
    f.axis("MoveX", 1);
    f.step(4, .125);
    REQUIRE_FALSE(f.audio.events.empty());
    const auto forward =
        f.get<Transform>("character-visual").current.rotation * glm::vec3(0, 0, -1);
    CHECK(glm::length(forward - glm::vec3(1, 0, 0)) < .00002F);
    CHECK(f.get<AnimationPlayer>("character-visual").speed == doctest::Approx(1 / std::sqrt(2.F)));
    CHECK(f.position().z == doctest::Approx(-1.45F));
}
TEST_CASE("Several contact crossings keep distinct ordinals and overflow emits nothing") {
    Audible f;
    f.axis("MoveX", 1);
    SUBCASE("Three contacts in one long step") {
        f.step(1, 1.25);
        REQUIRE(f.audio.events.size() == 3);
        for (std::uint32_t index = 0; index < 3; ++index) {
            CHECK(f.audio.events[index].tick == 0);
            CHECK(f.audio.events[index].ordinal == index);
        }
    }
    SUBCASE("Unrepresentable contact burst fails explicitly") {
        f.get<Character>("character").walkReferenceSpeed = .001F;
        f.world->beginStep();
        f.audio.collecting = true;
        const input::State state{0, f.actions, f.axes, {}};
        const auto result = f.game.fixedUpdate(*f.world, {1, 0, state, &f.audio});
        f.audio.collecting = false;
        REQUIRE_FALSE(result);
        CHECK(result.error().message.find("capacity") != std::string::npos);
        CHECK(f.audio.events.empty());
    }
}
TEST_CASE("Door sound occurs once at a nearby Interact and never outside reach") {
    Audible f;
    f.press("Interact");
    f.step(1, .125);
    CHECK(f.audio.events.empty());
    f.place({0, 0, -1.5F});
    f.press("Interact");
    f.step(1, .125);
    REQUIRE(f.audio.events.size() == 1);
    CHECK(f.audio.events.front().tick == 1);
    CHECK(std::string_view(f.audio.events.front().emitter.data()) == "door-west");
    CHECK(f.audio.events.front().sound == f.get<Door>("door-west").openingSound.sound);
    f.press("Interact");
    f.step(8, .125);
    f.press("Interact");
    f.step(1, .125);
    CHECK(f.get<Door>("door-west").state == DoorState::Open);
    CHECK(f.audio.events.size() == 1);
}
TEST_CASE("Facing takes the bounded short arc across the quaternion sign boundary") {
    Audible f;
    auto& character = f.get<Character>("character");
    character.turnRadiansPerSecond = glm::radians(90.F);
    auto pose = f.get<Transform>("character-visual").current;
    pose.rotation = glm::angleAxis(glm::radians(170.F), glm::vec3(0, 1, 0));
    REQUIRE(f.world->teleport(character.visual, pose));
    const float target = glm::radians(-170.F);
    f.axis("MoveX", -std::sin(target));
    f.axis("MoveZ", -std::cos(target));
    f.step(1, .125);
    const auto expected = glm::angleAxis(glm::radians(181.25F), glm::vec3(0, 1, 0));
    const auto rotation = f.get<Transform>("character-visual").current.rotation;
    CHECK(glm::length(rotation * glm::vec3(0, 0, -1) - expected * glm::vec3(0, 0, -1)) < .00002F);
    CHECK(glm::length(rotation) == doctest::Approx(1));
}
TEST_CASE("Snapshot in a fade preserves the exact future sound decisions and facing") {
    double seconds = .125;
    int warmup = 1;
    int replay = 6;
    SUBCASE("Binary-exact step") {}
    SUBCASE("Ordinary sixty-hertz replay") {
        seconds = 1. / 60.;
        warmup = 5;
        replay = 60;
    }
    Audible f;
    f.axis("MoveX", 1);
    f.step(warmup, seconds);
    REQUIRE(f.get<AnimationPlayer>("character-visual").targetClip == f.clip("walk"));
    const auto saved = scene::snapshot(*f.world, f.codecs);
    REQUIRE(saved);
    const auto tick = f.tick;
    f.audio.events.clear();
    f.step(replay, seconds);
    const auto expected = f.audio.events;
    REQUIRE_FALSE(expected.empty());
    const auto ending = scene::snapshot(*f.world, f.codecs);
    REQUIRE(ending);
    auto restored = scene::restore(*saved, f.codecs, &f.assets);
    REQUIRE(restored);
    f.game.stop(*f.world);
    f.world = std::move(*restored);
    f.tick = tick;
    f.audio.events.clear();
    REQUIRE(f.game.start(*f.world, {f.mapping, f.tick, &f.audio}));
    CHECK(f.audio.events.empty());
    f.step(replay, seconds);
    CHECK(f.audio.events == expected);
    const auto actual = scene::snapshot(*f.world, f.codecs);
    REQUIRE(actual);
    CHECK(actual->canonical == ending->canonical);
    CHECK(actual->temporal == ending->temporal);
}
TEST_CASE("Sound cues require a service, a listener and a looping animated character") {
    Audible f;
    f.game.stop(*f.world);
    SUBCASE("Missing service") {
        CHECK_FALSE(f.game.start(*f.world, {f.mapping, f.tick}));
    }
    SUBCASE("Disabled listener") {
        f.get<AudioListener>("camera").enabled = false;
        CHECK_FALSE(f.game.start(*f.world, {f.mapping, f.tick, &f.audio}));
    }
    SUBCASE("Non-looping playback") {
        f.get<AnimationPlayer>("character-visual").loop = false;
        CHECK_FALSE(f.game.start(*f.world, {f.mapping, f.tick, &f.audio}));
    }
    CHECK(f.audio.events.empty());
}
TEST_CASE(
    "Game sound codecs preserve paths and reject invalid or missing sources transactionally") {
    Audible f;
    auto& character = f.get<Character>("character");
    character.footstep.gain = .4F;
    character.animationFadeSeconds = .35F;
    character.turnRadiansPerSecond = 2;
    character.firstFootstepPhase = .125F;
    const auto saved = scene::snapshot(*f.world, f.codecs);
    REQUIRE(saved);
    auto copy = scene::restore(*saved, f.codecs, &f.assets);
    REQUIRE(copy);
    const auto copied = (*copy)->registry().get<Character>(*(*copy)->find("character"));
    CHECK(copied.footstep.sound == character.footstep.sound);
    CHECK(copied.footstep.gain == .4F);
    CHECK(copied.animationFadeSeconds == .35F);
    CHECK(copied.turnRadiansPerSecond == 2);
    CHECK(copied.firstFootstepPhase == .125F);
    CHECK(*f.world->soundPath(copied.footstep.sound) == "step.wav");
    for (const auto& [field, value] : std::array<std::pair<const char*, scene::Json>, 7>{
             {{"turnRadiansPerSecond", 0},
              {"animationFadeSeconds", -1},
              {"firstFootstepPhase", .5},
              {"footstep",
               {{"sound", "missing.wav"}, {"gain", 1}, {"minDistance", 1}, {"maxDistance", 2}}},
              {"footstep",
               {{"sound", "stereo.wav"}, {"gain", 1}, {"minDistance", 1}, {"maxDistance", 2}}},
              {"footstep",
               {{"sound", "step.wav"}, {"gain", 5}, {"minDistance", 1}, {"maxDistance", 2}}},
              {"footstep",
               {{"sound", "step.wav"}, {"gain", 1}, {"minDistance", 2}, {"maxDistance", 2}}}}}) {
        auto data = scene::Json::parse(saved->canonical);
        for (auto& entity : data["entities"])
            if (entity["id"] == "character")
                entity["components"]["game.Character"]["data"][field] = value;
        CHECK_FALSE(scene::deserialize(data.dump(), f.codecs, &f.assets));
        CHECK(f.sounds.get(character.footstep.sound));
        CHECK(scene::snapshot(*f.world, f.codecs)->canonical == saved->canonical);
    }
}
TEST_CASE("Version two game components explicitly migrate to disabled sound cues") {
    Audible f;
    const auto saved = scene::snapshot(*f.world, f.codecs);
    REQUIRE(saved);
    auto data = scene::Json::parse(saved->canonical);
    for (auto& entity : data["entities"]) {
        auto& components = entity["components"];
        if (components.contains("game.Character")) {
            auto& component = components["game.Character"];
            component["version"] = 2;
            for (const auto* field :
                 {"turnRadiansPerSecond", "animationFadeSeconds", "firstFootstepPhase", "footstep"})
                component["data"].erase(field);
        }
        if (components.contains("game.Door")) {
            components["game.Door"]["version"] = 2;
            components["game.Door"]["data"].erase("openingSound");
        }
    }
    auto migrated = scene::deserialize(data.dump(), f.codecs, &f.assets);
    REQUIRE(migrated);
    CHECK_FALSE(
        (*migrated)->registry().get<Character>(*(*migrated)->find("character")).footstep.sound);
    CHECK_FALSE(
        (*migrated)->registry().get<Door>(*(*migrated)->find("door-west")).openingSound.sound);
}
TEST_CASE("Steady gameplay with recorded sounds allocates no C++ memory") {
    Audible f;
    f.axis("MoveX", 1);
    f.step(8);
    bool succeeded = true;
    somnium::testing::beginAllocationProbe();
    for (unsigned step = 0; step < 128 && succeeded; ++step) {
        const input::State state{f.tick, f.actions, f.axes, {}};
        f.world->beginStep();
        f.audio.tick = f.tick;
        f.audio.collecting = true;
        succeeded = bool(f.game.fixedUpdate(*f.world, {1. / 60., f.tick, state, &f.audio})) &&
                    bool(scene::advanceAnimations(*f.world, 1. / 60.)) &&
                    bool(scene::advanceAudio(*f.world, 1. / 60.)) && bool(f.world->propagate());
        f.audio.collecting = false;
        ++f.tick;
    }
    const auto allocations = somnium::testing::endAllocationProbe();
    REQUIRE(succeeded);
    CHECK(allocations == 0);
    CHECK_FALSE(f.audio.events.empty());
}
} // namespace somnium::game
