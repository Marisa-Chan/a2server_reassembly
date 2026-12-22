// Map rotation countdown, state persistence, and self-restart hooks, ported
// from srvmgr/map_rotation.cpp (notify_about_map_rotation @ 48AA87,
// map_rotation @ 48ABA4).

#include "map_rotation.h"

#include "../director.h"
#include "../game_app.h"
#include "../net.h"
#include "../server.h"
#include "config_new.h"
#include "ctl_handle.h"
#include "hat_net.h"
#include "server_state.h"
#include "tangar_log.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <string>

namespace {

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
    if (g_Director->multi_tenant) {
        if (g_Director->server != nullptr) {
            g_Director->server->KickAllPlayers();
            g_Director->server->RequestShutdown();
        }
        return;
    }
    ReleaseServerInstanceMutex();
    g_Director->config.ExitingCleanly = true;
    std::exit(0);
}

void RestartProcess()
{
#ifdef _WIN32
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
    g_Director->ll_driver.Close();
    g_Director->hat_ll_driver.Close();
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

        g_Director->config.ExitingCleanly = true;
        ExitProcess(0);
    } else {
        Log() << "Restarting server: failed to create new process, error " << GetLastError() << ". Exiting.";
        g_Director->config.ExitingCleanly = true;
        ExitProcess(1);
    }
#else
    Log() << "POSIX mode: reloading map in-place instead of restarting process";
    if (g_Director->server != nullptr) {
        g_Director->server->RequestMapReload();
    }
#endif
}

} // namespace

bool AcquireServerInstanceMutex(uint32_t server_id, const std::string& ip_address)
{
#ifdef _WIN32
    if (g_Director->server_instance_mutex_win != nullptr) {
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
        g_Director->server_instance_mutex_win = h;
        return true;
    }

    CloseHandle(h);
    return false;
#else
    if (g_Director->server_instance_mutex_linux >= 0) {
        return true;
    }

    std::string name = MakeServerMutexName(server_id, ip_address);
    for (char& ch : name) {
        if (ch == '\\' || ch == '/') {
            ch = '_';
        }
    }
    std::string lock_path = "/tmp/" + name + ".lock";
    int32_t fd = ::open(lock_path.c_str(), O_CREAT | O_RDWR, 0666);
    if (fd < 0) {
        return true;
    }
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return false;
    }
    g_Director->server_instance_mutex_linux = fd;
    return true;
#endif
}

void ReleaseServerInstanceMutex()
{
#ifdef _WIN32
    if (g_Director->server_instance_mutex_win != nullptr) {
        ReleaseMutex(g_Director->server_instance_mutex_win);
        CloseHandle(g_Director->server_instance_mutex_win);
        g_Director->server_instance_mutex_win = nullptr;
    }
#else
    if (g_Director->server_instance_mutex_linux >= 0) {
        ::flock(g_Director->server_instance_mutex_linux, LOCK_UN);
        ::close(g_Director->server_instance_mutex_linux);
        g_Director->server_instance_mutex_linux = -1;
    }
#endif
}

// 48ABA4
void MapRotation()
{
    int map_index = static_cast<int>(g_Director->server_config.current_map_index);

    Log() << "Rolling maps, new index: " << map_index << " out of " << IntSize(g_Director->server_config.map_durations);

    g_Director->server_state.map_index = map_index;
    g_Director->server_state.Save();

    if (g_Director->config.server_restart_on_map_change) {
        if (g_Director->multi_tenant) {
            Log() << "Multi-tenant mode: reloading map in-place instead of restarting process";
            if (g_Director->server != nullptr) {
                g_Director->server->RequestMapReload();
            }
            return;
        }
        RestartProcess();
        return;
    }

    if (!g_Director->config.server_rotate_maps && map_index == 0) {
        Log() << "Stopping server after the last map";
        StopServer();
    }
}

// 48AA87
void NotifyAboutMapRotation(int32_t remaining_ms, int32_t throttle_div_16)
{
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE && g_Director->server_config.gameType != GAME_TYPE_ARENA) {
        return;
    }

    int remaining = remaining_ms / 1000;
    int throttle = throttle_div_16 << 4;

    // Vanilla logic: post "server will restart in X minutes" every minute for the last 10 minutes.
    if (1 < remaining && remaining < 660 && (remaining_ms % 60000) < throttle) {
        g_Director->net_main.SendTeamNotify(0x0C, remaining, nullptr);
    }

    // Vanilla logic: post "server will restart in X seconds" every 15 sec for the minute.
    if (1 < remaining && remaining < 60 && (remaining_ms % 15000) < throttle) {
        g_Director->net_main.SendTeamNotify(0x0C, remaining, nullptr);
    }

    // Post "server will restart in X seconds" every second for the last 10 seconds.
    if (remaining <= 10 && (remaining_ms % 1000) < throttle) {
        g_Director->net_main.SendTeamNotify(0x0C, remaining, nullptr);
    }
}
