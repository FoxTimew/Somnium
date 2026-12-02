// Owns a small pulse in scene data, independently of any example game.
// Only resolved input identifiers live outside the reconstructible World.
#pragma once
#include <somnium/runtime/game_module.hpp>

namespace balise {
namespace SOMNIUM_PROJECT_GENERATION {}
// Non-inline: EnTT must distinguish types belonging to concurrently loaded generations.
using namespace SOMNIUM_PROJECT_GENERATION;
} // namespace balise
namespace balise::SOMNIUM_PROJECT_GENERATION {
struct Pulse {
    float period = 2, amplitude = .5F;
    double elapsed = 0;
    bool active = true;
};
somnium::Result<void> registerCodecs(somnium::scene::CodecRegistry& codecs);
class Game final : public somnium::runtime::Gameplay {
  public:
    somnium::Result<void> start(somnium::scene::World&,
                                const somnium::runtime::StartContext&) override;
    somnium::Result<void> applicationUpdate(somnium::scene::World&,
                                            const somnium::runtime::FixedUpdate&,
                                            somnium::runtime::GameCommands&) override;
    somnium::Result<somnium::runtime::ServiceState>
    serviceState(const somnium::scene::World&) const override;
    somnium::Result<void> afterRestart(somnium::scene::World&, std::uint32_t,
                                       somnium::runtime::GameCommands&) override;
    somnium::Result<void> fixedUpdate(somnium::scene::World&,
                                      const somnium::runtime::FixedUpdate&) override;
    somnium::Result<void> emitInterface(const somnium::scene::World&,
                                        somnium::ui::Context&) const override;
    void stop(somnium::scene::World&) override;

  private:
    somnium::input::ActionId m_pulse;
    somnium::input::ContextId m_context;
};
} // namespace balise::SOMNIUM_PROJECT_GENERATION
