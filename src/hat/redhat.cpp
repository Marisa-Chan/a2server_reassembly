#include <fstream>

#include "config.h"
#include "socket.h"
#include "sql.h"
#include "utils.h"
#include "listener.h"
#include "status.h"
#include "login.h"
#include "circle.h"
#include "thresholds.h"
#include "relic.h"
#include "patch/build_version.h"
#include "core/fs_util.h"
#include "core/minidump.h"
#include "core/time_util.h"
#include <csignal>
#include <cstring>
#include <exception>
#ifdef _WIN32
#include <cstdlib>
#include <windows.h>
#endif

void H_Quit()
{
    Printf(LOG_Info, "[HC] Hat is shutting down.\n");
    Net_Quit();
    SQL_Close();
}

void LGN_DBConvert(std::string directory);

#ifdef _WIN32
namespace {

volatile LONG g_hat_in_crash = 0;
char g_hat_dump_stem[MAX_PATH] = "redhat_crash_";

void InitHatDumpStem() {
    std::string exe_dir = FsGetExeDirectory();
    if (exe_dir.empty()) {
        return;
    }
    std::string logs_dir = FsJoinPath(exe_dir, "logs");
    std::string prefix = FsCreateDirectory(logs_dir.c_str())
        ? (logs_dir + "\\redhat_crash_")
        : (exe_dir + "\\redhat_crash_");
    std::strncpy(g_hat_dump_stem, prefix.c_str(), sizeof(g_hat_dump_stem) - 1);
    g_hat_dump_stem[sizeof(g_hat_dump_stem) - 1] = '\0';
}

void LogHatCrashLine(const char* line, void* /*user_data*/) {
    Printf(LOG_Error, "%s\n", line);
}

void WriteHatMinidump(EXCEPTION_POINTERS* info) {
    char dmp_path[MAX_PATH] = {};
    uint32_t err = 0;
    minidump::Result res = minidump::WriteCrashMinidump(
        g_hat_dump_stem, info, dmp_path, sizeof(dmp_path), &err);
    if (res == minidump::Result::kOk) {
        Printf(LOG_Error, "[crash_filter] Wrote minidump: %s\n", dmp_path);
    } else if (res == minidump::Result::kCreateFileFailed) {
        Printf(LOG_Error, "[crash_filter] Failed to create minidump file %s (err=%u)\n", dmp_path, err);
    } else {
        Printf(LOG_Error, "[crash_filter] MiniDumpWriteDump failed for %s (err=%u)\n", dmp_path, err);
    }
}

void HandleHatFatalRuntimeError(const char* reason) {
    if (InterlockedCompareExchange(&g_hat_in_crash, 1, 0) != 0) {
        TerminateProcess(GetCurrentProcess(), 1);
        return;
    }

    __try {
        Printf(LOG_Error, "[crash_filter] Fatal runtime error: %s\n", reason != nullptr ? reason : "FATAL");
        CONTEXT ctx = {};
        RtlCaptureContext(&ctx);
        WriteHatMinidump(nullptr);
        minidump::WalkStackTrace(&ctx, &LogHatCrashLine);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }

    TerminateProcess(GetCurrentProcess(), 1);
}

void OnHatTerminate() {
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
    HandleHatFatalRuntimeError(detail.c_str());
}

void OnHatPureCall() {
    HandleHatFatalRuntimeError("CRT pure virtual function call (_purecall)");
}

void OnHatInvalidParameter(const wchar_t* /*expression*/,
                           const wchar_t* /*function*/,
                           const wchar_t* /*file*/,
                           unsigned int /*line*/,
                           uintptr_t /*reserved*/) {
    HandleHatFatalRuntimeError("CRT invalid parameter handler");
}

void OnHatAbortSignal(int /*sig*/) {
    HandleHatFatalRuntimeError("SIGABRT");
}

LONG WINAPI ExceptionHandler(EXCEPTION_POINTERS* info) {
    if (InterlockedCompareExchange(&g_hat_in_crash, 1, 0) != 0) {
        TerminateProcess(GetCurrentProcess(), 1);
        return EXCEPTION_EXECUTE_HANDLER;
    }

    __try {
        WriteHatMinidump(info);

        if (info != nullptr && info->ContextRecord != nullptr && info->ExceptionRecord != nullptr) {
            char reg_buf[1024] = {};
            minidump::FormatExceptionRegisters(info, reg_buf, sizeof(reg_buf));
            if (reg_buf[0] != '\0') {
                Printf(LOG_Error, "%s\n", reg_buf);
            }
            minidump::WalkStackTrace(info->ContextRecord, &LogHatCrashLine);
        }

        ExitProcess(1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TerminateProcess(GetCurrentProcess(), 1);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

void SetExceptionFilter() {
    InitHatDumpStem();
#ifndef __SANITIZE_ADDRESS__
    SetUnhandledExceptionFilter(&ExceptionHandler);
    std::set_terminate(&OnHatTerminate);
    _set_purecall_handler(&OnHatPureCall);
    _set_invalid_parameter_handler(&OnHatInvalidParameter);
    std::signal(SIGABRT, &OnHatAbortSignal);
#endif
}
#else
static volatile std::sig_atomic_t g_hat_stop_requested = 0;

static void HatSignalHandler(int) {
    g_hat_stop_requested = 1;
}

void SetExceptionFilter() {
    std::signal(SIGINT, &HatSignalHandler);
    std::signal(SIGTERM, &HatSignalHandler);
}
#endif

void GiveCircleReward(std::string value) {
    size_t colon_pos = value.find(':');

    if (colon_pos == std::string::npos) {
        Printf(LOG_Error, "Wrong format: should be like `-give-circle-reward=coolnickname:1`\n");
        return;
    }

    std::string nickname = value.substr(0, colon_pos);
    std::string reward_str = value.substr(colon_pos + 1);
    int reward_index = std::stoi(reward_str);
    
    SimpleSQL query{Format("SELECT id, class, bag FROM characters WHERE nick = '%s' AND deleted = 0;", SQL_Escape(nickname).c_str())};
    if (!query) {
        Printf(LOG_Error, "Failed to query character with nick %s\n", nickname.c_str());
        return;
    }

    if (query.result->NumRows() == 0) {
        Printf(LOG_Error, "Character with nick %s not found\n", nickname.c_str());
        return;
    }

    if (query.result->NumRows() > 1) {
        Printf(LOG_Error, "Found %d characters with nick '%s'. Reward not given.\n", static_cast<int>(query.result->NumRows()), nickname.c_str());
        return;
    }

    query.result->NextRow();
    auto chr_id = query.result->GetInt("id");
    auto sex = static_cast<uint8_t>(query.result->GetInt("class"));
    auto bag = query.result->GetString("bag");

    auto item_list = Login_UnserializeItems(bag);

    CItem item;
    if (reward_index == 0) {
        if (sex & sex::wizard) {
            item = ascension_staff;
        } else {
            item = ascension_crown;
        }
    } else {
        item = circle::Reward(sex, reward_index);
    }
    Printf(LOG_Info, "Giving reward id=%d to character '%s'\n", item.Id, nickname.c_str());

    if (!item.Id) {
        Printf(LOG_Error, "No reward\n");
        return;
    }

    CCharacter chr;
    chr.ID = chr_id;
    auto sigil = BestowSigil(chr);
    if (!sigil) {
        Printf(LOG_Error, "Failed to bestow a sigil upon character %d\n", chr_id);
        return;
    }
    EmbossSigil(item, sigil);

    item_list.Items.push_back(std::move(item));
    std::string new_bag = Login_SerializeItems(item_list);

    SimpleSQL insert{Format("UPDATE characters SET bag = '%s' WHERE id = %d;", SQL_Escape(new_bag).c_str(), chr_id)};
    if (!insert) {
        Printf(LOG_Error, "Failed to update\n");
        return;
    }

    Printf(LOG_Info, "Done!\n");
}

bool H_Init(int argc, char* argv[])
{
    atexit(H_Quit);
    SetExceptionFilter();

#ifdef _WIN32
    SetConsoleTitle("Red Hat");

    HANDLE wHnd = GetStdHandle(STD_OUTPUT_HANDLE);
    SMALL_RECT windowSize = {0, 0, 119, 49};
    COORD bufferSize = {120, 300};

    // Change the console window size:
    SetConsoleScreenBufferSize(wHnd, bufferSize);
    SetConsoleWindowInfo(wHnd, TRUE, &windowSize);
#endif

    if(!ReadConfig("redhat.cfg")) return false;
    if(!SQL_Init()) return false;

    if(!Login_UnlockAll())
        Printf(LOG_Warning, "[HC] Unable to hat-unlock all logins.\n");

    bool exit_ = false;
    for(int i = 0; i < argc; i++)
    {
        std::string arg = argv[i];
        if(arg == "-droptables")
        {
            SQL_DropTables();
            exit_ = true;
        }
        else if(arg == "-createtables")
        {
            SQL_CreateTables();
            exit_ = true;
        }
        else if(arg == "-convertlgn" && i != argc-1)
        {
            std::string arg2 = argv[i+1];
            LGN_DBConvert(arg2);
            exit_ = true;
        }
        else if(arg == "-updatetables")
        {
            SQL_UpdateTables();
            exit_ = true;
        } else if (arg.find("-give-circle-reward=") == 0) {
            // Format: `-give-circle-reward=coolnickname:1` will give the first circle reward to the character with nickname `coolnickname`.
            GiveCircleReward(arg.substr(strlen("-give-circle-reward=")));
            exit_ = true;
        } else if (arg == "-create-table-checkpoint") {
            SQL_CreateTableCheckpoint();
            exit_ = true;
        } else if (arg == "-fix-shelves") {
            SQL_FixShelves();
            exit_ = true;
        } else if (arg == "-update-allow-female") {
            SQL_UpdateAllowFemale();
            exit_ = true;
        } else if (arg == "-update-reclassed") {
            SQL_UpdateReclassed();
            exit_ = true;
        } else if (arg == "-update-sigil") {
            SQL_UpdateSigil();
            exit_ = true;
        } else if (arg == "-update-checkpoint") {
            SQL_UpdateCheckpoint();
            exit_ = true;
        } else if (arg == "-restore-relics-dry-run") {
            RestoreRelics(true);
            exit_ = true;
        } else if (arg == "-restore-relics-for-real") {
            RestoreRelics(false);
            exit_ = true;
        }
    }
    if(exit_) return false;

    SQL_UpdateCirclesAndTreasures();
    SQL_UpdateCampaign();

    Printf(LOG_Info, "[HC] Red Hat (version: %s) started.\n",
           (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");

    Net_Init();

    if (!thresholds::LoadAndSaveDefaultThresholds("thresholds.cfg", true)) {
        return false;
    }

    if (Config::RestoreRelicsOnStartup) {
        Printf(LOG_Info, "[relic] Restoring relics on startup\n");
        RestoreRelics(false);
    }

    return true;
}

void H_Process()
{
#ifdef _WIN32
    while(true)
#else
    while(!g_hat_stop_requested)
#endif
    {
        Net_Listen();
        ST_Generate();
        SleepMs(1);
    }
}

int main(int argc, char* argv[])
{
    if(!H_Init(argc, argv)) return 1;
    H_Process();
    return 0;
}