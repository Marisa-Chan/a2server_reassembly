// Ported from srvmgr/crash_filter.cpp and srvmgr.cpp (DllMain crash save),
// extended with timestamped MiniDumpWriteDump (.dmp) output via dbghelp,
// process-wide host/crash logging, and CRT/C++ fatal handlers.

#include "crash_filter.h"

#include "../core/fs_util.h"
#include "../core/platform_compat.h"
#include "../director.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <mutex>
#include <string>

#ifdef _WIN32

#include "config_new.h"
#include "netlog.h"
#include "tangar_log.h"

#include "../game_app.h"
#include "../player.h"
#include "../players_list.h"
#include "../server.h"
#include "../unit.h"

#include <windows.h>
#include <dbghelp.h>
#include <stdlib.h>

#include "core/minidump.h"

namespace tangar_crash {

namespace {

volatile LONG g_in_crash_handler = 0;
volatile LONG g_filter_installed = 0;
std::atomic<bool> g_multi_tenant_mode{false};

std::mutex g_emergency_save_mutex;
std::function<void()> g_emergency_save_all_cb;

std::mutex g_log_dir_mutex;
char g_serv_dump_prefix[MAX_PATH] = {};
char g_serv_tag[16] = "0";
std::atomic<bool> g_serv_dump_loc_ready{false};

thread_local const char* g_crash_phase = nullptr;

bool FolderStartsWithServer(const char* folder) {
    if (folder == nullptr) {
        return false;
    }
    return _strnicmp(folder, "server", 6) == 0;
}

void EnsureServDumpLocLocked() {
    if (g_serv_dump_loc_ready.load()) {
        return;
    }
    g_serv_dump_prefix[0] = '\0';
    std::strcpy(g_serv_tag, "0");

    char exe_path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(nullptr, exe_path, MAX_PATH - 1);
    if (len == 0) {
        return;
    }

    char* last_slash = strrchr(exe_path, '\\');
    if (last_slash == nullptr) {
        return;
    }
    *last_slash = '\0'; // exe_path = <exe_dir>

    const bool multi_tenant = g_multi_tenant_mode.load();
    char* parent_slash = strrchr(exe_path, '\\');
    bool use_parent_logs = false;

    if (!multi_tenant && parent_slash != nullptr) {
        const char* folder = parent_slash + 1;
        const char* end = folder + strlen(folder);
        const char* p = end;
        while (p > folder && p[-1] >= '0' && p[-1] <= '9') {
            --p;
        }
        if (FolderStartsWithServer(folder) && p != end &&
            (end - p) < static_cast<ptrdiff_t>(sizeof(g_serv_tag))) {
            std::strcpy(g_serv_tag, p);
            use_parent_logs = true;
        }
    }

    char candidate_dir[MAX_PATH] = {};
    if (use_parent_logs) {
        *parent_slash = '\0'; // <parent of ServerN>
        _snprintf(candidate_dir, sizeof(candidate_dir) - 1, "%s\\logs", exe_path);
    } else {
        _snprintf(candidate_dir, sizeof(candidate_dir) - 1, "%s\\logs", exe_path);
    }
    candidate_dir[sizeof(candidate_dir) - 1] = '\0';

    DWORD attrs = GetFileAttributesA(candidate_dir);
    bool dir_ok = (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
    if (!dir_ok) {
        if (CreateDirectoryA(candidate_dir, nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS) {
            dir_ok = true;
        }
    }

    if (dir_ok) {
        _snprintf(g_serv_dump_prefix, sizeof(g_serv_dump_prefix) - 1, "%s\\", candidate_dir);
    } else {
        // Fallback directly to <exe_dir>\ if creating logs\ failed (e.g. permissions).
        _snprintf(g_serv_dump_prefix, sizeof(g_serv_dump_prefix) - 1, "%s\\", exe_path);
    }
    g_serv_dump_prefix[sizeof(g_serv_dump_prefix) - 1] = '\0';
    g_serv_dump_loc_ready.store(true);
}

void GetLogDirPrefix(char* out_prefix, size_t cap, char* out_tag, size_t tag_cap) {
    if (!g_serv_dump_loc_ready.load()) {
        std::lock_guard<std::mutex> lock(g_log_dir_mutex);
        EnsureServDumpLocLocked();
    }
    if (out_prefix != nullptr && cap > 0) {
        std::strncpy(out_prefix, g_serv_dump_prefix, cap - 1);
        out_prefix[cap - 1] = '\0';
    }
    if (out_tag != nullptr && tag_cap > 0) {
        std::strncpy(out_tag, g_serv_tag, tag_cap - 1);
        out_tag[tag_cap - 1] = '\0';
    }
}

void AppendTimestampedFileLine(const char* filename, const char* text, bool add_newline) {
    if (filename == nullptr || text == nullptr) {
        return;
    }

    char prefix[MAX_PATH] = {};
    GetLogDirPrefix(prefix, sizeof(prefix), nullptr, 0);

    char full_path[MAX_PATH + 64] = {};
    _snprintf(full_path, sizeof(full_path) - 1, "%s%s", prefix, filename);
    full_path[sizeof(full_path) - 1] = '\0';

    // Use zero-heap Win32 APIs (GetLocalTime + CreateFileA + WriteFile) so
    // crash logging still succeeds even if the CRT/NT heap is corrupted or
    // locked by the faulting thread.
    SYSTEMTIME st = {};
    GetLocalTime(&st);

    char out[4352] = {};
    int written = _snprintf(out, sizeof(out) - 1,
                            "[%u.%.2u.%.4u %u:%.2u:%.2u.%.3u] [pid=%lu tid=%lu] %s%s",
                            static_cast<unsigned>(st.wDay),
                            static_cast<unsigned>(st.wMonth),
                            static_cast<unsigned>(st.wYear),
                            static_cast<unsigned>(st.wHour),
                            static_cast<unsigned>(st.wMinute),
                            static_cast<unsigned>(st.wSecond),
                            static_cast<unsigned>(st.wMilliseconds),
                            static_cast<unsigned long>(GetCurrentProcessId()),
                            static_cast<unsigned long>(GetCurrentThreadId()),
                            text,
                            add_newline ? "\n" : "");
    if (written <= 0) {
        return;
    }
    DWORD bytes_to_write = static_cast<DWORD>(written < static_cast<int>(sizeof(out)) ? written : static_cast<int>(sizeof(out) - 1));

    HANDLE h = CreateFileA(full_path,
                           FILE_APPEND_DATA,
                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr,
                           OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL,
                           nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD bytes_written = 0;
        WriteFile(h, out, bytes_to_write, &bytes_written, nullptr);
        CloseHandle(h);
    }
}

void CrashLogV(const char* format, va_list va) {
    char buf[4096] = {};
    std::vsnprintf(buf, sizeof(buf) - 1, format, va);
    buf[sizeof(buf) - 1] = '\0';

    const size_t len = std::strlen(buf);
    const bool has_nl = (len > 0 && buf[len - 1] == '\n');
    AppendTimestampedFileLine("crash.log", buf, !has_nl);

    if (g_Director != nullptr) {
        log_format("%s", buf);
    }
}

void CrashLog(const char* format, ...) {
    va_list va;
    va_start(va, format);
    CrashLogV(format, va);
    va_end(va);
}

void LogThreadContextHeader(const char* kind, const EXCEPTION_POINTERS* info = nullptr) {
    const char* phase = g_crash_phase != nullptr ? g_crash_phase : "(none)";
    unsigned int exc_code = 0;
    unsigned long long exc_addr = 0;
    if (info != nullptr && info->ExceptionRecord != nullptr) {
        exc_code = static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode);
        exc_addr = static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress));
    }

