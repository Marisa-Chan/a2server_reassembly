#include "core/alloc_tracker.h"

#ifdef A2_LEAK_TRACKER

#include <cstddef>
#include <new>

// MSVC init_seg(compiler) runs this sentinel's constructor BEFORE all user
// static initializers and its destructor AFTER all user static destructors,
// so any remaining live allocations in OnProcessExit() are true leaks.
#pragma warning(push)
#pragma warning(disable : 4074)
#pragma init_seg(compiler)
namespace {
struct AllocTrackerExitSentinel {
    AllocTrackerExitSentinel() noexcept = default;
    ~AllocTrackerExitSentinel() noexcept {
        alloc_tracker::OnProcessExit();
    }
};
AllocTrackerExitSentinel g_alloc_tracker_exit_sentinel;
} // namespace
#pragma warning(pop)

// --- Scalar operator new / delete ---

void* operator new(std::size_t size) {
    return alloc_tracker::TrackedAlloc(size, 0, alloc_tracker::AllocKind::kScalar, false);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    return alloc_tracker::TrackedAlloc(size, 0, alloc_tracker::AllocKind::kScalar, true);
}

void operator delete(void* ptr) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kScalar);
}

void operator delete(void* ptr, std::size_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kScalar);
}

void operator delete(void* ptr, const std::nothrow_t&) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kScalar);
}

// --- Array operator new[] / delete[] ---

void* operator new[](std::size_t size) {
    return alloc_tracker::TrackedAlloc(size, 0, alloc_tracker::AllocKind::kArray, false);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return alloc_tracker::TrackedAlloc(size, 0, alloc_tracker::AllocKind::kArray, true);
}

void operator delete[](void* ptr) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kArray);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kArray);
}

void operator delete[](void* ptr, const std::nothrow_t&) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kArray);
}

// --- C++17 aligned operator new / delete ---

#if defined(__cpp_aligned_new)
void* operator new(std::size_t size, std::align_val_t al) {
    return alloc_tracker::TrackedAlloc(size, static_cast<std::size_t>(al), alloc_tracker::AllocKind::kAlignedScalar, false);
}

void* operator new(std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept {
    return alloc_tracker::TrackedAlloc(size, static_cast<std::size_t>(al), alloc_tracker::AllocKind::kAlignedScalar, true);
}

void operator delete(void* ptr, std::align_val_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedScalar);
}

void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedScalar);
}

void operator delete(void* ptr, std::align_val_t, const std::nothrow_t&) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedScalar);
}

void* operator new[](std::size_t size, std::align_val_t al) {
    return alloc_tracker::TrackedAlloc(size, static_cast<std::size_t>(al), alloc_tracker::AllocKind::kAlignedArray, false);
}

void* operator new[](std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept {
    return alloc_tracker::TrackedAlloc(size, static_cast<std::size_t>(al), alloc_tracker::AllocKind::kAlignedArray, true);
}

void operator delete[](void* ptr, std::align_val_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedArray);
}

void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedArray);
}

void operator delete[](void* ptr, std::align_val_t, const std::nothrow_t&) noexcept {
    alloc_tracker::TrackedFree(ptr, alloc_tracker::AllocKind::kAlignedArray);
}
#endif

#endif // A2_LEAK_TRACKER
