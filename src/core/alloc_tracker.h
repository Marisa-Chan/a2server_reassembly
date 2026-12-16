#pragma once

#include <cstddef>
#include <cstdint>

namespace alloc_tracker {

struct Stats {
    uint64_t total_allocs = 0;
    uint64_t total_frees = 0;
    uint64_t live_count = 0;
    uint64_t live_bytes = 0;
    uint64_t peak_live_bytes = 0;
    uint64_t mismatch_count = 0;
    uint64_t unknown_free_count = 0;
    uint32_t os_handle_count = 0;
    uint32_t gdi_object_count = 0;
    uint32_t user_object_count = 0;
};

struct Checkpoint {
    uint64_t seq = 0;
    Stats stats{};
};

#ifdef A2_LEAK_TRACKER

enum class AllocKind : uint8_t {
    kScalar = 1,
    kArray = 2,
    kAlignedScalar = 3,
    kAlignedArray = 4,
};

// Internal entry points called by global operator new/delete hooks.
void* TrackedAlloc(size_t size, size_t alignment, AllocKind kind, bool is_nothrow);
void TrackedFree(void* ptr, AllocKind expected_kind) noexcept;

// Capture a point-in-time allocation sequence number and OS resource snapshot.
Checkpoint CaptureCheckpoint();

// Return current live allocation and OS/GDI/USER handle statistics.
Stats GetStats();

// Configure an optional file path to append reports to (also honors A2_LEAK_LOG env var).
void SetReportPath(const char* path);

// Control whether the shutdown sentinel dumps remaining leaks after static destructors.
void SetDumpOnExit(bool enabled);

// Dump allocations created strictly after `cp` that are still live.
// Returns the number of live allocations remaining since `cp`.
uint64_t DumpLeaksSince(const Checkpoint& cp, const char* label, size_t max_stacks = 50);

// Dump all currently live allocations (plus mismatch / handle summary).
// Returns the number of live allocations.
uint64_t DumpAllLeaks(const char* label = "shutdown", size_t max_stacks = 50);

// Called by the init_seg(compiler) sentinel at process teardown.
void OnProcessExit();

#else

inline Checkpoint CaptureCheckpoint() {
    return Checkpoint{};
}

inline Stats GetStats() {
    return Stats{};
}

inline void SetReportPath(const char* /*path*/) {}
inline void SetDumpOnExit(bool /*enabled*/) {}

inline uint64_t DumpLeaksSince(const Checkpoint& /*cp*/, const char* /*label*/, size_t /*max_stacks*/ = 50) {
    return 0;
}

inline uint64_t DumpAllLeaks(const char* /*label*/ = "shutdown", size_t /*max_stacks*/ = 50) {
    return 0;
}

#endif

} // namespace alloc_tracker
