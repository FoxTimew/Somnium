// Checks deterministic clocks and handles, then compares real unbound SDL stream output.
// No window, GPU or output device is needed by these tests.
#include "fixtures.hpp"
#include <SDL3/SDL_audio.h>
#include <array>
#include <doctest/doctest.h>
#include <limits>
#include <somnium/audio/native.hpp>
#include <somnium/audio/voice_pool.hpp>

namespace {
using namespace somnium;
using namespace somnium::audio;
using detail::Access;
VoiceState sample(bool loop = false) {
    return {{{0, 1}, {}, 0, loop}, 1.0};
}
} // namespace
TEST_CASE("Voice clocks and generations do not depend on output consumption") {
    detail::VoicePool first, delayed;
    const auto a = first.play(sample());
    const auto b = delayed.play(sample());
    REQUIRE(a);
    REQUIRE(b);
    for (int tick = 0; tick < 4; ++tick) {
        REQUIRE(first.advance(0.25));
        REQUIRE(delayed.advance(0.25));
        CHECK(first.contains(*a) == delayed.contains(*b));
    }
    CHECK_FALSE(first.contains(*a));
    CHECK_FALSE(first.state(*a));
    CHECK_FALSE(first.stop(*a));
    auto next = first.play(sample(true));
    REQUIRE(next);
    CHECK(next->index == a->index);
    CHECK(next->generation != a->generation);
    REQUIRE(first.advance(12.5));
    CHECK(first.state(*next)->playback.time == 12.5);
    CHECK_FALSE(first.advance(-1));
    CHECK_FALSE(first.advance(std::numeric_limits<double>::infinity()));
    CHECK(first.state(*next)->playback.time == 12.5);
}
TEST_CASE("Gameplay pause freezes only its clocks in the common voice pool") {
    detail::VoicePool pool;
    auto gameplay = sample(true);
    auto interface = sample(true);
    interface.playback.usage = core::AudioUsage::Interface;
    auto gameVoice = pool.play(gameplay), uiVoice = pool.play(interface);
    REQUIRE(gameVoice);
    REQUIRE(uiVoice);
    REQUIRE(pool.advance(.25));
    for (int tick = 0; tick < 120; ++tick)
        REQUIRE(pool.advance(core::kFixedStepSeconds, true));
    CHECK(pool.state(*gameVoice)->playback.time == .25);
    CHECK(pool.state(*uiVoice)->playback.time == doctest::Approx(2.25));
    REQUIRE(pool.advance(.25));
    CHECK(pool.state(*gameVoice)->playback.time == .5);
    for (std::size_t index = 2; index < core::kMaxAudioVoices; ++index)
        REQUIRE(pool.play(index % 2 ? gameplay : interface));
    CHECK_FALSE(pool.play(interface));
    CHECK_FALSE(pool.play(gameplay));
    CHECK(pool.active() == core::kMaxAudioVoices);
    interface.playback.usage = static_cast<core::AudioUsage>(99);
    CHECK_FALSE(pool.play(interface));
}
TEST_CASE("Offline gameplay suspension keeps the exact next sample and never refills its queue") {
    testing::Sounds sounds;
    auto ramp = sounds.manager.acquire("ramp.wav");
    REQUIRE(ramp);
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    auto& device = **created;
    REQUIRE(device.prepare(*ramp));
    auto gameplay = device.play({*ramp, {}, 0, true});
    auto interface = device.play({*ramp, {}, 0, true, core::AudioUsage::Interface});
    REQUIRE(gameplay);
    REQUIRE(interface);
    REQUIRE(device.refill({}));
    std::array<float, 126> first{};
    REQUIRE(*Access::readVoice(device, *gameplay, first) == first.size());
    const auto queue = *Access::queuedFrames(device, *gameplay);
    const auto started = device.statistics().started;
    REQUIRE(device.setGameplayPaused(true));
    for (int tick = 0; tick < 120; ++tick) {
        REQUIRE(device.advance(core::kFixedStepSeconds));
        REQUIRE(device.refill({}));
        std::array<float, 1600> samples{};
        REQUIRE(*Access::readVoice(device, *interface, samples) == samples.size());
        CHECK(*Access::queuedFrames(device, *gameplay) == queue);
    }
    CHECK(device.state(*gameplay)->playback.time == 0);
    CHECK(device.state(*interface)->playback.time == doctest::Approx(2));
    REQUIRE(device.setGameplayPaused(false));
    std::array<float, 256> resumed{};
    REQUIRE(*Access::readVoice(device, *gameplay, resumed) == resumed.size());
    for (std::size_t i = 0; i < resumed.size(); ++i)
        CHECK(resumed[i] == static_cast<float>((63 + i / 2) % 256) / 512.F);
    CHECK(device.statistics().started == started);
    CHECK(device.statistics().underruns == 0);
    REQUIRE(device.advance(core::kFixedStepSeconds));
    CHECK(device.state(*gameplay)->playback.time == core::kFixedStepSeconds);
}
TEST_CASE("Voice capacity refuses the thirty-third voice without stealing") {
    detail::VoicePool pool;
    std::array<Voice, core::kMaxAudioVoices> voices{};
    for (auto& voice : voices) {
        auto result = pool.play(sample(true));
        REQUIRE(result);
        voice = *result;
    }
    auto rejected = pool.play(sample());
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code == ErrorCode::CapacityExceeded);
    REQUIRE(pool.stop(voices[7]));
    auto reused = pool.play(sample());
    REQUIRE(reused);
    CHECK(reused->index == 7);
    CHECK(reused->generation != voices[7].generation);
    for (std::size_t index = 0; index < voices.size(); ++index)
        CHECK(pool.contains(voices[index]) == (index != 7));
}
TEST_CASE("Transition prefill is bounded and never changes normal queue or logical time") {
    testing::Sounds sounds;
    auto handle = sounds.manager.acquire("mono.wav");
    REQUIRE(handle);
    auto output = Access::create(sounds.manager, true);
    REQUIRE(output);
    auto& device = **output;
    REQUIRE(device.prepare(*handle));
    auto voice = device.play({*handle, {}, 0, true});
    REQUIRE(voice);
    REQUIRE(device.refill({}));
    const auto normal = core::kAudioBlockFrames * core::kAudioQueueBlocks;
    CHECK(*Access::queuedFrames(device, *voice) == normal);
    CHECK_FALSE(device.prefill({}, 0));
    CHECK_FALSE(device.prefill({}, core::kAudioPrefillLimitFrames + 1));
    REQUIRE(device.prefill({}, core::kAudioModulePrefillFrames));
    CHECK(*Access::queuedFrames(device, *voice) == core::kAudioModulePrefillFrames);
    REQUIRE(device.prefill({}, core::kAudioModulePrefillFrames));
    CHECK(*Access::queuedFrames(device, *voice) == core::kAudioModulePrefillFrames);
    REQUIRE(device.refill({}));
    CHECK(*Access::queuedFrames(device, *voice) == core::kAudioModulePrefillFrames);
    CHECK(device.state(*voice)->playback.time == 0);
    std::array<float, static_cast<std::size_t>(core::kAudioBlockFrames) * 2> block{};
    while (*Access::queuedFrames(device, *voice) > normal) {
        auto consumed = Access::readVoice(device, *voice, block);
        REQUIRE(consumed);
        REQUIRE(*consumed > 0);
        REQUIRE(device.refill({}));
    }
    for (int round = 0; round < 20; ++round) {
        REQUIRE(Access::readVoice(device, *voice, block));
        REQUIRE(device.refill({}));
        CHECK(*Access::queuedFrames(device, *voice) == normal);
    }
    CHECK(device.statistics().started == 1);
    CHECK(device.state(*voice)->playback.time == 0);
}
TEST_CASE("Voice completion occurs on the exact fixed-step boundary despite roundoff") {
    detail::VoicePool tinyPool;
    auto tiny = sample();
    tiny.duration = core::kAudioClockToleranceSeconds / 2;
    auto tinyVoice = tinyPool.play(tiny);
    REQUIRE(tinyVoice);
    REQUIRE(tinyPool.advance(0));
    CHECK(tinyPool.contains(*tinyVoice));
    for (const auto ticks : {6, 12, 30, 120}) {
        detail::VoicePool pool;
        auto source = sample();
        source.duration = static_cast<double>(ticks) / 60.0;
        auto voice = pool.play(source);
        REQUIRE(voice);
        for (int tick = 1; tick < ticks; ++tick) {
            REQUIRE(pool.advance(core::kFixedStepSeconds));
            CHECK(pool.contains(*voice));
        }
        REQUIRE(pool.advance(core::kFixedStepSeconds));
        CHECK_FALSE(pool.contains(*voice));
    }
    detail::VoicePool pool;
    auto voice = pool.play(sample());
    REQUIRE(voice);
    REQUIRE(pool.advance(1.0 - 2 * core::kAudioClockToleranceSeconds));
    CHECK(pool.contains(*voice));
    REQUIRE(pool.advance(2 * core::kAudioClockToleranceSeconds));
    CHECK_FALSE(pool.contains(*voice));
}
TEST_CASE("Invalid voice requests and application gains leave existing playback unchanged") {
    detail::VoicePool pool;
    auto running = pool.play(sample(true));
    REQUIRE(running);
    auto invalid = sample();
    invalid.playback.time = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(pool.play(invalid));
    invalid = sample();
    invalid.playback.time = 1;
    CHECK_FALSE(pool.play(invalid));
    invalid = sample();
    invalid.duration = 0;
    CHECK_FALSE(pool.play(invalid));
    Source source;
    source.gain = core::kMaxAudioGain + 1;
    CHECK_FALSE(pool.update(*running, source));
    CHECK(pool.state(*running)->playback.source.gain == 1);
    CHECK(pool.active() == 1);
    testing::Sounds sounds;
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    REQUIRE((*created)->setSettings({0.5F, true}));
    CHECK_FALSE((*created)->setSettings({-1, false}));
    CHECK_FALSE((*created)->setSettings({std::numeric_limits<float>::quiet_NaN(), false}));
    CHECK((*created)->settings() == Settings{0.5F, true});
}
TEST_CASE("Prepared sound capacity is bounded and stale generations are reclaimed cold") {
    testing::Sounds sounds;
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    std::array<assets::SoundHandle, core::kMaxPreparedSounds> handles{};
    for (std::size_t index = 0; index < handles.size(); ++index) {
        auto requested = sounds.manager.acquire("sound-" + std::to_string(index) + ".wav");
        REQUIRE(requested);
        handles[index] = *requested;
        REQUIRE((*created)->prepare(*requested));
    }
    auto overflow = sounds.manager.acquire("overflow.wav");
    REQUIRE(overflow);
    auto rejected = (*created)->prepare(*overflow);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code == ErrorCode::CapacityExceeded);
    REQUIRE(sounds.manager.release(handles[0]));
    REQUIRE((*created)->prepare(*overflow));
    CHECK_FALSE((*created)->play({handles[0]}));
    CHECK((*created)->play({*overflow}));
}
TEST_CASE("Spatial stereo gains use linear distance and listener-relative pan") {
    Source source;
    source.spatial = true;
    source.minDistance = 1;
    source.maxDistance = 9;
    auto center = spatialGains(source, {});
    REQUIRE(center);
    CHECK(center->left == 0.5F);
    CHECK(center->right == 0.5F);
    source.position = {5, 0, 0};
    auto right = spatialGains(source, {});
    REQUIRE(right);
    CHECK(right->left == 0);
    CHECK(right->right == 0.5F);
    auto left = spatialGains(source, {{0, 0, 0}, {-1, 0, 0}});
    REQUIRE(left);
    CHECK(left->left == 0.5F);
    CHECK(left->right == 0);
    source.position = {0, 0, -1};
    CHECK(spatialGains(source, {})->left == 0.5F);
    source.position = {0, 0, -9};
    CHECK(spatialGains(source, {})->left == 0);
    source.position = {0, 0, -12};
    CHECK(spatialGains(source, {})->left == 0);
    source.spatial = false;
    CHECK(spatialGains(source, {})->left == 1);
    source.maxDistance = source.minDistance;
    CHECK_FALSE(spatialGains(source, {}));
    source.maxDistance = 9;
    source.gain = -1;
    CHECK_FALSE(spatialGains(source, {}));
    source.gain = 1;
    CHECK_FALSE(spatialGains(source, {{0, 0, 0}, {2, 0, 0}}));
    source.position.x = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(spatialGains(source, {}));
}
TEST_CASE("Prepared voices retain assets and replacement purges the old queue") {
    testing::Sounds sounds;
    auto handle = sounds.manager.acquire("mono.wav");
    REQUIRE(handle);
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    auto& device = **created;
    CHECK_FALSE(device.play({*handle}));
    REQUIRE(device.prepare(*handle));
    auto voice = device.play({*handle});
    REQUIRE(voice);
    REQUIRE(sounds.manager.release(*handle));
    CHECK(sounds.manager.get(*handle));
    REQUIRE(device.refill({}));
    CHECK(*Access::queuedFrames(device, *voice) == 2048);
    REQUIRE(device.advance(1));
    CHECK_FALSE(device.contains(*voice));
    CHECK(device.statistics().draining == 1);
    auto next = device.play({*handle, {}, 0, true});
    REQUIRE(next);
    CHECK(next->index == voice->index);
    CHECK(next->generation != voice->generation);
    CHECK(*Access::queuedFrames(device, *next) == 0);
    REQUIRE(device.stop(*next));
    CHECK_FALSE(sounds.manager.get(*handle));
    CHECK_FALSE(device.play({*handle}));
}
TEST_CASE("Offline stream mix and spatialization match exact binary gains") {
    testing::Sounds sounds;
    auto handle = sounds.manager.acquire("mono.wav");
    REQUIRE(handle);
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    auto& device = **created;
    REQUIRE(device.prepare(*handle));
    Source source;
    source.gain = 0.5F;
    source.spatial = true;
    source.position = {5, 0, 0};
    source.minDistance = 1;
    source.maxDistance = 9;
    auto first = device.play({*handle, source, 0, true});
    REQUIRE(first);
    source.gain = 0.25F;
    auto second = device.play({*handle, source, 0, true});
    REQUIRE(second);
    std::array<float, 2048> a{}, b{};
    for (int round = 0; round < 100; ++round) {
        REQUIRE(device.refill({}));
        REQUIRE(*Access::readVoice(device, *first, a) == a.size());
        REQUIRE(*Access::readVoice(device, *second, b) == b.size());
        REQUIRE(SDL_MixAudio(reinterpret_cast<Uint8*>(a.data()),
                             reinterpret_cast<const Uint8*>(b.data()), SDL_AUDIO_F32,
                             static_cast<Uint32>(sizeof(a)), 1));
        for (std::size_t frame = 0; frame < a.size() / 2; ++frame) {
            CHECK(a[frame * 2] == 0);
            CHECK(a[frame * 2 + 1] == 0.1875F);
        }
        REQUIRE(device.advance(1024.0 / 48000.0));
    }
    CHECK(device.state(*first)->playback.time > 2);
    CHECK(device.statistics().underruns == 0);
}
TEST_CASE("Stereo sources remain nonspatial and one-shot tails drain exactly") {
    testing::Sounds sounds;
    auto stereo = sounds.manager.acquire("stereo.wav");
    REQUIRE(stereo);
    auto shortSound = sounds.manager.acquire("short.wav");
    REQUIRE(shortSound);
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    auto& device = **created;
    REQUIRE(device.prepare(*stereo));
    REQUIRE(device.prepare(*shortSound));
    Source source;
    source.spatial = true;
    CHECK_FALSE(device.play({*stereo, source}));
    source.spatial = false;
    auto voice = device.play({*stereo, source});
    REQUIRE(voice);
    REQUIRE(device.refill({}));
    std::array<float, 16> output{};
    REQUIRE(*Access::readVoice(device, *voice, output) == output.size());
    CHECK(output[0] == 0.5F);
    CHECK(output[1] == -0.25F);
    REQUIRE(device.stop(*voice));
    voice = device.play({*shortSound});
    REQUIRE(voice);
    REQUIRE(sounds.manager.release(*shortSound));
    REQUIRE(device.refill({}));
    REQUIRE(device.advance(0.1));
    CHECK_FALSE(device.contains(*voice));
    CHECK(sounds.manager.get(*shortSound));
    REQUIRE(*Access::readVoice(device, *voice, output) == output.size());
    REQUIRE(*Access::readVoice(device, *voice, output) == 0);
    REQUIRE(device.refill({}));
    CHECK_FALSE(sounds.manager.get(*shortSound));
}
TEST_CASE("Cold resampling is checked independently of the exact same-rate oracle") {
    testing::Sounds sounds;
    auto handle = sounds.manager.acquire("resample.wav");
    REQUIRE(handle);
    auto created = Access::create(sounds.manager, true);
    REQUIRE(created);
    auto& device = **created;
    REQUIRE(device.prepare(*handle));
    auto voice = device.play({*handle});
    REQUIRE(voice);
    std::array<float, 2048> output{};
    std::size_t frames = 0;
    double maxError = 0;
    for (;;) {
        REQUIRE(device.refill({}));
        auto read = Access::readVoice(device, *voice, output);
        REQUIRE(read);
        if (*read == 0)
            break;
        for (std::size_t frame = 0; frame < *read / 2; ++frame) {
            const auto absolute = frames + frame;
            if (absolute < 64 || absolute >= 48000 - 64)
                continue;
            const double expected =
                0.5 * std::sin(2 * 3.141592653589793 * 200 * static_cast<double>(absolute) / 48000);
            maxError = std::max(maxError, std::abs(output[frame * 2] - expected));
            CHECK(output[frame * 2] == output[frame * 2 + 1]);
        }
        frames += *read / 2;
    }
    CHECK(frames == 48000);
    CHECK(maxError < 0.002);
}
