#include "core/alloc_tracker.h"

#ifdef A2_LEAK_TRACKER

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#include <io.h>
#include <malloc.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace alloc_tracker {

namespace {

constexpr size_t kMaxFrames = 16;
constexpr size_t kInitialAllocCap = 1u << 16; // 65536 slots
constexpr size_t kInitialStackCap = 1u << 12; // 4096 unique stacks
constexpr size_t kMaxMismatchRecords = 64;

void* const kTombstone = reinterpret_cast<void*>(static_cast<uintptr_t>(1));

struct AllocSlot {
    void* ptr;
    size_t size;
    uint64_t seq;
    uint32_t stack_id;
    uint8_t kind;
    uint8_t pad[3];
};

struct StackRecord {
    uint64_t hash;
    uint16_t frame_count;
    uint16_t pad;
    void* frames[kMaxFrames];
};

struct StackHashSlot {
    uint64_t hash;
    uint32_t stack_id; // 0 = empty, otherwise 1-based index into stack_records
    uint32_t pad;
};

struct MismatchRecord {
    uint32_t alloc_stack_id;
    uint32_t free_stack_id;
    size_t size;
    uint8_t alloc_kind;
    uint8_t free_kind;
    uint8_t is_unknown;
    uint8_t pad;
};

struct AggEntry {
    uint32_t stack_id;
    uint64_t count;
    uint64_t total_bytes;
    uint8_t kind;
};

// All state is zero-initialized POD so it is safe before any C++ static
// constructor runs and after every C++ static destructor has finished.
SRWLOCK g_lock = SRWLOCK_INIT;

AllocSlot* g_alloc_slots = nullptr;
size_t g_alloc_cap = 0;
size_t g_alloc_used = 0;      // live + tombstones
size_t g_alloc_live = 0;

StackRecord* g_stack_records = nullptr;
size_t g_stack_record_cap = 0;
size_t g_stack_record_count = 0;

StackHashSlot* g_stack_hash = nullptr;
size_t g_stack_hash_cap = 0;

MismatchRecord g_mismatches[kMaxMismatchRecords] = {};
size_t g_mismatch_recorded = 0;

uint64_t g_next_seq = 1;
uint64_t g_total_allocs = 0;
uint64_t g_total_frees = 0;
uint64_t g_live_bytes = 0;
uint64_t g_peak_live_bytes = 0;
uint64_t g_mismatch_count = 0;
uint64_t g_unknown_free_count = 0;

bool g_dump_on_exit = true;
bool g_exited = false;
char g_report_path[MAX_PATH] = {};

thread_local int32_t t_suppress_depth = 0;

struct ScopedSuppress {
    ScopedSuppress() noexcept {
        ++t_suppress_depth;
    }
    ~ScopedSuppress() noexcept {
        --t_suppress_depth;
    }
};

void* VAllocZero(size_t bytes) noexcept {
    return VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
}

void VFree(void* ptr) noexcept {
    if (ptr != nullptr) {
        VirtualFree(ptr, 0, MEM_RELEASE);
    }
}

uint64_t HashPtr(void* ptr) noexcept {
    uintptr_t x = reinterpret_cast<uintptr_t>(ptr);
    uint64_t h = static_cast<uint64_t>(x);
    h ^= h >> 16;
    h *= 0x85EBCA6B85EBCA6BULL;
    h ^= h >> 13;
    h *= 0xC2B2AE35C2B2AE35ULL;
    h ^= h >> 16;
    return h;
}

uint64_t HashFrames(void* const* frames, uint16_t count) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (uint16_t i = 0; i < count; ++i) {
        uint64_t v = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(frames[i]));
        h ^= v;
        h *= 1099511628211ULL;
    }
    if (h == 0) {
        h = 1;
    }
    return h;
}

const char* KindName(uint8_t k) noexcept {
    switch (static_cast<AllocKind>(k)) {
        case AllocKind::kScalar: return "new";
        case AllocKind::kArray: return "new[]";
        case AllocKind::kAlignedScalar: return "aligned new";
        case AllocKind::kAlignedArray: return "aligned new[]";
        default: return "unknown";
    }
}

