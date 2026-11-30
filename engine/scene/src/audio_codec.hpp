// Registers authored sound sources and the single enabled listener through ordinary codecs.
// These codecs also serve shipping persistence and the generic iteration inspector.
#pragma once
#include <somnium/scene/serialization.hpp>

namespace somnium::scene {
[[nodiscard]] Result<void> registerAudioCodecs(CodecRegistry& codecs);
} // namespace somnium::scene
