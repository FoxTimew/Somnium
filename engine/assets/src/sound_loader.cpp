// Decodes integer RIFF/WAVE PCM with checked chunk arithmetic and a bounded float result.
// No SDL decoder or filesystem access crosses the assets boundary.
#include <somnium/assets/sound.hpp>
#include <somnium/core/profile.hpp>

#include <climits>
#include <optional>

namespace somnium::assets {
namespace {
using Bytes = std::span<const std::byte>;
std::uint32_t little(Bytes bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i)
        value |= std::uint32_t(std::to_integer<std::uint8_t>(bytes[i])) << (i * 8);
    return value;
}
bool tag(Bytes bytes, std::size_t offset, std::string_view value) {
    for (std::size_t i = 0; i < value.size(); ++i)
        if (bytes[offset + i] != std::byte(static_cast<unsigned char>(value[i])))
            return false;
    return true;
}
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, "WAV: " + std::move(message)});
}
} // namespace
Result<Sound> SoundLoader::load(const core::ByteReader& reader, std::string_view path) const {
    auto bytes = reader.read(path);
    if (!bytes)
        return tl::unexpected(bytes.error());
    auto decoded = decode(*bytes);
    if (!decoded)
        return tl::unexpected(
            Error{decoded.error().code, std::string(path) + ": " + decoded.error().message});
    return decoded;
}
Result<Sound> SoundLoader::decode(std::span<const std::byte> bytes) const {
    SOMNIUM_PROFILE_SCOPE("assets.sound");
    if (bytes.size() < 12 || bytes.size() > core::kMaxResourceBytes)
        return invalid("invalid or oversized RIFF byte count");
    if (!tag(bytes, 0, "RIFF") || !tag(bytes, 8, "WAVE"))
        return invalid("expected little-endian RIFF/WAVE");
    const auto riffSize = std::uint64_t(little(bytes.subspan(4, 4))) + 8;
    if (riffSize < 12 || riffSize > bytes.size())
        return invalid("truncated or invalid RIFF size");
    bytes = bytes.first(static_cast<std::size_t>(riffSize));
    std::optional<Bytes> format, data;
    for (std::size_t offset = 12; offset < bytes.size();) {
        if (bytes.size() - offset < 8)
            return invalid("truncated chunk header");
        const auto length = little(bytes.subspan(offset + 4, 4));
        const auto begin = offset + 8;
        if (length > bytes.size() - begin)
            return invalid("chunk exceeds RIFF bounds");
        const auto end = begin + length;
        if ((length & 1U) != 0 && end == bytes.size())
            return invalid("missing odd chunk padding");
        if (tag(bytes, offset, "fmt ")) {
            if (format)
                return invalid("duplicate fmt chunk");
            format = bytes.subspan(begin, length);
        } else if (tag(bytes, offset, "data")) {
            if (data)
                return invalid("duplicate data chunk");
            data = bytes.subspan(begin, length);
        }
        offset = end + (length & 1U);
    }
    if (!format || !data)
        return invalid("required fmt or data chunk is absent");
    if (format->size() < 16)
        return invalid("truncated PCM format");
    if (little(format->first(2)) != 1)
        return invalid("only integer PCM tag 1 is supported (no float, extensible or compression)");
    if (format->size() != 16 &&
        (format->size() < 18 || little(format->subspan(16, 2)) != format->size() - 18))
        return invalid("invalid format extension length");
    const auto channels = little(format->subspan(2, 2));
    const auto rate = little(format->subspan(4, 4));
    const auto bits = little(format->subspan(14, 2));
    if (channels != 1 && channels != 2)
        return invalid("only mono and stereo are supported");
    if (rate == 0 || rate > INT_MAX)
        return invalid("invalid sample rate");
    if (bits != 8 && bits != 16 && bits != 24 && bits != 32)
        return invalid("expected 8, 16, 24 or 32 bits per sample");
    const auto sampleBytes = bits / 8;
    const auto block = channels * sampleBytes;
    if (little(format->subspan(12, 2)) != block ||
        std::uint64_t(little(format->subspan(8, 4))) != std::uint64_t(rate) * block)
        return invalid("inconsistent block alignment or byte rate");
    if (data->empty() || data->size() % block != 0)
        return invalid("data must contain nonempty whole sample frames");
    const auto count = data->size() / sampleBytes;
    if (count > core::kMaxResourceBytes / sizeof(float))
        return invalid("decoded PCM exceeds resource byte limit");
    Sound result{rate, channels, std::vector<float>(count)};
    const auto sign = std::int64_t{1} << (bits - 1);
    for (std::size_t i = 0; i < count; ++i) {
        const auto raw = little(data->subspan(i * sampleBytes, sampleBytes));
        const auto signedValue =
            bits == 8 ? std::int64_t(raw) - 128
                      : (raw >= sign ? std::int64_t(raw) - (sign * 2) : std::int64_t(raw));
        result.samples[i] =
            static_cast<float>(static_cast<double>(signedValue) / static_cast<double>(sign));
    }
    return result;
}
} // namespace somnium::assets
