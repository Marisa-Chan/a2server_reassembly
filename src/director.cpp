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
    return FsIsAbsolutePath(path);
}

std::string GetExeDirectory() {
    return FsGetExeDirectory();
}

std::string NormalizeDirectoryPath(const std::string& path) {
    return FsNormalizeDirectoryPath(path);
}

void Director::SetBaseDirFromConfigPath(const char* cfg_path) {
    if (cfg_path == nullptr || cfg_path[0] == '\0') {
        this->base_dir = GetExeDirectory();
        return;
    }
    const std::string norm_cfg = FsNormalizePath(cfg_path);
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(std::filesystem::path(norm_cfg), ec);
    if (ec) {
        p = std::filesystem::path(norm_cfg);
    }
    const std::string parent = p.lexically_normal().parent_path().string();
    if (parent.empty()) {
        this->base_dir = GetExeDirectory();
    } else {
        this->base_dir = NormalizeDirectoryPath(parent);
    }
}

std::string ResolveTenantPath(const std::string& path, bool fallback_to_exe) {
    if (path.empty() || FsIsAbsolutePath(path)) {
        return FsNormalizePath(path);
    }

    const std::string tenant_dir = (g_Director != nullptr) ? g_Director->base_dir : "";
    if (!tenant_dir.empty()) {
        const std::string cand = FsJoinPath(tenant_dir, path);
        if (!fallback_to_exe) {
            return cand;
        }
        if (FsExists(cand.c_str())) {
            return cand;
        }
    }

    if (fallback_to_exe) {
        const std::string exe_dir = GetExeDirectory();
        if (!exe_dir.empty()) {
            const std::string exe_cand = FsJoinPath(exe_dir, path);
            if (FsExists(exe_cand.c_str())) {
                return exe_cand;
            }
        }
    }

    return FsNormalizePath(path);
}

std::string ResolveTenantDirPath(const std::string& path, bool trailing_slash) {
    if (path.empty()) {
        return "";
    }
    std::string resolved = ResolveTenantPath(path, false);
    if (trailing_slash && !resolved.empty() && resolved.back() != '\\' && resolved.back() != '/') {
        resolved.push_back(static_cast<char>(std::filesystem::path::preferred_separator));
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
