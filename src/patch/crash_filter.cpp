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

    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t now_t = std::chrono::system_clock::to_time_t(now);
    struct tm local_tm {};
    localtime_s(&local_tm, &now_t);

    FILE* fp = fopen(full_path, "a");
    if (fp != nullptr) {
        fprintf(fp, "[%d.%.2d.%.4d %d:%.2d:%.2d.%.3d] [pid=%lu tid=%lu] %s%s",
                local_tm.tm_mday, local_tm.tm_mon + 1, local_tm.tm_year + 1900,
                local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec,
                static_cast<int>(ms.count()),
                static_cast<unsigned long>(GetCurrentProcessId()),
                static_cast<unsigned long>(GetCurrentThreadId()),
                text,
                add_newline ? "\n" : "");
        fclose(fp);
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

void LogThreadContextHeader(const char* kind) {
    const char* phase = g_crash_phase != nullptr ? g_crash_phase : "(none)";
    char summary[512] = {};
    if (g_Director != nullptr) {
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
    } else {
        _snprintf(summary, sizeof(summary) - 1,
                  "[crash_filter] %s (pid=%lu, tid=%lu, thread=non-tenant, multi_tenant=%d, phase=%s)",
                  kind != nullptr ? kind : "CRASH",
                  static_cast<unsigned long>(GetCurrentProcessId()),
                  static_cast<unsigned long>(GetCurrentThreadId()),
                  g_multi_tenant_mode.load() ? 1 : 0,
                  phase);
    }
    summary[sizeof(summary) - 1] = '\0';
    AppendTimestampedFileLine("host.log", summary, true);
    CrashLog("%s\n", summary);
}

void WriteMinidump(EXCEPTION_POINTERS* info) {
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
    const uint32_t dump_type = static_cast<uint32_t>(MiniDumpNormal | MiniDumpWithThreadInfo);
    minidump::Result res = minidump::WriteTimestampedMinidump(
        stem, info, dump_type, dmp_path, sizeof(dmp_path), &err);
    if (res == minidump::Result::kOk) {
        CrashLog("[crash_filter] Wrote minidump: %s\n", dmp_path);
    } else if (res == minidump::Result::kCreateFileFailed) {
        CrashLog("[crash_filter] Failed to create minidump file %s (err=%u)\n", dmp_path, err);
    } else {
        CrashLog("[crash_filter] MiniDumpWriteDump failed for %s (err=%u)\n", dmp_path, err);
    }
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

void Traceback(const CONTEXT* orig_ctx) {
    if (orig_ctx == nullptr) {
        return;
    }

    CONTEXT ctx = *orig_ctx;
    HANDLE hProcess = GetCurrentProcess();
    HANDLE hThread = GetCurrentThread();

    STACKFRAME64 frame = {};
#ifdef _M_X64
    frame.AddrPC.Offset = ctx.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = ctx.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = ctx.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
    const DWORD machine_type = IMAGE_FILE_MACHINE_AMD64;
#else
    frame.AddrPC.Offset = ctx.Eip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = ctx.Ebp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = ctx.Esp;
    frame.AddrStack.Mode = AddrModeFlat;
    const DWORD machine_type = IMAGE_FILE_MACHINE_I386;
#endif

    if (!SymInitialize(hProcess, nullptr, TRUE)) {
        CrashLog("[crash_filter] Failed to initialize symbol table\n");
    }

    CrashLog("=== Stack Trace Start ===\n");

    for (int i = 0; i < 64; ++i) {
        if (!StackWalk64(machine_type, hProcess, hThread, &frame, &ctx,
                         nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) {
            break;
        }

        DWORD64 addr = frame.AddrPC.Offset;
        if (i > 0 && addr == 0) {
            break;
        }

        uint8_t symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME] = {};
        SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(symbolBuffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = MAX_SYM_NAME;

        DWORD64 displacement = 0;
        if (SymFromAddr(hProcess, addr, &displacement, symbol)) {
            CrashLog("  [0x%08llx] %s + 0x%llx\n",
                     static_cast<unsigned long long>(addr),
                     symbol->Name,
                     static_cast<unsigned long long>(displacement));
            netlog::logf("CRASH", "  [0x%08llx] %s + 0x%llx",
                         static_cast<unsigned long long>(addr), symbol->Name,
                         static_cast<unsigned long long>(displacement));
        } else {
            CrashLog("  [0x%08llx] (no symbol)\n",
                     static_cast<unsigned long long>(addr));
        }
    }

    SymCleanup(hProcess);
    CrashLog("=== Stack Trace End ===\n");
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

    __try {
        LogThreadContextHeader("UNHANDLED SEH EXCEPTION");
        WriteMinidump(info);

        if (info != nullptr && info->ContextRecord != nullptr && info->ExceptionRecord != nullptr) {
#ifdef _M_X64
            CrashLog("EXCEPTION DUMP:\nrax=%016llXh,rbx=%016llXh,rcx=%016llXh,rdx=%016llXh,\n"
                     "rsp=%016llXh,rbp=%016llXh,rsi=%016llXh,rdi=%016llXh,\n"
                     "r8=%016llXh,r9=%016llXh,r10=%016llXh,r11=%016llXh,\n"
                     "r12=%016llXh,r13=%016llXh,r14=%016llXh,r15=%016llXh;\n"
                     "rip=%016llXh;\naddr=%016llXh,code=%08Xh,flags=%08Xh\n",
                     static_cast<unsigned long long>(info->ContextRecord->Rax),
                     static_cast<unsigned long long>(info->ContextRecord->Rbx),
                     static_cast<unsigned long long>(info->ContextRecord->Rcx),
                     static_cast<unsigned long long>(info->ContextRecord->Rdx),
                     static_cast<unsigned long long>(info->ContextRecord->Rsp),
                     static_cast<unsigned long long>(info->ContextRecord->Rbp),
                     static_cast<unsigned long long>(info->ContextRecord->Rsi),
                     static_cast<unsigned long long>(info->ContextRecord->Rdi),
                     static_cast<unsigned long long>(info->ContextRecord->R8),
                     static_cast<unsigned long long>(info->ContextRecord->R9),
                     static_cast<unsigned long long>(info->ContextRecord->R10),
                     static_cast<unsigned long long>(info->ContextRecord->R11),
                     static_cast<unsigned long long>(info->ContextRecord->R12),
                     static_cast<unsigned long long>(info->ContextRecord->R13),
                     static_cast<unsigned long long>(info->ContextRecord->R14),
                     static_cast<unsigned long long>(info->ContextRecord->R15),
                     static_cast<unsigned long long>(info->ContextRecord->Rip),
                     static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress)),
                     static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode),
                     static_cast<unsigned int>(info->ExceptionRecord->ExceptionFlags));
            netlog::logf("CRASH", "code=%08X rip=%016llX addr=%016llX (dump written, see .dmp)",
                         static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode),
                         static_cast<unsigned long long>(info->ContextRecord->Rip),
                         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress)));

            PrintStackTrace(static_cast<uintptr_t>(info->ContextRecord->Rbp));
