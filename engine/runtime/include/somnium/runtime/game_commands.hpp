// Collects bounded application commands before the fixed-step boundary applies them.
// Repeated compatible requests merge; a contradictory batch has no service side effects.
#pragma once
#include <optional>
#include <somnium/input/configuration.hpp>

namespace somnium::runtime {
struct ServiceState {
    bool paused = false;
    input::ContextId context{0};
};
class GameCommands final {
  public:
    GameCommands() = default;
    explicit GameCommands(bool hasInitialSnapshot) : m_hasInitial(hasInitialSnapshot) {}
    // Availability belongs to the session, not to serialized gameplay or menu state.
    [[nodiscard]] bool hasInitialSnapshot() const {
        return m_hasInitial;
    }
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> pause(bool paused);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> context(input::ContextId context);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> captureInitial();
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> restart(std::uint32_t reason = 0);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> quit();
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> validate(const input::Configuration& mapping,
                                                           ServiceState projection) const;
    [[nodiscard]] bool capturesInitial() const {
        return m_capture;
    }
    [[nodiscard]] std::optional<std::uint32_t> restartReason() const {
        return m_restart;
    }
    [[nodiscard]] bool quits() const {
        return m_quit;
    }

  private:
    [[nodiscard]] Result<void> reject(const char* message);
    std::optional<bool> m_paused;
    std::optional<input::ContextId> m_context;
    std::optional<std::uint32_t> m_restart;
    bool m_capture = false, m_quit = false;
    bool m_hasInitial = false;
    const char* m_error = nullptr;
};
} // namespace somnium::runtime
