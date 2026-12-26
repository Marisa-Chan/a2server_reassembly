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

void Traceback(EXCEPTION_POINTERS *info) {
    CONTEXT* ctx = info->ContextRecord;

    HANDLE hProcess = GetCurrentProcess();
    HANDLE hThread = GetCurrentThread();

    STACKFRAME64 frame = {};
#ifdef _M_X64
    frame.AddrPC.Offset = ctx->Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = ctx->Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = ctx->Rsp;
    frame.AddrStack.Mode = AddrModeFlat;

    uint32_t machineType = IMAGE_FILE_MACHINE_AMD64;
#else
    frame.AddrPC.Offset = ctx->Eip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = ctx->Ebp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = ctx->Esp;
    frame.AddrStack.Mode = AddrModeFlat;

    uint32_t machineType = IMAGE_FILE_MACHINE_I386;
#endif

    if (!SymInitialize(hProcess, NULL, TRUE)) {
        printf("[crash_filter] Failed to initialize symbol table\n");
    }

#ifdef _M_X64
    printf("EXCEPTION DUMP:\nrax=%016llXh,rbx=%016llXh,rcx=%016llXh,rdx=%016llXh,\n"
           "rsp=%016llXh,rbp=%016llXh,rsi=%016llXh,rdi=%016llXh,\n"
           "r8=%016llXh,r9=%016llXh,r10=%016llXh,r11=%016llXh,\n"
           "r12=%016llXh,r13=%016llXh,r14=%016llXh,r15=%016llXh;\n"
           "rip=%016llXh;\naddr=%p,code=%08lXh,flags=%08lXh\n",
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
           info->ExceptionRecord->ExceptionAddress,
           static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode),
           static_cast<unsigned long>(info->ExceptionRecord->ExceptionFlags));
#else
    printf("EXCEPTION DUMP:\neax=%08Xh,ebx=%08Xh,ecx=%08Xh,edx=%08Xh,\nesp=%08Xh,ebp=%08Xh,esi=%08Xh,edi=%08Xh;\neip=%08Xh;\naddr=%p,code=%08lXh,flags=%08lXh\n",
            static_cast<unsigned int>(ctx->Eax),
            static_cast<unsigned int>(ctx->Ebx),
            static_cast<unsigned int>(ctx->Ecx),
            static_cast<unsigned int>(ctx->Edx),
            static_cast<unsigned int>(ctx->Esp),
            static_cast<unsigned int>(ctx->Ebp),
            static_cast<unsigned int>(ctx->Esi),
            static_cast<unsigned int>(ctx->Edi),
            static_cast<unsigned int>(ctx->Eip),
            info->ExceptionRecord->ExceptionAddress,
            static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode),
            static_cast<unsigned long>(info->ExceptionRecord->ExceptionFlags));
#endif

    printf("=== Stack Trace Start ===\n");

    for (int i = 0; i < 64; ++i) {
        if (!StackWalk64(machineType, hProcess, hThread, &frame, ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
            break;
        }

        uint64_t addr = frame.AddrPC.Offset;
        if (i && addr == 0) {
            break;
        }

        uint8_t symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME] = {};
        SYMBOL_INFO* symbol = (SYMBOL_INFO*)symbolBuffer;
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = MAX_SYM_NAME;

        DWORD64 displacement = 0;

        if (SymFromAddr(hProcess, addr, &displacement, symbol)) {
            printf("  [0x%08llx] %s + 0x%llx\n", addr, symbol->Name, displacement);
        } else {
            printf("  [0x%08llx] (no symbol)\n", addr);
        }
    }

    SymCleanup(hProcess);
    printf("=== Stack Trace End ===\n");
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
