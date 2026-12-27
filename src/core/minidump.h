#pragma once

#ifdef _WIN32

#include <cstddef>
#include <cstdint>
#include <windows.h>

namespace minidump {

enum class Result : uint32_t {
    kOk = 0,
    kCreateFileFailed = 1,
    kWriteDumpFailed = 2,
};

// Creates `<stem>YYYYMMDD_HHMMSS[_NN].dmp` and writes a minidump via MiniDumpWriteDump.
// `dump_type` is a MINIDUMP_TYPE bitmask. `out_path` (optional) receives the chosen path;
// `out_err` (optional) receives GetLastError() on failure.
Result WriteTimestampedMinidump(const char* stem,
                                EXCEPTION_POINTERS* info,
                                uint32_t dump_type,
                                char* out_path = nullptr,
                                size_t out_path_cap = 0,
                                uint32_t* out_err = nullptr);

// Convenience wrapper using MiniDumpNormal | MiniDumpWithThreadInfo.
Result WriteCrashMinidump(const char* stem,
                          EXCEPTION_POINTERS* info,
                          char* out_path = nullptr,
                          size_t out_path_cap = 0,
                          uint32_t* out_err = nullptr);

using LogLineFn = void (*)(const char* line, void* user_data);

// Format x86/x64 CPU registers and exception metadata into `out` (null-terminated).
void FormatExceptionRegisters(const EXCEPTION_POINTERS* info, char* out, size_t cap);

// Walk up to 64 stack frames using StackWalk64 + dbghelp symbols, invoking `log_line`
// once per line (without trailing newline). Safe on both x86 and x64.
void WalkStackTrace(const CONTEXT* orig_ctx, LogLineFn log_line, void* user_data = nullptr);

} // namespace minidump

#endif // _WIN32
