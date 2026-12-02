// Shares a CPU-only courtyard fixture for deterministic game and sound decisions.
// Models and PCM are synthetic immutable assets; no SDL or window is initialized.
#pragma once
#include "audio_recorder.hpp"
#include <courtyard/codecs.hpp>
#include <courtyard/sandbox_game.hpp>
#include <doctest/doctest.h>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/audio.hpp>

namespace somnium::courtyard::testing {
inline std::string read(const char* path) {
    std::ifstream stream(path);
    REQUIRE(stream.good());
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}
struct Fixture {
    struct Reader final : core::ByteReader {
        Result<core::Bytes> read(std::string_view) const override {
            return tl::unexpected(Error{ErrorCode::Io, "No files in synthetic animation test"});
        }
    } reader;
    struct Loader final : assets::Loader<assets::Model> {
        std::vector<assets::AnimationClip> clips;
        Result<assets::Model> load(const core::ByteReader&, std::string_view) const override {
            assets::Model model;
            model.topology.resize(1);
            model.skins.push_back({{0}, {glm::mat4(1)}});
            model.clips = clips;
            return model;
        }
    } loader;
    assets::AssetManager<assets::Model> models{reader, loader};
    struct SoundLoader final : assets::Loader<assets::Sound> {
        Result<assets::Sound> load(const core::ByteReader&, std::string_view path) const override {
            if (path == "missing.wav")
                return tl::unexpected(Error{ErrorCode::Io, "Missing synthetic WAV"});
            return assets::Sound{48000, path == "stereo.wav" ? 2U : 1U,
                                 std::vector<float>(4800, .25F)};
        }
    } soundLoader;
    assets::AssetManager<assets::Sound> sounds{reader, soundLoader};
    somnium::testing::AudioRecorder audio{sounds};
    scene::AssetContext assets{models, &sounds};
    scene::CodecRegistry codecs;
    std::unique_ptr<scene::World> world;
    input::Configuration mapping;
    SandboxGame game;
    std::vector<input::ButtonState> actions;
    std::vector<float> axes;
    std::uint64_t tick = 0;
    Result<void> started;
    explicit Fixture(bool animated = false,
                     std::vector<assets::AnimationClip> clips = {{"idle", 2, {}}, {"walk", .8, {}}},
                     bool mustStart = true, bool sound = false) {
        loader.clips = std::move(clips);
        REQUIRE(scene::registerBuiltinCodecs(codecs));
        REQUIRE(registerCodecs(codecs));
        auto loaded = scene::deserialize(
            read(SOMNIUM_PROJECT_ROOT "/tests/fixtures/courtyard.json"), codecs, &assets);
        REQUIRE(loaded);
        world = std::move(*loaded);
        if (animated) {
            const auto visual = entity("character-visual");
            const auto handle = world->requestModel("synthetic.gltf");
            REQUIRE(handle);
            world->registry().emplace<MeshRenderer>(visual, *handle);
            auto& player = world->registry().emplace<AnimationPlayer>(visual);
            if (const auto idle = assets::findClip(world->modelData(*handle)->get(), "idle"))
                player.clip = *idle;
        }
        if (sound) {
            auto footstep = world->requestSound("step.wav");
            auto door = world->requestSound("door.wav");
            REQUIRE(footstep);
            REQUIRE(door);
            get<Character>("character").footstep.sound = *footstep;
            get<Door>("door-west").openingSound.sound = *door;
            get<Door>("door-east").openingSound.sound = *door;
            world->registry().emplace<AudioListener>(entity("camera"));
        }
        auto configured =
            input::Configuration::parse(read(SOMNIUM_PROJECT_ASSETS "/input/courtyard.json"));
        REQUIRE(configured);
        mapping = std::move(*configured);
        actions.resize(mapping.actions().size());
        axes.resize(mapping.axes().size());
        started = game.start(*world, {mapping, 0, &audio});
        if (mustStart) {
            INFO((started ? "ok" : started.error().message));
            REQUIRE(started);
        }
    }
    ~Fixture() {
        game.stop(*world);
    }
    entt::entity entity(std::string_view id) {
        auto found = world->find(id);
        REQUIRE(found);
        return *found;
    }
    template <typename T> T& get(std::string_view id) {
        return world->registry().get<T>(entity(id));
    }
    void axis(std::string_view name, float value) {
        auto id = mapping.axis(name);
        REQUIRE(id);
        axes[id->value] = value;
    }
    void press(std::string_view name) {
        auto id = mapping.action(name);
        REQUIRE(id);
        actions[id->value].pressed = true;
    }
    // Test calls state a count followed by the duration of each simulated step.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void step(int count = 1, double seconds = 1. / 60.) {
        for (int i = 0; i < count; ++i) {
            const input::State state{tick, actions, axes, {}};
            world->beginStep();
            audio.tick = tick;
            audio.collecting = true;
            auto result = game.fixedUpdate(*world, {seconds, tick, state, &audio});
            audio.collecting = false;
            INFO((result ? "ok" : result.error().message));
            REQUIRE(result);
            REQUIRE(scene::advanceAnimations(*world, seconds));
            REQUIRE(scene::advanceAudio(*world, seconds));
            REQUIRE(world->propagate());
            ++tick;
            std::fill(actions.begin(), actions.end(), input::ButtonState{});
        }
    }
    void place(glm::vec3 position) {
        auto pose = get<Transform>("character").current;
        pose.position = position;
        REQUIRE(world->teleport(entity("character"), pose));
    }
    glm::vec3 position() {
        return get<Transform>("character").current.position;
    }
    std::uint32_t clip(std::string_view name) {
        const auto model = world->modelData(get<MeshRenderer>("character-visual").model);
        REQUIRE(model);
        const auto found = assets::findClip(model->get(), name);
        REQUIRE(found);
        return *found;
    }
};
} // namespace somnium::courtyard::testing
