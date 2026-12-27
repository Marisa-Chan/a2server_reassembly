#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#ifdef _WIN32
#include <conio.h>
#include <winsock2.h>
#include <windows.h>
#include <corecrt_memory.h>
#include <dbghelp.h> // must be included after windows.h
#endif

#include "cli.h"
#include "core/minidump.h"
#include "director.h"

int       a2_argc;
const char** a2_argv;
uint8_t a2_mbctype[257];
void* a2_pioinfo[64];
FILE* a2_stdout;
FILE* a2_stderr;

#ifdef _WIN32

// Retail binaries are /SUBSYSTEM:WINDOWS: no terminal window next to the
// game/server window. Terminal output still works in three cases:
//   - launched from a console (cmd/PowerShell): we attach the parent console
//   - stdout/stderr redirected (> file, pipe): handles stay valid, untouched
//   - "-console" on the command line: force a console window (debugging)
static void RedirectStdioToConsole() {
    // CONERR$ is not a device name; console stderr shares CONOUT$.
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    freopen_s(&f, "CONIN$", "r", stdin);
}

static void InitGuiConsole() {
    bool want_console = g_Cli.console;
#ifndef A2CLIENT
    if (g_Cli.web_ui && !g_Cli.window && !g_Cli.headless) {
        want_console = true;
    }
#endif
    if (want_console) {
        if (GetConsoleWindow() == nullptr && !AttachConsole(ATTACH_PARENT_PROCESS)) {
            AllocConsole();
        }
        if (GetConsoleWindow() != nullptr) {
            RedirectStdioToConsole();
        }
        return;
    }

    // Launched from a console without redirection: keep printf flowing to
    // the launching terminal. Explorer/double-click launches fail here
    // silently and stay console-free.
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            RedirectStdioToConsole();
        }
    }
}

// With the WINDOWS subsystem there is usually no console at crash time;
// pop one so the printf trace and the "press any key" wait still work.
static void EnsureCrashConsole() {
    if (GetConsoleWindow() != nullptr) {
        return;
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        AllocConsole();
    }
    RedirectStdioToConsole();
}

static void PrintStackLine(const char* line, void* /*user_data*/) {
    printf("%s\n", line);
}

void Traceback(EXCEPTION_POINTERS *info) {
    if (info == nullptr) {
        return;
    }

    char reg_buf[1024] = {};
    minidump::FormatExceptionRegisters(info, reg_buf, sizeof(reg_buf));
    if (reg_buf[0] != '\0') {
        printf("%s\n", reg_buf);
    }

    minidump::WalkStackTrace(info->ContextRecord, &PrintStackLine);
}

uint32_t ExceptionHandler(EXCEPTION_POINTERS *info) {
    __try {
        EnsureCrashConsole();
        Traceback(info);

        printf("Press any key to exit...\n");
        fflush(stdout);
        _getch();

        fflush(stdout);
        fflush(stderr);
        ExitProcess(1);
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { /* empty */ }

    return EXCEPTION_EXECUTE_HANDLER;
}

#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/common_interface_defs.h>
// GUI binaries (/SUBSYSTEM:WINDOWS) have no attached stderr when launched from
// Explorer, so default ASan to writing reports to a2_asan.log.<pid> in the
// working directory unless ASAN_OPTIONS explicitly sets log_path=.
static void InitAsanDefaultLogPath() {
    const char* env = getenv("ASAN_OPTIONS");
    if (env != nullptr && strstr(env, "log_path=") != nullptr) {
        return;
    }
    __sanitizer_set_report_path("a2_asan.log");
}

#pragma warning(push)
#pragma warning(disable : 4074)
#pragma init_seg(compiler)
struct AsanLogPathInit {
    AsanLogPathInit() {
        InitAsanDefaultLogPath();
    }
};
static AsanLogPathInit s_asan_log_path_init;
#pragma warning(pop)
#endif

void SetExceptionFilter() {
#ifndef __SANITIZE_ADDRESS__
    SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER)&ExceptionHandler);
#endif
}

int GameAppWinMain(HINSTANCE hInstance, int nCmdShow);

int APIENTRY WinMain(HINSTANCE hInst, HINSTANCE /*hInstPrev*/, PSTR /*cmdline*/, int cmdshow) {
    InitPrimaryDirector();
    memset(a2_pioinfo, 0, sizeof(a2_pioinfo));
    memset(a2_mbctype, 0, sizeof(a2_mbctype));
    a2_stdout = stdout;
    a2_stderr = stderr;
    a2_argc = __argc;
    a2_argv = (const char**)__argv;

    InitCli(__argc, (const char* const*)__argv);
    InitGuiConsole();
    if (g_Cli.help) {
        PrintCliUsage(stdout);
        fflush(stdout);
        return 0;
    }
    PrintCliWarnings(stderr);
    fflush(stderr);
    SetExceptionFilter();

    return GameAppWinMain(hInst, cmdshow);
}

#else

int GameAppMain();

int main(int argc, char* argv[]) {
    InitPrimaryDirector();
    memset(a2_pioinfo, 0, sizeof(a2_pioinfo));
    memset(a2_mbctype, 0, sizeof(a2_mbctype));
    a2_stdout = stdout;
    a2_stderr = stderr;
    a2_argc = argc;
    a2_argv = const_cast<const char**>(argv);

    InitCli(argc, const_cast<const char* const*>(argv));
    if (g_Cli.help) {
        PrintCliUsage(stdout);
        fflush(stdout);
        return 0;
    }
    PrintCliWarnings(stderr);

    return GameAppMain();
}

#endif // _WIN32
