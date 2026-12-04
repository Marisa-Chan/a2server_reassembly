#include "editor/editor_crash.h"

#ifdef A2EDITOR_PATCH

#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstring>

namespace {

volatile LONG g_in_editor_crash = 0;

void WriteEditorMinidump(EXCEPTION_POINTERS* info) {
    SYSTEMTIME tm = {};
    ::GetLocalTime(&tm);

    char dmp_path[MAX_PATH] = {};
    ::_snprintf(dmp_path, sizeof(dmp_path) - 1,
                "editor_crash_%04u%02u%02u_%02u%02u%02u.dmp",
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
                        "editor_crash_%04u%02u%02u_%02u%02u%02u_%02u.dmp",
                        static_cast<unsigned>(tm.wYear),
                        static_cast<unsigned>(tm.wMonth),
                        static_cast<unsigned>(tm.wDay),
                        static_cast<unsigned>(tm.wHour),
                        static_cast<unsigned>(tm.wMinute),
                        static_cast<unsigned>(tm.wSecond),
                        seq);
            hFile = ::CreateFileA(dmp_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
    }
    if (hFile == INVALID_HANDLE_VALUE) {
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION exc = {};
    exc.ThreadId = ::GetCurrentThreadId();
    exc.ExceptionPointers = info;
    exc.ClientPointers = FALSE;

    MINIDUMP_TYPE flags = static_cast<MINIDUMP_TYPE>(
        MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithThreadInfo);

    ::MiniDumpWriteDump(::GetCurrentProcess(), ::GetCurrentProcessId(), hFile, flags,
                        info != nullptr ? &exc : nullptr, nullptr, nullptr);
    ::CloseHandle(hFile);
}

LONG WINAPI EditorUnhandledExceptionFilter(EXCEPTION_POINTERS* info) {
    if (::InterlockedExchange(&g_in_editor_crash, 1) == 0) {
        WriteEditorMinidump(info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void InstallEditorCrashFilter() {
    ::SetUnhandledExceptionFilter(&EditorUnhandledExceptionFilter);
}

#endif
