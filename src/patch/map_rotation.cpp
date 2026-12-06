// Map rotation countdown, state persistence, and self-restart hooks, ported
// from srvmgr/map_rotation.cpp (notify_about_map_rotation @ 48AA87,
// map_rotation @ 48ABA4).

#include "map_rotation.h"

#include "../game_app.h"
#include "../net.h"
#include "../server.h"
#include "config_new.h"
#include "ctl_handle.h"
#include "hat_net.h"
#include "server_state.h"
#include "tangar_log.h"

#include <windows.h>

#include <cstdlib>
#include <string>

namespace {

HANDLE g_server_instance_mutex = nullptr;

std::string MakeServerMutexName(uint32_t server_id, const std::string& ip_address)
{
    if (server_id != 0) {
        return "Local\\rea2s_server_" + std::to_string(server_id);
    }
    std::string sanitized = ip_address;
    for (char& ch : sanitized) {
        if (ch == ':' || ch == '\\' || ch == '/') {
            ch = '_';
        }
    }
    return "Local\\rea2s_server_addr_" + sanitized;
}

void StopServer()
{
    ReleaseServerInstanceMutex();
    Config::ExitingCleanly = true;
    std::exit(0);
}

void RestartProcess()
{
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);

    LPCWSTR raw_args = GetCommandLineW();
    std::wstring cmd_line(raw_args != nullptr ? raw_args : L"");

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};

    Log() << "Restarting server on map change...";

    // Close all listening/HAT sockets and release the single-instance mutex
    // before spawning the replacement process so it can bind ports and claim
    // ownership immediately without racing the exiting parent.
    tangar_ctl::StopControlThread();
    g_CLlDriver.Close();
    g_HatLLDriver.Close();
    tangar_hat::NetHatShutdown();
    ReleaseServerInstanceMutex();

    BOOL created = CreateProcessW(
        path,
        cmd_line.empty() ? nullptr : &cmd_line[0],
        NULL, NULL,
        FALSE,
        0,
        NULL, NULL,
        &si, &pi
    );

    if (created) {
        Log() << "Restarting server: new instance created successfully, cleaning up current process";

        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);

        Config::ExitingCleanly = true;
        ExitProcess(0);
    } else {
        Log() << "Restarting server: failed to create new process, error " << GetLastError() << ". Exiting.";
        Config::ExitingCleanly = true;
        ExitProcess(1);
    }
}

} // namespace

bool AcquireServerInstanceMutex(uint32_t server_id, const std::string& ip_address)
{
    if (g_server_instance_mutex != nullptr) {
        return true;
    }

    std::string mutex_name = MakeServerMutexName(server_id, ip_address);
    HANDLE h = CreateMutexA(nullptr, FALSE, mutex_name.c_str());
    if (h == nullptr) {
        Log() << "Warning: CreateMutexA(" << mutex_name << ") failed with error " << GetLastError();
        return true;
    }

    DWORD wait_res = WaitForSingleObject(h, 0);
    if (wait_res == WAIT_OBJECT_0 || wait_res == WAIT_ABANDONED) {
        g_server_instance_mutex = h;
        return true;
    }

    CloseHandle(h);
    return false;
}

void ReleaseServerInstanceMutex()
{
    if (g_server_instance_mutex != nullptr) {
        ReleaseMutex(g_server_instance_mutex);
        CloseHandle(g_server_instance_mutex);
        g_server_instance_mutex = nullptr;
    }
}

// 48ABA4
void MapRotation()
{
    int map_index = static_cast<int>(g_ServerConfig.current_map_index);

    Log() << "Rolling maps, new index: " << map_index << " out of " << IntSize(g_ServerConfig.map_durations);

    server_state.map_index = map_index;
    server_state.Save();

    if (Config::server_restart_on_map_change) {
        RestartProcess();
        return;
    }

    if (!Config::server_rotate_maps && map_index == 0) {
        Log() << "Stopping server after the last map";
        StopServer();
    }
}

// 48AA87
void NotifyAboutMapRotation(int32_t remaining_ms, int32_t throttle_div_16)
{
    if (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE && g_ServerConfig.gameType != GAME_TYPE_ARENA) {
        return;
    }

    int remaining = remaining_ms / 1000;
    int throttle = throttle_div_16 << 4;

    // Vanilla logic: post "server will restart in X minutes" every minute for the last 10 minutes.
    if (1 < remaining && remaining < 660 && (remaining_ms % 60000) < throttle) {
        g_NetStru1_main.SendTeamNotify(0x0C, remaining, nullptr);
    }

    // Vanilla logic: post "server will restart in X seconds" every 15 sec for the minute.
    if (1 < remaining && remaining < 60 && (remaining_ms % 15000) < throttle) {
        g_NetStru1_main.SendTeamNotify(0x0C, remaining, nullptr);
    }

    // Post "server will restart in X seconds" every second for the last 10 seconds.
    if (remaining <= 10 && (remaining_ms % 1000) < throttle) {
        g_NetStru1_main.SendTeamNotify(0x0C, remaining, nullptr);
    }
}
