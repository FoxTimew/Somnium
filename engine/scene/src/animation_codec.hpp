// Registers the engine's animation state in the same extensible codec table as transforms.
// No tool-specific state or renderer type enters this registration boundary.
#pragma once
#include <somnium/scene/serialization.hpp>

namespace somnium::scene {
[[nodiscard]] Result<void> registerAnimationCodec(CodecRegistry& codecs);
} // namespace somnium::scene
