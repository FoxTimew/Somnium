// Measures the actual dummy-device output across World and gameplay-module transactions.
// A constant signal makes starvation visible without mistaking a waveform zero for silence.
#include "audio_observer.hpp"
#include "fixtures.hpp"
#include "iteration_session.hpp"
#include "scene_audio.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <somnium/audio/native.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/runtime/reloadable_game.hpp>
#include <thread>

namespace {
using namespace somnium;
using namespace somnium::runtime;
void check(bool value, const char* message) {
    if (!value) {
        std::fprintf(stderr, "Audio lifecycle proof: %s\n", message);
        std::exit(1);
    }
}
template <typename T> T must(Result<T> value) {
    if (!value) {
        std::fprintf(stderr, "Audio lifecycle proof: %s\n", value.error().message.c_str());
        std::exit(1);
    }
    return std::move(*value);
}
void must(Result<void> value) {
    if (!value) {
        std::fprintf(stderr, "Audio lifecycle proof: %s\n", value.error().message.c_str());
        std::exit(1);
    }
}
struct SoundLoader final : assets::Loader<assets::Sound> {
    assets::SoundLoader files;
    audio::testing::Loader signals;
    Result<assets::Sound> load(const core::ByteReader& reader,
                               std::string_view path) const override {
        return path == "lifecycle.wav" ? signals.load(reader, path) : files.load(reader, path);
    }
};
} // namespace
int main(int argc, char** argv) {
    if (argc != 4)
        return 2;
    auto game = must(ReloadableGame::create({argv[1]}));
    auto reader = must(platform::FileReader::create(argv[2]));
    assets::ModelLoader modelLoader;
    SoundLoader soundLoader;
    assets::AssetManager<assets::Model> models(reader, modelLoader);
    audio::SoundManager sounds(reader, soundLoader);
    auto device = must(audio::Device::create(sounds));
    SceneAudio service(*device, sounds);
    scene::AssetContext assets{models, &sounds};
    auto world = must(scene::load(reader, "scenes/courtyard.json", game->codecs(), &assets));
    for (auto entity : world->traverse()) {
        if (auto* source = world->registry().try_get<AudioSource>(entity))
            source->playing = false;
        if (auto* listener = world->registry().try_get<AudioListener>(entity))
            listener->enabled = false;
    }
    const auto entity = must(world->create("lifecycle-source"));
    auto& source = world->registry().emplace<AudioSource>(entity);
    source.sound = must(world->requestSound("lifecycle.wav"));
    source.loop = true;
    source.spatial = false;
    const auto listener = must(world->create("lifecycle-listener"));
    world->registry().emplace<AudioListener>(listener);
    must(world->propagate());
    auto mapping = must(input::Configuration::load(reader, "input/courtyard.json"));
    IterationSession session(world, *game, game->codecs(), mapping, &assets, &service);
    const auto editing = must(scene::snapshot(*world, game->codecs()));
    auto observer = must(audio::testing::Observer::create(*device));
    must(session.play(0));
    must(service.start(*world));
    auto pump = [&](std::chrono::milliseconds duration) {
        const auto end = std::chrono::steady_clock::now() + duration;
        do {
            must(service.refill(*world));
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        } while (std::chrono::steady_clock::now() < end);
    };
    scene::Json report{{"version", 2},
                       {"build", SOMNIUM_AUDIO_LIFECYCLE_BUILD},
                       {"mode", "bounded-prefill"},
                       {"driver", device->info().driver},
                       {"buffer_frames", device->info().bufferFrames},
                       {"normal_queue_frames", core::kAudioBlockFrames * core::kAudioQueueBlocks},
                       {"status", "measuring"},
                       {"operations", scene::Json::array()}};
    const auto writeReport = [&] {
        std::ofstream file(argv[3]);
        file << report.dump(2) << '\n';
        file.close();
        check(bool(file), "cannot write audio lifecycle report");
    };
    auto measure = [&](const char* name, std::uint32_t frames, auto&& operation,
                       bool reconcile = true) {
        pump(std::chrono::milliseconds(100));
        const auto voice = service.sourceVoice("lifecycle-source");
        const auto drainDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
        while (must(audio::detail::Access::queuedFrames(*device, voice)) >
                   core::kAudioBlockFrames * core::kAudioQueueBlocks &&
               std::chrono::steady_clock::now() < drainDeadline)
            pump(std::chrono::milliseconds(2));
        check(must(audio::detail::Access::queuedFrames(*device, voice)) <=
                  core::kAudioBlockFrames * core::kAudioQueueBlocks,
              "previous prefill did not return to the normal queue before measurement");
        const auto started = device->statistics().started;
        const auto before = observer->read();
        const auto underruns = device->statistics().underruns;
        const auto fillBegin = std::chrono::steady_clock::now();
        must(service.prefill(*world, frames));
        const auto fillMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fillBegin)
                .count();
        const auto begin = std::chrono::steady_clock::now();
        operation();
        if (reconcile) {
            must(service.prepare(*world));
            must(service.synchronize(*world));
        }
        const auto elapsed =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin)
                .count();
        must(service.refill(*world));
        pump(std::chrono::milliseconds(30));
        const auto after = observer->read();
        check(after.signalSamples > before.signalSamples, "no output observed around operation");
        check(after.incorrectSamples == 0, "nonfinite device output");
        if (reconcile) {
            check(service.sourceVoice("lifecycle-source") == voice, "loop generation restarted");
            check(device->statistics().started == started, "loop playback restarted");
        }
        report["operations"].push_back({{"name", name},
                                        {"prefill_frames", frames},
                                        {"prefill_milliseconds", fillMs},
                                        {"milliseconds", elapsed},
                                        {"underruns", device->statistics().underruns - underruns},
                                        {"silent_frames", after.silentFrames - before.silentFrames},
                                        {"callbacks", after.callbacks - before.callbacks},
                                        {"voice_preserved", reconcile}});
        writeReport();
        check(device->statistics().underruns == underruns,
              "queue starved during planned transition");
        check(after.silentFrames == before.silentFrames,
              "postmix silence during planned transition");
    };
    // Match the largest editor history: sixteen undo states plus the Play snapshot.
    // Every sample loads a fresh native image of the real game, including its symbols.
    std::array<const scene::WorldSnapshot*, 17> preserved{};
    preserved.fill(&editing);
    constexpr std::size_t kSamples = 20;
    std::array<double, kSamples> exchanges{};
    for (std::size_t sample = 0; sample < kSamples; ++sample) {
        measure("module-exchange", core::kAudioModulePrefillFrames, [&] {
            must(game->replace(world, {mapping, 0, &service}, true, &assets, preserved,
                               sample % 2 == 0 ? "v2.json" : "game.json"));
        });
        exchanges[sample] = report["operations"].back()["milliseconds"].get<double>();
    }
    auto sorted = exchanges;
    std::ranges::sort(sorted);
    const double p95 = sorted[18]; // Nearest rank: ceil(0.95 * 20) - 1.
    report["module_exchange"] = {
        {"samples", exchanges},
        {"preserved_snapshots", preserved.size()},
        {"p95_milliseconds", p95},
        {"max_milliseconds", sorted.back()},
        {"twice_p95_frames", std::ceil(2 * p95 * core::kAudioSampleRate / 1000.0)},
        {"prefill_frames", core::kAudioModulePrefillFrames},
        {"percentile",
         "nearest rank, no discarded warmup, includes native load and audio reconciliation"}};
    writeReport();
    measure("module-rollback", core::kAudioModulePrefillFrames, [&] {
        auto failed = game->replace(world, {mapping, 0, &service}, true, &assets, preserved,
                                    "bad_start.json");
        check(!failed && game->usable(), "candidate did not roll back");
    });
    measure("world-restore", core::kAudioScenePrefillFrames, [&] {
        auto saved = must(scene::snapshot(*world, game->codecs()));
        auto restored = must(scene::restore(saved, game->codecs(), &assets));
        // Retire module-owned subscriptions before their registry, just as Stop does.
        game->stop(*world);
        world = std::move(restored);
        must(game->start(*world, {mapping, 0, &service}));
    });
    measure(
        "stop-restore-before-cut", core::kAudioScenePrefillFrames, [&] { must(session.stop()); },
        false);
    must(service.stop());
    check(device->statistics().active == 0 && device->statistics().draining == 0,
          "Stop left output voices");
    must(device->setSettings({.25F, true}));
    check(must(scene::snapshot(*world, game->codecs())).canonical == editing.canonical,
          "application settings changed editing World");
    const auto playBegin = std::chrono::steady_clock::now();
    must(session.play(1));
    must(service.start(*world));
    const double playMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - playBegin)
            .count();
    check(device->settings() == audio::Settings{.25F, true}, "Play reset application settings");
    report["play_milliseconds"] = playMs;
    report["play_silence"] =
        "intentional: editing device paused; initial queue filled before resume";
    must(session.stop());
    must(service.stop());
    report["status"] = "validated";
    writeReport();
    return 0;
}
