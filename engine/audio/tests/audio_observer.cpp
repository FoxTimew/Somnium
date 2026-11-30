// Counts bounded postmix observations with lock-free atomics and no audio-thread allocation.
// SDL's callback removal synchronizes before reset or destruction of the test context.
#include "audio_observer.hpp"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_timer.h>
#include <atomic>
#include <cmath>
#include <somnium/audio/native.hpp>

namespace somnium::audio::testing {
struct Observer::Impl {
    SDL_AudioDeviceID device = 0;
    std::atomic<std::uint64_t> signalSamples{0}, silentFrames{0}, exactSamples{0},
        incorrectSamples{0}, firstSignalNs{0}, callbacks{0};
    std::atomic<bool> comparing{false};
    std::atomic<float> expected{0};
    static void SDLCALL postmix(void* userdata, const SDL_AudioSpec* spec, float* samples,
                                int bytes) {
        auto& self = *static_cast<Impl*>(userdata);
        const auto count = bytes / static_cast<int>(sizeof(float));
        const bool comparing = self.comparing.load(std::memory_order_relaxed);
        const float expected = self.expected.load(std::memory_order_relaxed);
        std::uint64_t signal = 0, silent = 0, exact = 0, incorrect = 0;
        for (int frame = 0; frame < count / spec->channels; ++frame) {
            bool audible = false;
            for (int channel = 0; channel < spec->channels; ++channel) {
                const float value = samples[frame * spec->channels + channel];
                if (!std::isfinite(value)) {
                    ++incorrect;
                    ++signal;
                    audible = true;
                    continue;
                }
                if (std::abs(value) > 0.000001F) {
                    audible = true;
                    ++signal;
                    if (comparing) {
                        if (value == expected)
                            ++exact;
                        else
                            ++incorrect;
                    }
                }
            }
            if (!audible)
                ++silent;
        }
        if (signal) {
            std::uint64_t empty = 0;
            self.firstSignalNs.compare_exchange_strong(empty, SDL_GetTicksNS(),
                                                       std::memory_order_relaxed);
        }
        self.signalSamples.fetch_add(signal, std::memory_order_relaxed);
        self.silentFrames.fetch_add(silent, std::memory_order_relaxed);
        self.exactSamples.fetch_add(exact, std::memory_order_relaxed);
        self.incorrectSamples.fetch_add(incorrect, std::memory_order_relaxed);
        self.callbacks.fetch_add(1, std::memory_order_relaxed);
    }
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);
Observer::Observer(std::unique_ptr<Impl> implementation) : m_impl(std::move(implementation)) {}
Observer::~Observer() {
    (void)SDL_SetAudioPostmixCallback(m_impl->device, nullptr, nullptr);
}
Result<std::unique_ptr<Observer>> Observer::create(Device& device) {
    auto implementation = std::make_unique<Impl>();
    implementation->device = detail::Access::native(device);
    if (!implementation->device)
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Postmix needs a real logical device"});
    auto observer = std::unique_ptr<Observer>(new Observer(std::move(implementation)));
    auto reset = observer->reset();
    if (!reset)
        return tl::unexpected(reset.error());
    return observer;
}
Result<void> Observer::reset(std::optional<float> expected) {
    if (!SDL_SetAudioPostmixCallback(m_impl->device, nullptr, nullptr))
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    m_impl->signalSamples.store(0);
    m_impl->silentFrames.store(0);
    m_impl->exactSamples.store(0);
    m_impl->incorrectSamples.store(0);
    m_impl->firstSignalNs.store(0);
    m_impl->callbacks.store(0);
    m_impl->comparing.store(expected.has_value());
    m_impl->expected.store(expected.value_or(0));
    if (!SDL_SetAudioPostmixCallback(m_impl->device, Impl::postmix, m_impl.get()))
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    return {};
}
Observation Observer::read() const {
    return {m_impl->signalSamples.load(), m_impl->silentFrames.load(),
            m_impl->exactSamples.load(),  m_impl->incorrectSamples.load(),
            m_impl->firstSignalNs.load(), m_impl->callbacks.load()};
}
} // namespace somnium::audio::testing
