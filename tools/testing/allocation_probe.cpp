// Interposes all C++ allocation forms in the test executable to measure warmed engine paths.
// Thread-local instrumentation excludes driver workers and exists only in this test binary.
#include "allocation_probe.hpp"
#include <cstdlib>
#include <new>
#if defined(_WIN32)
#include <malloc.h>
#endif
namespace {
thread_local bool active = false;
thread_local std::size_t allocations = 0;
void count() {
    if (active)
        ++allocations;
}
void* allocate(std::size_t size) {
    count();
    auto* value = std::malloc(size ? size : 1);
    if (!value)
        std::abort();
    return value;
}
void* aligned(std::size_t size, std::align_val_t align) {
    count();
    const auto alignment = static_cast<std::size_t>(align);
#if defined(_WIN32)
    auto* value = _aligned_malloc(size ? size : 1, alignment);
#else
    auto* value =
        std::aligned_alloc(alignment, ((size ? size : 1) + alignment - 1) / alignment * alignment);
#endif
    if (!value)
        std::abort();
    return value;
}
void releaseAligned(void* pointer) {
#if defined(_WIN32)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}
} // namespace
void* operator new(std::size_t size) {
    return allocate(size);
}
void* operator new[](std::size_t size) {
    return allocate(size);
}
void operator delete(void* value) noexcept {
    std::free(value);
}
void operator delete[](void* value) noexcept {
    std::free(value);
}
void operator delete(void* value, std::size_t) noexcept {
    std::free(value);
}
void operator delete[](void* value, std::size_t) noexcept {
    std::free(value);
}
void* operator new(std::size_t size, std::align_val_t alignment) {
    return aligned(size, alignment);
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return aligned(size, alignment);
}
void operator delete(void* value, std::align_val_t) noexcept {
    releaseAligned(value);
}
void operator delete[](void* value, std::align_val_t) noexcept {
    releaseAligned(value);
}
void operator delete(void* value, std::size_t, std::align_val_t) noexcept {
    releaseAligned(value);
}
void operator delete[](void* value, std::size_t, std::align_val_t) noexcept {
    releaseAligned(value);
}
namespace somnium::testing {
void beginAllocationProbe() {
    allocations = 0;
    active = true;
}
std::size_t endAllocationProbe() {
    active = false;
    return allocations;
}
} // namespace somnium::testing
