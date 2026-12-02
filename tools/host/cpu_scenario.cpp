// Runs project-authored replay scenarios through the production CPU session.
// Projects inspect serialized reports instead of including runtime's private mechanisms.
#include "allocation_probe.hpp"
#include "play_session.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <somnium/core/profile.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/input_replay.hpp>
#include <somnium/runtime/game_module.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/audio.hpp>
#include <somnium/scene/serialization.hpp>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include "edit_session.hpp"
#include <somnium/runtime/reloadable_game.hpp>
#endif
#include <thread>

somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration);

namespace {
using namespace somnium;
using scene::Json;
template <typename T> T must(Result<T> value) {
    if (!value) {
        std::cerr << "CPU scenario: " << value.error().message << '\n';
        std::exit(1);
    }
    return std::move(*value);
}
void must(Result<void> value) {
    if (!value) {
        std::cerr << "CPU scenario: " << value.error().message << '\n';
        std::exit(1);
    }
}
std::filesystem::path native(std::string_view text) {
    return std::filesystem::path(
        std::u8string_view(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}
struct RecordedSound {
    std::uint64_t step = 0;
    std::array<char, 128> emitter{};
    std::uint32_t ordinal = 0;
    float gain = 0;
    bool spatial = false;
    core::AudioUsage usage = core::AudioUsage::Gameplay;
};
struct CountedModels final : assets::Loader<assets::Model> {
    mutable std::size_t loads = 0;
    assets::ModelLoader loader;
    Result<assets::Model> load(const core::ByteReader& reader,
                               std::string_view path) const override {
        ++loads;
        return loader.load(reader, path);
    }
};
class Decisions final : public runtime::AudioCommands {
  public:
    explicit Decisions(assets::AssetManager<assets::Sound>& sounds) : m_sounds(sounds) {
        m_prepared.reserve(32);
        events.reserve(4096);
    }
    Result<void> prepareSound(assets::SoundHandle handle) override {
        auto value = m_sounds.get(handle);
        if (!value)
            return tl::unexpected(value.error());
        if (std::ranges::find(m_prepared, handle) == m_prepared.end())
            m_prepared.push_back(handle);
        return {};
    }
    Result<void> playOneShot(const runtime::SoundEvent& event) override {
        if (!collecting || std::ranges::find(m_prepared, event.sound) == m_prepared.end())
            return tl::unexpected(Error{ErrorCode::InvalidState, "Unprepared CPU sound decision"});
        if (events.size() == events.capacity() ||
            event.emitter.size() >= RecordedSound{}.emitter.size())
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "CPU sound report capacity exceeded"});
        RecordedSound value{step, {}, event.ordinal, event.gain, event.spatial, event.usage};
        std::copy(event.emitter.begin(), event.emitter.end(), value.emitter.begin());
        events.push_back(value);
        return {};
    }
    std::vector<RecordedSound> events;
    std::uint64_t step = 0;
    bool collecting = false;

  private:
    assets::AssetManager<assets::Sound>& m_sounds;
    std::vector<assets::SoundHandle> m_prepared;
};
class Resources final : public ui::Resources {
  public:
    explicit Resources(const scene::World& world) : m_world(world) {}
    Result<ui::FontView> font(assets::FontHandle handle, std::uint32_t scale) const override {
        auto value = m_world.fontData(handle);
        if (!value)
            return tl::unexpected(value.error());
        if (scale == 0 || scale > value->get().scales.size())
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid CPU font scale"});
        return ui::FontView{value->get().scales[scale - 1],
                            {handle.index * 4 + scale, handle.generation}};
    }
    Result<ui::ImageView> image(assets::AssetHandle<assets::Image> handle) const override {
        auto value = m_world.imageData(handle);
        if (!value)
            return tl::unexpected(value.error());
        return ui::ImageView{{handle.index + 1024, handle.generation},
                             {value->get().width, value->get().height}};
    }
    core::UiImageId solid() const override {
        return {0, 1};
    }