#else
            CrashLog("EXCEPTION DUMP:\neax=%08Xh,ebx=%08Xh,ecx=%08Xh,edx=%08Xh,\n"
                     "esp=%08Xh,ebp=%08Xh,esi=%08Xh,edi=%08Xh;\neip=%08Xh;\n"
                     "addr=%08Xh,code=%08Xh,flags=%08Xh\n",
                     static_cast<unsigned int>(info->ContextRecord->Eax),
                     static_cast<unsigned int>(info->ContextRecord->Ebx),
                     static_cast<unsigned int>(info->ContextRecord->Ecx),
                     static_cast<unsigned int>(info->ContextRecord->Edx),
                     static_cast<unsigned int>(info->ContextRecord->Esp),
                     static_cast<unsigned int>(info->ContextRecord->Ebp),
                     static_cast<unsigned int>(info->ContextRecord->Esi),
                     static_cast<unsigned int>(info->ContextRecord->Edi),
                     static_cast<unsigned int>(info->ContextRecord->Eip),
                     static_cast<unsigned int>(reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress)),
                     static_cast<unsigned int>(info->ExceptionRecord->ExceptionCode),
                     static_cast<unsigned int>(info->ExceptionRecord->ExceptionFlags));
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
        ExitProcess(1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TerminateProcess(GetCurrentProcess(), 1);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

// First-chance hook: log the stack of C++ exceptions (0xE06D7363) at throw
// time, before any handler unwinds the stack. This is what makes throw sites
// of MFC "improper argument" boxes visible. Rate-limited and guarded so it
// can never deadlock on dbghelp.
volatile LONG g_in_first_chance = 0;

LONG WINAPI FirstChanceHandler(EXCEPTION_POINTERS* info) {
    if (info == nullptr || info->ExceptionRecord == nullptr || info->ContextRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (info->ExceptionRecord->ExceptionCode != 0xE06D7363) { // C++ EH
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

void SetExceptionFilter() {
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

void SetExceptionFilter() {
    bool expected = false;
    if (g_filter_installed.compare_exchange_strong(expected, true)) {
        std::set_terminate(&OnPosixTerminate);
        std::signal(SIGABRT, &OnPosixAbort);
    }
}

} // namespace tangar_crash

#endif // _WIN32
