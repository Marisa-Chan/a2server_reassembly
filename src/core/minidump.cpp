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

} // namespace minidump

#endif // _WIN32