bool IsAlignedKind(uint8_t k) noexcept {
    return k == static_cast<uint8_t>(AllocKind::kAlignedScalar) ||
           k == static_cast<uint8_t>(AllocKind::kAlignedArray);
}

bool IsArrayKind(uint8_t k) noexcept {
    return k == static_cast<uint8_t>(AllocKind::kArray) ||
           k == static_cast<uint8_t>(AllocKind::kAlignedArray);
}

bool RehashAllocTableLocked(size_t new_cap) noexcept {
    AllocSlot* next = static_cast<AllocSlot*>(VAllocZero(new_cap * sizeof(AllocSlot)));
    if (next == nullptr) {
        return false;
    }
    size_t mask = new_cap - 1;
    size_t live = 0;
    for (size_t i = 0; i < g_alloc_cap; ++i) {
        void* p = g_alloc_slots[i].ptr;
        if (p != nullptr && p != kTombstone) {
            size_t idx = static_cast<size_t>(HashPtr(p)) & mask;
            while (next[idx].ptr != nullptr) {
                idx = (idx + 1) & mask;
            }
            next[idx] = g_alloc_slots[i];
            ++live;
        }
    }
    VFree(g_alloc_slots);
    g_alloc_slots = next;
    g_alloc_cap = new_cap;
    g_alloc_used = live;
    g_alloc_live = live;
    return true;
}

bool EnsureAllocCapacityLocked() noexcept {
    if (g_alloc_cap == 0) {
        return RehashAllocTableLocked(kInitialAllocCap);
    }
    // Keep load factor (including tombstones) <= 65%.
    if ((g_alloc_used + 1) * 10 >= g_alloc_cap * 6) {
        size_t new_cap = (g_alloc_live * 10 >= g_alloc_cap * 4) ? (g_alloc_cap * 2) : g_alloc_cap;
        return RehashAllocTableLocked(new_cap);
    }
    return true;
}

bool RehashStackTableLocked(size_t new_cap) noexcept {
    StackHashSlot* next = static_cast<StackHashSlot*>(VAllocZero(new_cap * sizeof(StackHashSlot)));
    if (next == nullptr) {
        return false;
    }
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < g_stack_hash_cap; ++i) {
        if (g_stack_hash[i].stack_id != 0) {
            size_t idx = static_cast<size_t>(g_stack_hash[i].hash) & mask;
            while (next[idx].stack_id != 0) {
                idx = (idx + 1) & mask;
            }
            next[idx] = g_stack_hash[i];
        }
    }
    VFree(g_stack_hash);
    g_stack_hash = next;
    g_stack_hash_cap = new_cap;
    return true;
}

uint32_t InternStackLocked(void* const* frames, uint16_t count) noexcept {
    if (count == 0) {
        return 0;
    }
    if (g_stack_hash_cap == 0) {
        if (!RehashStackTableLocked(kInitialStackCap * 2)) {
            return 0;
        }
    } else if ((g_stack_record_count + 1) * 10 >= g_stack_hash_cap * 6) {
        if (!RehashStackTableLocked(g_stack_hash_cap * 2)) {
            return 0;
        }
    }

    uint64_t h = HashFrames(frames, count);
    size_t mask = g_stack_hash_cap - 1;
    size_t idx = static_cast<size_t>(h) & mask;
    while (g_stack_hash[idx].stack_id != 0) {
        if (g_stack_hash[idx].hash == h) {
            uint32_t id = g_stack_hash[idx].stack_id;
            const StackRecord& rec = g_stack_records[id - 1];
            if (rec.frame_count == count &&
                std::memcmp(rec.frames, frames, count * sizeof(void*)) == 0) {
                return id;
            }
        }
        idx = (idx + 1) & mask;
    }

    if (g_stack_record_count >= g_stack_record_cap) {
        size_t new_cap = (g_stack_record_cap == 0) ? kInitialStackCap : (g_stack_record_cap * 2);
        StackRecord* next = static_cast<StackRecord*>(VAllocZero(new_cap * sizeof(StackRecord)));
        if (next == nullptr) {
            return 0;
        }
        if (g_stack_records != nullptr) {
            std::memcpy(next, g_stack_records, g_stack_record_count * sizeof(StackRecord));
            VFree(g_stack_records);
        }
        g_stack_records = next;
        g_stack_record_cap = new_cap;
    }

    uint32_t new_id = static_cast<uint32_t>(g_stack_record_count + 1);
    StackRecord& rec = g_stack_records[g_stack_record_count];
    rec.hash = h;
    rec.frame_count = count;
    std::memcpy(rec.frames, frames, count * sizeof(void*));
    ++g_stack_record_count;

    g_stack_hash[idx].hash = h;
    g_stack_hash[idx].stack_id = new_id;
    return new_id;
}

