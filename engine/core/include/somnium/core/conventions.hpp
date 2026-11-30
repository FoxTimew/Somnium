// Defines the shared numeric and coordinate conventions of the engine.
// SDL viewport/front-face validation belongs to phase 1 and ADR-0002.
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

namespace somnium::core {
// Right-handed world, +Y up, meters, camera toward -Z. Column vectors:
// clip = projectionRH_ZO * view * world * position; local = T * R * S.
// Quaternions in memory and scene v2 ([x,y,z,w]); radians at API boundaries.
// Euler degrees only in the editor and v1 migration: extrinsic X,Y,Z (Rz * Ry * Rx).
// Validate squared length in double; never normalize accepted file values or change sign.
inline constexpr double kQuaternionUnitTolerance = 1e-5;
inline constexpr double kFixedStepSeconds = 1.0 / 60.0;
inline constexpr double kMaxFrameSeconds = 0.250;
inline constexpr std::uint32_t kMaxFixedSteps = 8;
inline constexpr std::uint32_t kInvalidHandleIndex = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::uint32_t kInvalidGeneration = 0;
inline constexpr std::uint32_t kFirstGeneration = 1;
inline constexpr std::uint64_t kMaxResourceBytes = 256ULL * 1024ULL * 1024ULL;
inline constexpr std::uint32_t kMaxSkinJoints = 85;
inline constexpr std::uint32_t kMaxFramePalettes = 64;
inline constexpr std::uint32_t kMaxUniformBytes = 4096;
inline constexpr std::uint32_t kUiReferenceWidth = 960;
inline constexpr std::uint32_t kUiReferenceHeight = 540;
inline constexpr std::uint32_t kMaxUiScale = 4;
inline constexpr std::uint32_t kMaxUiQuads = 4096;
inline constexpr std::uint32_t kMaxUiButtons = 64;
inline constexpr std::uint32_t kMaxUiImages = 32;
// Integer screen geometry remains exactly representable in shader float arithmetic.
inline constexpr std::int32_t kMaxUiCoordinate = 1 << 20;
inline constexpr std::uint32_t kUiRepeatDelaySteps = 18;
inline constexpr std::uint32_t kUiRepeatIntervalSteps = 6;
inline constexpr std::uint32_t kMaxFontGlyphs = 256;
inline constexpr std::uint32_t kMaxFontKerningPairs = 16384;
inline constexpr std::uint32_t kMaxFontAtlasExtent = 4096;
inline constexpr std::uint32_t kMaxFontManifestBytes = 4 * 1024 * 1024;
inline constexpr std::uint32_t kMaxAudioVoices = 32;
inline constexpr std::uint32_t kMaxPreparedSounds = 64;
inline constexpr std::uint32_t kAudioSampleRate = 48000;
inline constexpr std::uint32_t kAudioBlockFrames = 1024;
inline constexpr std::uint32_t kAudioQueueBlocks = 2;
// Common calibration: largest Windows/Linux Debug p95, rounded up to a microsecond.
// Evidence: docs/validation/phase-5/prefill/. Two times p95, capped at two seconds.
inline constexpr std::uint32_t kAudioModuleMeasuredP95Microseconds = 813852;
inline constexpr std::uint32_t kAudioPrefillLimitFrames = 2 * kAudioSampleRate;
inline constexpr std::uint32_t kAudioModulePrefillFrames = std::min(
    kAudioPrefillLimitFrames,
    static_cast<std::uint32_t>(
        (2ULL * kAudioModuleMeasuredP95Microseconds * kAudioSampleRate + 999999ULL) / 1000000ULL));
inline constexpr std::uint32_t kAudioScenePrefillFrames = kAudioSampleRate / 4;
inline constexpr float kMaxAudioGain = 4.0F;
// Only completion comparisons tolerate one nanosecond of accumulated fixed-step roundoff.
inline constexpr double kAudioClockToleranceSeconds = 1e-9;
inline constexpr float kSkinNormalDeterminantTolerance = 1e-8F;
inline constexpr double kSkinWeightUnitTolerance = 1e-5;
inline constexpr float kClipNearDepth = 0.0F;
inline constexpr float kClipFarDepth = 1.0F;
} // namespace somnium::core
