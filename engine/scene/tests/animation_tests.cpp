// Proves pose maths, fixed-step interpolation and snapshot transactions on CPU.
// Analytic clocks deliberately cross loop/fade boundaries without touching a device.
#include <cmath>
#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/serialization.hpp>

namespace {
using namespace somnium;
using namespace somnium::scene;
assets::Model model() {
    assets::Model value;
    value.topology.resize(2);
    value.topology[1].parent = 0;
    value.topology[1].bind.translation = {0, 1, 0};
    value.skins.push_back(
        {{0, 1}, {glm::mat4(1), glm::translate(glm::mat4(1), glm::vec3(0, -1, 0))}});
    assets::AnimationChannel channel;
    channel.times = {0, 1};
    channel.values = {{0, 0, 0, 0}, {2, 0, 0, 0}};
    value.clips.push_back({"first", 1, {channel}});
    channel.values = {{0, 2, 0, 0}, {0, 4, 0, 0}};
    value.clips.push_back({"second", 1, {channel}});
    return value;
}
void near(glm::vec3 a, glm::vec3 b) {
    for (int i = 0; i < 3; ++i)
        CHECK(a[i] == doctest::Approx(b[i]).epsilon(1e-5));
}
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view) const override {
        return core::Bytes{};
    }
};
struct Loader final : assets::Loader<assets::Model> {
    Result<assets::Model> load(const core::ByteReader&, std::string_view) const override {
        return model();
    }
};
} // namespace

TEST_CASE("clip sampling handles exact keys, STEP, loops and bind defaults") {
    auto source = model();
    std::array<assets::JointPose, 2> pose;
    for (auto [time, expected] : {std::pair{0.0, 0.F}, {.25, .5F}, {1.0, 2.F}, {8.0, 2.F}}) {
        REQUIRE(sampleClip(source, 0, time, false, pose));
        near(pose[0].translation, {expected, 0, 0});
        near(pose[1].translation, {0, 1, 0});
    }
    REQUIRE(sampleClip(source, 0, 8.25, true, pose));
    near(pose[0].translation, {.5F, 0, 0});
    source.clips[0].channels[0].interpolation = assets::Interpolation::Step;
    REQUIRE(sampleClip(source, 0, .999, false, pose));
    near(pose[0].translation, {0, 0, 0});
    REQUIRE(sampleClip(source, 0, 1, false, pose));
    near(pose[0].translation, {2, 0, 0});
    source.clips[0].duration = 0;
    source.clips[0].channels[0].times = {0};
    source.clips[0].channels[0].values = {{3, 0, 0, 0}};
    REQUIRE(sampleClip(source, 0, 100, true, pose));
    near(pose[0].translation, {3, 0, 0});
    CHECK_FALSE(sampleClip(source, 2, 0, true, pose));
    CHECK_FALSE(sampleClip(source, 0, -1, true, pose));
    CHECK_FALSE(sampleClip(source, 0, 0, true, std::span(pose).first(1)));
}

TEST_CASE(
    "rotation follows the short quaternion arc and palette includes ancestors and inverse binds") {
    auto source = model();
    auto& channel = source.clips[0].channels[0];
    channel.path = assets::AnimationPath::Rotation;
    const auto half = std::sqrt(.5F);
    channel.values = {{0, 0, 0, 1}, {0, 0, -half, -half}};
    std::array<assets::JointPose, 2> pose;
    REQUIRE(sampleClip(source, 0, .5, false, pose));
    near(pose[0].rotation * glm::vec3(1, 0, 0), {half, half, 0});
    std::array<glm::mat4, 2> worlds, palette;
    REQUIRE(buildPalette(source, 0, pose, worlds, palette));
    near(glm::vec3(palette[1] * glm::vec4(1, 0, 0, 1)), {half, half, 0});
    source.topology[0].fixedMatrix = glm::translate(glm::mat4(1), glm::vec3(3, 0, 0));
    REQUIRE(buildPalette(source, 0, pose, worlds, palette));
    near(glm::vec3(palette[1] * glm::vec4(1, 0, 0, 1)), {3 + half, half, 0});
    CHECK_FALSE(buildPalette(source, 0, pose, worlds, std::span(palette).first(1)));
}