uint16_t CaptureFrames(void** out_frames, DWORD skip_frames) noexcept {
    USHORT n = CaptureStackBackTrace(skip_frames, static_cast<DWORD>(kMaxFrames), out_frames, nullptr);
    return static_cast<uint16_t>(n);
}

void QueryOsResources(Stats* out) noexcept {
    DWORD handle_count = 0;
    if (GetProcessHandleCount(GetCurrentProcess(), &handle_count)) {
        out->os_handle_count = static_cast<uint32_t>(handle_count);
    }
    out->gdi_object_count = static_cast<uint32_t>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    out->user_object_count = static_cast<uint32_t>(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
}

struct ReportSink {
    HANDLE file_handle = INVALID_HANDLE_VALUE;
    HANDLE stderr_handle = INVALID_HANDLE_VALUE;
    bool to_debugger = false;

    void Open() noexcept {
        this->to_debugger = (IsDebuggerPresent() != 0);

        if (stderr != nullptr) {
            int fd = _fileno(stderr);
            if (fd >= 0) {
                intptr_t osf = _get_osfhandle(fd);
                if (osf != -1) {
                    HANDLE h = reinterpret_cast<HANDLE>(osf);
                    if (GetFileType(h) != FILE_TYPE_UNKNOWN) {
                        this->stderr_handle = h;
                    }
                }
            }
        }
        if (this->stderr_handle == INVALID_HANDLE_VALUE) {
            HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
            if (err != nullptr && err != INVALID_HANDLE_VALUE && GetFileType(err) != FILE_TYPE_UNKNOWN) {
                this->stderr_handle = err;
            }
        }

        const char* path = nullptr;
        char env_buf[MAX_PATH] = {};
        if (g_report_path[0] != '\0') {
            path = g_report_path;
        } else {
            DWORD len = GetEnvironmentVariableA("A2_LEAK_LOG", env_buf, MAX_PATH);
            if (len > 0 && len < MAX_PATH) {
                path = env_buf;
            }
        }

        if ((path == nullptr || path[0] == '\0') &&
            this->stderr_handle == INVALID_HANDLE_VALUE &&
            !this->to_debugger) {
            path = "a2_leaks.log";
        }

        if (path != nullptr && path[0] != '\0') {
            this->file_handle = CreateFileA(
                path,
                FILE_APPEND_DATA,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                OPEN_ALWAYS,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
        }
    }

    void Close() noexcept {
        if (this->file_handle != INVALID_HANDLE_VALUE) {
            CloseHandle(this->file_handle);
            this->file_handle = INVALID_HANDLE_VALUE;
        }
    }

    void WriteLine(const char* fmt, ...) noexcept {
        char buf[1024];
        va_list ap;
        va_start(ap, fmt);
        int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        if (n <= 0) {
            return;
        }
        size_t len = static_cast<size_t>(n);
        if (len >= sizeof(buf)) {
            len = sizeof(buf) - 1;
        }
        DWORD written = 0;
        if (this->stderr_handle != INVALID_HANDLE_VALUE) {
            WriteFile(this->stderr_handle, buf, static_cast<DWORD>(len), &written, nullptr);
        }
        if (this->file_handle != INVALID_HANDLE_VALUE) {
            WriteFile(this->file_handle, buf, static_cast<DWORD>(len), &written, nullptr);
        }
        if (this->to_debugger) {
            OutputDebugStringA(buf);
        }
    }
};

const char* BaseName(const char* path) noexcept {
    if (path == nullptr) {
        return "";
    }
    const char* p = path;
    const char* last = path;
    while (*p != '\0') {
        if (*p == '\\' || *p == '/') {
            last = p + 1;
        }
        ++p;
    }
    return last;
}

void PrintStack(ReportSink& sink, HANDLE proc, bool sym_ok, uint32_t stack_id) noexcept {
    if (stack_id == 0 || stack_id > g_stack_record_count) {
        sink.WriteLine("        (no stack captured)\n");
        return;
    }
    const StackRecord& rec = g_stack_records[stack_id - 1];
    for (uint16_t f = 0; f < rec.frame_count; ++f) {
        uint64_t addr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(rec.frames[f]));
        if (sym_ok) {
            uint8_t sym_buf[sizeof(SYMBOL_INFO) + MAX_SYM_NAME] = {};
            SYMBOL_INFO* sym = reinterpret_cast<SYMBOL_INFO*>(sym_buf);
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = MAX_SYM_NAME;
            DWORD64 disp = 0;
            bool has_sym = (SymFromAddr(proc, addr, &disp, sym) != 0);

            IMAGEHLP_LINE64 line_info = {};
            line_info.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
            DWORD line_disp = 0;
            bool has_line = (SymGetLineFromAddr64(proc, addr, &line_disp, &line_info) != 0);

            if (has_sym && has_line) {
                sink.WriteLine("        #%02u %s (%s:%lu)\n",
                               static_cast<unsigned>(f),
                               sym->Name,
                               BaseName(line_info.FileName),
                               static_cast<unsigned long>(line_info.LineNumber));
            } else if (has_sym) {
                sink.WriteLine("        #%02u %s + 0x%llx\n",
                               static_cast<unsigned>(f),
                               sym->Name,
                               static_cast<unsigned long long>(disp));
            } else {
                sink.WriteLine("        #%02u [0x%08llx]\n",
                               static_cast<unsigned>(f),
                               static_cast<unsigned long long>(addr));
            }
        } else {
            sink.WriteLine("        #%02u [0x%08llx]\n",
                           static_cast<unsigned>(f),
                           static_cast<unsigned long long>(addr));
        }
    }
}

bool EnvFlagTrue(const char* name) noexcept {
    char buf[32] = {};
    DWORD len = GetEnvironmentVariableA(name, buf, sizeof(buf));
    if (len == 0 || len >= sizeof(buf)) {
        return false;
    }
    return buf[0] == '1' || buf[0] == 'y' || buf[0] == 'Y' || buf[0] == 't' || buf[0] == 'T';
}

size_t EnvMaxStacks(size_t fallback) noexcept {
    char buf[32] = {};
    DWORD len = GetEnvironmentVariableA("A2_LEAK_MAX_STACKS", buf, sizeof(buf));
    if (len == 0 || len >= sizeof(buf)) {
        return fallback;
    }
    unsigned long v = std::strtoul(buf, nullptr, 10);
    return (v > 0) ? static_cast<size_t>(v) : fallback;
}

uint64_t DumpInternal(uint64_t min_seq_exclusive,
                      const Stats* baseline_stats,
                      const char* label,
                      size_t max_stacks) noexcept {
    ScopedSuppress suppress;

    // Copy snapshot under lock into VirtualAlloc buffers so symbolization never holds g_lock.
    AcquireSRWLockExclusive(&g_lock);

    Stats cur = {};
    cur.total_allocs = g_total_allocs;
    cur.total_frees = g_total_frees;
    cur.live_count = g_alloc_live;
    cur.live_bytes = g_live_bytes;
    cur.peak_live_bytes = g_peak_live_bytes;
    cur.mismatch_count = g_mismatch_count;
    cur.unknown_free_count = g_unknown_free_count;

    size_t stack_count = g_stack_record_count;
    AggEntry* agg = nullptr;
    if (stack_count > 0) {
        agg = static_cast<AggEntry*>(VAllocZero((stack_count + 1) * sizeof(AggEntry)));
    }

    uint64_t matched_count = 0;
    uint64_t matched_bytes = 0;

    if (agg != nullptr) {
        for (size_t i = 0; i < g_alloc_cap; ++i) {
            const AllocSlot& slot = g_alloc_slots[i];
            if (slot.ptr != nullptr && slot.ptr != kTombstone && slot.seq > min_seq_exclusive) {
                ++matched_count;
                matched_bytes += slot.size;
                uint32_t sid = (slot.stack_id <= stack_count) ? slot.stack_id : 0;
                agg[sid].stack_id = sid;
                agg[sid].count += 1;
                agg[sid].total_bytes += slot.size;
                if (agg[sid].kind == 0) {
                    agg[sid].kind = slot.kind;
                }
            }
        }
    }

    MismatchRecord mismatches_copy[kMaxMismatchRecords] = {};
    size_t mismatch_copy_count = g_mismatch_recorded;
    if (mismatch_copy_count > 0) {
        std::memcpy(mismatches_copy, g_mismatches, mismatch_copy_count * sizeof(MismatchRecord));
    }

    ReleaseSRWLockExclusive(&g_lock);

    QueryOsResources(&cur);

    // Compact non-empty aggregate entries and sort descending by total_bytes.
    size_t non_empty = 0;
    AggEntry* sorted = nullptr;
    if (agg != nullptr) {
        for (size_t i = 0; i <= stack_count; ++i) {
            if (agg[i].count > 0) {
                ++non_empty;
            }
        }
        if (non_empty > 0) {
            sorted = static_cast<AggEntry*>(VAllocZero(non_empty * sizeof(AggEntry)));
            if (sorted != nullptr) {
                size_t dst = 0;
                for (size_t i = 0; i <= stack_count; ++i) {
                    if (agg[i].count > 0) {
                        sorted[dst++] = agg[i];
                    }
                }
                std::sort(sorted, sorted + non_empty, [](const AggEntry& a, const AggEntry& b) {
                    if (a.total_bytes != b.total_bytes) {
                        return a.total_bytes > b.total_bytes;
                    }
                    return a.count > b.count;
                });
            }
        }
    }

    ReportSink sink;
    sink.Open();

    const char* tag = (label != nullptr && label[0] != '\0') ? label : "report";
    sink.WriteLine("\n[ALLOC_TRACKER] === Leak Report: %s ===\n", tag);
    sink.WriteLine("[ALLOC_TRACKER] Matched live: %llu allocs, %llu bytes (total live: %llu allocs, %llu bytes, peak: %llu bytes)\n",
                   static_cast<unsigned long long>(matched_count),
                   static_cast<unsigned long long>(matched_bytes),
                   static_cast<unsigned long long>(cur.live_count),
                   static_cast<unsigned long long>(cur.live_bytes),
                   static_cast<unsigned long long>(cur.peak_live_bytes));
    sink.WriteLine("[ALLOC_TRACKER] Lifetime: %llu allocs, %llu frees | mismatches: %llu | unknown_frees: %llu\n",
                   static_cast<unsigned long long>(cur.total_allocs),
                   static_cast<unsigned long long>(cur.total_frees),
                   static_cast<unsigned long long>(cur.mismatch_count),
                   static_cast<unsigned long long>(cur.unknown_free_count));
    if (baseline_stats != nullptr) {
        int64_t dh = static_cast<int64_t>(cur.os_handle_count) - static_cast<int64_t>(baseline_stats->os_handle_count);
        int64_t dg = static_cast<int64_t>(cur.gdi_object_count) - static_cast<int64_t>(baseline_stats->gdi_object_count);
        int64_t du = static_cast<int64_t>(cur.user_object_count) - static_cast<int64_t>(baseline_stats->user_object_count);
        sink.WriteLine("[ALLOC_TRACKER] OS Handles: %u (%+lld) | GDI: %u (%+lld) | USER: %u (%+lld)\n",
                       cur.os_handle_count, static_cast<long long>(dh),
                       cur.gdi_object_count, static_cast<long long>(dg),
                       cur.user_object_count, static_cast<long long>(du));
    } else {
        sink.WriteLine("[ALLOC_TRACKER] OS Handles: %u | GDI: %u | USER: %u\n",
                       cur.os_handle_count, cur.gdi_object_count, cur.user_object_count);
    }

    HANDLE proc = GetCurrentProcess();
    bool sym_ok = false;
    if (non_empty > 0 || mismatch_copy_count > 0) {
        SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        sym_ok = (SymInitialize(proc, nullptr, TRUE) != 0);
    }

    if (non_empty > 0 && sorted != nullptr) {
        size_t limit = (max_stacks < non_empty) ? max_stacks : non_empty;
        sink.WriteLine("[ALLOC_TRACKER] Top leaking callstacks (showing %zu of %zu unique stacks):\n",
                       limit, non_empty);
        for (size_t i = 0; i < limit; ++i) {
            const AggEntry& e = sorted[i];
            uint64_t avg = (e.count > 0) ? (e.total_bytes / e.count) : 0;
            sink.WriteLine("  #%zu  %llu bytes (%llu allocs, avg %llu B) [%s]\n",
                           i + 1,
                           static_cast<unsigned long long>(e.total_bytes),
                           static_cast<unsigned long long>(e.count),
                           static_cast<unsigned long long>(avg),
                           KindName(e.kind));
            PrintStack(sink, proc, sym_ok, e.stack_id);
        }
    } else {
        sink.WriteLine("[ALLOC_TRACKER] Zero leaked C++ allocations.\n");
    }

    if (mismatch_copy_count > 0) {
        sink.WriteLine("[ALLOC_TRACKER] Recorded allocator mismatches / unknown frees (showing %zu):\n",
                       mismatch_copy_count);
        for (size_t i = 0; i < mismatch_copy_count; ++i) {
            const MismatchRecord& m = mismatches_copy[i];
            if (m.is_unknown != 0) {
                sink.WriteLine("  [MISMATCH #%zu] %s on untracked pointer (malloc/delete mismatch or double-free):\n",
                               i + 1, KindName(m.free_kind));
                PrintStack(sink, proc, sym_ok, m.free_stack_id);
            } else {
                sink.WriteLine("  [MISMATCH #%zu] Allocated with %s (%zu B), freed with %s:\n",
                               i + 1, KindName(m.alloc_kind), m.size, KindName(m.free_kind));
                sink.WriteLine("      Allocated at:\n");
                PrintStack(sink, proc, sym_ok, m.alloc_stack_id);
                sink.WriteLine("      Freed at:\n");
                PrintStack(sink, proc, sym_ok, m.free_stack_id);
            }
        }
    }

    sink.WriteLine("[ALLOC_TRACKER] === End Report ===\n");

    if (sym_ok) {
        SymCleanup(proc);
    }
    sink.Close();
    VFree(sorted);
    VFree(agg);

    return matched_count;
}

} // namespace

