// Exercises the integrated output on a dummy or explicitly requested real device.
// Memory interception and the postmix observer are test-only, outside shipping binaries.
#include "allocation_probe.hpp"
#include "audio_observer.hpp"
#include "fixtures.hpp"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <somnium/audio/native.hpp>

namespace {
using namespace somnium;
using namespace somnium::audio;
std::atomic<bool> observing{false};
std::atomic<std::uint64_t> allocations{0};
void count() {
    if (observing.load(std::memory_order_relaxed))
        allocations.fetch_add(1, std::memory_order_relaxed);
}
void* SDLCALL trackedMalloc(std::size_t bytes) {
    count();
    return std::malloc(bytes);
}
void* SDLCALL trackedCalloc(std::size_t number, std::size_t bytes) {
    count();
    return std::calloc(number, bytes);
}
void* SDLCALL trackedRealloc(void* pointer, std::size_t bytes) {
    count();
    return std::realloc(pointer, bytes);
}
void SDLCALL trackedFree(void* pointer) {
    std::free(pointer);
}
void require(bool condition, const char* operation) {
    if (!condition) {
        std::fprintf(stderr, "%s: %s\n", operation, SDL_GetError());
        std::exit(1);
    }
}
template <typename T> T take(Result<T> result) {
    if (!result) {
        std::fprintf(stderr, "%s\n", result.error().message.c_str());
        std::exit(1);
    }
    return std::move(*result);
}
void check(Result<void> result) {
    if (!result) {
        std::fprintf(stderr, "%s\n", result.error().message.c_str());
        std::exit(1);
    }
}
void pump(Device& device, std::uint64_t milliseconds) {
    const auto deadline = SDL_GetTicksNS() + milliseconds * 1'000'000;
    while (SDL_GetTicksNS() < deadline) {
        check(device.refill({}));
        SDL_Delay(1);
    }
}
void signal(Device& device, const audio::testing::Observer& observer) {
    const auto deadline = SDL_GetTicksNS() + 2'000'000'000;
    while (!observer.read().firstSignalNs && SDL_GetTicksNS() < deadline) {
        check(device.refill({}));
        SDL_Delay(1);
    }
    require(observer.read().firstSignalNs != 0, "Signal did not reach postmix");
}
nlohmann::json gameplayPause(Device& device, audio::testing::Observer& observer,
                             assets::SoundHandle sound, bool exact) {
    check(device.stopAll());
    check(device.setSettings({1, false}));
    const auto gameplay = take(device.play({sound, {{0, 0, 0}, .03125F}, 0, true}));
    const auto interface =
        take(device.play({sound, {{0, 0, 0}, .015625F}, 0, true, core::AudioUsage::Interface}));
    pump(device, 100);
    const auto started = device.statistics().started;
    const auto underruns = device.statistics().underruns;
    const auto wait = std::max<std::uint64_t>(
        80, (3000ULL * device.info().bufferFrames + device.info().sampleRate - 1) /
                device.info().sampleRate);
    std::array<double, 20> suspension{}, resumption{};
    std::uint64_t silent = 0;
    for (std::size_t sample = 0; sample < suspension.size(); ++sample) {
        check(device.refill({}));
        auto begin = SDL_GetTicksNS();
        check(device.setGameplayPaused(true));
        suspension[sample] = static_cast<double>(SDL_GetTicksNS() - begin) / 1'000'000.;
        const auto queue = take(detail::Access::queuedFrames(device, gameplay));
        const auto time = take(device.state(gameplay)).playback.time;
        pump(device, wait);
        check(observer.reset(exact ? std::optional<float>(.0078125F) : std::nullopt));
        pump(device, wait);
        const auto paused = observer.read();
        require(paused.callbacks && paused.signalSamples && !paused.incorrectSamples &&
                    !paused.silentFrames,
                "Interface output stopped or gameplay remained audible during suspension");
        require(take(detail::Access::queuedFrames(device, gameplay)) == queue,
                "Suspension consumed or refilled gameplay queue");
        check(device.advance(core::kFixedStepSeconds));
        require(take(device.state(gameplay)).playback.time == time &&
                    take(device.state(interface)).playback.time > time,
                "Suspension advanced gameplay clock or froze interface clock");
        begin = SDL_GetTicksNS();
        check(device.setGameplayPaused(false));
        resumption[sample] = static_cast<double>(SDL_GetTicksNS() - begin) / 1'000'000.;
        pump(device, wait);
        check(observer.reset(exact ? std::optional<float>(.0234375F) : std::nullopt));
        pump(device, wait);
        const auto resumed = observer.read();
        require(resumed.callbacks && resumed.signalSamples && !resumed.incorrectSamples,
                "Gameplay output did not resume with interface output");
        silent += resumed.silentFrames + paused.silentFrames;
        require(device.statistics().underruns == underruns && !silent,
                "Suspension/resumption caused an underrun");
    }
    // A real SDL error, rather than a replacement implementation of BindAudioStreams.
    check(device.setGameplayPaused(true));
    const auto queue = take(detail::Access::queuedFrames(device, gameplay));
    const auto original =
        detail::Access::exchangeBindingDevice(device, SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    const auto rejected = device.setGameplayPaused(false);
    (void)detail::Access::exchangeBindingDevice(device, original);
    require(!rejected && device.gameplayPaused() &&
                take(detail::Access::queuedFrames(device, gameplay)) == queue,
            "Failed resume changed the paused state or its queue");
    check(device.setGameplayPaused(false));
    pump(device, wait);
    require(device.statistics().started == started, "Pause restarted a voice");
    const auto p95 = [](auto samples) {
        std::sort(samples.begin(), samples.end());
        return samples[18];
    };
    nlohmann::json report{{"suspension_ms", suspension},
                          {"resumption_ms", resumption},
                          {"suspension_p95_ms", p95(suspension)},
                          {"resumption_p95_ms", p95(resumption)},
                          {"underruns", device.statistics().underruns - underruns},
                          {"silent_frames", silent},
                          {"queue_and_voice_preserved", true},
                          {"interface_continuous", true},
                          {"bind_failure_preserves_pause", true},
                          {"scope", "SDL atomic stream binding and postmix; not acoustic output"}};
    check(device.stopAll());
    return report;
}
} // namespace
int main(int argc, char** argv) {
    require(argc == 3, "usage: somnium_audio_output dummy|real result.json");
    const std::string mode = argv[1];
    require(mode == "dummy" || mode == "real", "Unknown audio proof mode");
    require(SDL_SetMemoryFunctions(trackedMalloc, trackedCalloc, trackedRealloc, trackedFree),
            "Install allocation observation");
    observing.store(true);
    auto* sdlWitness = SDL_malloc(16);
    observing.store(false);
    require(sdlWitness && allocations.load() > 0, "SDL allocation observation is inactive");
    SDL_free(sdlWitness);
    somnium::testing::beginAllocationProbe();
    auto* cppWitness = ::operator new(16);
    const auto witnessed = somnium::testing::endAllocationProbe();
    ::operator delete(cppWitness);
    require(witnessed > 0, "C++ allocation observation is inactive");
    if (mode == "dummy")
        require(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE),
                "Select dummy audio driver");
    audio::testing::Sounds sounds;
    auto mono = take(sounds.manager.acquire("mono.wav"));
    auto quiet = take(sounds.manager.acquire("quiet.wav"));
    auto device = take(Device::create(sounds.manager));
    require(mode == "dummy" ? device->info().driver == "dummy"
                            : device->info().driver != "dummy" && device->info().driver != "disk",
            "Unexpected audio driver");
    check(device->prepare(mono));
    check(device->prepare(quiet));
    auto observer = take(audio::testing::Observer::create(*device));
    nlohmann::json report = {
        {"version", 1},
        {"mode", mode},
        {"driver", device->info().driver},
        {"device", device->info().name},
        {"frequency", device->info().sampleRate},
        {"channels", device->info().channels},
        {"buffer_frames", device->info().bufferFrames},
        {"buffer_ms", 1000.0 * device->info().bufferFrames / device->info().sampleRate}};
    if (mode == "dummy") {
        check(device->setSettings({0.5F, false}));
        Source source;
        source.gain = 0.25F;
        const auto first = take(device->play({mono, source}));
        const auto second = take(device->play({mono, source}));
        check(observer->reset(0.125F));
        check(device->refill({}));
        check(device->setPaused(false));
        signal(*device, *observer);
        pump(*device, 1100);
        const auto observed = observer->read();
        require(observed.exactSamples == 96000 && observed.incorrectSamples == 0,
                "Device mix differs from two-source closed form");
        check(device->advance(1));
        check(device->refill({}));
        require(!device->contains(first) && !device->contains(second) &&
                    device->statistics().draining == 0,
                "One-shots did not finish and release");
        report["device_mix_exact_samples"] = observed.exactSamples;
        check(device->setPaused(true));
        check(device->stopAll());
    }
    check(device->setSettings({1, false}));
    const auto loop = take(device->play({quiet, {}, 0, true}));
    check(device->refill({}));
    check(device->setPaused(false));
    signal(*device, *observer);
    pump(*device, 120);
    check(observer->reset());
    const auto queueBeforePause = take(detail::Access::queuedFrames(*device, loop));
    check(device->setPaused(true));
    SDL_Delay(70);
    require(take(detail::Access::queuedFrames(*device, loop)) <= queueBeforePause,
            "Paused queue grew unexpectedly");
    const auto pausedQueue = take(detail::Access::queuedFrames(*device, loop));
    SDL_Delay(70);
    require(take(detail::Access::queuedFrames(*device, loop)) == pausedQueue &&
                device->contains(loop),
            "Pause consumed queue or invalidated voice");
    check(device->setPaused(false));
    pump(*device, 120);
    check(device->setSettings({0.5F, true}));
    pump(*device, 80);
    check(observer->reset());
    pump(*device, 100);
    require(observer->read().callbacks > 0 && observer->read().signalSamples == 0,
            "Muted device emitted samples");
    require(device->settings() == Settings{0.5F, true}, "Mute changed the remembered master gain");
    check(device->setSettings({0.5F, false}));
    signal(*device, *observer);
    report["pause_preserves_voice"] = true;
    report["mute_exact"] = true;
    check(device->stopAll());
    report["gameplay_pause"] = gameplayPause(*device, *observer, mono, mode == "dummy");
    std::array<Voice, core::kMaxAudioVoices> voices{};
    Source low;
    low.gain = 0.02F;
    for (auto& voice : voices)
        voice = take(device->play({quiet, low, 0, true}));
    require(!device->play({quiet}), "Saturated device stole a voice");
    pump(*device, 600);
    const auto prefillBefore = device->statistics().underruns;
    const auto prefillBegin = SDL_GetTicksNS();
    check(device->prefill({}, core::kAudioModulePrefillFrames));
    report["transition_prefill_32_ms"] =
        static_cast<double>(SDL_GetTicksNS() - prefillBegin) / 1000000.0;
    require(device->statistics().underruns == prefillBefore,
            "Prefilling early voices starved later voices");
    report["transition_prefill_frames"] = core::kAudioModulePrefillFrames;
    const auto drainDeadline = SDL_GetTicksNS() + 6000000000ULL;
    const auto normal = core::kAudioBlockFrames * core::kAudioQueueBlocks;
    const auto aboveNormal = [&] {
        return std::any_of(voices.begin(), voices.end(), [&](Voice voice) {
            return take(detail::Access::queuedFrames(*device, voice)) > normal;
        });
    };
    while (aboveNormal() && SDL_GetTicksNS() < drainDeadline)
        pump(*device, 2);
    for (const auto voice : voices)
        require(take(detail::Access::queuedFrames(*device, voice)) <= normal,
                "Transition queue did not return to its normal bound");
    pump(*device, 100);
    allocations.store(0);
    observing.store(true);
    somnium::testing::beginAllocationProbe();
    for (int tick = 0; tick < 400; ++tick) {
        check(device->advance(0.002));
        check(device->refill({}));
        if (tick % 40 == 0) {
            check(device->stop(voices[0]));
            voices[0] = take(device->play({quiet, low, 0, true}));
        }
        SDL_Delay(2);
    }
    const auto cppAllocations = somnium::testing::endAllocationProbe();
    observing.store(false);
    const auto sdlAllocations = allocations.load();
    report["steady_cpp_allocations"] = cppAllocations;
    report["steady_sdl_allocations"] = sdlAllocations;
    require(cppAllocations == 0 && sdlAllocations == 0, "Active warmed voices allocated");
    const auto before = device->statistics();
    SDL_Delay(120);
    check(device->refill({}));
    const auto after = device->statistics();
    require(after.underruns > before.underruns &&
                after.blocks - before.blocks <=
                    static_cast<std::uint64_t>(core::kMaxAudioVoices) * core::kAudioQueueBlocks,
            "Starvation was not counted or catch-up exceeded its bound");
    for (auto voice : voices)
        require(take(detail::Access::queuedFrames(*device, voice)) <=
                    core::kAudioBlockFrames * core::kAudioQueueBlocks,
                "Queue exceeded normal bound");
    report["injected_delay_ms"] = 120;
    report["injected_underruns"] = after.underruns - before.underruns;
    report["max_voices"] = core::kMaxAudioVoices;
    report["normal_queue_frames"] = core::kAudioBlockFrames * core::kAudioQueueBlocks;
    check(device->stopAll());
    std::vector<double> latency;
    latency.reserve(20);
    for (int trial = 0; trial < 20; ++trial) {
        SDL_Delay(30);
        check(observer->reset());
        const auto start = SDL_GetTicksNS();
        const auto voice = take(device->play({quiet}));
        check(device->refill({}));
        signal(*device, *observer);
        latency.push_back(static_cast<double>(observer->read().firstSignalNs - start) /
                          1'000'000.0);
        check(device->stop(voice));
    }
    report["enqueue_to_postmix_ms"] = latency;
    std::sort(latency.begin(), latency.end());
    report["latency_min_ms"] = latency.front();
    report["latency_median_ms"] = (latency[9] + latency[10]) * 0.5;
    report["latency_p95_ms"] = latency[18];
    report["latency_max_ms"] = latency.back();
    report["latency_scope"] = "play/refill to SDL postmix; not acoustic output";
    report["status"] = "validated";
    observer.reset();
    device.reset();
    std::ofstream output(argv[2]);
    output << report.dump(2) << '\n';
    require(output.good(), "Write integrated audio proof");
    std::puts(report.dump(2).c_str());
}
