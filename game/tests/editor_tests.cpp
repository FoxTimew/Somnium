// Exercises codec-driven edits, persistence and real gameplay without a window or GPU.
// A test-only component proves that the editor has no built-in list of game types.
#include "edit_session.hpp"
#include "scene_editor.hpp"
#include <chrono>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <somnium/game/codecs.hpp>
#include <somnium/game/sandbox_game.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/scene/animation.hpp>

namespace {
using namespace somnium;
using namespace somnium::scene;
struct Widget {
    float value = 1, previous = 1;
    std::string label = "fixture";
};
ComponentCodec widgetCodec(const bool* rejectRestore = nullptr) {
    ComponentCodec codec{"consumer.Widget", 1,
                         [](const World& world, entt::entity entity) {
                             return world.registry().all_of<Widget>(entity);
                         },
                         [](const World& world, entt::entity entity) -> Result<Json> {
                             const auto& widget = world.registry().get<Widget>(entity);
                             return Json{{"value", widget.value}, {"label", widget.label}};
                         },
                         [](World& world, entt::entity entity, const Json& data,
                            DeserializeContext&) -> Result<void> {
                             auto fields = requireFields(data, {"value", "label"});
                             if (!fields)
                                 return fields;
                             auto value = readNumber(data, "value");
                             auto label = readString(data, "label");
                             if (!value)
                                 return tl::unexpected(value.error());
                             if (!label)
                                 return tl::unexpected(label.error());
                             if (*value < 0)
                                 return tl::unexpected(Error{ErrorCode::InvalidArgument,
                                                             "Widget value must be nonnegative"});
                             world.registry().emplace<Widget>(entity, *value, *value, *label);
                             return {};
                         }};
    codec.captureTemporal = [](const World& world, entt::entity entity) -> Result<Json> {
        return Json{{"previous", world.registry().get<Widget>(entity).previous}};
    };
    codec.restoreTemporal = [rejectRestore](World& world, entt::entity entity,
                                            const Json& data) -> Result<void> {
        if (rejectRestore && *rejectRestore)
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Injected restore failure"});
        auto previous = readNumber(data, "previous");
        if (!previous)
            return tl::unexpected(previous.error());
        world.registry().get<Widget>(entity).previous = *previous;
        return {};
    };
    codec.editor.initial = {{"value", 1}, {"label", "fixture"}};
    return codec;
}
std::string canonical(const World& world, const CodecRegistry& codecs) {
    auto result = serialize(world, codecs);
    REQUIRE(result);
    return *result;
}
struct EmptyReader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view) const override {
        return core::Bytes{};
    }
};
struct ModelLoader final : assets::Loader<assets::Model> {
    Result<assets::Model> load(const core::ByteReader&, std::string_view path) const override {
        if (path == "models/animated.glb") {
            assets::Model model;
            model.topology.resize(1);
            model.skins.push_back({{0}, {glm::mat4(1)}});
            model.clips = {{"idle", 2, {}}, {"walk", .8, {}}};
            return model;
        }
        if (path != "models/valid.glb")
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing editor model"});
        return assets::Model{};
    }
};
struct Editing {
    bool rejectRestore = false;
    EmptyReader reader;
    ModelLoader loader;
    assets::AssetManager<assets::Model> models{reader, loader};
    struct SoundLoader final : assets::Loader<assets::Sound> {
        Result<assets::Sound> load(const core::ByteReader&, std::string_view path) const override {
            if (path != "audio/valid.wav")
                return tl::unexpected(Error{ErrorCode::NotFound, "Missing editor sound"});
            return assets::Sound{48000, 1, std::vector<float>(4800, .25F)};
        }
    } soundLoader;
    assets::AssetManager<assets::Sound> sounds{reader, soundLoader};
    AssetContext assets{models, &sounds};
    CodecRegistry codecs;
    std::unique_ptr<World> world = std::make_unique<World>(&assets);
    Editing() {
        REQUIRE(registerBuiltinCodecs(codecs));
        REQUIRE(game::registerCodecs(codecs));
        REQUIRE(codecs.add(widgetCodec(&rejectRestore)));
        REQUIRE(world->create("root"));
        REQUIRE(world->create("child"));
        REQUIRE(world->create("other"));
        REQUIRE(world->reparent(*world->find("child"), *world->find("root")));
    }
    Result<void> apply(const Json& command) {
        auto changed = runtime::editWorld(*world, codecs, command, &assets);
        if (!changed)
            return tl::unexpected(changed.error());
        world = std::move(changed->world);
        return {};
    }
    template <typename T> T& get(std::string_view id) {
        return world->registry().get<T>(*world->find(id));
    }
};
Json set(std::string id, std::string component, Json data, std::string op = "set") {
    return {{"op", std::move(op)},
            {"id", std::move(id)},
            {"component", std::move(component)},
            {"data", std::move(data)}};
}
Json transform(float x, float scale = 1) {
    return {{"position", {x, 0, 0}}, {"rotation", {0, 0, 0, 1}}, {"scale", {scale, scale, scale}}};
}
template <typename Fixture, typename Check> void withEditor(Fixture& f, Check check) {
    namespace fs = std::filesystem;
    const auto directory =
        fs::temp_directory_path() /
        ("somnium-history-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(fs::create_directory(directory));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    } cleanup{directory};
    {
        std::ofstream source(directory / "scene.json", std::ios::binary);
        source << canonical(*f.world, f.codecs);
        source.close();
        REQUIRE(source.good());
    }
    auto files = platform::SourceFiles::create(directory.generic_string());
    REQUIRE(files);
    input::Configuration mapping;
    game::SandboxGame game;
    runtime::IterationSession modes(f.world, game, f.codecs, mapping, &f.assets);
    runtime::EditSession editor(f.world, modes, f.codecs, *files, "scene.json", &f.assets);
    REQUIRE(editor.initialize());
    check(editor);
}
} // namespace
TEST_CASE("Duplicate a real courtyard door with internal pivot then undo redo and save") {
    auto reader = platform::FileReader::create(SOMNIUM_GAME_ASSETS);
    REQUIRE(reader);
    assets::ModelLoader modelLoader;
    assets::SoundLoader soundLoader;
    assets::AssetManager<assets::Model> models(*reader, modelLoader);
    assets::AssetManager<assets::Sound> sounds(*reader, soundLoader);
    struct RealEditing {
        scene::AssetContext assets;
        scene::CodecRegistry codecs;
        std::unique_ptr<scene::World> world;
    } f{{models, &sounds}, {}, {}};
    REQUIRE(registerBuiltinCodecs(f.codecs));
    REQUIRE(game::registerCodecs(f.codecs));
    auto loaded = scene::load(*reader, "scenes/courtyard.json", f.codecs, &f.assets);
    REQUIRE(loaded);
    f.world = std::move(*loaded);
    withEditor(f, [&](runtime::EditSession& editor) {
        const auto before = *snapshot(*f.world, f.codecs);
        const auto size = f.world->size();
        const auto doorId = std::string("door-west");
        const auto originalPivot = std::string(
            *f.world->id(f.world->registry().get<game::Door>(*f.world->find(doorId)).pivot));
        auto duplicated = editor.execute({{"op", "duplicate"}, {"id", doorId}}, 0);
        REQUIRE(duplicated);
        REQUIRE(duplicated->selected);
        const auto copiedId = *duplicated->selected;
        const auto copied = *f.world->find(copiedId);
        const auto pivot = f.world->registry().get<game::Door>(copied).pivot;
        CHECK(*f.world->id(pivot) != originalPivot);
        CHECK(f.world->registry().get<Hierarchy>(pivot).parent == copied);
        const auto leaf = f.world->registry().get<Hierarchy>(pivot).firstChild;
        REQUIRE(leaf != entt::null);
        CHECK(f.world->registry().all_of<MeshRenderer>(leaf));
        CHECK(f.world->registry().get<Hierarchy>(copied).parent ==
              f.world->registry().get<Hierarchy>(*f.world->find(doorId)).parent);
        CHECK(f.world->size() == size + 3);
        const auto after = *snapshot(*f.world, f.codecs);
        REQUIRE(editor.execute({{"op", "undo"}}, 1));
        CHECK(snapshot(*f.world, f.codecs)->canonical == before.canonical);
        CHECK(snapshot(*f.world, f.codecs)->temporal == before.temporal);
        CHECK_FALSE(f.world->find(copiedId));
        CHECK_FALSE(editor.dirty());
        REQUIRE(editor.execute({{"op", "redo"}}, 2));
        CHECK(snapshot(*f.world, f.codecs)->canonical == after.canonical);
        CHECK(snapshot(*f.world, f.codecs)->temporal == after.temporal);
        REQUIRE(editor.execute({{"op", "save"}}, 3));
        CHECK_FALSE(editor.dirty());
        auto restored = restore(after, f.codecs, &f.assets);
        REQUIRE(restored);
        const auto restoredDoor = *(*restored)->find(copiedId);
        const auto restoredPivot = (*restored)->registry().get<game::Door>(restoredDoor).pivot;
        CHECK((*restored)->registry().get<Hierarchy>(restoredPivot).parent == restoredDoor);
    });
}
TEST_CASE("Walk reference speed is editable, saved and restored by undo and redo") {
    Editing f;
    auto initial = f.codecs.find("game.Character")->editor.initial;
    initial["visual"] = "child";
    REQUIRE(f.apply(set("other", "game.Character", initial, "add")));
    withEditor(f, [&](runtime::EditSession& editor) {
        auto edited = initial;
        edited["walkReferenceSpeed"] = 1.25;
        REQUIRE(editor.execute(set("other", "game.Character", edited), 0));
        CHECK(f.get<game::Character>("other").walkReferenceSpeed == 1.25F);
        CHECK(editor.dirty());
        REQUIRE(editor.execute({{"op", "save"}}, 0));
        CHECK_FALSE(editor.dirty());
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK(f.get<game::Character>("other").walkReferenceSpeed == 3);
        CHECK(editor.dirty());
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
        CHECK(f.get<game::Character>("other").walkReferenceSpeed == 1.25F);
        CHECK_FALSE(editor.dirty());
        REQUIRE(editor.execute({{"op", "reload"}, {"discard", false}}, 0));
        CHECK(f.get<game::Character>("other").walkReferenceSpeed == 1.25F);
        CHECK_FALSE(editor.dirty());
    });
}
TEST_CASE("Save, Play Stop and explicit reload preserve the editor baseline transactionally") {
    namespace fs = std::filesystem;
    Editing f;
    std::ifstream fixture(SOMNIUM_GAME_FIXTURE);
    const std::string text{std::istreambuf_iterator<char>(fixture),
                           std::istreambuf_iterator<char>()};
    auto loaded = deserialize(text, f.codecs, &f.assets);
    REQUIRE(loaded);
    f.world = std::move(*loaded);
    REQUIRE(f.apply(set("character-visual", "somnium.MeshRenderer",
                        {{"model", "models/animated.glb"}}, "add")));
    REQUIRE(f.apply(set("character-visual", "somnium.AnimationPlayer",
                        f.codecs.find("somnium.AnimationPlayer")->editor.initial, "add")));
    std::ifstream mappingFile(SOMNIUM_GAME_MAPPING);
    const std::string mappingText{std::istreambuf_iterator<char>(mappingFile),
                                  std::istreambuf_iterator<char>()};
    auto mapping = input::Configuration::parse(mappingText);
    REQUIRE(mapping);
    const auto directory =
        fs::temp_directory_path() /
        ("somnium-edit-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(fs::create_directory(directory));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    } cleanup{directory};
    const auto write = [&](std::string_view value) {
        std::ofstream file(directory / "scene.json", std::ios::binary);
        file << value;
        file.close();
        REQUIRE(file.good());
    };
    write(canonical(*f.world, f.codecs));
    auto files = platform::SourceFiles::create(directory.generic_string());
    REQUIRE(files);
    game::SandboxGame game;
    runtime::IterationSession modes(f.world, game, f.codecs, *mapping, &f.assets);
    runtime::EditSession editor(f.world, modes, f.codecs, *files, "scene.json", &f.assets);
    REQUIRE(editor.initialize());
    auto character = f.codecs.find("game.Character")->editor.initial;
    character["speed"] = 4;
    character["visual"] = "character-visual";
    REQUIRE(editor.execute(set("character", "game.Character", character), 0));
    CHECK(editor.dirty());
    const auto editing = canonical(*f.world, f.codecs);
    REQUIRE(editor.execute({{"op", "play"}}, 20));
    std::vector<input::ButtonState> buttons(mapping->actions().size());
    std::vector<float> axes(mapping->axes().size());
    axes[mapping->axis("MoveX")->value] = 1;
    for (std::uint64_t step = 20; step != 30; ++step) {
        f.world->beginStep();
        REQUIRE(game.fixedUpdate(*f.world, {1. / 60., step, {step, buttons, axes, {}}}));
        REQUIRE(advanceAnimations(*f.world, 1. / 60.));
        REQUIRE(f.world->propagate());
    }
    const auto model = f.world->modelData(f.get<MeshRenderer>("character-visual").model);
    REQUIRE(model);
    const auto walk = assets::findClip(model->get(), "walk");
    REQUIRE(walk);
    CHECK(f.get<AnimationPlayer>("character-visual").targetClip == *walk);
    CHECK(f.get<AnimationPlayer>("character-visual").time > 0);
    CHECK(canonical(*f.world, f.codecs) != editing);
    CHECK_FALSE(editor.execute({{"op", "save"}}, 30));
    CHECK(editor.error().find("Play") != std::string::npos);
    CHECK_FALSE(editor.execute({{"op", "undo"}}, 30));
    CHECK_FALSE(editor.execute({{"op", "redo"}}, 30));
    REQUIRE(editor.execute({{"op", "stop"}}, 30));
    CHECK(f.get<AnimationPlayer>("character-visual").time == 0);
    CHECK(f.get<AnimationPlayer>("character-visual").targetClip == core::kInvalidHandleIndex);
    CHECK(canonical(*f.world, f.codecs) == editing);
    CHECK(editor.dirty());
    CHECK(editor.undoCount() == 1);
    REQUIRE(editor.execute({{"op", "save"}}, 31));
    CHECK_FALSE(editor.dirty());
    REQUIRE(files->read("scene.json"));
    CHECK(*files->read("scene.json") == editing);
    REQUIRE(editor.execute({{"op", "save"}}, 32));
    CHECK(*files->read("scene.json") == editing);
    REQUIRE(editor.execute(set("character", "somnium.Name", {{"value", "Unsaved"}}), 33));
    const auto unsaved = canonical(*f.world, f.codecs);
    CHECK_FALSE(editor.execute({{"op", "reload"}, {"discard", false}}, 34));
    write("{invalid");
    CHECK_FALSE(editor.execute({{"op", "reload"}, {"discard", true}}, 34));
    CHECK(editor.undoCount() == 2);
    CHECK(canonical(*f.world, f.codecs) == unsaved);
    CHECK(editor.dirty());
    CHECK_FALSE(editor.execute({{"op", "save"}}, 35));
    CHECK(editor.dirty());
    CHECK(*files->read("scene.json") == "{invalid");
    write(editing);
    REQUIRE(editor.execute({{"op", "reload"}, {"discard", true}}, 36));
    CHECK_FALSE(editor.dirty());
    CHECK(canonical(*f.world, f.codecs) == editing);
    auto restarted = deserialize(*files->read("scene.json"), f.codecs, &f.assets);
    REQUIRE(restarted);
    CHECK(canonical(**restarted, f.codecs) == editing);
}
