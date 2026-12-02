// Exercises codec-driven edits and persistence with an autonomous CPU consumer.
// A test-only component proves that the editor has no built-in list of game types.
#include "edit_session.hpp"
#include "scene_editor.hpp"
#include <chrono>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <somnium/core/assert.hpp>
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

struct Reference {
    entt::entity target = entt::null;
};
ComponentCodec referenceCodec() {
    ComponentCodec codec{
        "consumer.Reference", 1,
        [](const World& world, entt::entity entity) {
            return world.registry().all_of<Reference>(entity);
        },
        [](const World& world, entt::entity entity) -> Result<Json> {
            auto id = world.id(world.registry().get<Reference>(entity).target);
            if (!id)
                return tl::unexpected(id.error());
            return Json{{"target", *id}};
        },
        [](World& world, entt::entity entity, const Json& data,
           DeserializeContext& context) -> Result<void> {
            auto fields = requireFields(data, {"target"});
            if (!fields)
                return fields;
            auto target = readString(data, "target");
            if (!target)
                return tl::unexpected(target.error());
            world.registry().emplace<Reference>(entity);
            context.deferEntity(
                entity, "consumer.Reference/target", *target,
                [](World& result, entt::entity owner, entt::entity resolved) -> Result<void> {
                    result.registry().get<Reference>(owner).target = resolved;
                    return {};
                });
            return {};
        }};
    codec.editor.initial = {{"target", "root"}};
    return codec;
}
class EditorGame final : public runtime::Gameplay {
  public:
    Result<void> start(World& world, const runtime::StartContext&) override {
        if (!world.find("root"))
            return tl::unexpected(Error{ErrorCode::NotFound, "Editor fixture root missing"});
        m_running = true;
        return {};
    }
    Result<void> applicationUpdate(World&, const runtime::FixedUpdate&,
                                   runtime::GameCommands& commands) override {
        return commands.pause(false);
    }
    Result<runtime::ServiceState> serviceState(const World&) const override {
        return runtime::ServiceState{false, {0}};
    }
    Result<void> afterRestart(World&, std::uint32_t, runtime::GameCommands& commands) override {
        return commands.pause(false);
    }
    Result<void> fixedUpdate(World& world, const runtime::FixedUpdate& update) override {
        SOMNIUM_ASSERT(m_running);
        auto entity = world.find("root");
        if (!entity)
            return tl::unexpected(entity.error());
        auto pose = world.registry().get<Transform>(*entity).current;
        pose.position.x += static_cast<float>(update.seconds);
        for (auto animated : world.registry().view<AnimationPlayer>()) {
            auto& player = world.registry().get<AnimationPlayer>(animated);
            auto model = world.modelData(world.registry().get<MeshRenderer>(animated).model);
            if (!model)
                return tl::unexpected(model.error());
            auto clip = assets::findClip(model->get(), "walk");
            if (!clip)
                return tl::unexpected(clip.error());
            if (player.targetClip != *clip) {
                auto result = transitionAnimation(player, *clip, .2);
                if (!result)
                    return result;
            }
        }
        return world.setLocal(*entity, pose);
    }
    Result<void> emitInterface(const World&, ui::Context& context) const override {
        return context.panel({0, 0, 10, 10}, {1, 0, 0, 1});
    }
    void stop(World&) override {
        m_running = false;
    }

