// Produces exact CPU PCM signals without files or an operating-system audio device.
// The normal typed manager still owns and leases every signal used by these tests.
#pragma once
#include <cmath>
#include <somnium/audio/device.hpp>

namespace somnium::audio::testing {
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view) const override {
        return core::Bytes{};
    }
};
struct Loader final : assets::Loader<assets::Sound> {
    Result<assets::Sound> load(const core::ByteReader&, std::string_view path) const override {
        if (path == "missing.wav")
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing PCM fixture"});
        assets::Sound sound;
        sound.sampleRate = path == "resample.wav" ? 24000U : core::kAudioSampleRate;
        sound.channels = path == "stereo.wav" ? 2U : 1U;
        const auto frames = path == "short.wav" ? 8U : sound.sampleRate;
        sound.samples.resize(static_cast<std::size_t>(frames) * sound.channels);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            float value = path == "quiet.wav" ? 0.01F : 0.5F;
            if (path == "ramp.wav")
                value = static_cast<float>(frame % 256) / 512.F;
            if (path == "resample.wav")
                value = static_cast<float>(0.5 *
                                           std::sin(2 * 3.141592653589793 * 200 *
                                                    static_cast<double>(frame) / sound.sampleRate));
            sound.samples[frame * sound.channels] = value;
            if (sound.channels == 2)
                sound.samples[frame * 2 + 1] = -0.25F;
        }
        return sound;
    }
};
struct Sounds {
    Reader reader;
    Loader loader;
    SoundManager manager{reader, loader};
};
} // namespace somnium::audio::testing