  private:
    const scene::World& m_world;
};
Json captureState(const scene::World& world, const scene::CodecRegistry& codecs) {
    auto value = must(scene::snapshot(world, codecs));
    return {{"canonical", Json::parse(value.canonical)}, {"temporal", Json::parse(value.temporal)}};
}
Result<void> validateScenario(const Json& spec) {
    auto invalid = [](const std::string& field) -> Result<void> {
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid CPU scenario: " + field});
    };
    auto required = spec;
    if (required.is_object()) {
        required.erase("labels");
        required.erase("editor");
        required.erase("restore");
        required.erase("modules");
        required.erase("tracy");
        required.erase("benchmark");
    }
    auto fields = scene::requireFields(
        required, {"schema", "scene", "input", "replay", "steps", "extent", "samples", "measure"});
    if (!fields)
        return fields;
    if (!spec["schema"].is_number_unsigned() || spec["schema"] != 1)
        return invalid("schema must be 1");
    if (!spec["steps"].is_number_unsigned() || spec["steps"] == 0 || spec["steps"] > 100000)
        return invalid("steps must be in [1,100000]");
    for (const auto* key : {"scene", "input", "replay"})
        if (!spec[key].is_string())
            return invalid(key);
    if (!spec["extent"].is_array() || spec["extent"].size() != 2)
        return invalid("extent must contain width and height");
    for (const auto& dimension : spec["extent"])
        if (!dimension.is_number_unsigned() || dimension == 0 || dimension > 16384)
            return invalid("extent must be in [1,16384]");
    auto validStep = [&](const Json& value) {
        return value.is_number_unsigned() && value < spec["steps"];
    };
    if (!spec["samples"].is_array() || !spec["measure"].is_array())
        return invalid("samples and measure must be arrays");
    for (const auto& step : spec["samples"])
        if (!validStep(step))
            return invalid("sample step is out of range");
    for (const auto& range : spec["measure"])
        if (!range.is_array() || range.size() != 2 || !validStep(range[0]) ||
            !validStep(range[1]) || range[0] > range[1])
            return invalid("measure requires ordered inclusive step pairs");
    if (spec.contains("restore")) {
        if (!spec["restore"].is_array() || spec.contains("editor") || spec.contains("modules"))
            return invalid("restore requires an array outside editor mode");
        for (const auto& step : spec["restore"])
            if (!validStep(step))
                return invalid("restore step is out of range");
    }
    if (spec.contains("tracy") && !spec["tracy"].is_boolean())
        return invalid("tracy must be boolean");
    if (spec.contains("benchmark") && !spec["benchmark"].is_boolean())
        return invalid("benchmark must be boolean");
    if (spec.contains("modules")) {
        const auto& modules = spec["modules"];
        auto moduleFields = scene::requireFields(modules, {"root", "exchanges"});
        if (!moduleFields)
            return moduleFields;
        if (spec.contains("editor") || !modules["root"].is_string() ||
            !modules["exchanges"].is_array())
            return invalid("modules requires a root and exchanges outside editor mode");
        for (const auto& exchange : modules["exchanges"]) {
            auto exchangeFields =
                scene::requireFields(exchange, {"step", "publication", "expect_error"});
            if (!exchangeFields)
                return exchangeFields;
            if (!validStep(exchange["step"]) || !exchange["publication"].is_string() ||
                !exchange["expect_error"].is_boolean())
                return invalid("invalid module exchange step or publication");
        }
    }
    if (spec.contains("labels")) {
        if (!spec["labels"].is_array())
            return invalid("labels must be an array");
        for (const auto& label : spec["labels"]) {
            fields = scene::requireFields(label, {"font", "text"});
            if (!fields)
                return fields;
            if (!label["font"].is_string() || !label["text"].is_string())
                return invalid("label font and text must be strings");
        }
    }
    if (spec.contains("editor")) {
        if (!spec["editor"].is_array())
            return invalid("editor must be an array");
        for (const auto& command : spec["editor"]) {
            auto entry = command;
            if (entry.is_object())
                entry.erase("expect_error");
            fields = scene::requireFields(entry, {"step", "command"});
            if (!fields)
                return fields;
            if (!validStep(command["step"]) || !command["command"].is_object() ||
                (command.contains("expect_error") && !command["expect_error"].is_boolean()))
                return invalid("editor step, command or expect_error");
        }
    }
    return {};
}
Json labels(const scene::World& world, const core::QuadList& actual, const Json& requested) {
    Resources resources(world);
    core::QuadList expected;
    expected.extent = actual.extent;
    expected.quads.reserve(core::kMaxUiQuads);
    Json result = Json::object();
    for (const auto& entry : requested) {
        must(scene::requireFields(entry, {"font", "text"}));
        const auto fontPath = must(scene::readString(entry, "font"));
        const auto text = must(scene::readString(entry, "text"));
        auto found = std::ranges::find_if(world.requestedFonts(), [&](auto handle) {
            return must(world.fontPath(handle)) == fontPath;
        });
        if (found == world.requestedFonts().end()) {
            std::cerr << "CPU label references an unrequested font: " << fontPath << '\n';
            std::exit(1);
        }
        expected.quads.clear();
        ui::Context context(expected, resources);
        must(context.label({0, 0, static_cast<int>(actual.extent.width), 200}, *found, text));
        result[text] =
            !expected.quads.empty() &&
            std::search(actual.quads.begin(), actual.quads.end(), expected.quads.begin(),
                        expected.quads.end(), [](const auto& left, const auto& right) {
                            return left.image == right.image && left.source == right.source;
                        }) != actual.quads.end();
    }
    return result;
}
int execute(char** argv) {
    const std::array<std::string_view, 2> roots{argv[1], argv[2]};
    auto reader = must(platform::FileReader::createOrdered(roots));
    std::ifstream scenarioFile(native(argv[3]), std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(scenarioFile), {}};
    auto spec = Json::parse(source, nullptr, false);
    must(validateScenario(spec));
    const auto scenePath = must(scene::readString(spec, "scene"));
    const auto inputPath = must(scene::readString(spec, "input"));
    const auto replayPath = must(scene::readString(spec, "replay"));
    const auto count = must(scene::readUnsigned(spec, "steps"));
    CountedModels modelLoader;
    assets::SoundLoader soundLoader;
    assets::FontLoader fontLoader;
    assets::ImageLoader imageLoader;
    assets::AssetManager<assets::Model> models(reader, modelLoader);
    assets::AssetManager<assets::Sound> sounds(reader, soundLoader);
    assets::AssetManager<assets::Font> fonts(reader, fontLoader);
    assets::AssetManager<assets::Image> images(reader, imageLoader);
    scene::AssetContext assets{models, &sounds, &fonts, &images};
    Decisions audio(sounds);
    runtime::ModuleRegistration registration;
    std::unique_ptr<runtime::Gameplay> game;
#if defined(SOMNIUM_ENABLE_ITERATION)
    runtime::ReloadableGame* module = nullptr;
    if (spec.contains("modules")) {
        auto loaded =
            must(runtime::ReloadableGame::create({spec["modules"]["root"].get<std::string>()}));
        module = loaded.get();
        game = std::move(loaded);
    } else
#else
    if (spec.contains("modules")) {
        std::cerr << "Module scenario requires iteration\n";
        return 2;
    }
#endif
    {
        must(scene::registerBuiltinCodecs(registration.codecs));
        game.reset(must(createProject(registration)));
    }
    const auto& codecs =
#if defined(SOMNIUM_ENABLE_ITERATION)
        module ? module->codecs() :
#endif
               registration.codecs;
    if (!game) {
        std::cerr << "Project factory returned null gameplay\n";
        return 1;
    }
    auto world = must(scene::load(reader, scenePath, codecs, &assets));
    input::Input input(must(input::Configuration::load(reader, inputPath)));
    std::optional<platform::InputReplay> replay;
    if (!replayPath.empty())
        replay = must(platform::InputReplay::load(reader, replayPath));
    core::QuadList quads;
    quads.extent = {spec["extent"][0].get<std::uint32_t>(), spec["extent"][1].get<std::uint32_t>()};
    quads.quads.reserve(core::kMaxUiQuads);
    const bool editing = spec.contains("editor");
#if defined(SOMNIUM_ENABLE_ITERATION)
    auto files = must(platform::SourceFiles::create(argv[2]));
    runtime::IterationSession modes(world, *game, codecs, input.configuration(), &assets, &audio);
    std::optional<runtime::EditSession> editor;
    if (editing) {
        editor.emplace(world, modes, codecs, files, scenePath, &assets);
        must(editor->initialize());
    }
#else
    if (editing) {
        std::cerr << "Editor scenario requires iteration\n";
        return 2;
    }
#endif
    runtime::PlaySession play(world, *game, codecs, input, &assets, &audio);
    if (!editing) {
        must(game->start(*world, {input.configuration(), 0, &audio}));
        must(play.reset(0));
    }
    const bool tracy = spec.value("tracy", false);
    if (tracy) {
#if defined(SOMNIUM_ENABLE_PROFILING)
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!tracy::GetProfiler().IsConnected() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (!tracy::GetProfiler().IsConnected()) {
            std::cerr << "Tracy collector did not connect\n";
            return 1;
        }
#else
        std::cerr << "Tracy scenario requires profiling\n";
        return 2;
#endif
    }
    Json report{{"schema", 1},
                {"samples", Json::array()},
                {"audio", Json::array()},
                {"restored", Json::array()},
                {"exchanges", Json::array()},
                {"commands", Json::array()}};
    std::size_t allocations = 0;
    for (std::uint64_t step = 0; step < count; ++step) {
        if (spec.contains("restore") &&
            std::ranges::find(spec["restore"], Json(step)) != spec["restore"].end()) {
            const auto saved = must(scene::snapshot(*world, codecs));
            auto candidate = must(scene::restore(saved, codecs, &assets));
            const auto sameLeases = []<typename T>(std::span<const T> left,
                                                   std::span<const T> right) {
                return std::ranges::equal(left, right);
            };
            if (!sameLeases(world->requestedFonts(), candidate->requestedFonts()) ||
                !sameLeases(world->requestedImages(), candidate->requestedImages())) {
                std::cerr << "CPU restoration replaced a live UI asset lease\n";
                return 1;
            }
            game->stop(*world);
            must(game->start(*candidate, {input.configuration(), play.simulationTick(), &audio}));
            const auto restored = must(scene::snapshot(*candidate, codecs));
            if (restored.canonical != saved.canonical || restored.temporal != saved.temporal) {
                std::cerr << "CPU restoration changed the project snapshot\n";
                return 1;
            }
            if (registration.detach)
                registration.detach(*world);
            world.swap(candidate);
            report["restored"].push_back(step);
        }
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (module) {
            for (const auto& exchange : spec["modules"]["exchanges"]) {
                if (exchange["step"] != step)
                    continue;
                const auto before = must(scene::snapshot(*world, codecs));
                const auto loadsBefore = modelLoader.loads;
                std::vector<assets::AssetHandle<assets::Model>> modelHandles;
                for (auto entity : world->traverse())
                    if (const auto* mesh = world->registry().try_get<MeshRenderer>(entity))
                        modelHandles.push_back(mesh->model);
                const auto* initialState = play.initial();
                const bool hadInitial = initialState != nullptr;
                const auto initial = initialState ? *initialState : scene::WorldSnapshot{};
                const auto fontsBefore =
                    std::vector(world->requestedFonts().begin(), world->requestedFonts().end());
                const scene::WorldSnapshot* preserved[] = {&before};
                Json storagesBefore = Json::array();
                for (const auto& storage : module->storages())
                    storagesBefore.push_back(
                        {{"codec", storage.codec}, {"type", storage.id}, {"size", storage.size}});
                const auto begin = std::chrono::steady_clock::now();
                auto result = module->replace(
                    world, {input.configuration(), play.simulationTick(), &audio}, true, &assets,
                    preserved, exchange["publication"].get<std::string>(), play.initial());
                const auto elapsed = std::chrono::duration<double, std::milli>(
                                         std::chrono::steady_clock::now() - begin)
                                         .count();
                if (!module->usable())
                    must(result);
                if (bool(result) == exchange["expect_error"].get<bool>()) {
                    std::cerr << "Unexpected module exchange result\n";
                    if (!result)
                        std::cerr << result.error().message << '\n';
                    return 1;
                }
                const auto after = must(scene::snapshot(*world, codecs));
                bool initialChanged = false;
                if (hadInitial) {
                    const auto* currentInitial = play.initial();
                    initialChanged = !currentInitial ||
                                     initial.canonical != currentInitial->canonical ||
                                     initial.temporal != currentInitial->temporal;
                }
                if (before.canonical != after.canonical || before.temporal != after.temporal ||
                    !std::ranges::equal(fontsBefore, world->requestedFonts()) || initialChanged) {
                    std::cerr
                        << "Module exchange changed a scene, initial snapshot or font lease\n";
                    std::cerr << "canonical differences: "
                              << Json::diff(Json::parse(before.canonical),
                                            Json::parse(after.canonical))
                              << "\ntemporal differences: "
                              << Json::diff(Json::parse(before.temporal),
                                            Json::parse(after.temporal))
                              << '\n';
                    return 1;
                }
                if (result && (loadsBefore != modelLoader.loads ||
                               !std::ranges::all_of(modelHandles, [&](auto handle) {
                                   return bool(models.get(handle));
                               }))) {
                    std::cerr << "Module exchange reloaded live model assets\n";
                    return 1;
                }
                Json storagesAfter = Json::array();
                for (const auto& storage : module->storages())
                    storagesAfter.push_back(
                        {{"codec", storage.codec}, {"type", storage.id}, {"size", storage.size}});
                report["exchanges"].push_back({{"step", step},
                                               {"success", bool(result)},
                                               {"milliseconds", elapsed},
                                               {"error", result ? "" : result.error().message},
                                               {"before", storagesBefore},
                                               {"after", storagesAfter},
                                               {"retained_images", module->imageCount()}});
                if (result)
                    must(play.reproject());
            }
        }
        if (editing) {
            for (const auto& command : spec["editor"]) {
                if (command.at("step") != step)
                    continue;
                auto result = editor->execute(command.at("command"), step);
                Json observation{{"step", step}, {"success", bool(result)}};
                if (result) {
                    const auto& selected = result->selected;
                    observation["selected"] = selected ? Json(*selected) : Json(nullptr);
                } else
                    observation["error"] = result.error().message;
                report["commands"].push_back(std::move(observation));
                if (!result && !command.value("expect_error", false))
                    must(Result<void>(tl::unexpected(result.error())));
                if (result && command.value("expect_error", false)) {
                    std::cerr << "CPU editor command unexpectedly succeeded\n";
                    return 1;
                }
            }
        }
#endif
        bool measure = false;
        for (const auto& range : spec["measure"])
            measure |= step >= range.at(0).get<std::uint64_t>() &&
                       step <= range.at(1).get<std::uint64_t>();
        audio.step = step;
        audio.collecting = true;
        if (measure)
            testing::beginAllocationProbe();
        if (replay)
            must(input.enqueue(must(replay->next(step))));
        auto state = must(input.advance(step));
        Result<void> advanced;
        if (!editing)
            advanced = play.step({core::kFixedStepSeconds, step, state, &audio, quads.extent});
#if defined(SOMNIUM_ENABLE_ITERATION)
        else if (modes.playing()) {
            world->beginStep();
            advanced = game->fixedUpdate(
                *world, {core::kFixedStepSeconds, step, state, &audio, quads.extent});
            if (advanced)
                advanced = scene::advanceAnimations(*world, core::kFixedStepSeconds);
            if (advanced)
                advanced = scene::advanceAudio(*world, core::kFixedStepSeconds);
            if (advanced)
                advanced = world->propagate();
        }
#endif
        quads.quads.clear();
        Resources resources(*world);
        ui::Context context(quads, resources);
        if (advanced && !editing)
            advanced = game->emitInterface(*world, context);
        if (measure)
            allocations += testing::endAllocationProbe();
        audio.collecting = false;
        must(advanced);
        SOMNIUM_PROFILE_FRAME();
        if (std::ranges::find(spec["samples"], Json(step)) == spec["samples"].end())
            continue;
        auto sample = captureState(*world, codecs);
        sample["step"] = step;
        sample["simulation_tick"] = play.simulationTick();
        sample["paused"] = play.paused();
        sample["quads"] = quads.quads.size();
        sample["labels"] = labels(*world, quads, spec.value("labels", Json::array()));
        if (play.initial())
            sample["initial"] = {{"canonical", Json::parse(play.initial()->canonical)},
                                 {"temporal", Json::parse(play.initial()->temporal)}};
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (editor)
            sample["editor"] = {{"dirty", editor->dirty()},
                                {"undo", editor->undoCount()},
                                {"redo", editor->redoCount()},
                                {"playing", modes.playing()}};
#endif
        report["samples"].push_back(std::move(sample));
    }
    for (const auto& event : audio.events)
        report["audio"].push_back({{"step", event.step},
                                   {"emitter", event.emitter.data()},
                                   {"ordinal", event.ordinal},
                                   {"gain", event.gain},
                                   {"spatial", event.spatial},
                                   {"interface", event.usage == core::AudioUsage::Interface}});
    report["allocations"] = allocations;
    report["quit"] = play.quits();
    report["tracy_connected"] = tracy;
    if (spec.value("benchmark", false)) {
        const auto original = must(scene::snapshot(*world, codecs));
        std::vector<double> captures, restorations;
        std::vector<scene::WorldSnapshot> retained;
        for (int index = -20; index < 200; ++index) {
            const auto begin = std::chrono::steady_clock::now();
            auto saved = must(scene::snapshot(*world, codecs));
            const auto captured = std::chrono::steady_clock::now();
            auto candidate = must(scene::restore(saved, codecs, &assets));
            const auto restored = std::chrono::steady_clock::now();
            auto again = must(scene::snapshot(*candidate, codecs));
            if (saved.canonical != original.canonical || saved.temporal != original.temporal ||
                again.canonical != saved.canonical || again.temporal != saved.temporal) {
                std::cerr << "Snapshot benchmark changed scene state\n";
                return 1;
            }
            if (index >= 0) {
                captures.push_back(
                    std::chrono::duration<double, std::milli>(captured - begin).count());
                restorations.push_back(
                    std::chrono::duration<double, std::milli>(restored - captured).count());
            }
            if (index >= 184)
                retained.push_back(std::move(saved));
        }
        std::ranges::sort(captures);
        std::ranges::sort(restorations);
        std::size_t bytes = 0;
        for (const auto& saved : retained)
            bytes += saved.retainedBytes();
        report["benchmark"] = {{"scene", scenePath},
                               {"entities", world->size()},
                               {"warmup", 20},
                               {"samples", 200},
                               {"p50_ms", captures[99]},
                               {"p95_ms", captures[189]},
                               {"max_ms", captures.back()},
                               {"restore_p50_ms", restorations[99]},
                               {"restore_p95_ms", restorations[189]},
                               {"restore_max_ms", restorations.back()},
                               {"retained_16_bytes", bytes},
                               {"canonical_bytes", original.canonical.size()},
                               {"undo_memory_budget_met", bytes <= std::size_t{16} * 1024 * 1024}};
    }
    if (!editing)
        game->stop(*world);
#if defined(SOMNIUM_ENABLE_ITERATION)
    else if (modes.playing())
        must(modes.stop());
#endif
    if (registration.detach)
        registration.detach(*world);
    std::ofstream output(native(argv[4]), std::ios::binary);
    output << report.dump(2) << '\n';
    output.close();
    if (!output) {
        std::cerr << "Cannot write CPU scenario report\n";
        return 1;
    }
    std::cout << "CPU_SCENARIO_COMPLETE " << count << " steps, " << allocations
              << " measured allocations\n";
    if (tracy)
        std::this_thread::sleep_for(std::chrono::seconds(1));
    return 0;
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "Usage: somnium-test-host <products> <assets> <scenario.json> <report.json>\n";
        return 2;
    }
    return execute(argv);
}
