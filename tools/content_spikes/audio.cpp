// Isolated SDL audio experiment: main-thread queues, offline mix and postmix timing.
// Allocation hooks are test instrumentation only; no such global state enters the engine.
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
std::atomic<bool> observing{false};
std::atomic<std::uint64_t> allocations{0};
void countAllocation() {
    if (observing.load(std::memory_order_relaxed)) {
        allocations.fetch_add(1, std::memory_order_relaxed);
    }
}
void* SDLCALL trackedMalloc(std::size_t bytes) {
    countAllocation();
    return std::malloc(bytes);
}
void* SDLCALL trackedCalloc(std::size_t count, std::size_t bytes) {
    countAllocation();
    return std::calloc(count, bytes);
}
void* SDLCALL trackedRealloc(void* pointer, std::size_t bytes) {
    countAllocation();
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
constexpr int kFrames = 1024;
using Block = std::array<float, kFrames * 2>;
constexpr int kBytes = static_cast<int>(sizeof(Block));
const SDL_AudioSpec kSpec{SDL_AUDIO_F32, 2, 48000};
struct Observation {
    std::atomic<Uint64> firstSignal{0};
    std::atomic<Uint64> lastSignal{0};
    std::atomic<Uint64> signalSamples{0};
    std::atomic<Uint64> silentCallbacks{0};
    std::atomic<bool> compareMix{false};
    std::atomic<Uint64> incorrectMixSamples{0};
    std::atomic<Uint64> exactMixSamples{0};
};
static_assert(std::atomic<Uint64>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
void SDLCALL postmix(void* userdata, const SDL_AudioSpec*, float* samples, int bytes) {
    auto& observation = *static_cast<Observation*>(userdata);
    Uint64 nonzero = 0;
    for (int i = 0; i < bytes / static_cast<int>(sizeof(float)); ++i) {
        nonzero += std::abs(samples[i]) > 0.000001F ? 1U : 0U;
        if (observation.compareMix.load(std::memory_order_relaxed) && samples[i] != 0) {
            if (samples[i] == 0.125F) {
                observation.exactMixSamples.fetch_add(1, std::memory_order_relaxed);
            } else {
                observation.incorrectMixSamples.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }
    if (nonzero != 0) {
        const auto now = SDL_GetTicksNS();
        Uint64 empty = 0;
        observation.firstSignal.compare_exchange_strong(empty, now);
        observation.lastSignal.store(now);
        observation.signalSamples.fetch_add(nonzero);
    } else {
        observation.silentCallbacks.fetch_add(1);
    }
}
void waitSignal(const Observation& observation) {
    const auto deadline = SDL_GetTicksNS() + 2'000'000'000;
    while (observation.firstSignal.load() == 0 && SDL_GetTicksNS() < deadline) {
        SDL_Delay(1);
    }
    require(observation.firstSignal.load() != 0, "signal did not reach postmix within 2 s");
}
nlohmann::json offline() {
    std::array<SDL_AudioStream*, 32> streams{};
    Block source{}, output{};
    for (int i = 0; i < kFrames; ++i) {
        source[static_cast<std::size_t>(2 * i)] = (i % 2 == 0 ? 0.5F : -0.5F);
        source[static_cast<std::size_t>(2 * i + 1)] = 0.25F;
    }
    for (auto& stream : streams) {
        stream = SDL_CreateAudioStream(&kSpec, &kSpec);
        require(stream != nullptr, "create offline stream");
        require(SDL_SetAudioStreamGain(stream, 0.5F), "offline gain");
    }
    std::uint64_t compared = 0;
    for (int round = 0; round < 80; ++round) {
        if (round == 16) {
            allocations.store(0);
            observing.store(true);
        }
        for (auto* stream : streams) {
            require(SDL_PutAudioStreamData(stream, source.data(), kBytes), "offline enqueue");
            require(SDL_GetAudioStreamData(stream, output.data(), kBytes) == kBytes,
                    "offline dequeue");
            for (std::size_t i = 0; i < output.size(); ++i) {
                require(output[i] == source[i] * 0.5F, "offline stream gain differs");
                ++compared;
            }
        }
    }
    observing.store(false);
    const auto allocationCount = allocations.load();
    // Two same-frequency contributions with exactly representable gains; no resampling.
    // SDL_MixAudio is used only for this bounded two-source oracle, not a many-voice mixer.
    Block mix{};
    require(SDL_MixAudio(reinterpret_cast<Uint8*>(mix.data()),
                         reinterpret_cast<const Uint8*>(source.data()), SDL_AUDIO_F32, kBytes,
                         0.5F),
            "offline mix A");
    require(SDL_MixAudio(reinterpret_cast<Uint8*>(mix.data()),
                         reinterpret_cast<const Uint8*>(source.data()), SDL_AUDIO_F32, kBytes,
                         0.25F),
            "offline mix B");
    for (std::size_t i = 0; i < mix.size(); ++i) {
        require(mix[i] == source[i] * 0.75F, "offline mix differs");
    }
    for (auto* stream : streams) {
        SDL_DestroyAudioStream(stream);
    }
    require(allocationCount == 0, "steady offline SDL stream allocation");
    return {{"samples_exact", compared + mix.size()},
            {"voices", 32},
            {"warmup_rounds", 16},
            {"observed_rounds", 64},
            {"sdl_allocations_after_warmup", allocationCount}};
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 3, "usage: spike_audio dummy|real output-directory");
    const std::string mode = argv[1];
    require(mode == "dummy" || mode == "real", "audio mode");
    require(SDL_SetMemoryFunctions(trackedMalloc, trackedCalloc, trackedRealloc, trackedFree),
            "allocation instrumentation");
    require(SDL_Init(SDL_INIT_AUDIO), "audio init");
    const std::string driver = SDL_GetCurrentAudioDriver();
    require(mode == "dummy" ? driver == "dummy" : driver != "dummy" && driver != "disk",
            "actual audio driver");
    nlohmann::json report = {
        {"version", 1}, {"mode", mode}, {"driver", driver}, {"offline", offline()}};
    const auto device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &kSpec);
    require(device != 0, "open device");
    require(SDL_PauseAudioDevice(device), "pause for setup");
    SDL_AudioSpec actual{};
    int sampleFrames = 0;
    require(SDL_GetAudioDeviceFormat(device, &actual, &sampleFrames), "device format");
    report["device"] = SDL_GetAudioDeviceName(device);
    report["frequency"] = actual.freq;
    report["channels"] = actual.channels;
    report["buffer_frames"] = sampleFrames;
    report["buffer_ms"] = 1000.0 * sampleFrames / actual.freq;
    std::array<SDL_AudioStream*, 2> voices{};
    for (auto& stream : voices) {
        stream = SDL_CreateAudioStream(&kSpec, nullptr);
        require(stream != nullptr, "create voice");
    }
    require(SDL_BindAudioStreams(device, voices.data(), static_cast<int>(voices.size())),
            "bind voices");
    Observation observation;
    require(SDL_SetAudioPostmixCallback(device, postmix, &observation), "postmix probe");
    require(SDL_SetAudioDeviceGain(device, 0.5F), "master gain");
    require(SDL_SetAudioStreamGain(voices[0], 0.5F), "source gain");
    Block tone{};
    for (std::size_t i = 0; i < tone.size(); ++i) {
        // Quiet alternating blocks: no microphone or loopback, no acoustic claim.
        tone[i] = (i / 48 % 2 == 0 ? 0.01F : -0.01F);
    }
    require(SDL_PutAudioStreamData(voices[0], tone.data(), kBytes), "one-shot enqueue");
    require(SDL_FlushAudioStream(voices[0]), "one-shot end");
    require(SDL_ResumeAudioDevice(device), "start playback");
    waitSignal(observation);
    SDL_Delay(120);
    require(SDL_GetAudioStreamQueued(voices[0]) == 0 && observation.silentCallbacks.load() > 0,
            "one-shot completion");
    report["one_shot_completed"] = true;
    const auto start = SDL_GetTicksNS();
    int blocks = 0;
    while (SDL_GetTicksNS() - start < 250'000'000) {
        const auto queued = SDL_GetAudioStreamQueued(voices[1]);
        require(queued >= 0, "loop queue");
        if (queued < 2 * kBytes) {
            require(SDL_PutAudioStreamData(voices[1], tone.data(), kBytes), "loop refill");
            ++blocks;
        }
        SDL_Delay(1);
    }
    require(blocks >= 8 && observation.lastSignal.load() > start + 150'000'000,
            "loop did not continue");
    report["loop_blocks"] = blocks;
    require(SDL_ClearAudioStream(voices[1]), "stop loop");
    require(SDL_SetAudioDeviceGain(device, 0), "mute");
    SDL_Delay(60);
    const auto signalsBeforeMute = observation.signalSamples.load();
    require(SDL_PutAudioStreamData(voices[0], tone.data(), kBytes), "muted enqueue");
    require(SDL_FlushAudioStream(voices[0]), "muted end");
    SDL_Delay(120);
    require(observation.signalSamples.load() == signalsBeforeMute, "mute emitted signal");
    report["mute_exact"] = true;
    require(SDL_SetAudioDeviceGain(device, 0.5F), "unmute");
    if (mode == "dummy") {
        require(SDL_PauseAudioDevice(device), "pause mix proof");
        require(SDL_ClearAudioStream(voices[0]) && SDL_ClearAudioStream(voices[1]),
                "clear mix proof");
        Block first{}, second{};
        first.fill(0.25F);
        second.fill(0.5F);
        require(SDL_SetAudioStreamGain(voices[1], 0.25F), "second source gain");
        require(SDL_PutAudioStreamData(voices[0], first.data(), kBytes), "mix first");
        require(SDL_PutAudioStreamData(voices[1], second.data(), kBytes), "mix second");
        require(SDL_FlushAudioStream(voices[0]) && SDL_FlushAudioStream(voices[1]), "mix end");
        observation.compareMix.store(true);
        require(SDL_ResumeAudioDevice(device), "resume mix proof");
        SDL_Delay(120);
        require(SDL_SetAudioPostmixCallback(device, nullptr, nullptr), "finish mix probe");
        observation.compareMix.store(false);
        require(observation.exactMixSamples.load() == kFrames * 2 &&
                    observation.incorrectMixSamples.load() == 0,
                "SDL device mix differs from closed form");
        report["device_mix_exact_samples"] = observation.exactMixSamples.load();
        require(SDL_SetAudioPostmixCallback(device, postmix, &observation), "restore probe");
    }
    std::vector<double> latency;
    latency.reserve(20);
    for (int trial = 0; trial < 20; ++trial) {
        SDL_Delay(60);
        // Removing the callback synchronizes with the audio thread before reset.
        require(SDL_SetAudioPostmixCallback(device, nullptr, nullptr), "synchronize probe");
        observation.firstSignal.store(0);
        require(SDL_SetAudioPostmixCallback(device, postmix, &observation), "arm probe");
        const auto enqueued = SDL_GetTicksNS();
        require(SDL_PutAudioStreamData(voices[0], tone.data(), kBytes), "latency enqueue");
        require(SDL_FlushAudioStream(voices[0]), "latency end");
        waitSignal(observation);
        latency.push_back(static_cast<double>(observation.firstSignal.load() - enqueued) /
                          1'000'000.0);
    }
    report["enqueue_to_postmix_ms"] = latency;
    std::sort(latency.begin(), latency.end());
    report["latency_min_ms"] = latency.front();
    report["latency_median_ms"] = (latency[9] + latency[10]) * 0.5;
    report["latency_p95_ms"] = latency[18];
    report["latency_max_ms"] = latency.back();
    report["latency_scope"] = "enqueue to SDL postmix on running device; not acoustic output";
    require(SDL_SetAudioPostmixCallback(device, nullptr, nullptr), "remove probe");
    for (auto* stream : voices) {
        SDL_DestroyAudioStream(stream);
    }
    SDL_CloseAudioDevice(device);
    SDL_Quit();
    report["status"] = "validated";
    const std::filesystem::path output = argv[2];
    std::filesystem::create_directories(output);
    std::ofstream file(output / "result.json");
    file << report.dump(2) << '\n';
    require(file.good(), "write audio result");
    std::puts(report.dump(2).c_str());
}
