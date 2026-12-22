#include "director.h"

#include <cstring>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

#include "core/fs_util.h"
#include "resource.h"
#include "shop.h"
#include "table.h"

thread_local Director* g_Director = nullptr;

namespace {

GameDataRes& GetDefaultGameDataRes() {
    static GameDataRes default_data;
    return default_data;
}

} // namespace

Director::Director()
    : hat_connector(0),
      net_main(1),
      net_local(0),
      ll_driver(&this->net_main),
      hat_ll_driver(&this->hat_connector) {
    this->ll_driver.director = this;
    this->hat_ll_driver.director = this;
}

Director::~Director() {
    if (this->ctl.control_thread.joinable()) {
        this->ctl.stop_event.Set();
        this->ctl.control_thread.join();
    }
#ifdef _WIN32
    if (this->server_instance_mutex_win != nullptr) {
        ReleaseMutex(this->server_instance_mutex_win);
        CloseHandle(this->server_instance_mutex_win);
        this->server_instance_mutex_win = nullptr;
    }
#else
    if (this->server_instance_mutex_linux >= 0) {
        ::flock(this->server_instance_mutex_linux, LOCK_UN);
        ::close(this->server_instance_mutex_linux);
        this->server_instance_mutex_linux = -1;
    }
#endif
}

Shop& Director::DefaultShop() {
    if (!this->default_shop) {
        ScopedDirector guard(this);
        this->default_shop = std::make_unique<Shop>();
    }
    return *this->default_shop;
}

void Director::ResetDefaultShop() {
    this->default_shop.reset();
}

bool IsAbsolutePath(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    if (path[0] == '\\' || path[0] == '/') {
        return true;
    }
    return path.size() >= 2 && path[1] == ':';
}

std::string GetExeDirectory() {
#ifdef _WIN32
    char module_fn[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, module_fn, MAX_PATH - 1) == 0) {
        return "";
    }
    std::filesystem::path p = std::filesystem::path(module_fn).lexically_normal().parent_path();
    return p.string();
#else
    char module_fn[4096] = {};
    ssize_t len = readlink("/proc/self/exe", module_fn, sizeof(module_fn) - 1);
    if (len <= 0) {
        return "";
    }
    module_fn[len] = '\0';
    std::filesystem::path p = std::filesystem::path(module_fn).lexically_normal().parent_path();
    return p.string();
#endif
}

std::string NormalizeDirectoryPath(const std::string& path) {
    if (path.empty()) {
        return "";
    }
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(std::filesystem::path(path), ec);
    if (ec) {
        p = std::filesystem::path(path);
    }
    std::string out = p.lexically_normal().string();
    while (out.size() > 3 && (out.back() == '\\' || out.back() == '/')) {
        out.pop_back();
    }
    return out;
}

void Director::SetBaseDirFromConfigPath(const char* cfg_path) {
    if (cfg_path == nullptr || cfg_path[0] == '\0') {
        this->base_dir = GetExeDirectory();
        return;
    }
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(std::filesystem::path(cfg_path), ec);
    if (ec) {
        p = std::filesystem::path(cfg_path);
    }
    std::filesystem::path parent = p.lexically_normal().parent_path();
    if (parent.empty()) {
        this->base_dir = GetExeDirectory();
    } else {
        this->base_dir = NormalizeDirectoryPath(parent.string());
    }
}

std::string ResolveTenantPath(const std::string& path, bool fallback_to_exe) {
    if (path.empty() || IsAbsolutePath(path)) {
        return path;
    }

    const std::string tenant_dir = (g_Director != nullptr) ? g_Director->base_dir : "";
    if (!tenant_dir.empty()) {
        std::filesystem::path cand = (std::filesystem::path(tenant_dir) / path).lexically_normal();
        std::string cand_str = cand.string();
        if (!fallback_to_exe) {
            return cand_str;
        }
        std::error_code ec;
        if (std::filesystem::exists(cand, ec)) {
            return cand_str;
        }
    }

    if (fallback_to_exe) {
        const std::string exe_dir = GetExeDirectory();
        if (!exe_dir.empty()) {
            std::filesystem::path exe_cand = (std::filesystem::path(exe_dir) / path).lexically_normal();
            std::error_code ec;
            if (std::filesystem::exists(exe_cand, ec)) {
                return exe_cand.string();
            }
        }
    }

    return path;
}

std::string ResolveTenantDirPath(const std::string& path, bool trailing_slash) {
    if (path.empty()) {
        return "";
    }
    std::string resolved = ResolveTenantPath(path, false);
    if (trailing_slash && !resolved.empty() && resolved.back() != '\\' && resolved.back() != '/') {
        resolved.push_back('\\');
    }
    return resolved;
}

bool Director::InitResources(std::string* error_out) {
    ScopedDirector guard(this);

    const std::string res_dir = !this->config.ResourceDir.empty()
        ? NormalizeDirectoryPath(ResolveTenantPath(this->config.ResourceDir, false))
        : this->base_dir;
    const std::string exe_dir = NormalizeDirectoryPath(GetExeDirectory());

    auto overlay = std::make_unique<Resources>(&Resources::ResFiles);

    if (!res_dir.empty()) {
        overlay->AddPath(res_dir.c_str());
    }
    if (!this->base_dir.empty() && _stricmp(this->base_dir.c_str(), res_dir.c_str()) != 0) {
        overlay->AddPath(this->base_dir.c_str());
    }

    bool world_mounted = false;
    if (!this->config.WorldRes.empty()) {
        std::string world_path = ResolveTenantPath(this->config.WorldRes, true);
        if (!overlay->TryAddResFilePath(world_path.c_str(), "world")) {
            if (error_out != nullptr) {
                *error_out = "Failed to load WorldRes \"" + world_path + "\".";
            }
            return false;
        }
        world_mounted = true;
    }

    if (!world_mounted) {
        if (!overlay->TryAddResFile("world_srv.res")) {
            overlay->TryAddResFile("world.res");
        }
    }

    const bool same_as_exe = !res_dir.empty() && !exe_dir.empty() &&
        _stricmp(res_dir.c_str(), exe_dir.c_str()) == 0;
    if (!same_as_exe) {
        overlay->TryAddResFile("patch.res");
        overlay->TryAddResFile("main.res");
        overlay->TryAddResFile("scenario.res");
        overlay->TryAddResFile("graphics.res");
    }

    if (!res_dir.empty()) {
        std::string update_lst = res_dir + "\\update.lst";
        if (FsIsRegularFile(update_lst.c_str())) {
            overlay->MarkSubstitutedFilesFrom(update_lst.c_str());
        }
    }

    this->resources = std::move(overlay);
    return true;
}

bool Director::LoadGameData(std::string* error_out) {
    ScopedDirector guard(this);

    // Assign game_data before ParseWorldIn so ParseTxtFiles spell lookups
    // via GetGameDataRes() resolve against this tenant's instance.
    this->game_data = std::make_shared<GameDataRes>();
    int32_t rc = this->game_data->ParseWorldIn("World\\Data\\");
    if (rc != 0) {
        this->game_data.reset();
        if (error_out != nullptr) {
            *error_out = "Failed to load World\\Data\\ from resources.";
        }
        return false;
    }
    return true;
}

GameDataRes& GetGameDataRes() {
    if (g_Director != nullptr && g_Director->game_data != nullptr) {
        return *g_Director->game_data;
    }
    return GetDefaultGameDataRes();
}

Director& GetPrimaryDirector() {
    static Director primary;
    return primary;
}

void InitPrimaryDirector() {
    g_Director = &GetPrimaryDirector();
}
