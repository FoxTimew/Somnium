// Proves PCM signedness/interleaving against generated extrema, then mutates RIFF boundaries.
// Real file bytes pass through the injected reader and the ordinary typed asset manager.
#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <somnium/assets/sound.hpp>

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
using namespace somnium;
using namespace somnium::assets;
using Bytes = core::Bytes;
Bytes fixture(std::string_view name) {
    std::ifstream input(std::string(SOMNIUM_ASSET_FIXTURES) + "/audio/" + std::string(name),
                        std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(input),
                                 std::istreambuf_iterator<char>()};
    const auto bytes = std::as_bytes(std::span(data));
    return {bytes.begin(), bytes.end()};
}
void write(Bytes& bytes, std::size_t offset, std::uint32_t value, std::size_t count = 4) {
    for (std::size_t i = 0; i < count; ++i)
        bytes[offset + i] = std::byte((value >> (i * 8)) & 255U);
}
std::uint32_t read(const Bytes& bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= std::to_integer<std::uint32_t>(bytes[offset + i]) << (i * 8);
    return value;
}
std::size_t chunk(const Bytes& bytes, const char* tag) {
    for (std::size_t offset = 12; offset + 8 <= bytes.size();) {
        if (std::memcmp(bytes.data() + offset, tag, 4) == 0)
            return offset;
        const auto count = read(bytes, offset + 4);
        offset += 8 + count + (count & 1U);
    }
    FAIL("Fixture chunk not found");
    return 0;
}
void resizeRiff(Bytes& bytes) {
    write(bytes, 4, static_cast<std::uint32_t>(bytes.size() - 8));
}
struct Reader final : core::ByteReader {
    Bytes bytes = fixture("pcm16-stereo.wav");
    mutable int reads = 0;
    Result<Bytes> read(std::string_view path) const override {
        ++reads;
        if (path != "sound.wav")
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing sound fixture"});
        return bytes;
    }
};
void reject(const Bytes& bytes, std::string_view diagnostic) {
    auto result = SoundLoader{}.decode(bytes);
    REQUIRE_FALSE(result);
    CHECK(result.error().code == ErrorCode::InvalidArgument);
    CHECK(result.error().message.find(diagnostic) != std::string::npos);
}
} // namespace
TEST_CASE("WAV integer depths decode signed extrema and interleaved channels exactly") {
    const auto provenance = fixture("provenance.json");
    const auto metadata =
        nlohmann::json::parse(reinterpret_cast<const char*>(provenance.data()),
                              reinterpret_cast<const char*>(provenance.data()) + provenance.size());
    for (const auto& entry : metadata.at("fixtures")) {
        const auto name = entry.at("name").get<std::string>();
        CAPTURE(name);
        auto sound = SoundLoader{}.decode(fixture(name));
        REQUIRE(sound);
        CHECK(sound->sampleRate == entry.at("rate").get<std::uint32_t>());
        CHECK(sound->channels == entry.at("channels").get<std::uint32_t>());
        CHECK(sound->frames() == entry.at("frames").get<std::size_t>());
        CHECK(sound->duration() == 5.0 / 48000.0);
        REQUIRE(sound->samples.size() == entry.at("samples").size());
        for (std::size_t i = 0; i < sound->samples.size(); ++i) {
            CHECK(std::isfinite(sound->samples[i]));
            CHECK(sound->samples[i] == entry.at("samples").at(i).get<float>());
        }
    }
}
TEST_CASE("WAV rejects truncated RIFF and chunk ranges without reading beyond the input") {
    const auto original = fixture("pcm16-stereo.wav");
    for (std::size_t size = 0; size < original.size(); ++size) {
        CAPTURE(size);
        CHECK_FALSE(SoundLoader{}.decode(std::span(original).first(size)));
    }
    auto bytes = original;
    write(bytes, 4, 0xFFFFFFFFU);
    reject(bytes, "RIFF size");
    bytes = original;
    write(bytes, chunk(bytes, "data") + 4, 0xFFFFFFFFU);
    reject(bytes, "chunk exceeds");
    bytes = original;
    bytes.resize(15);
    resizeRiff(bytes);
    reject(bytes, "chunk header");
    bytes = fixture("pcm8-mono.wav");
    bytes.pop_back();
    resizeRiff(bytes);
    reject(bytes, "padding");
    bytes = original;
    bytes[0] = std::byte{'X'};
    reject(bytes, "RIFF/WAVE");
    bytes = original;
    bytes[8] = std::byte{'X'};
    reject(bytes, "RIFF/WAVE");
    bytes = original;
    write(bytes, 4, 3);
    reject(bytes, "RIFF size");
}
TEST_CASE("WAV requires unique format and data but accepts unknown padded chunks") {
    const auto original = fixture("pcm16-stereo.wav");
    for (const auto* tag : {"fmt ", "data"}) {
        auto bytes = original;
        const auto offset = chunk(bytes, tag);
        bytes[offset] = std::byte{'X'};
        reject(bytes, "absent");
        bytes = original;
        const auto count = read(bytes, offset + 4);
        const Bytes duplicate(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                              bytes.begin() + static_cast<std::ptrdiff_t>(offset + 8 + count));
        bytes.insert(bytes.end(), duplicate.begin(), duplicate.end());
        resizeRiff(bytes);
        reject(bytes, "duplicate");
    }
    CHECK(SoundLoader{}.decode(original)); // The JUNK chunk has three bytes plus one pad byte.
    auto empty = original;
    empty.resize(chunk(empty, "data") + 8);
    write(empty, empty.size() - 4, 0);
    resizeRiff(empty);
    reject(empty, "nonempty whole");
}
TEST_CASE("WAV rejects unsupported encodings and inconsistent PCM format fields") {
    const auto original = fixture("pcm16-stereo.wav");
    const auto fmt = chunk(original, "fmt ") + 8;
    for (const auto encoding : {3U, 6U, 0xFFFEU}) {
        auto bytes = original;
        write(bytes, fmt, encoding, 2);
        reject(bytes, "PCM tag 1");
    }
    for (const auto channels : {0U, 3U}) {
        auto bytes = original;
        write(bytes, fmt + 2, channels, 2);
        reject(bytes, "mono and stereo");
    }
    for (const auto rate : {0U, 0x80000000U}) {
        auto bytes = original;
        write(bytes, fmt + 4, rate);
        reject(bytes, "sample rate");
    }
    auto bytes = original;
    write(bytes, fmt + 14, 12, 2);
    reject(bytes, "bits per sample");
    bytes = original;
    write(bytes, fmt + 12, 3, 2);
    reject(bytes, "block alignment");
    bytes = original;
    write(bytes, fmt + 8, 48000);
    reject(bytes, "byte rate");
    bytes = original;
    write(bytes, fmt + 16, 2, 2);
    reject(bytes, "extension length");
    bytes = original;
    const auto data = chunk(bytes, "data");
    const auto length = read(bytes, data + 4);
    write(bytes, data + 4, length - 1); // The remaining byte is its legal pad, not a sample.
    reject(bytes, "whole sample frames");
    for (const auto lengthValue : {15U, 17U}) {
        bytes = original;
        const auto fmtOffset = chunk(bytes, "fmt ");
        const auto previousLength = read(bytes, fmtOffset + 4);
        const auto padded = lengthValue + (lengthValue & 1U);
        bytes.erase(bytes.begin() + static_cast<std::ptrdiff_t>(fmtOffset + 8 + padded),
                    bytes.begin() + static_cast<std::ptrdiff_t>(fmtOffset + 8 + previousLength));
        write(bytes, fmtOffset + 4, lengthValue);
        resizeRiff(bytes);
        reject(bytes, lengthValue == 15 ? "truncated PCM" : "extension length");
    }
}
TEST_CASE("WAV decoded allocation is bounded before expanding eight-bit PCM") {
    auto bytes = fixture("pcm8-mono.wav");
    const auto offset = chunk(bytes, "data");
    const auto count = static_cast<std::uint32_t>(core::kMaxResourceBytes / sizeof(float) + 1);
    bytes.resize(offset + 8 + count + (count & 1U));
    write(bytes, offset + 4, count);
    resizeRiff(bytes);
    reject(bytes, "resource byte limit");
}
TEST_CASE("Sound assets retain by typed handle and roll back Failed requests") {
    Reader reader;
    SoundLoader loader;
    AssetManager<Sound> manager(reader, loader);
    auto handle = manager.acquire("./sound.wav");
    REQUIRE(handle);
    REQUIRE(manager.acquire(*handle));
    CHECK(reader.reads == 1);
    CHECK(*manager.state(*handle) == State::Ready);
    CHECK(manager.get(*handle)->get().channels == 2);
    CHECK_FALSE(manager.unload(*handle));
    REQUIRE(manager.release(*handle));
    CHECK(manager.get(*handle));
    REQUIRE(manager.release(*handle));
    CHECK_FALSE(manager.get(*handle));
    CHECK_FALSE(manager.acquire(*handle));
    auto reused = manager.acquire("sound.wav");
    REQUIRE(reused);
    CHECK(reused->index == handle->index);
    CHECK(reused->generation != handle->generation);
    REQUIRE(manager.release(*reused));
    reader.bytes[0] = std::byte{'X'};
    auto failed = manager.acquire("sound.wav");
    REQUIRE(failed);
    CHECK(*manager.state(*failed) == State::Failed);
    CHECK(manager.error(*failed)->message.find("sound.wav: WAV:") != std::string::npos);
    REQUIRE(manager.acquire(*failed));
    REQUIRE(manager.release(*failed));
    CHECK(*manager.state(*failed) == State::Failed);
    REQUIRE(manager.release(*failed));
    CHECK_FALSE(manager.state(*failed));
    auto missing = manager.acquire("missing.wav");
    REQUIRE(missing);
    CHECK(manager.error(*missing)->code == ErrorCode::NotFound);
    REQUIRE(manager.release(*missing));
}
