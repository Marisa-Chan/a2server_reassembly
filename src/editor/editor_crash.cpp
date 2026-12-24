#include "editor/editor_crash.h"

#include "core/minidump.h"

#include <windows.h>
#include <dbghelp.h>

namespace {

volatile LONG g_in_editor_crash = 0;

LONG WINAPI EditorUnhandledExceptionFilter(EXCEPTION_POINTERS* info) {
    if (::InterlockedExchange(&g_in_editor_crash, 1) == 0) {
        const uint32_t flags = static_cast<uint32_t>(
            MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithThreadInfo);
        minidump::WriteTimestampedMinidump("editor_crash_", info, flags);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void InstallEditorCrashFilter() {
#ifndef __SANITIZE_ADDRESS__
    ::SetUnhandledExceptionFilter(&EditorUnhandledExceptionFilter);
#endif
}
