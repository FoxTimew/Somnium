// Tests the production scene/audio bridge without a window or physical output device.
// Persistent IDs, fixed clocks and bounded requests survive complete World reconstruction.
#include "allocation_probe.hpp"
#include "fixtures.hpp"
#include "play_session.hpp"
#include "scene_audio.hpp"
#include <algorithm>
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
struct RestartGame final : Gameplay {
    Result<void> start(scene::World&, const StartContext&) override {
        return {};
    }
    Result<void> applicationUpdate(scene::World&, const FixedUpdate&, GameCommands&) override {
        return tl::unexpected(Error{ErrorCode::InvalidState, "Boundary-only restart fixture"});
    }
    Result<ServiceState> serviceState(const scene::World&) const override {
        return ServiceState{};
    }
    Result<void> afterRestart(scene::World&, std::uint32_t, GameCommands& commands) override {
        return commands.pause(false);
    }
    Result<void> fixedUpdate(scene::World&, const FixedUpdate&) override {
        return tl::unexpected(Error{ErrorCode::InvalidState, "Restart must not simulate"});
    }
    Result<void> emitInterface(const scene::World&, ui::Context&) const override {
        return tl::unexpected(Error{ErrorCode::InvalidState, "No interface in audio fixture"});
    }
    void stop(scene::World&) override {}
};
} // namespace
TEST_CASE("Failed restart asset or codec leaves World requests and scene voices intact") {
    for (bool badAsset : {false, true}) {
        Fixture fixture;
        RestartGame game;
        auto mapping = input::Configuration::parse(R"({"version":2,"actions":[],"axes":[],
            "contexts":[{"name":"Game","actions":[],"axes":[]}]})");
        REQUIRE(mapping);
        input::Input input(std::move(*mapping));
        PlaySession play(fixture.world, game, fixture.codecs, input, &fixture.assets,
                         fixture.service.get(), fixture.service.get());
        REQUIRE(play.reset(0));
        GameCommands capture;
        REQUIRE(capture.captureInitial());
        REQUIRE(play.apply(capture));
        auto document = scene::Json::parse(play.initial()->canonical);
        for (auto& entity : document["entities"])
            if (entity["id"] == "source") {
                auto& source = entity["components"]["somnium.AudioSource"];
                if (badAsset)
                    source["data"]["sound"] = "missing.wav";
                else
                    source["version"] = 999;
            }
        play.initial()->canonical = document.dump();
        const auto* address = fixture.world.get();
        const auto before = *scene::snapshot(*fixture.world, fixture.codecs);
        const auto voice = fixture.service->sourceVoice("source");
        const auto started = fixture.device->statistics().started;
        GameCommands restart;
        REQUIRE(restart.restart());
        CHECK_FALSE(play.apply(restart));
        CHECK(fixture.world.get() == address);
        CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == before.canonical);
        CHECK(scene::snapshot(*fixture.world, fixture.codecs)->temporal == before.temporal);
        CHECK(*fixture.world->soundPath(fixture.sound) == "mono.wav");
        CHECK(fixture.service->sourceVoice("source") == voice);
        CHECK(fixture.device->statistics().started == started);
        CHECK(fixture.sounds.manager.get(fixture.sound));
        REQUIRE(fixture.service->stop());
        fixture.world.reset();
        CHECK_FALSE(fixture.sounds.manager.state(fixture.sound));
    }
}
TEST_CASE("Paused scene audio keeps queues and gameplay clocks while interface events play") {
    Fixture fixture;
    fixture.step(0);
    const auto voice = fixture.service->sourceVoice("source");
    const auto queued = *audio::detail::Access::queuedFrames(*fixture.device, voice);
    const auto before = *scene::snapshot(*fixture.world, fixture.codecs);
    REQUIRE(fixture.service->pauseGameplay(true));
    for (std::uint64_t tick = 1; tick <= 120; ++tick) {
        REQUIRE(fixture.service->beginTick(tick));
        if (tick == 1) {
            SoundEvent event{fixture.sound, "source"};
            event.spatial = false;
            CHECK_FALSE(fixture.service->playOneShot(event));
            event.usage = core::AudioUsage::Interface;
            REQUIRE(fixture.service->playOneShot(event));
        }
        REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds, false));
        REQUIRE(fixture.service->refill(*fixture.world));
        CHECK(*audio::detail::Access::queuedFrames(*fixture.device, voice) == queued);
    }
    CHECK(fixture.device->statistics().started == 2);
    CHECK(fixture.service->sourceVoice("source") == voice);
    CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == before.canonical);
    REQUIRE(fixture.service->pauseGameplay(false));
    fixture.step(121);
    CHECK(fixture.service->sourceVoice("source") == voice);
    CHECK(fixture.device->statistics().underruns == 0);
}
TEST_CASE("Scene restart preserves current interface requests and application gain mute") {
    Fixture fixture;
    REQUIRE(fixture.device->setSettings({.25F, true}));
    REQUIRE(fixture.service->beginTick(0));
    SoundEvent event{fixture.sound, "source"};
    event.spatial = false;
    event.usage = core::AudioUsage::Interface;
    REQUIRE(fixture.service->playOneShot(event));
    const auto oldVoice = fixture.service->sourceVoice("source");
    REQUIRE(fixture.service->restart(*fixture.world, true));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds, false));
    CHECK(fixture.service->sourceVoice("source") != oldVoice);
    CHECK(fixture.device->statistics().started == 3);
    CHECK(fixture.device->settings() == audio::Settings{.25F, true});
    REQUIRE(fixture.service->beginTick(1));
    fixture.service->cancelTick();
    REQUIRE(fixture.service->beginTick(2));
    REQUIRE(fixture.service->completeStep(*fixture.world, core::kFixedStepSeconds, false));
}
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
