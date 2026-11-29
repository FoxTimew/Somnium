// Narrow test cooperation for observing the real SDL mixer without production callbacks.
// Offline voices use the same conversion, queue and gain code as a bound device.
#pragma once
#include <SDL3/SDL_audio.h>
#include <somnium/audio/device.hpp>
#include <span>

namespace somnium::audio::detail {
struct Access {
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::unique_ptr<Device>>
    create(SoundManager& sounds, bool offline);
    [[nodiscard]] SOMNIUM_ENGINE_API static SDL_AudioDeviceID native(const Device& device);
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::size_t>
    readVoice(Device& device, Voice voice, std::span<float> samples);
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::uint32_t> queuedFrames(const Device& device,
                                                                               Voice voice);
};
} // namespace somnium::audio::detail