void* TrackedAlloc(size_t size, size_t alignment, AllocKind kind, bool is_nothrow) {
    size_t alloc_size = (size == 0) ? 1 : size;
    bool aligned = IsAlignedKind(static_cast<uint8_t>(kind));

    auto raw_alloc = [&]() noexcept -> void* {
        if (aligned) {
            size_t a = (alignment < sizeof(void*)) ? sizeof(void*) : alignment;
            return _aligned_malloc(alloc_size, a);
        }
        return std::malloc(alloc_size);
    };

    void* ptr = nullptr;
    while (true) {
        ptr = raw_alloc();
        if (ptr != nullptr) {
            break;
        }
        std::new_handler handler = std::get_new_handler();
        if (handler == nullptr) {
            if (is_nothrow) {
                return nullptr;
            }
            throw std::bad_alloc();
        }
        if (is_nothrow) {
            try {
                handler();
            } catch (...) {
                return nullptr;
            }
        } else {
            handler();
        }
    }

    if (t_suppress_depth > 0 || g_exited) {
        return ptr;
    }

    ScopedSuppress suppress;
    void* frames[kMaxFrames];
    uint16_t frame_count = CaptureFrames(frames, 3);

    AcquireSRWLockExclusive(&g_lock);
    if (EnsureAllocCapacityLocked()) {
        uint32_t stack_id = InternStackLocked(frames, frame_count);
        size_t mask = g_alloc_cap - 1;
        size_t idx = static_cast<size_t>(HashPtr(ptr)) & mask;
        size_t first_tomb = g_alloc_cap;
        while (g_alloc_slots[idx].ptr != nullptr) {
            if (g_alloc_slots[idx].ptr == kTombstone) {
                if (first_tomb == g_alloc_cap) {
                    first_tomb = idx;
                }
            } else if (g_alloc_slots[idx].ptr == ptr) {
                // Reused address (should not happen unless previous free was suppressed).
                g_live_bytes -= g_alloc_slots[idx].size;
                g_alloc_slots[idx].size = size;
                g_alloc_slots[idx].seq = g_next_seq++;
                g_alloc_slots[idx].stack_id = stack_id;
                g_alloc_slots[idx].kind = static_cast<uint8_t>(kind);
                g_live_bytes += size;
                if (g_live_bytes > g_peak_live_bytes) {
                    g_peak_live_bytes = g_live_bytes;
                }
                ++g_total_allocs;
                ReleaseSRWLockExclusive(&g_lock);
                return ptr;
            }
            idx = (idx + 1) & mask;
        }
        size_t target = (first_tomb != g_alloc_cap) ? first_tomb : idx;
        if (first_tomb == g_alloc_cap) {
            ++g_alloc_used;
        }
        g_alloc_slots[target].ptr = ptr;
        g_alloc_slots[target].size = size;
        g_alloc_slots[target].seq = g_next_seq++;
        g_alloc_slots[target].stack_id = stack_id;
        g_alloc_slots[target].kind = static_cast<uint8_t>(kind);
        ++g_alloc_live;
        ++g_total_allocs;
        g_live_bytes += size;
        if (g_live_bytes > g_peak_live_bytes) {
            g_peak_live_bytes = g_live_bytes;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    return ptr;
}

void TrackedFree(void* ptr, AllocKind expected_kind) noexcept {
    if (ptr == nullptr) {
        return;
    }

    if (t_suppress_depth > 0 || g_exited) {
        if (IsAlignedKind(static_cast<uint8_t>(expected_kind))) {
            _aligned_free(ptr);
        } else {
            std::free(ptr);
        }
        return;
    }

    ScopedSuppress suppress;
    bool found = false;
    uint8_t actual_kind = static_cast<uint8_t>(expected_kind);
    uint32_t alloc_stack_id = 0;
    size_t alloc_size = 0;

    AcquireSRWLockExclusive(&g_lock);
    if (g_alloc_cap > 0) {
        size_t mask = g_alloc_cap - 1;
        size_t idx = static_cast<size_t>(HashPtr(ptr)) & mask;
        while (g_alloc_slots[idx].ptr != nullptr) {
            if (g_alloc_slots[idx].ptr == ptr) {
                found = true;
                actual_kind = g_alloc_slots[idx].kind;
                alloc_stack_id = g_alloc_slots[idx].stack_id;
                alloc_size = g_alloc_slots[idx].size;
                g_alloc_slots[idx].ptr = kTombstone;
                --g_alloc_live;
                ++g_total_frees;
                if (g_live_bytes >= alloc_size) {
                    g_live_bytes -= alloc_size;
                } else {
                    g_live_bytes = 0;
                }
                break;
            }
            idx = (idx + 1) & mask;
        }
    }

    uint8_t exp_k = static_cast<uint8_t>(expected_kind);
    if (!found) {
        ++g_unknown_free_count;
        if (g_mismatch_recorded < kMaxMismatchRecords) {
            void* frames[kMaxFrames];
            uint16_t fc = CaptureFrames(frames, 3);
            uint32_t fsid = InternStackLocked(frames, fc);
            MismatchRecord& rec = g_mismatches[g_mismatch_recorded++];
            rec.alloc_stack_id = 0;
            rec.free_stack_id = fsid;
            rec.size = 0;
            rec.alloc_kind = 0;
            rec.free_kind = exp_k;
            rec.is_unknown = 1;
        }
    } else if (IsArrayKind(actual_kind) != IsArrayKind(exp_k) ||
               IsAlignedKind(actual_kind) != IsAlignedKind(exp_k)) {
        ++g_mismatch_count;
        if (g_mismatch_recorded < kMaxMismatchRecords) {
            void* frames[kMaxFrames];
            uint16_t fc = CaptureFrames(frames, 3);
            uint32_t fsid = InternStackLocked(frames, fc);
            MismatchRecord& rec = g_mismatches[g_mismatch_recorded++];
            rec.alloc_stack_id = alloc_stack_id;
            rec.free_stack_id = fsid;
            rec.size = alloc_size;
            rec.alloc_kind = actual_kind;
            rec.free_kind = exp_k;
            rec.is_unknown = 0;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);

    // Always free using the actual allocator kind so mismatches are reported without crashing.
    if (IsAlignedKind(actual_kind)) {
        _aligned_free(ptr);
    } else {
        std::free(ptr);
    }
}

Checkpoint CaptureCheckpoint() {
    Checkpoint cp = {};
    AcquireSRWLockShared(&g_lock);
    cp.seq = (g_next_seq > 0) ? (g_next_seq - 1) : 0;
    cp.stats.total_allocs = g_total_allocs;
    cp.stats.total_frees = g_total_frees;
    cp.stats.live_count = g_alloc_live;
    cp.stats.live_bytes = g_live_bytes;
    cp.stats.peak_live_bytes = g_peak_live_bytes;
    cp.stats.mismatch_count = g_mismatch_count;
    cp.stats.unknown_free_count = g_unknown_free_count;
    ReleaseSRWLockShared(&g_lock);
    QueryOsResources(&cp.stats);
    return cp;
}

Stats GetStats() {
    return CaptureCheckpoint().stats;
}

void SetReportPath(const char* path) {
    AcquireSRWLockExclusive(&g_lock);
    if (path == nullptr) {
        g_report_path[0] = '\0';
    } else {
        std::strncpy(g_report_path, path, MAX_PATH - 1);
        g_report_path[MAX_PATH - 1] = '\0';
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void SetDumpOnExit(bool enabled) {
    AcquireSRWLockExclusive(&g_lock);
    g_dump_on_exit = enabled;
    ReleaseSRWLockExclusive(&g_lock);
}

uint64_t DumpLeaksSince(const Checkpoint& cp, const char* label, size_t max_stacks) {
    return DumpInternal(cp.seq, &cp.stats, label, EnvMaxStacks(max_stacks));
}

uint64_t DumpAllLeaks(const char* label, size_t max_stacks) {
    return DumpInternal(0, nullptr, label, EnvMaxStacks(max_stacks));
}

void OnProcessExit() {
    if (g_exited) {
        return;
    }
    bool should_dump = g_dump_on_exit && !EnvFlagTrue("A2_LEAK_QUIET");
    uint64_t leaks = 0;
    uint64_t mismatches = 0;
    if (should_dump) {
        leaks = DumpAllLeaks("shutdown", EnvMaxStacks(50));
        mismatches = g_mismatch_count + g_unknown_free_count;
    }
    g_exited = true;

    if (should_dump && EnvFlagTrue("A2_LEAK_FAIL_ON_LEAKS") && (leaks > 0 || mismatches > 0)) {
        _exit(2);
    }
}

} // namespace alloc_tracker

#endif // A2_LEAK_TRACKER