  private:
    bool m_running = false;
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
        REQUIRE(codecs.add(referenceCodec()));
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
    EditorGame game;
    runtime::IterationSession modes(f.world, game, f.codecs, mapping, &f.assets);
    runtime::EditSession editor(f.world, modes, f.codecs, *files, "scene.json", &f.assets);
    REQUIRE(editor.initialize());
    check(editor);
}
} // namespace
TEST_CASE("Duplicate preserves external references and rolls back a codec failure") {
    Editing f;
    auto& camera = f.world->registry().emplace<Reference>(*f.world->find("child"));
    camera.target = *f.world->find("other");
    f.world->registry().emplace<Widget>(*f.world->find("root"), 2.F, .5F, "root");
    const auto before = *snapshot(*f.world, f.codecs);
    auto duplicated =
        runtime::editWorld(*f.world, f.codecs, {{"op", "duplicate"}, {"id", "root"}}, &f.assets);
    REQUIRE(duplicated);
    const auto root = *duplicated->world->find(duplicated->selected);
    const auto child = duplicated->world->registry().get<Hierarchy>(root).firstChild;
    CHECK(*duplicated->world->id(duplicated->world->registry().get<Reference>(child).target) ==
          "other");
    CHECK(duplicated->world->registry().get<Widget>(root).previous == .5F);
    CHECK(duplicated->world->registry().get<Widget>(root).label == "root");
    f.rejectRestore = true;
    CHECK_FALSE(f.apply({{"op", "duplicate"}, {"id", "root"}}));
    CHECK(snapshot(*f.world, f.codecs)->canonical == before.canonical);
    CHECK(snapshot(*f.world, f.codecs)->temporal == before.temporal);
}
TEST_CASE("Sound source edits save reload undo and redo without leaking failed requests") {
    Editing f;
    REQUIRE(f.apply(set("root", "somnium.AudioListener", {{"enabled", true}}, "add")));
    withEditor(f, [&](runtime::EditSession& editor) {
        auto source = f.codecs.find("somnium.AudioSource")->editor.initial;
        source["sound"] = "audio/valid.wav";
        source["gain"] = .4;
        source["loop"] = true;
        REQUIRE(editor.execute(set("child", "somnium.AudioSource", source, "add"), 0));
        const auto handle = f.get<AudioSource>("child").sound;
        source["gain"] = .7;
        REQUIRE(editor.execute(set("child", "somnium.AudioSource", source), 0));
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK(f.get<AudioSource>("child").gain == .4F);
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
        CHECK(f.get<AudioSource>("child").gain == .7F);
        CHECK(f.get<AudioSource>("child").sound == handle);
        REQUIRE(editor.execute({{"op", "save"}}, 0));
        CHECK_FALSE(editor.dirty());
        const auto saved = canonical(*f.world, f.codecs);
        source["sound"] = "audio/missing.wav";
        CHECK_FALSE(editor.execute(set("child", "somnium.AudioSource", source), 0));
        CHECK(canonical(*f.world, f.codecs) == saved);
        CHECK_FALSE(editor.dirty());
        REQUIRE(f.sounds.get(handle));
        REQUIRE(editor.execute(
            {{"op", "remove"}, {"id", "child"}, {"component", "somnium.AudioSource"}}, 0));
        CHECK_FALSE(f.sounds.state(handle));
        REQUIRE(editor.execute({{"op", "reload"}, {"discard", true}}, 0));
        CHECK(f.get<AudioSource>("child").gain == .7F);
        CHECK(canonical(*f.world, f.codecs) == saved);
        CHECK_FALSE(editor.dirty());
    });
}
TEST_CASE("Animation codec edits save reload undo and redo through the generic editor") {
    Editing f;
    REQUIRE(
        f.apply(set("child", "somnium.MeshRenderer", {{"model", "models/animated.glb"}}, "add")));
    const auto initial = f.codecs.find("somnium.AnimationPlayer")->editor.initial;
    REQUIRE(f.apply(set("child", "somnium.AnimationPlayer", initial, "add")));
    const auto model = f.world->modelData(f.get<MeshRenderer>("child").model);
    REQUIRE(model);
    const auto walk = assets::findClip(model->get(), "walk");
    REQUIRE(walk);
    const auto missingClip = model->get().clips.size();
    withEditor(f, [&](runtime::EditSession& editor) {
        auto edited = initial;
        edited["speed"] = .5;
        edited["targetClip"] = *walk;
        edited["fadeDuration"] = .4;
        edited["fade"] = .1;
        edited["time"] = .75;
        edited["targetTime"] = .125;
        REQUIRE(editor.execute(set("child", "somnium.AnimationPlayer", edited), 0));
        CHECK(editor.dirty());
        CHECK(f.get<AnimationPlayer>("child").time == .75);
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK_FALSE(editor.dirty());
        CHECK(f.get<AnimationPlayer>("child").time == 0);
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
        const auto expected = canonical(*f.world, f.codecs);
        REQUIRE(editor.execute({{"op", "save"}}, 0));
        CHECK_FALSE(editor.dirty());
        REQUIRE(editor.execute({{"op", "reload"}, {"discard", false}}, 0));
        CHECK(canonical(*f.world, f.codecs) == expected);
        CHECK(f.get<AnimationPlayer>("child").targetTime == .125);
        CHECK(f.get<AnimationPlayer>("child").fade == .1);
        edited["clip"] = missingClip;
        CHECK_FALSE(editor.execute(set("child", "somnium.AnimationPlayer", edited), 0));
        CHECK(canonical(*f.world, f.codecs) == expected);
        CHECK_FALSE(editor.dirty());
    });
}
TEST_CASE("Undo and redo preserve exact snapshots and follow the saved baseline") {
    Editing f;
    REQUIRE(f.apply(set("child", "consumer.Widget", {{"value", 2}, {"label", "initial"}}, "add")));
    f.get<Widget>("child").previous = 0.25F;
    const auto initial = snapshot(*f.world, f.codecs);
    REQUIRE(initial);
    withEditor(f, [&](runtime::EditSession& editor) {
        CHECK_FALSE(editor.execute({{"op", "undo"}}, 0));
        REQUIRE(editor.execute(set("child", "consumer.Widget", {{"value", 7}, {"label", "edited"}}),
                               0));
        const auto edited = snapshot(*f.world, f.codecs);
        REQUIRE(edited);
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        auto restored = snapshot(*f.world, f.codecs);
        REQUIRE(restored);
        CHECK(restored->canonical == initial->canonical);
        CHECK(restored->temporal == initial->temporal);
        CHECK_FALSE(editor.dirty());
        CHECK(editor.undoCount() == 0);
        CHECK(editor.redoCount() == 1);
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
        restored = snapshot(*f.world, f.codecs);
        REQUIRE(restored);
        CHECK(restored->canonical == edited->canonical);
        CHECK(restored->temporal == edited->temporal);
        REQUIRE(editor.execute({{"op", "save"}}, 0));
        CHECK_FALSE(editor.dirty());
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK(editor.dirty());
        REQUIRE(editor.execute({{"op", "save"}}, 0));
        CHECK_FALSE(editor.dirty());
        CHECK(editor.redoCount() == 1);
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
        CHECK(editor.dirty());
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK_FALSE(editor.execute(
            set("child", "consumer.Widget", {{"value", -1}, {"label", "invalid"}}), 0));
        CHECK(editor.redoCount() == 1);
        REQUIRE(editor.execute(set("child", "somnium.Name", {{"value", "new branch"}}), 0));
        CHECK(editor.redoCount() == 0);
        CHECK(editor.undoCount() == 1);
        CHECK_FALSE(editor.execute({{"op", "redo"}}, 0));
        REQUIRE(editor.execute({{"op", "undo"}}, 0));
        CHECK_FALSE(editor.dirty());
    });
}
TEST_CASE("A failed history restoration changes neither cursor nor active asset requests") {
    Editing f;
    REQUIRE(f.apply(set("child", "somnium.MeshRenderer", {{"model", "models/valid.glb"}}, "add")));
    REQUIRE(f.apply(set("child", "consumer.Widget", {{"value", 2}, {"label", "initial"}}, "add")));
    const auto model = f.get<MeshRenderer>("child").model;
    withEditor(f, [&](runtime::EditSession& editor) {
        REQUIRE(editor.execute(set("child", "somnium.Name", {{"value", "edited"}}), 0));
        for (auto operation : {"undo", "redo"}) {
            const auto before = snapshot(*f.world, f.codecs);
            REQUIRE(before);
            const auto undo = editor.undoCount(), redo = editor.redoCount();
            const auto bytes = editor.historyBytes(), revision = editor.revision();
            const auto dirty = editor.dirty();
            f.rejectRestore = true;
            auto failed = editor.execute({{"op", operation}}, 0);
            REQUIRE_FALSE(failed);
            CHECK(failed.error().message.find("Injected restore failure") != std::string::npos);
            const auto after = snapshot(*f.world, f.codecs);
            REQUIRE(after);
            CHECK(after->canonical == before->canonical);
            CHECK(after->temporal == before->temporal);
            CHECK(editor.undoCount() == undo);
            CHECK(editor.redoCount() == redo);
            CHECK(editor.historyBytes() == bytes);
            CHECK(editor.revision() == revision);
            CHECK(editor.dirty() == dirty);
            CHECK(f.models.get(model));
            f.rejectRestore = false;
            REQUIRE(editor.execute({{"op", operation}}, 0));
        }
        f.world.reset();
        // History retains paths only; neither successful nor failed candidates leak requests.
        CHECK_FALSE(f.models.state(model));
    });
}
TEST_CASE("History bounds combine undo and redo and evict the oldest reachable states") {
    Editing f;
    withEditor(f, [&](runtime::EditSession& editor) {
        for (int index = 1; index <= 20; ++index)
            REQUIRE(
                editor.execute(set("root", "somnium.Name", {{"value", std::to_string(index)}}), 0));
        CHECK(editor.undoCount() == 16);
        for (int index = 19; index >= 4; --index) {
            REQUIRE(editor.execute({{"op", "undo"}}, 0));
            CHECK(f.get<Name>("root").value == std::to_string(index));
            CHECK(editor.undoCount() + editor.redoCount() == 16);
        }
        CHECK_FALSE(editor.execute({{"op", "undo"}}, 0));
        for (int index = 5; index <= 20; ++index) {
            REQUIRE(editor.execute({{"op", "redo"}}, 0));
            CHECK(f.get<Name>("root").value == std::to_string(index));
        }
        CHECK_FALSE(editor.execute({{"op", "redo"}}, 0));
        REQUIRE(editor.execute({{"op", "reload"}, {"discard", true}}, 0));
        CHECK(editor.undoCount() == 0);
        CHECK(editor.redoCount() == 0);
        CHECK(editor.historyBytes() == 0);
        constexpr auto budget = std::size_t{16} * 1024 * 1024;
        const std::string large(std::size_t{4} * 1024 * 1024, 'x');
        for (int index = 0; index < 6; ++index) {
            REQUIRE(editor.execute(
                set("root", "somnium.Name", {{"value", large + std::to_string(index)}}), 0));
            CHECK(editor.historyBytes() <= budget);
        }
        CHECK(editor.undoCount() < 6);
        const auto retained = editor.undoCount();
        for (std::size_t index = 0; index != retained; ++index) {
            REQUIRE(editor.execute({{"op", "undo"}}, 0));
            CHECK(editor.historyBytes() <= budget);
        }
        REQUIRE(editor.redoCount() != 0);
        const auto before = canonical(*f.world, f.codecs);
        const auto redo = editor.redoCount();
        CHECK_FALSE(editor.execute(
            set("root", "somnium.Name", {{"value", std::string(budget + 1, 'x')}}), 0));
        CHECK(editor.error().find("16 MiB") != std::string::npos);
        CHECK(canonical(*f.world, f.codecs) == before);
        CHECK(editor.redoCount() == redo);
        REQUIRE(editor.execute({{"op", "redo"}}, 0));
    });
}
TEST_CASE("Generic editor creates, assigns, reparents and deletes through ordinary codecs") {
    Editing f;
    REQUIRE(f.apply(
        {{"op", "create"}, {"id", "authored"}, {"name", "New entity"}, {"parent", "root"}}));
    REQUIRE(
        f.apply(set("authored", "somnium.MeshRenderer", {{"model", "models/valid.glb"}}, "add")));
    const auto model = f.get<MeshRenderer>("authored").model;
    REQUIRE(f.apply(set("authored", "consumer.Widget",
                        f.codecs.find("consumer.Widget")->editor.initial, "add")));
    REQUIRE(
        f.apply(set("authored", "consumer.Widget", {{"value", 7}, {"label", "Game component"}})));
    REQUIRE(f.apply(set("authored", "somnium.Name", {{"value", "Renamed"}})));
    REQUIRE(f.apply(set("authored", "somnium.Transform", transform(3))));
    CHECK(f.get<Widget>("authored").value == 7);
    CHECK(f.get<Name>("authored").value == "Renamed");
    CHECK(f.get<Transform>("authored").world[3].x == 3);
    REQUIRE(f.apply({{"op", "reparent"}, {"id", "authored"}, {"parent", "child"}}));
    CHECK(f.get<Hierarchy>("authored").parent == *f.world->find("child"));
    REQUIRE(f.apply({{"op", "remove"}, {"id", "authored"}, {"component", "consumer.Widget"}}));
    REQUIRE(f.apply({{"op", "delete"}, {"id", "root"}}));
    CHECK_FALSE(f.world->find("root"));
    CHECK_FALSE(f.world->find("child"));
    CHECK_FALSE(f.world->find("authored"));
    CHECK(f.world->find("other"));
    CHECK_FALSE(f.models.state(model));
}
TEST_CASE("Invalid edits preserve the active World, history and all model requests") {
    Editing f;
    REQUIRE(f.apply(set("child", "somnium.MeshRenderer", {{"model", "models/valid.glb"}}, "add")));
    REQUIRE(f.apply(set("other", "consumer.Reference", {{"target", "child"}}, "add")));
    REQUIRE(f.apply(set("child", "consumer.Widget", {{"value", 2}, {"label", "ok"}}, "add")));
    const auto original = snapshot(*f.world, f.codecs);
    REQUIRE(original);
    const auto handle = f.get<MeshRenderer>("child").model;
    for (const auto& command :
         {Json{{"op", "reparent"}, {"id", "root"}, {"parent", "child"}},
          Json{{"op", "delete"}, {"id", "child"}},
          Json{{"op", "remove"}, {"id", "root"}, {"component", "somnium.Transform"}},
          set("child", "somnium.MeshRenderer", {{"model", "models/missing.glb"}}),
          set("child", "consumer.Widget", {{"value", -1}, {"label", "bad"}}),
          set("root", "somnium.Transform", transform(0, 0)),
          set("root", "unknown.Component", Json::object(), "add")}) {
        CHECK_FALSE(f.apply(command));
        const auto after = snapshot(*f.world, f.codecs);
        REQUIRE(after);
        CHECK(after->canonical == original->canonical);
        CHECK(after->temporal == original->temporal);
        CHECK(f.models.get(handle));
    }
    REQUIRE(f.apply(set("child", "somnium.Camera",
                        {{"verticalFovRadians", 1}, {"near", .1}, {"far", 100}}, "add")));
    CHECK_FALSE(f.apply(set("root", "somnium.Transform", transform(0, 2))));
}
TEST_CASE("Unchanged codec histories survive while edited transform branches teleport") {
    Editing f;
    REQUIRE(f.apply(set("other", "consumer.Widget", {{"value", 9}, {"label", "keep"}}, "add")));
    f.get<Widget>("other").previous = 2;
    f.world->beginStep();
    REQUIRE(f.world->setLocal(*f.world->find("root"), {.position = {5, 0, 0}}));
    REQUIRE(f.world->setLocal(*f.world->find("child"), {.position = {3, 0, 0}}));
    REQUIRE(f.world->setLocal(*f.world->find("other"), {.position = {7, 0, 0}}));
    REQUIRE(f.apply(set("child", "somnium.Name", {{"value", "History unchanged"}})));
    CHECK(f.get<Transform>("root").previous.position.x == 0);
    CHECK(f.get<Transform>("child").previous.position.x == 0);
    CHECK(f.get<Widget>("other").previous == 2);
    REQUIRE(f.apply(set("root", "somnium.Transform", transform(8))));
    CHECK(f.get<Transform>("root").previous.position.x == 8);
    CHECK(f.get<Transform>("child").previous.position.x == 3);
    CHECK(f.get<Transform>("other").previous.position.x == 0);
    CHECK(f.get<Widget>("other").previous == 2);
    REQUIRE(f.apply(set("other", "consumer.Widget", {{"value", 11}, {"label", "changed"}})));
    CHECK(f.get<Widget>("other").previous == 11);
    REQUIRE(f.apply({{"op", "reparent"}, {"id", "child"}, {"parent", "other"}}));
    CHECK(f.get<Transform>("child").previous.position.x == 3);
    CHECK(f.get<Transform>("other").previous.position.x == 0);
}
TEST_CASE("Save, Play Stop and explicit reload preserve the editor baseline transactionally") {
    namespace fs = std::filesystem;
    Editing f;
    REQUIRE(
        f.apply(set("child", "somnium.MeshRenderer", {{"model", "models/animated.glb"}}, "add")));
    REQUIRE(f.apply(set("child", "somnium.AnimationPlayer",
                        f.codecs.find("somnium.AnimationPlayer")->editor.initial, "add")));
    REQUIRE(f.apply(set("root", "consumer.Widget", {{"value", 1}, {"label", "initial"}}, "add")));
    auto mapping = input::Configuration::parse(R"({"version":1,"actions":[],"axes":[]})");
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
    EditorGame game;
    runtime::IterationSession modes(f.world, game, f.codecs, *mapping, &f.assets);
    runtime::EditSession editor(f.world, modes, f.codecs, *files, "scene.json", &f.assets);
    REQUIRE(editor.initialize());
    REQUIRE(editor.execute(set("root", "consumer.Widget", {{"value", 4}, {"label", "edited"}}), 0));
    CHECK(editor.dirty());
    const auto editing = canonical(*f.world, f.codecs);
    REQUIRE(editor.execute({{"op", "play"}}, 20));
    std::vector<input::ButtonState> buttons(mapping->actions().size());
    std::vector<float> axes(mapping->axes().size());
    for (std::uint64_t step = 20; step != 30; ++step) {
        f.world->beginStep();
        REQUIRE(game.fixedUpdate(*f.world, {1. / 60., step, {step, buttons, axes, {}}}));
        REQUIRE(advanceAnimations(*f.world, 1. / 60.));
        REQUIRE(f.world->propagate());
    }
    const auto model = f.world->modelData(f.get<MeshRenderer>("child").model);
    REQUIRE(model);
    const auto walk = assets::findClip(model->get(), "walk");
    REQUIRE(walk);
    CHECK(f.get<AnimationPlayer>("child").targetClip == *walk);
    CHECK(f.get<AnimationPlayer>("child").time > 0);
    CHECK(canonical(*f.world, f.codecs) != editing);
    CHECK_FALSE(editor.execute({{"op", "save"}}, 30));
    CHECK(editor.error().find("Play") != std::string::npos);
    CHECK_FALSE(editor.execute({{"op", "undo"}}, 30));
    CHECK_FALSE(editor.execute({{"op", "redo"}}, 30));
    REQUIRE(editor.execute({{"op", "stop"}}, 30));
    CHECK(f.get<AnimationPlayer>("child").time == 0);
    CHECK(f.get<AnimationPlayer>("child").targetClip == core::kInvalidHandleIndex);
    CHECK(canonical(*f.world, f.codecs) == editing);
    CHECK(editor.dirty());
    CHECK(editor.undoCount() == 1);
    REQUIRE(editor.execute({{"op", "save"}}, 31));
    CHECK_FALSE(editor.dirty());
    REQUIRE(files->read("scene.json"));
    CHECK(*files->read("scene.json") == editing);
    REQUIRE(editor.execute({{"op", "save"}}, 32));
    CHECK(*files->read("scene.json") == editing);
    REQUIRE(editor.execute(set("root", "somnium.Name", {{"value", "Unsaved"}}), 33));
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
TEST_CASE("Editor replay rejects malformed, unordered and unversioned command streams") {
    REQUIRE(runtime::parseEditorReplay(
        R"({"version":1,"commands":[{"step":0,"command":{"op":"save"}},{"step":0,"command":{"op":"play"}}]})"));
    for (auto text :
         {R"({"version":2,"commands":[]})",
          R"({"version":1,"commands":[{"step":-1,"command":{}}]})",
          R"({"version":1,"commands":[{"step":2,"command":{}},{"step":1,"command":{}}]})",
          R"({"version":1,"commands":[{"step":0,"command":{},"errorContains":""}]})",
          R"({"version":1,"commands":[],"unknown":true})"})
        CHECK_FALSE(runtime::parseEditorReplay(text));
}
