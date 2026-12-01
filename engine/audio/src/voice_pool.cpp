// Implements deterministic voice lifetime and the closed-form stereo spatial model.
// Generations retire instead of wrapping; no output timing is consulted here.
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>
#include <somnium/audio/voice_pool.hpp>

namespace somnium::audio {
namespace {
bool finite(glm::vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
Error invalid(const char* message) {
    return {ErrorCode::InvalidArgument, message};
}
Error stale() {
    return {ErrorCode::InvalidHandle, "Stale audio voice"};
}
} // namespace
Result<StereoGains> spatialGains(const Source& source, const Listener& listener) {
    auto valid = detail::validateSource(source);
    if (!valid)
        return tl::unexpected(valid.error());
    valid = detail::validateListener(listener);
    if (!valid)
        return tl::unexpected(valid.error());
    if (!source.spatial)
        return StereoGains{};
    const glm::dvec3 direction = glm::dvec3(source.position) - glm::dvec3(listener.position);
    const double distance = glm::length(direction);
    const double pan =
        distance == 0
            ? 0
            : std::clamp(glm::dot(direction / distance, glm::dvec3(listener.right)), -1.0, 1.0);
    const double attenuation =
        std::clamp((static_cast<double>(source.maxDistance) - distance) /
                       (static_cast<double>(source.maxDistance) - source.minDistance),
                   0.0, 1.0);
    return StereoGains{static_cast<float>(attenuation * (1 - pan) * 0.5),
                       static_cast<float>(attenuation * (1 + pan) * 0.5)};
}
namespace detail {
Result<void> validateSource(const Source& source) {
    if (!finite(source.position) || !std::isfinite(source.gain) || source.gain < 0 ||
        source.gain > core::kMaxAudioGain || !std::isfinite(source.minDistance) ||
        !std::isfinite(source.maxDistance) || source.minDistance < 0 ||
        source.maxDistance <= source.minDistance)
        return tl::unexpected(invalid("Invalid audio source gain, position or distances"));
    return {};
}
Result<void> validateListener(const Listener& listener) {
    if (!finite(listener.position) || !finite(listener.right) ||
        std::abs(glm::dot(glm::dvec3(listener.right), glm::dvec3(listener.right)) - 1.0) >
            core::kQuaternionUnitTolerance)
        return tl::unexpected(
            invalid("Audio listener requires a finite position and unit right vector"));
    return {};
}
Result<Voice> VoicePool::play(const VoiceState& state) {
    if (state.playback.usage != core::AudioUsage::Gameplay &&
        state.playback.usage != core::AudioUsage::Interface)
        return tl::unexpected(invalid("Unknown audio usage"));
    auto valid = validateSource(state.playback.source);
    if (!valid)
        return tl::unexpected(valid.error());
    if (!state.playback.sound || !std::isfinite(state.duration) || state.duration <= 0 ||
        !std::isfinite(state.playback.time) || state.playback.time < 0 ||
        (!state.playback.loop && state.playback.time >= state.duration))
        return tl::unexpected(invalid("Invalid audio duration, time or sound"));
    for (std::uint32_t index = 0; index < m_slots.size(); ++index) {
        auto& slot = m_slots[index];
        if (!slot.active && !slot.retired) {
            slot.state = state;
            slot.active = true;
            return Voice{index, slot.generation};
        }
    }
    return tl::unexpected(Error{ErrorCode::CapacityExceeded, "All 32 audio voices are occupied"});
}
bool VoicePool::contains(Voice voice) const {
    return voice.index < m_slots.size() && m_slots[voice.index].active &&
           m_slots[voice.index].generation == voice.generation;
}
Result<VoiceState> VoicePool::state(Voice voice) const {
    if (!contains(voice))
        return tl::unexpected(stale());
    return m_slots[voice.index].state;
}
void VoicePool::retire(Slot& slot) {
    slot.active = false;
    if (slot.generation == std::numeric_limits<std::uint32_t>::max())
        slot.retired = true;
    else
        ++slot.generation;
}
Result<void> VoicePool::stop(Voice voice) {
    if (!contains(voice))
        return tl::unexpected(stale());
    retire(m_slots[voice.index]);
    return {};
}
Result<void> VoicePool::update(Voice voice, const Source& source) {
    if (!contains(voice))
        return tl::unexpected(stale());
    auto valid = validateSource(source);
    if (!valid)
        return valid;
    m_slots[voice.index].state.playback.source = source;
    return {};
}
Result<void> VoicePool::advance(double seconds, bool gameplayPaused) {
    if (!std::isfinite(seconds) || seconds < 0)
        return tl::unexpected(invalid("Invalid audio fixed-step delta"));
    if (seconds == 0)
        return {};
    const auto advancing = [gameplayPaused](const Slot& slot) {
        return slot.active &&
               (!gameplayPaused || slot.state.playback.usage == core::AudioUsage::Interface);
    };
    for (const auto& slot : m_slots)
        if (advancing(slot) && !std::isfinite(slot.state.playback.time + seconds))
            return tl::unexpected(invalid("Audio clock overflow"));
    for (auto& slot : m_slots) {
        if (!advancing(slot))
            continue;
        slot.state.playback.time += seconds;
        if (!slot.state.playback.loop &&
            slot.state.duration - slot.state.playback.time <= core::kAudioClockToleranceSeconds)
            retire(slot);
    }
    return {};
}
std::uint32_t VoicePool::active() const {
    return static_cast<std::uint32_t>(std::count_if(m_slots.begin(), m_slots.end(),
                                                    [](const Slot& slot) { return slot.active; }));
}
} // namespace detail
} // namespace somnium::audio
