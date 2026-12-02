// Validates project objective codecs and internal references with real CPU assets.
// Application sequencing and complete replays are exercised by scenarios.py through the host.
#include "gameplay_fixture.hpp"

namespace {
using namespace somnium;
using namespace somnium::courtyard;
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view path) const override {
        const auto location = path.starts_with("fonts/noto/")
                                  ? std::string(SOMNIUM_PROJECT_PRODUCTS "/fonts/noto") + "/" +
                                        std::string(path.substr(11))
                                  : std::string(SOMNIUM_PROJECT_ASSETS) + "/" + std::string(path);
        std::ifstream stream(location, std::ios::binary);
        if (!stream)
            return tl::unexpected(Error{ErrorCode::NotFound, location});
        const std::vector<char> data{std::istreambuf_iterator<char>(stream), {}};
        const auto bytes = std::as_bytes(std::span(data));
        return core::Bytes{bytes.begin(), bytes.end()};
    }
};
struct Playable {
    Reader reader;
    assets::ModelLoader modelLoader;
    assets::SoundLoader soundLoader;
    assets::FontLoader fontLoader;
    assets::AssetManager<assets::Model> models{reader, modelLoader};
    assets::AssetManager<assets::Sound> sounds{reader, soundLoader};
    assets::AssetManager<assets::Font> fonts{reader, fontLoader};
    scene::AssetContext assets{models, &sounds, &fonts};
    scene::CodecRegistry codecs;
    std::unique_ptr<scene::World> world;
    Playable() {
        REQUIRE(scene::registerBuiltinCodecs(codecs));
        REQUIRE(registerCodecs(codecs));
        auto loaded = scene::load(reader, "scenes/playable.json", codecs, &assets);
        INFO((loaded ? "loaded" : loaded.error().message));
        REQUIRE(loaded);
        world = std::move(*loaded);
    }
};
} // namespace

TEST_CASE(
    "Playable codecs restore references and reject malformed objective data transactionally") {
    Playable fixture;
    const auto saved = scene::snapshot(*fixture.world, fixture.codecs);
    REQUIRE(saved);
    auto restored = scene::restore(*saved, fixture.codecs, &fixture.assets);
    REQUIRE(restored);
    CHECK(scene::snapshot(**restored, fixture.codecs)->canonical == saved->canonical);
    CHECK((*restored)->registry().get<ExitTrigger>(*(*restored)->find("exit")).door ==
          *(*restored)->find("door-east"));
    CHECK((*restored)->registry().get<KeyPickup>(*(*restored)->find("key")).visual ==
          *(*restored)->find("key-visual"));
    for (const auto* failure : {"reference", "volume", "unknown"}) {
        auto data = scene::Json::parse(saved->canonical);
        for (auto& entity : data["entities"])
            if (entity["id"] == "key") {
                auto& key = entity["components"]["game.KeyPickup"]["data"];
                if (std::string_view(failure) == "reference")
                    key["visual"] = "missing";
                else if (std::string_view(failure) == "volume")
                    key["trigger"]["halfExtent"][0] = 0;
                else
                    key["unexpected"] = true;
            }
        CHECK_FALSE(scene::deserialize(data.dump(), fixture.codecs, &fixture.assets));
        CHECK(scene::snapshot(*fixture.world, fixture.codecs)->canonical == saved->canonical);
    }
}
