// Validates the whole scalar command batch before any World/device/input publication.
// Service projection belongs to gameplay World data; the engine knows no game screens.
#include <somnium/runtime/game_commands.hpp>
namespace somnium::runtime {
namespace {
auto invalid(const char* message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, message});
}
} // namespace
Result<void> GameCommands::reject(const char* message) {
    if (!m_error)
        m_error = message;
    return invalid(m_error);
}
Result<void> GameCommands::pause(bool paused) {
    if (m_error || (m_paused && *m_paused != paused))
        return reject("Conflicting pause requests");
    m_paused = paused;
    return {};
}
Result<void> GameCommands::context(input::ContextId context) {
    if (m_error || (m_context && *m_context != context))
        return reject("Conflicting input context requests");
    m_context = context;
    return {};
}
Result<void> GameCommands::captureInitial() {
    if (m_error || m_restart || m_quit)
        return reject("Capture cannot be combined with restart or quit");
    m_capture = true;
    return {};
}
Result<void> GameCommands::restart(std::uint32_t reason) {
    if (m_error || m_capture || m_quit || (m_restart && *m_restart != reason))
        return reject("Conflicting restart requests");
    m_restart = reason;
    return {};
}
Result<void> GameCommands::quit() {
    if (m_error || m_capture || m_restart)
        return reject("Quit cannot be combined with capture or restart");
    m_quit = true;
    return {};
}
Result<void> GameCommands::validate(const input::Configuration& mapping,
                                    ServiceState projection) const {
    if (m_error)
        return invalid(m_error);
    if (projection.context.value >= mapping.contexts().size() ||
        (m_context && m_context->value >= mapping.contexts().size()))
        return invalid("Unknown projected input context");
    if ((m_paused && *m_paused != projection.paused) ||
        (m_context && *m_context != projection.context))
        return invalid("Service request disagrees with gameplay World state");
    return {};
}
} // namespace somnium::runtime
