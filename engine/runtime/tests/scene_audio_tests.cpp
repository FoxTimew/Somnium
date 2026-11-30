// Tests the production scene/audio bridge without a window or physical output device.
// Persistent IDs, fixed clocks and bounded requests survive complete World reconstruction.
#include "allocation_probe.hpp"
#include "fixtures.hpp"
#include "scene_audio.hpp"
#include <doctest/doctest.h>
#include <somnium/audio/native.hpp>
#include <somnium/scene/audio.hpp>
#include <somnium/scene/serialization.hpp>

namespace {
using namespace somnium;
using namespace somnium::runtime;
struct Fixture {
    audio::testing::Sounds sounds;
    assets::ModelLoader loader;
    assets::AssetManager<assets::Model> models{sounds.reader, loader};
    scene::AssetContext assets{models, &sounds.manager};
    scene::CodecRegistry codecs;
    std::unique_ptr<scene::World> world = std::make_unique<scene::World>(&assets);
    std::unique_ptr<audio::Device> device;
    std::unique_ptr<SceneAudio> service;
    assets::SoundHandle sound{};
    Fixture(bool authored = true) {
        REQUIRE(scene::registerBuiltinCodecs(codecs));
        auto output = audio::detail::Access::create(sounds.manager, true);
        REQUIRE(output);
        device = std::move(*output);
        service = std::make_unique<SceneAudio>(*device, sounds.manager);
        auto source = world->create("source");
        auto listener = world->create("listener");
        REQUIRE(source);
        REQUIRE(listener);
        world->registry().emplace<AudioListener>(*listener);
        auto requested = world->requestSound("mono.wav");
        REQUIRE(requested);
        sound = *requested;
        if (authored) {
            auto& component = world->registry().emplace<AudioSource>(*source);
            component.sound = sound;
            component.loop = true;
        }
        REQUIRE(world->propagate());
        REQUIRE(service->prepareSound(sound));
        REQUIRE(service->start(*world));
    }
    void step(std::uint64_t tick) {
        REQUIRE(service->beginTick(tick));
        world->beginStep();
        REQUIRE(scene::advanceAudio(*world, core::kFixedStepSeconds));
        REQUIRE(world->propagate());
        REQUIRE(service->completeStep(*world, core::kFixedStepSeconds));
        REQUIRE(service->refill(*world));
    }
};
} // namespace
TEST_CASE("Scene audio retains voice generation and queue through an identical restored World") {
    Fixture fixture;
    for (std::uint64_t tick = 0; tick < 120; ++tick)
        fixture.step(tick);
    const auto voice = fixture.service->sourceVoice("source");
    REQUIRE(fixture.device->contains(voice));
    const auto queued = audio::detail::Access::queuedFrames(*fixture.device, voice);
    REQUIRE(queued);
    const auto saved = scene::snapshot(*fixture.world, fixture.codecs);
    REQUIRE(saved);
    REQUIRE(fixture.device->setSettings({.25F, true}));
    auto candidate = scene::restore(*saved, fixture.codecs, &fixture.assets);
    REQUIRE(candidate);
    fixture.world = std::move(*candidate);
    REQUIRE(fixture.service->prepare(*fixture.world));
    REQUIRE(fixture.service->synchronize(*fixture.world));
    CHECK(fixture.service->sourceVoice("source") == voice);
    CHECK(fixture.device->statistics().started == 1);
    CHECK(*audio::detail::Access::queuedFrames(*fixture.device, voice) == *queued);
    CHECK(fixture.device->settings() == audio::Settings{.25F, true});
    CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == saved->canonical);
    // Deliberate seek changes the generation, rather than retaining an unrelated output cursor.
    auto& source = fixture.world->registry().get<AudioSource>(*fixture.world->find("source"));
    source.time = .25;
    REQUIRE(fixture.service->synchronize(*fixture.world));
    CHECK(fixture.service->sourceVoice("source") != voice);
    CHECK(fixture.device->statistics().started == 2);
    REQUIRE(fixture.service->stop());
    CHECK(fixture.device->statistics().active == 0);
    CHECK(fixture.device->statistics().draining == 0);
    CHECK(fixture.device->paused());
    CHECK(fixture.device->settings() == audio::Settings{.25F, true});
    REQUIRE(fixture.service->start(*fixture.world));
    CHECK(fixture.device->statistics().active == 1);
    CHECK_FALSE(fixture.device->paused());
}
TEST_CASE("One-shot decisions deduplicate exact tick emitter ordinals without replaying steps") {
    Fixture fixture(false);
    const SoundEvent event{fixture.sound, "source", 0, .5F, 1, 10, true};
    CHECK_FALSE(fixture.service->playOneShot(event));
    REQUIRE(fixture.service->beginTick(4));
    REQUIRE(fixture.service->playOneShot(event));
    REQUIRE(fixture.service->playOneShot(event));
    auto conflicting = event;
    conflicting.gain = .25F;
    CHECK_FALSE(fixture.service->playOneShot(conflicting));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds));
    CHECK(fixture.device->statistics().started == 1);
    CHECK_FALSE(fixture.service->beginTick(4));
    CHECK_FALSE(fixture.service->beginTick(3));
    REQUIRE(fixture.service->beginTick(5));
    REQUIRE(fixture.service->playOneShot(event));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds));
    CHECK(fixture.device->statistics().started == 2);
    REQUIRE(fixture.service->refill(*fixture.world));
    CHECK_FALSE(fixture.service->playOneShot(event));
    REQUIRE(fixture.service->stop());
    CHECK_FALSE(fixture.service->beginTick(6));
    REQUIRE(fixture.service->start(*fixture.world));
    REQUIRE(fixture.service->beginTick(0));
    REQUIRE(fixture.service->playOneShot(event));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds));
    CHECK(fixture.device->statistics().started == 3);
    CHECK_FALSE(fixture.service->beginTick(0));
}
TEST_CASE("One-shot command overflow is explicit and all accepted requests survive catchup") {
    Fixture fixture(false);
    REQUIRE(fixture.service->beginTick(0));
    for (std::uint32_t ordinal = 0; ordinal < core::kMaxAudioVoices; ++ordinal)
        REQUIRE(fixture.service->playOneShot({fixture.sound, "source", ordinal}));
    auto overflow = fixture.service->playOneShot({fixture.sound, "source", core::kMaxAudioVoices});
    REQUIRE_FALSE(overflow);
    CHECK(overflow.error().code == ErrorCode::CapacityExceeded);
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds));
    CHECK(fixture.device->statistics().active == core::kMaxAudioVoices);
    for (std::uint64_t tick = 1; tick <= 60; ++tick)
        fixture.step(tick);
    CHECK(fixture.device->statistics().active == 0);
    REQUIRE(fixture.service->beginTick(61));
    REQUIRE(fixture.service->playOneShot({fixture.sound, "source", 0}));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds));
    CHECK(fixture.device->statistics().started == 33);
}
TEST_CASE("Listener world orientation sets pan independently of its scale") {
    Fixture fixture;
    const auto listener = *fixture.world->find("listener");
    Trs local;
    local.position = {2, 3, 4};
    local.rotation = glm::angleAxis(glm::radians(90.F), glm::vec3(0, 1, 0));
    local.scale = glm::vec3(3);
    REQUIRE(fixture.world->teleport(listener, local));
    REQUIRE(fixture.world->propagate());
    auto result = fixture.service->listener(*fixture.world);
    REQUIRE(result);
    REQUIRE(result->has_value());
    const auto heard = result->value_or(audio::Listener{});
    CHECK(heard.position == local.position);
    CHECK(heard.right.x == doctest::Approx(0).epsilon(.00001));
    CHECK(heard.right.z == doctest::Approx(-1).epsilon(.00001));
    CHECK(glm::length(heard.right) == doctest::Approx(1));
    REQUIRE(fixture.service->stop());
    fixture.world->registry().get<AudioListener>(listener).enabled = false;
    CHECK_FALSE(fixture.service->start(*fixture.world));
    CHECK(fixture.device->paused());
}
TEST_CASE("Stable scene audio updates and output refills allocate no C++ memory") {
    Fixture fixture;
    for (std::uint64_t tick = 0; tick < 8; ++tick)
        fixture.step(tick);
    const auto voice = fixture.service->sourceVoice("source");
    std::array<float, static_cast<std::size_t>(core::kAudioBlockFrames) * 2> samples{};
    bool succeeded = true;
    testing::beginAllocationProbe();
    for (std::uint64_t tick = 8; tick < 128 && succeeded; ++tick) {
        fixture.world->beginStep();
        succeeded = bool(fixture.service->beginTick(tick)) &&
                    bool(scene::advanceAudio(*fixture.world, core::kFixedStepSeconds)) &&
                    bool(fixture.world->propagate()) &&
                    bool(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds)) &&
                    bool(audio::detail::Access::readVoice(*fixture.device, voice, samples)) &&
                    bool(fixture.service->refill(*fixture.world));
    }
    const auto allocations = testing::endAllocationProbe();
    REQUIRE(succeeded);
    CHECK(allocations == 0);
}
