// Observes the SDL postmix only in tests, with synchronized callback removal.
// Runtime lifecycle tests can consume counters without including an SDL header.
#pragma once
#include <optional>
#include <somnium/audio/device.hpp>

namespace somnium::audio::testing {
struct Observation {
    std::uint64_t signalSamples = 0;
    std::uint64_t silentFrames = 0;
    std::uint64_t exactSamples = 0;
    std::uint64_t incorrectSamples = 0;
    std::uint64_t firstSignalNs = 0;
    std::uint64_t callbacks = 0;
};
class Observer final {
  public:
    [[nodiscard]] static Result<std::unique_ptr<Observer>> create(Device& device);
    ~Observer();
    Observer(const Observer&) = delete;
    Observer& operator=(const Observer&) = delete;
    [[nodiscard]] Result<void> reset(std::optional<float> expected = std::nullopt);
    [[nodiscard]] Observation read() const;

  private:
    struct Impl;
    explicit Observer(std::unique_ptr<Impl> implementation);
    std::unique_ptr<Impl> m_impl;
};
} // namespace somnium::audio::testing
