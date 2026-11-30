// Counts C++ allocations on the executing test thread, excluding setup and readback files.
// This instrumentation is linked only into tests, never an engine or sandbox target.
#pragma once
#include <cstddef>
namespace somnium::testing {
void beginAllocationProbe();
[[nodiscard]] std::size_t endAllocationProbe();
} // namespace somnium::testing