    char summary[640] = {};
    if (g_Director != nullptr) {
        if (exc_code != 0) {
            _snprintf(summary, sizeof(summary) - 1,
                      "[crash_filter] %s (code=0x%08X, addr=0x%llX, pid=%lu, tid=%lu, server_id=%u, multi_tenant=%d, map_loaded=%d, exiting=%d, phase=%s)",
                      kind != nullptr ? kind : "CRASH",
                      exc_code,
                      exc_addr,
                      static_cast<unsigned long>(GetCurrentProcessId()),
                      static_cast<unsigned long>(GetCurrentThreadId()),
                      static_cast<unsigned>(g_Director->config.ServerID),
                      g_Director->multi_tenant ? 1 : 0,
                      g_Director->config.MapLoaded ? 1 : 0,
                      g_Director->config.ExitingCleanly ? 1 : 0,
                      phase);
        } else {
            _snprintf(summary, sizeof(summary) - 1,
                      "[crash_filter] %s (pid=%lu, tid=%lu, server_id=%u, multi_tenant=%d, map_loaded=%d, exiting=%d, phase=%s)",
                      kind != nullptr ? kind : "CRASH",
                      static_cast<unsigned long>(GetCurrentProcessId()),
                      static_cast<unsigned long>(GetCurrentThreadId()),
                      static_cast<unsigned>(g_Director->config.ServerID),
                      g_Director->multi_tenant ? 1 : 0,
                      g_Director->config.MapLoaded ? 1 : 0,
                      g_Director->config.ExitingCleanly ? 1 : 0,
                      phase);
        }
    } else {
        if (exc_code != 0) {
            _snprintf(summary, sizeof(summary) - 1,
                      "[crash_filter] %s (code=0x%08X, addr=0x%llX, pid=%lu, tid=%lu, thread=non-tenant, multi_tenant=%d, phase=%s)",
                      kind != nullptr ? kind : "CRASH",
                      exc_code,
                      exc_addr,
                      static_cast<unsigned long>(GetCurrentProcessId()),
                      static_cast<unsigned long>(GetCurrentThreadId()),
                      g_multi_tenant_mode.load() ? 1 : 0,
                      phase);
        } else {
            _snprintf(summary, sizeof(summary) - 1,
                      "[crash_filter] %s (pid=%lu, tid=%lu, thread=non-tenant, multi_tenant=%d, phase=%s)",
                      kind != nullptr ? kind : "CRASH",
                      static_cast<unsigned long>(GetCurrentProcessId()),
                      static_cast<unsigned long>(GetCurrentThreadId()),
                      g_multi_tenant_mode.load() ? 1 : 0,
                      phase);
        }
    }
    summary[sizeof(summary) - 1] = '\0';
    // Write to host.log and crash.log via heap-free Win32 WriteFile first,
    // before touching log_format() (which uses std::string/fopen).
    AppendTimestampedFileLine("host.log", summary, true);
    AppendTimestampedFileLine("crash.log", summary, true);
    if (g_Director != nullptr) {
        log_format("%s\n", summary);
    }
}

bool WriteMinidump(EXCEPTION_POINTERS* info) {
    char stem[MAX_PATH + 32] = {};
    #ifdef A2CLIENT
    std::strcpy(stem, "client_crash_");
    #else
    char prefix[MAX_PATH] = {};
    char tag[16] = {};
    GetLogDirPrefix(prefix, sizeof(prefix), tag, sizeof(tag));
    if (g_multi_tenant_mode.load()) {
        _snprintf(stem, sizeof(stem) - 1, "%srea2s_crash_", prefix);
    } else {
        _snprintf(stem, sizeof(stem) - 1, "%ssrvmgr%s_crash_", prefix, tag);
    }
    stem[sizeof(stem) - 1] = '\0';
    #endif

    char dmp_path[MAX_PATH] = {};
    uint32_t err = 0;
    minidump::Result res = minidump::WriteCrashMinidump(
        stem, info, dmp_path, sizeof(dmp_path), &err);
    if (res == minidump::Result::kOk) {
        CrashLog("[crash_filter] Wrote minidump: %s\n", dmp_path);
        return true;
    } else if (res == minidump::Result::kCreateFileFailed) {
        CrashLog("[crash_filter] Failed to create minidump file %s (err=%u)\n", dmp_path, err);
    } else {
        CrashLog("[crash_filter] MiniDumpWriteDump failed for %s (err=%u)\n", dmp_path, err);
    }
    return false;
}

void PrintStackTrace(uintptr_t frame_ptr) {
#ifdef _M_X64
    // On x64 Windows, frame pointers are not guaranteed; StackWalk64 provides the unwound trace.
    (void)frame_ptr;
#else
    char trace_buf[2048] = {};
    int pos = _snprintf(trace_buf, sizeof(trace_buf) - 1,
                        "0x%08Xh <= ", static_cast<unsigned int>(frame_ptr));

    if (frame_ptr != 0 && (frame_ptr & 3u) == 0 && !IsBadReadPtr(reinterpret_cast<const void*>(frame_ptr), sizeof(uintptr_t))) {
        uintptr_t stebp = *reinterpret_cast<const uintptr_t*>(frame_ptr);
        for (int depth = 0; depth < 64; ++depth) {
            if (stebp == 0 || (stebp & 3u) != 0 ||
                IsBadReadPtr(reinterpret_cast<const void*>(stebp), 2 * sizeof(uintptr_t))) {
                break;
            }
            uintptr_t ret_addr = *reinterpret_cast<const uintptr_t*>(stebp + sizeof(uintptr_t));
            if (pos > 0 && static_cast<size_t>(pos) < sizeof(trace_buf) - 32) {
                int n = _snprintf(trace_buf + pos, sizeof(trace_buf) - 1 - static_cast<size_t>(pos),
                                  "%08Xh <= ", static_cast<unsigned int>(ret_addr));
                if (n > 0) {
                    pos += n;
                }
            }
            uintptr_t next_ebp = *reinterpret_cast<const uintptr_t*>(stebp);
            if (next_ebp <= stebp) {
                break;
            }
            stebp = next_ebp;
        }
    }

    CrashLog("BEGIN STACK TRACE: %sEND STACK TRACE\n", trace_buf);
#endif
}

void LogCrashStackLine(const char* line, void* /*user_data*/) {
    CrashLog("%s\n", line);
    if (line[0] == ' ' && std::strstr(line, "(no symbol)") == nullptr) {
        netlog::logf("CRASH", "%s", line);
    }
}

void Traceback(const CONTEXT* orig_ctx) {
    minidump::WalkStackTrace(orig_ctx, &LogCrashStackLine);
}

__declspec(noinline) void EmergencySaveCurrentDirector() {
    if (g_Director == nullptr || g_Director->server == nullptr || g_Director->players == nullptr) {
        return;
    }

    for (auto it = g_Director->players->list.begin(); it != g_Director->players->list.end();) {
        Player* player = *it++;
        if (player == nullptr || player->is_ai != 0 || player->main_unit == nullptr) {
            continue;
        }
        g_Director->server->SaveCharacter(player->main_unit);
    }
}

__declspec(noinline) bool RunEmergencySaveAllCallbackSEH(const std::function<void()>* cb) {
    __try {
        (*cb)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

__declspec(noinline) bool RunEmergencySaveCurrentDirectorSEH() {
    __try {
        EmergencySaveCurrentDirector();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void EmergencySaveWithSEH() {
    std::function<void()> save_all_cb;
    {
        std::lock_guard<std::mutex> lock(g_emergency_save_mutex);
        save_all_cb = g_emergency_save_all_cb;
    }

    if (save_all_cb) {
        CrashLog("[crash_filter] Attempting emergency character save across all active tenants...\n");
        if (RunEmergencySaveAllCallbackSEH(&save_all_cb)) {
            CrashLog("[crash_filter] Multi-tenant emergency character save finished.\n");
        } else {
            CrashLog("[crash_filter] Multi-tenant emergency character save failed.\n");
        }
        return;
    }

    if (g_Director == nullptr) {
        CrashLog("[crash_filter] Non-tenant thread crash: no Director bound for emergency save.\n");
        return;
    }

    if (g_Director->config.MapLoaded) {
        CrashLog("Trying to save characters...\n");
        if (RunEmergencySaveCurrentDirectorSEH()) {
            CrashLog("upd_all(): Characters saved.\n");
        } else {
            CrashLog("upd_all() failed.\n");
        }
    } else {
        CrashLog("Exception was caught, but there is no map. Not saving characters.\n");
    }
}

void HandleFatalRuntimeError(const char* reason) {
    if (InterlockedCompareExchange(&g_in_crash_handler, 1, 0) != 0) {
        TerminateProcess(GetCurrentProcess(), 1);
        return;
    }

    __try {
        LogThreadContextHeader(reason != nullptr ? reason : "FATAL");
        CONTEXT ctx = {};
        RtlCaptureContext(&ctx);
        WriteMinidump(nullptr);
#ifdef _M_X64
        PrintStackTrace(static_cast<uintptr_t>(ctx.Rbp));
#else
        PrintStackTrace(static_cast<uintptr_t>(ctx.Ebp));
#endif
        Traceback(&ctx);
        if (g_IsServer != 0) {
            EmergencySaveWithSEH();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }

    TerminateProcess(GetCurrentProcess(), 1);
}

void OnTerminate() {
    std::string detail = "std::terminate";
    try {
        std::exception_ptr eptr = std::current_exception();
        if (eptr) {
            std::rethrow_exception(eptr);
        }
    } catch (const std::exception& ex) {
        detail += ": ";
        detail += ex.what();
    } catch (...) {
        detail += ": unknown C++ exception";
    }
    HandleFatalRuntimeError(detail.c_str());
}

void OnPureCall() {
    HandleFatalRuntimeError("CRT pure virtual function call (_purecall)");
}

void OnInvalidParameter(const wchar_t* /*expression*/,
                        const wchar_t* /*function*/,
                        const wchar_t* /*file*/,
                        unsigned int /*line*/,
                        uintptr_t /*reserved*/) {
    HandleFatalRuntimeError("CRT invalid parameter handler");
}

void OnAbortSignal(int /*sig*/) {
    HandleFatalRuntimeError("SIGABRT");
}

LONG WINAPI UnhandledCrashFilter(EXCEPTION_POINTERS* info) {
    __try {
        const bool multi_tenant = g_multi_tenant_mode.load() ||
                                  (g_Director != nullptr && g_Director->multi_tenant);
        if (!multi_tenant && g_Director != nullptr && g_Director->config.ExitingCleanly) {
            return EXCEPTION_EXECUTE_HANDLER;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }

    if (InterlockedCompareExchange(&g_in_crash_handler, 1, 0) != 0) {
        TerminateProcess(GetCurrentProcess(), 1);
        return EXCEPTION_EXECUTE_HANDLER;
    }

    bool dump_written = false;
    __try {
        LogThreadContextHeader("UNHANDLED SEH EXCEPTION", info);
        dump_written = WriteMinidump(info);

        if (info != nullptr && info->ContextRecord != nullptr && info->ExceptionRecord != nullptr) {
            char reg_buf[1024] = {};
            minidump::FormatExceptionRegisters(info, reg_buf, sizeof(reg_buf));
            if (reg_buf[0] != '\0') {
                CrashLog("%s\n", reg_buf);
            }
#ifdef _M_X64
            netlog::logf("CRASH", "code=%08X rip=%016llX addr=%016llX (dump written, see .dmp)",
                         static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode),
                         static_cast<unsigned long long>(info->ContextRecord->Rip),
                         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress)));

            PrintStackTrace(static_cast<uintptr_t>(info->ContextRecord->Rbp));
#else
            netlog::logf("CRASH", "code=%08X eip=%08X addr=%08X (dump written, see .dmp)",
                         static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode),
                         static_cast<unsigned int>(info->ContextRecord->Eip),
                         static_cast<unsigned int>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress)));

            PrintStackTrace(static_cast<uintptr_t>(info->ContextRecord->Ebp));
#endif
            Traceback(info->ContextRecord);
        }

        if (g_IsServer != 0) {
            EmergencySaveWithSEH();
        }
        // Use TerminateProcess rather than ExitProcess so static/DLL destructors
        // do not hang or fault on a corrupted heap after we already logged + dumped.
        TerminateProcess(GetCurrentProcess(), 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        AppendTimestampedFileLine("host.log",
                                  "[crash_filter] Secondary exception inside UnhandledCrashFilter",
                                  true);
        if (!dump_written) {
            // Let Windows Error Reporting record Event ID 1000 / LocalDump instead
            // of terminating silently with no dump.
            return EXCEPTION_CONTINUE_SEARCH;
        }
        TerminateProcess(GetCurrentProcess(), 1);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

// First-chance hook:
// 1. Capture fatal heap/stack exceptions (STATUS_HEAP_CORRUPTION,
//    STATUS_STACK_BUFFER_OVERRUN, STATUS_STACK_OVERFLOW) via zero-heap Win32
//    logging + minidump because Windows bypasses SetUnhandledExceptionFilter
//    for heap corruption / fast-fail.
// 2. Log the stack of C++ exceptions (0xE06D7363) at throw time, before any
//    handler unwinds the stack. Rate-limited and guarded so it can never
//    deadlock on dbghelp.
volatile LONG g_in_first_chance = 0;

LONG WINAPI FirstChanceHandler(EXCEPTION_POINTERS* info) {
    if (info == nullptr || info->ExceptionRecord == nullptr || info->ContextRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code == STATUS_HEAP_CORRUPTION ||
        code == STATUS_STACK_BUFFER_OVERRUN ||
        code == STATUS_STACK_OVERFLOW) {
        if (InterlockedCompareExchange(&g_in_crash_handler, 1, 0) == 0) {
            __try {
                LogThreadContextHeader("FATAL VEH EXCEPTION", info);
                WriteMinidump(info);
                char reg_buf[1024] = {};
                minidump::FormatExceptionRegisters(info, reg_buf, sizeof(reg_buf));
                if (reg_buf[0] != '\0') {
                    AppendTimestampedFileLine("crash.log", reg_buf, true);
                }
                Traceback(info->ContextRecord);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                AppendTimestampedFileLine("host.log",
                                          "[crash_filter] Secondary exception inside fatal FirstChanceHandler",
                                          true);
            }
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (code != 0xE06D7363) { // C++ EH
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (InterlockedCompareExchange(&g_in_first_chance, 1, 0) != 0) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    __try {
        CrashLog("[crash_filter] C++ exception at throw time (tid=%lu, phase=%s):\n",
                 static_cast<unsigned long>(GetCurrentThreadId()),
                 g_crash_phase != nullptr ? g_crash_phase : "(none)");
        netlog::logf("CRASH", "C++ exception at throw time:");
#ifdef _M_X64
        PrintStackTrace(static_cast<uintptr_t>(info->ContextRecord->Rbp));
#else
        PrintStackTrace(static_cast<uintptr_t>(info->ContextRecord->Ebp));
#endif
        Traceback(info->ContextRecord);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    InterlockedExchange(&g_in_first_chance, 0);
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void SetMultiTenantMode(bool enabled) {
    g_multi_tenant_mode.store(enabled);
    std::lock_guard<std::mutex> lock(g_log_dir_mutex);
    g_serv_dump_loc_ready.store(false);
    EnsureServDumpLocLocked();
}

void SetEmergencySaveAllCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lock(g_emergency_save_mutex);
    g_emergency_save_all_cb = std::move(cb);
}

void SetCrashPhase(const char* phase) {
    g_crash_phase = phase;
}

const char* GetCrashPhase() {
    return g_crash_phase;
}

void LogHostEvent(const char* format, ...) {
    if (format == nullptr) {
        return;
    }
    char buf[4096] = {};
    va_list va;
    va_start(va, format);
    std::vsnprintf(buf, sizeof(buf) - 1, format, va);
    buf[sizeof(buf) - 1] = '\0';
    va_end(va);

    const size_t len = std::strlen(buf);
    const bool has_nl = (len > 0 && buf[len - 1] == '\n');
    AppendTimestampedFileLine("host.log", buf, !has_nl);
}

void WriteDiagnostic(const char* reason) {
    CONTEXT ctx = {};
    RtlCaptureContext(&ctx);

    LogThreadContextHeader(reason != nullptr ? reason : "DIAGNOSTIC");
    netlog::logf("CRASH", "diagnostic: %s", reason != nullptr ? reason : "");

    WriteMinidump(nullptr);
    Traceback(&ctx);
}

void EnsureThreadStackGuarantee() {
    ULONG stack_size = 32 * 1024;
    SetThreadStackGuarantee(&stack_size);
}

void SetExceptionFilter() {
    EnsureThreadStackGuarantee();
#ifndef __SANITIZE_ADDRESS__
    SetUnhandledExceptionFilter(&UnhandledCrashFilter);
    if (InterlockedCompareExchange(&g_filter_installed, 1, 0) == 0) {
        AddVectoredExceptionHandler(1, &FirstChanceHandler);
        std::set_terminate(&OnTerminate);
        _set_purecall_handler(&OnPureCall);
        _set_invalid_parameter_handler(&OnInvalidParameter);
        std::signal(SIGABRT, &OnAbortSignal);
    }
#endif
}

} // namespace tangar_crash

#else

#include <unistd.h>

namespace tangar_crash {

namespace {

std::atomic<bool> g_multi_tenant_mode{false};
std::atomic<bool> g_filter_installed{false};
std::mutex g_emergency_save_mutex;
std::function<void()> g_emergency_save_all_cb;
thread_local const char* g_crash_phase = nullptr;

void AppendPosixLogLine(const char* filename, const char* text) {
    if (filename == nullptr || text == nullptr) {
        return;
    }
    const std::string exe_dir = FsGetExeDirectory();
    const std::string log_path = exe_dir.empty()
        ? (std::string("logs/") + filename)
        : FsJoinPath(FsJoinPath(exe_dir, "logs"), filename);
    FsCreateParentDirectories(log_path);

    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t now_t = std::chrono::system_clock::to_time_t(now);
    struct tm local_tm {};
    localtime_r(&now_t, &local_tm);

    FILE* fp = fopen(log_path.c_str(), "a");
    if (fp != nullptr) {
        const size_t len = std::strlen(text);
        const bool has_nl = (len > 0 && text[len - 1] == '\n');
        fprintf(fp, "[%d.%.2d.%.4d %d:%.2d:%.2d.%.3d] [pid=%lu] %s%s",
                local_tm.tm_mday, local_tm.tm_mon + 1, local_tm.tm_year + 1900,
                local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec,
                static_cast<int>(ms.count()),
                static_cast<unsigned long>(getpid()),
                text,
                has_nl ? "" : "\n");
        fclose(fp);
    }
}

void OnPosixTerminate() {
    std::string detail = "std::terminate";
    try {
        std::exception_ptr eptr = std::current_exception();
        if (eptr) {
            std::rethrow_exception(eptr);
        }
    } catch (const std::exception& ex) {
        detail += ": ";
        detail += ex.what();
    } catch (...) {
        detail += ": unknown C++ exception";
    }
    AppendPosixLogLine("crash.log", detail.c_str());
    _exit(1);
}

void OnPosixAbort(int /*sig*/) {
    AppendPosixLogLine("crash.log", "SIGABRT");
    _exit(1);
}

} // namespace

void SetMultiTenantMode(bool enabled) {
    g_multi_tenant_mode.store(enabled);
}

void SetEmergencySaveAllCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lock(g_emergency_save_mutex);
    g_emergency_save_all_cb = std::move(cb);
}

void SetCrashPhase(const char* phase) {
    g_crash_phase = phase;
}

const char* GetCrashPhase() {
    return g_crash_phase;
}

void LogHostEvent(const char* format, ...) {
    if (format == nullptr) {
        return;
    }
    char buf[4096] = {};
    va_list va;
    va_start(va, format);
    std::vsnprintf(buf, sizeof(buf) - 1, format, va);
    buf[sizeof(buf) - 1] = '\0';
    va_end(va);
    AppendPosixLogLine("host.log", buf);
}

void WriteDiagnostic(const char* reason) {
    AppendPosixLogLine("crash.log", reason != nullptr ? reason : "DIAGNOSTIC");
}

void EnsureThreadStackGuarantee() {
}

void SetExceptionFilter() {
    bool expected = false;
    if (g_filter_installed.compare_exchange_strong(expected, true)) {
        std::set_terminate(&OnPosixTerminate);
        std::signal(SIGABRT, &OnPosixAbort);
    }
}

} // namespace tangar_crash

#endif // _WIN32