TEST_CASE("unwrapped clocks interpolate before modulo including zero speed") {
    const auto source = model();
    AnimationPlayer player;
    player.previousTime = .875;
    player.time = 1.125;
    std::array<assets::JointPose, 2> pose, scratch;
    for (auto [alpha, x] : {std::pair{0.F, 1.75F}, {.5F, 0.F}, {1.F, .25F}}) {
        REQUIRE(sampleAnimation(source, player, alpha, pose, scratch));
        near(pose[0].translation, {x, 0, 0});
    }
    player.speed = 0;
    beginAnimationStep(player);
    REQUIRE(advanceAnimation(player, 4));
    CHECK(player.time == 1.125);
    CHECK(player.previousTime == 1.125);
    CHECK_FALSE(advanceAnimation(player, -1));
    CHECK(player.time == 1.125);
}

TEST_CASE("two-clip fades blend, reverse continuously and collapse only at the next step") {
    const auto source = model();
    AnimationPlayer player;
    player.loop = false;
    REQUIRE(transitionAnimation(player, 1, 1));
    beginAnimationStep(player);
    REQUIRE(advanceAnimation(player, .5));
    std::array<assets::JointPose, 2> before, after, scratch;
    REQUIRE(sampleAnimation(source, player, 1, before, scratch));
    near(before[0].translation, {.5F, 1.5F, 0});
    REQUIRE(transitionAnimation(player, 0, 1));
    REQUIRE(sampleAnimation(source, player, 1, after, scratch));
    near(after[0].translation, before[0].translation);
    CHECK_FALSE(transitionAnimation(player, 2, 1));
    beginAnimationStep(player);
    REQUIRE(advanceAnimation(player, .5));
    CHECK(player.targetClip == 0);
    REQUIRE(sampleAnimation(source, player, 1, after, scratch));
    near(after[0].translation, {2, 0, 0});
    beginAnimationStep(player);
    CHECK(player.clip == 0);
    CHECK(player.targetClip == core::kInvalidHandleIndex);
    REQUIRE(sampleAnimation(source, player, 0, after, scratch));
    near(after[0].translation, {2, 0, 0});
    REQUIRE(transitionAnimation(player, 1, 0));
    CHECK(player.clip == 1);
    CHECK(player.time == 0);
}

TEST_CASE("animation snapshots retain double clocks and partial or completed fade history") {
    for (double duration : {.125, .5}) {
        Reader reader;
        Loader loader;
        assets::AssetManager<assets::Model> models(reader, loader);
        AssetContext context{models};
        auto world = std::make_unique<World>(&context);
        auto entity = world->create("animated");
        REQUIRE(entity);
        auto handle = world->requestModel("rig.gltf");
        REQUIRE(handle);
        world->registry().emplace<MeshRenderer>(*entity, *handle);
        auto& player = world->registry().emplace<AnimationPlayer>(*entity);
        player.time = 16777216.123456789;
        REQUIRE(transitionAnimation(player, 1, .5));
        world->beginStep();
        REQUIRE(advanceAnimations(*world, duration));
        CodecRegistry codecs;
        REQUIRE(registerBuiltinCodecs(codecs));
        auto saved = snapshot(*world, codecs);
        REQUIRE(saved);
        auto restored = restore(*saved, codecs, &context);
        REQUIRE(restored);
        auto id = (*restored)->find("animated");
        REQUIRE(id);
        const auto& other = (*restored)->registry().get<AnimationPlayer>(*id);
        CHECK(other.time == player.time);
        CHECK(other.previousTime == player.previousTime);
        CHECK(other.targetTime == player.targetTime);
        CHECK(other.previousTargetTime == player.previousTargetTime);
        CHECK(other.fade == player.fade);
        CHECK(other.previousFade == player.previousFade);
        CHECK(other.targetClip == player.targetClip);
        CHECK(snapshot(**restored, codecs)->canonical == saved->canonical);
        CHECK(snapshot(**restored, codecs)->temporal == saved->temporal);
        restored->reset();
        auto corrupt = *saved;
        auto json = Json::parse(corrupt.canonical);
        json["entities"][0]["components"]["somnium.AnimationPlayer"]["data"]["clip"] = 99;
        corrupt.canonical = json.dump();
        CHECK_FALSE(restore(corrupt, codecs, &context));
        CHECK(models.get(*handle));
        CHECK(snapshot(*world, codecs)->canonical == saved->canonical);
        world.reset();
        CHECK_FALSE(models.get(*handle)); // A failed staging World retained no extra request.
    }
}
