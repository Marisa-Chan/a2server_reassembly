#include "core/minidump.h"

#ifdef _WIN32

#include <dbghelp.h>
#include <cstdio>
#include <cstring>

namespace minidump {

Result WriteTimestampedMinidump(const char* stem,
                                EXCEPTION_POINTERS* info,
                                uint32_t dump_type,
                                char* out_path,
                                size_t out_path_cap,
                                uint32_t* out_err) {
    SYSTEMTIME tm = {};
    ::GetLocalTime(&tm);

    char dmp_path[MAX_PATH] = {};
    ::_snprintf(dmp_path, sizeof(dmp_path) - 1,
                "%s%04u%02u%02u_%02u%02u%02u.dmp",
                stem != nullptr ? stem : "crash_",
                static_cast<unsigned>(tm.wYear),
                static_cast<unsigned>(tm.wMonth),
                static_cast<unsigned>(tm.wDay),
                static_cast<unsigned>(tm.wHour),
                static_cast<unsigned>(tm.wMinute),
                static_cast<unsigned>(tm.wSecond));

    HANDLE hFile = ::CreateFileA(dmp_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                 CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE && ::GetLastError() == ERROR_FILE_EXISTS) {
        for (unsigned seq = 1; seq < 100 && hFile == INVALID_HANDLE_VALUE; ++seq) {
            ::_snprintf(dmp_path, sizeof(dmp_path) - 1,
                        "%s%04u%02u%02u_%02u%02u%02u_%02u.dmp",
                        stem != nullptr ? stem : "crash_",
                        static_cast<unsigned>(tm.wYear),
                        static_cast<unsigned>(tm.wMonth),
                        static_cast<unsigned>(tm.wDay),
                        static_cast<unsigned>(tm.wHour),
                        static_cast<unsigned>(tm.wMinute),
                        static_cast<unsigned>(tm.wSecond),
                        seq);
            hFile = ::CreateFileA(dmp_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hFile == INVALID_HANDLE_VALUE && ::GetLastError() != ERROR_FILE_EXISTS) {
                break;
            }
        }
    }

    if (out_path != nullptr && out_path_cap > 0) {
        std::strncpy(out_path, dmp_path, out_path_cap - 1);
        out_path[out_path_cap - 1] = '\0';
    }

    if (hFile == INVALID_HANDLE_VALUE) {
        if (out_err != nullptr) {
            *out_err = static_cast<uint32_t>(::GetLastError());
        }
        return Result::kCreateFileFailed;
    }

    MINIDUMP_EXCEPTION_INFORMATION mdei = {};
    mdei.ThreadId = ::GetCurrentThreadId();
    mdei.ExceptionPointers = info;
    mdei.ClientPointers = FALSE;

    BOOL ok = ::MiniDumpWriteDump(::GetCurrentProcess(),
                                  ::GetCurrentProcessId(),
                                  hFile,
                                  static_cast<MINIDUMP_TYPE>(dump_type),
                                  info != nullptr ? &mdei : nullptr,
                                  nullptr,
                                  nullptr);
    uint32_t err = ok ? 0u : static_cast<uint32_t>(::GetLastError());
    ::CloseHandle(hFile);

    if (out_err != nullptr) {
        *out_err = err;
    }
    return ok ? Result::kOk : Result::kWriteDumpFailed;
}

Result WriteCrashMinidump(const char* stem,
                          EXCEPTION_POINTERS* info,
                          char* out_path,
                          size_t out_path_cap,
                          uint32_t* out_err) {
    const uint32_t dump_type = static_cast<uint32_t>(MiniDumpNormal | MiniDumpWithThreadInfo);
    return WriteTimestampedMinidump(stem, info, dump_type, out_path, out_path_cap, out_err);
}

void FormatExceptionRegisters(const EXCEPTION_POINTERS* info, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return;
    }
    out[0] = '\0';
    if (info == nullptr || info->ContextRecord == nullptr || info->ExceptionRecord == nullptr) {
        return;
    }

