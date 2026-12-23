#include "server_state.h"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>

#include "player_settings.h"
#include "tangar_log.h"

#include "../core/fs_util.h"
#include "../director.h"
#include "../game_app.h"

std::string ResolveServerStateFilename() {
    if (g_Director != nullptr && !g_Director->config.ServerStateFile.empty()) {
        return FsResolvePath(g_Director->config.ServerStateFile);
    }
    return FsResolvePath("server_state.dat");
}

ServerState::ServerState() : map_index(0) {
}

bool ServerState::Save() {
    const std::string filename_str = ResolveServerStateFilename();
    const char* filename = filename_str.c_str();
    FsCreateParentDirectories(filename_str);
    std::ofstream f(filename, std::ios::out | std::ios::trunc);
    if (!f) {
        Printf("[server_state] save: failed to open '%s' for writing: %s", filename, std::strerror(errno));
        return false;
    }

    f << this->map_index << '\n';

    // Save map order directly from the game's map array (0x6D15F0).
    f << "map_order " << IntSize(g_Director->server_config.map_names);
    for (int i = 0; i < IntSize(g_Director->server_config.map_names); ++i) {
        f << ' ' << (g_Director->server_config.map_names[i]).c_str();
    }
    f << '\n';

    // Prune entries older than 1 week so RAM and server_state.dat stay bounded.
    settings::PruneExpired(7 * 24 * 3600);

    // Save player settings. We store only autobuff masks and default diplomacy for now.
    settings::ForEachReadonly([&f](const std::string& player_name, settings::PlayerSettings* player_settings) {
        if (player_settings->autobuff_mask != 0) {
            f << "player_settings_autobuff_mask " << player_name << ' ' << player_settings->last_modified << ' ' << player_settings->autobuff_mask << '\n';
        }
        if (player_settings->default_diplomacy != 0) {
            f << "player_settings_default_diplomacy " << player_name << ' ' << player_settings->last_modified << ' ' << player_settings->default_diplomacy << '\n';
        }
    });

    f.close();
    if (!f) {
        Printf("[server_state] save: failed to write to '%s': %s", filename, std::strerror(errno));
        return false;
    }
    return true;
}

bool ServerState::ThrottledSave() {
    std::lock_guard<std::mutex> lock(g_Director->server_state_save_mutex);
    if (time(NULL) - g_Director->server_state_last_save < 60) {
        return false;
    }
    g_Director->server_state_last_save = time(NULL);
    return this->Save();
}

bool ServerState::Load() {
    const std::string filename_str = ResolveServerStateFilename();
    const char* filename = filename_str.c_str();
    std::ifstream f(filename, std::ios::in);
    if (!f) {
        Printf("[server_state] load: failed to open '%s' for reading: %s", filename, std::strerror(errno));
        return false;
    }

    f >> this->map_index;

    std::string section;

    while (true) {
        f >> section;
        if (!f) {
            break;
        }

        if (section == "map_order") {
            int count;
            f >> count;

            if (!f) {
                Printf("[server_state] load: failed to read map count from '%s': %s", filename, std::strerror(errno));
                return false;
            }

            if (count < 0 || count > 1000) {
                Printf("[server_state] load: invalid map count %d in '%s'", count, filename);
                return false;
            }

            this->map_order.resize(count);
            for (int i = 0; i < count; ++i) {
                f >> this->map_order[i];
            }

            if (!f) {
                Printf("[server_state] load: failed to read map order from '%s': %s", filename, std::strerror(errno));
                return false;
            }
        } else if (section == "player_settings_autobuff_mask") {
            std::string player_name;
            time_t last_modified;
            uint32_t mask;
            f >> player_name >> last_modified >> mask;

            if (!f) {
                Printf("[server_state] load: failed to read player_settings_autobuff_mask from '%s': %s", filename, std::strerror(errno));
                return false;
            }

            // Skip timestamps older than 1 week.
            if (time(NULL) - last_modified > 7 * 24 * 3600) {
                continue;
            }

            auto* ps = settings::FindOrCreate(player_name.c_str());
            ps->autobuff_mask = mask;
            ps->last_modified = last_modified;
        } else if (section == "player_settings_default_diplomacy") {
            std::string player_name;
            time_t last_modified;
            uint32_t mask;
            f >> player_name >> last_modified >> mask;

            if (!f) {
                Printf("[server_state] load: failed to read player_settings_default_diplomacy from '%s': %s", filename, std::strerror(errno));
                return false;
            }

            // Skip timestamps older than 1 week.
            if (time(NULL) - last_modified > 7 * 24 * 3600) {
                continue;
            }

            auto* ps = settings::FindOrCreate(player_name.c_str());
            ps->default_diplomacy = mask;
            ps->last_modified = last_modified;
        } else {
            Printf("[server_state] load: unknown section '%s' in '%s'", section.c_str(), filename);
            return false;
        }
    }

    return true;
}
