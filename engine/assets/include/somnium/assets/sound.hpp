// Describes immutable interleaved PCM independently of any device or audio library.
// Conversion to the output format belongs to audio, after this bounded source decode.
#pragma once
#include <somnium/assets/manager.hpp>
#include <somnium/core/export.hpp>
#include <span>

namespace somnium::assets {
struct Sound {
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
    std::vector<float> samples;
    [[nodiscard]] std::size_t frames() const {
        return channels == 0 ? 0 : samples.size() / channels;
    }
    [[nodiscard]] double duration() const {
        return sampleRate == 0 ? 0.0 : static_cast<double>(frames()) / sampleRate;
    }
};
using SoundHandle = AssetHandle<Sound>;
class SOMNIUM_ENGINE_TYPE SoundLoader final : public Loader<Sound> {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Sound> load(const core::ByteReader& reader,
                                                        std::string_view path) const override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Sound> decode(std::span<const std::byte> bytes) const;
};
} // namespace somnium::assets
