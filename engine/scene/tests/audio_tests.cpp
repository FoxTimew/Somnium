// Exercises authored audio without a device: fixed clocks, checked codecs and staged leases.
// The synthetic loader makes failed requests and exact duration boundaries observable.
#include <doctest/doctest.h>
#include <limits>
#include <somnium/scene/audio.hpp>
#include <somnium/scene/serialization.hpp>

namespace {
using namespace somnium;
using namespace somnium::scene;
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view) const override {
        return tl::unexpected(Error{ErrorCode::NotFound, "Synthetic fixture has no files"});
    }
};
struct Sounds final : assets::Loader<assets::Sound> {
    Result<assets::Sound> load(const core::ByteReader&, std::string_view path) const override {
        if (path == "missing.wav")
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing sound fixture"});
        const std::uint32_t channels = path == "stereo.wav" ? 2U : 1U;
        return assets::Sound{600, channels, std::vector<float>(std::size_t{1200} * channels, .25F)};
    }
};
struct Fixture {
    Reader reader;
    assets::ModelLoader modelsLoader;
    Sounds soundsLoader;
    assets::AssetManager<assets::Model> models{reader, modelsLoader};
    assets::AssetManager<assets::Sound> sounds{reader, soundsLoader};
    AssetContext context{models, &sounds};
    CodecRegistry codecs;
    Fixture() {
        REQUIRE(registerBuiltinCodecs(codecs));
    }
    std::unique_ptr<World> world() {
        auto result = std::make_unique<World>(&context);
        auto entity = result->create("loop");
        REQUIRE(entity);
        auto handle = result->requestSound("loop.wav");
        REQUIRE(handle);
        auto& source = result->registry().emplace<AudioSource>(*entity);
        source.sound = *handle;
        source.loop = true;
        auto listener = result->create("listener");
        REQUIRE(listener);
        result->registry().emplace<AudioListener>(*listener);
        REQUIRE(result->propagate());
        return result;
    }
};
AudioSource& source(World& world) {
    auto entity = world.find("loop");
    REQUIRE(entity);
    return world.registry().get<AudioSource>(*entity);
}
Json& sourceData(Json& document) {
    for (auto& record : document["entities"])
        if (record["id"] == "loop")
            return record["components"]["somnium.AudioSource"]["data"];
    FAIL("Missing loop source record");
    return document;
}
} // namespace
TEST_CASE("Audio snapshot preserves unwrapped clocks and releases all staged sound requests") {
    Fixture fixture;
    auto world = fixture.world();
    auto& loop = source(*world);
    loop.time = 16777216.123456789;
    loop.gain = .25F;
    const auto handle = loop.sound;
    auto saved = snapshot(*world, fixture.codecs);
    REQUIRE(saved);
    CHECK(saved->canonical.find("loop.wav") != std::string::npos);
    CHECK(saved->canonical.find("muted") == std::string::npos);
    CHECK(saved->canonical.find("master") == std::string::npos);
    auto candidate = restore(*saved, fixture.codecs, &fixture.context);
    REQUIRE(candidate);
    CHECK(source(**candidate).time == loop.time);
    CHECK(source(**candidate).gain == .25F);
    CHECK(source(**candidate).sound == handle);
    CHECK(snapshot(**candidate, fixture.codecs)->canonical == saved->canonical);
    world.reset();
    CHECK(fixture.sounds.get(handle));
    candidate->reset();
    CHECK_FALSE(fixture.sounds.get(handle));
}
TEST_CASE("Failed audio restore is transactional after acquisitions and malformed fields") {
    Fixture fixture;
    auto world = fixture.world();
    const auto handle = source(*world).sound;
    const auto saved = snapshot(*world, fixture.codecs);
    REQUIRE(saved);
    for (const auto& replacement : {Json("missing.wav"), Json(42)}) {
        auto invalid = Json::parse(saved->canonical);
        sourceData(invalid)["sound"] = replacement;
        auto failed = deserialize(invalid.dump(), fixture.codecs, &fixture.context);
        REQUIRE_FALSE(failed);
        CHECK(snapshot(*world, fixture.codecs)->canonical == saved->canonical);
        CHECK(fixture.sounds.get(handle));
    }
    // This failure is after a second Ready asset was acquired by the candidate.
    auto invalid = Json::parse(saved->canonical);
    sourceData(invalid)["sound"] = "candidate.wav";
    sourceData(invalid)["gain"] = -1;
    auto failed = deserialize(invalid.dump(), fixture.codecs, &fixture.context);
    REQUIRE_FALSE(failed);
    CHECK(failed.error().message.find("loop") != std::string::npos);
    auto released = fixture.sounds.identify("candidate.wav");
    REQUIRE(released);
    CHECK(*fixture.sounds.state(*released) == assets::State::Unloaded);
    REQUIRE(fixture.sounds.unload(*released));
    invalid = Json::parse(saved->canonical);
    sourceData(invalid)["muted"] = true;
    CHECK_FALSE(deserialize(invalid.dump(), fixture.codecs, &fixture.context));
    AssetContext noSounds{fixture.models};
    CHECK_FALSE(restore(*saved, fixture.codecs, &noSounds));
    world.reset();
    CHECK_FALSE(fixture.sounds.get(handle));
}
TEST_CASE("Audio validates a single listener, mono spatial sources and finite bounds") {
    Fixture fixture;
    auto world = fixture.world();
    auto& loop = source(*world);
    const auto listener = *world->find("listener");
    auto& enabled = world->registry().get<AudioListener>(listener).enabled;
    enabled = false;
    CHECK_FALSE(world->validate());
    loop.spatial = false;
    CHECK(world->validate());
    enabled = true;
    auto extra = world->create("other");
    REQUIRE(extra);
    world->registry().emplace<AudioListener>(*extra);
    CHECK_FALSE(world->validate());
    REQUIRE(world->destroy(*extra));
    // Scale does not multiply attenuation radii; extraction normalizes the right vector.
    auto local = world->registry().get<Transform>(listener).current;
    local.scale = glm::vec3(2);
    REQUIRE(world->teleport(listener, local));
    CHECK(world->validate());
    auto stereo = world->requestSound("stereo.wav");
    REQUIRE(stereo);
    loop.sound = *stereo;
    CHECK(world->validate());
    loop.spatial = true;
    CHECK_FALSE(world->validate());
    loop.spatial = false;
    loop.minDistance = loop.maxDistance;
    CHECK_FALSE(world->validate());
    loop.minDistance = 0;
    loop.time = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(world->validate());
}
TEST_CASE("Scene audio clocks finish at fixed-step boundaries and preserve looping time") {
    Fixture fixture;
    auto world = fixture.world();
    auto& loop = source(*world);
    loop.loop = false;
    for (int tick = 1; tick <= 120; ++tick) {
        REQUIRE(advanceAudio(*world, core::kFixedStepSeconds));
        CHECK(loop.playing == (tick < 120));
    }
    CHECK(loop.time == 2.0);
    REQUIRE(advanceAudio(*world, 10));
    CHECK(loop.time == 2.0);
    loop.loop = loop.playing = true;
    REQUIRE(advanceAudio(*world, 10.25));
    CHECK(loop.time == 12.25);
    CHECK_FALSE(advanceAudio(*world, -1));
    CHECK_FALSE(advanceAudio(*world, std::numeric_limits<double>::infinity()));
    CHECK(loop.time == 12.25);
    loop.time = std::numeric_limits<double>::max();
    CHECK_FALSE(advanceAudio(*world, loop.time));
    CHECK(loop.time == std::numeric_limits<double>::max());
}
#if defined(SOMNIUM_ENABLE_ITERATION)
TEST_CASE("Audio editor descriptions expose authored fields and exclude application settings") {
    Fixture fixture;
    const auto* codec = fixture.codecs.find("somnium.AudioSource");
    REQUIRE(codec);
    CHECK(codec->editor.initial["sound"] == "");
    CHECK(codec->editor.initial.contains("gain"));
    CHECK_FALSE(codec->editor.initial.contains("muted"));
    const auto* listener = fixture.codecs.find("somnium.AudioListener");
    REQUIRE(listener);
    CHECK(listener->editor.initial["enabled"] == true);
}
#endif