    const CONTEXT* ctx = info->ContextRecord;
    const EXCEPTION_RECORD* rec = info->ExceptionRecord;
#ifdef _M_X64
    ::_snprintf(out, cap - 1,
                "EXCEPTION DUMP:\nrax=%016llXh,rbx=%016llXh,rcx=%016llXh,rdx=%016llXh,\n"
                "rsp=%016llXh,rbp=%016llXh,rsi=%016llXh,rdi=%016llXh,\n"
                "r8=%016llXh,r9=%016llXh,r10=%016llXh,r11=%016llXh,\n"
                "r12=%016llXh,r13=%016llXh,r14=%016llXh,r15=%016llXh;\n"
                "rip=%016llXh;\naddr=%016llXh,code=%08Xh,flags=%08Xh",
                static_cast<unsigned long long>(ctx->Rax),
                static_cast<unsigned long long>(ctx->Rbx),
                static_cast<unsigned long long>(ctx->Rcx),
                static_cast<unsigned long long>(ctx->Rdx),
                static_cast<unsigned long long>(ctx->Rsp),
                static_cast<unsigned long long>(ctx->Rbp),
                static_cast<unsigned long long>(ctx->Rsi),
                static_cast<unsigned long long>(ctx->Rdi),
                static_cast<unsigned long long>(ctx->R8),
                static_cast<unsigned long long>(ctx->R9),
                static_cast<unsigned long long>(ctx->R10),
                static_cast<unsigned long long>(ctx->R11),
                static_cast<unsigned long long>(ctx->R12),
                static_cast<unsigned long long>(ctx->R13),
                static_cast<unsigned long long>(ctx->R14),
                static_cast<unsigned long long>(ctx->R15),
                static_cast<unsigned long long>(ctx->Rip),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(rec->ExceptionAddress)),
                static_cast<unsigned int>(rec->ExceptionCode),
                static_cast<unsigned int>(rec->ExceptionFlags));
#else
    ::_snprintf(out, cap - 1,
                "EXCEPTION DUMP:\neax=%08Xh,ebx=%08Xh,ecx=%08Xh,edx=%08Xh,\n"
                "esp=%08Xh,ebp=%08Xh,esi=%08Xh,edi=%08Xh;\neip=%08Xh;\n"
                "addr=%08Xh,code=%08Xh,flags=%08Xh",
                static_cast<unsigned int>(ctx->Eax),
                static_cast<unsigned int>(ctx->Ebx),
                static_cast<unsigned int>(ctx->Ecx),
                static_cast<unsigned int>(ctx->Edx),
                static_cast<unsigned int>(ctx->Esp),
                static_cast<unsigned int>(ctx->Ebp),
                static_cast<unsigned int>(ctx->Esi),
                static_cast<unsigned int>(ctx->Edi),
                static_cast<unsigned int>(ctx->Eip),
                static_cast<unsigned int>(reinterpret_cast<uintptr_t>(rec->ExceptionAddress)),
                static_cast<unsigned int>(rec->ExceptionCode),
                static_cast<unsigned int>(rec->ExceptionFlags));
#endif
    out[cap - 1] = '\0';
}

void WalkStackTrace(const CONTEXT* orig_ctx, LogLineFn log_line, void* user_data) {
    if (orig_ctx == nullptr || log_line == nullptr) {
        return;
    }

    CONTEXT ctx = *orig_ctx;
    HANDLE hProcess = ::GetCurrentProcess();
    HANDLE hThread = ::GetCurrentThread();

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

    if (!::SymInitialize(hProcess, nullptr, TRUE)) {
        log_line("[crash_filter] Failed to initialize symbol table", user_data);
    }

    log_line("=== Stack Trace Start ===", user_data);

    for (int i = 0; i < 64; ++i) {
        if (!::StackWalk64(machine_type, hProcess, hThread, &frame, &ctx,
                           nullptr, ::SymFunctionTableAccess64, ::SymGetModuleBase64, nullptr)) {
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

        char line_buf[512] = {};
        DWORD64 displacement = 0;
        if (::SymFromAddr(hProcess, addr, &displacement, symbol)) {
            ::_snprintf(line_buf, sizeof(line_buf) - 1,
                        "  [0x%08llx] %s + 0x%llx",
                        static_cast<unsigned long long>(addr),
                        symbol->Name,
                        static_cast<unsigned long long>(displacement));
        } else {
            ::_snprintf(line_buf, sizeof(line_buf) - 1,
                        "  [0x%08llx] (no symbol)",
                        static_cast<unsigned long long>(addr));
        }
        line_buf[sizeof(line_buf) - 1] = '\0';
        log_line(line_buf, user_data);
    }

    ::SymCleanup(hProcess);
    log_line("=== Stack Trace End ===", user_data);
}

} // namespace minidump

#endif // _WIN32
