#include "hat_runner.h"

#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "config.h"
#include "listener.h"
#include "login.h"
#include "patch/build_version.h"
#include "relic.h"
#include "server.h"
#include "sql.h"
#include "status.h"
#include "thresholds.h"
#include "utils.h"

namespace {

constexpr size_t kMaxBufferedHatLogs = 500;

std::string StripTrailingNewlines(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) {
        s.pop_back();
    }
    return s;
}

} // namespace

HatRunner::HatRunner(const HatRunnerOptions& options)
    : options_(options) {
}

HatRunner::~HatRunner() {
    this->RequestStop();
    this->Wait();
}

void HatRunner::RecordLog(uint32_t level, const std::string& formatted_line) {
    std::function<void()> cb;
    {
        std::lock_guard<std::mutex> lock(this->state_mutex_);
        // Split multi-line messages into individual display lines for list boxes.
        size_t start = 0;
        while (start < formatted_line.size()) {
            size_t nl = formatted_line.find('\n', start);
            std::string piece = (nl == std::string::npos)
                ? formatted_line.substr(start)
                : formatted_line.substr(start, nl - start);
            piece = StripTrailingNewlines(std::move(piece));
            if (!piece.empty()) {
                HatLogEntry entry;
                entry.seq = this->next_log_seq_++;
                entry.level = level;
                entry.text = std::move(piece);
                this->recent_logs_.push_back(std::move(entry));
                if (this->recent_logs_.size() > kMaxBufferedHatLogs) {
                    this->recent_logs_.pop_front();
                }
            }
            if (nl == std::string::npos) {
                break;
            }
            start = nl + 1;
        }
        cb = this->notify_cb_;
    }
    if (cb) {
        cb();
    }
}

void HatRunner::PublishSnapshot() {
    HatUiSnapshot snap;
    snap.cfg_path = this->options_.cfg_path.empty() ? "redhat.cfg" : this->options_.cfg_path;
    snap.listen_address = Config::HatAddress;
    snap.client_port = Config::HatPort;
    snap.server_port = Config::IHatPort;
    snap.db_type = Config::SqlType;
    snap.running = this->running_.load();

    uint32_t total_players = 0;
    for (HatServer* srv : Servers) {
        if (srv == nullptr) {
            continue;
        }
        HatServerSummary item;
        item.server_id = static_cast<uint32_t>(srv->Number);
        item.name = srv->Name;
        item.address = Format("%s:%u", srv->Address.c_str(), srv->Port);
        item.connected = (srv->Connection != nullptr);
        item.active = (srv->Connection != nullptr && srv->Connection->Active);
        if (item.active) {
            item.map_name = srv->Info.MapName;
            item.player_count = static_cast<uint32_t>(srv->Info.PlayerCount);
            total_players += item.player_count;
            for (const ServerPlayer& p : srv->Info.Players) {
                item.player_names.push_back(p.Nickname);
            }
        }
        snap.servers.push_back(std::move(item));
    }
    snap.total_players = total_players;

    {
        std::lock_guard<std::mutex> lock(this->state_mutex_);
        this->snapshot_ = std::move(snap);
    }
}

bool HatRunner::Initialize(std::string* error_out) {
    if (this->initialized_) {
        return true;
    }

    SetHatLogCallback(
        [this](unsigned long level, const std::string& line) {
            this->RecordLog(static_cast<uint32_t>(level), line);
        },
        this->options_.echo_console);

    const std::string cfg = this->options_.cfg_path.empty() ? "redhat.cfg" : this->options_.cfg_path;
    if (!ReadConfig(cfg)) {
        if (error_out != nullptr) {
            *error_out = "Failed to load HAT config \"" + cfg + "\".";
        }
        SetHatLogCallback(nullptr, true);
        return false;
    }

    if (!SQL_Init()) {
        std::string sql_err = SQL_Error();
        if (error_out != nullptr) {
            *error_out = sql_err.empty()
                ? "Failed to initialize HAT SQL database (" + Config::SqlType + ")."
                : "Failed to initialize HAT SQL database: " + sql_err;
        }
        Net_Quit();
        SetHatLogCallback(nullptr, true);
        return false;
    }

    SQL_UpdateCirclesAndTreasures();

    if (!Login_UnlockAll()) {
        Printf(LOG_Warning, "[HC] Unable to hat-unlock all logins.\n");
    }

    Printf(LOG_Info, "[HC] Red Hat (version: %s) started.\n",
           (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");

    std::string net_err;
    if (!Net_InitEx(this->options_.init_winsock, &net_err)) {
        Net_Quit();
        SQL_Close();
        SetHatLogCallback(nullptr, true);
        if (error_out != nullptr) {
            *error_out = net_err;
        }
        return false;
    }

    try {
        Printf(LOG_Info, "[thresholds] Loading thresholds\n");
#include "thresholds.generated.h"
        thresholds::thresholds.LoadFromContent(default_thresholds);

        std::string thresholds_out = Config::BaseDir.empty()
            ? "thresholds.cfg"
            : (std::filesystem::path(Config::BaseDir) / "thresholds.cfg").lexically_normal().string();
        Printf(LOG_Info, "[thresholds] Saving thresholds for servers to %s\n", thresholds_out.c_str());
        std::ofstream f_out(thresholds_out.c_str());
        f_out.write(default_thresholds, static_cast<std::streamsize>(std::strlen(default_thresholds)));
        if (!f_out) {
            Printf(LOG_Warning, "[thresholds] Warning: failed to write %s\n", thresholds_out.c_str());
        }
        f_out.close();

        Printf(LOG_Info, "[thresholds] Thresholds OK\n");
    } catch (const thresholds::ParseException& e) {
        Printf(LOG_Error, "Thresholds: %s\n", e.what());
        Net_Quit();
        SQL_Close();
        SetHatLogCallback(nullptr, true);
        if (error_out != nullptr) {
            *error_out = std::string("Thresholds parse error: ") + e.what();
        }
        return false;
    }

    if (Config::RestoreRelicsOnStartup) {
        Printf(LOG_Info, "[relic] Restoring relics on startup\n");
        RestoreRelics(false);
    }

    this->initialized_ = true;
    this->PublishSnapshot();
    return true;
}

bool HatRunner::Start() {
    if (!this->initialized_ || this->running_.load()) {
        return false;
    }
    this->stop_requested_.store(false);
    this->running_.store(true);
    this->thread_ = std::thread([this]() {
        this->ThreadMain();
    });
    return true;
}

void HatRunner::ThreadMain() {
    auto last_snap = std::chrono::steady_clock::now();
    this->PublishSnapshot();

    while (!this->stop_requested_.load()) {
        Net_Listen();
        ST_Generate();

        auto now = std::chrono::steady_clock::now();
        if (now - last_snap >= std::chrono::milliseconds(250)) {
            this->PublishSnapshot();
            last_snap = now;
        }
        Sleep(1);
    }

    Printf(LOG_Info, "[HC] Hat is shutting down.\n");
    Net_Quit();
    SQL_Close();
    this->running_.store(false);
    this->PublishSnapshot();
    SetHatLogCallback(nullptr, true);
}

void HatRunner::RequestStop() {
    this->stop_requested_.store(true);
}

void HatRunner::Wait() {
    if (this->thread_.joinable()) {
        this->thread_.join();
    } else if (this->initialized_) {
        // Initialize() succeeded but Start() was never called.
        Net_Quit();
        SQL_Close();
        SetHatLogCallback(nullptr, true);
    }
    this->initialized_ = false;
}

std::vector<std::string> HatRunner::GetConfiguredServerConfigs() const {
    std::vector<std::string> out;
    for (HatServer* srv : Servers) {
        if (srv != nullptr && !srv->ConfigPath.empty()) {
            out.push_back(srv->ConfigPath);
        }
    }
    return out;
}

HatUiSnapshot HatRunner::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    return this->snapshot_;
}

std::vector<HatLogEntry> HatRunner::GetLogsSince(uint64_t after_seq) const {
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    std::vector<HatLogEntry> out;
    for (const HatLogEntry& entry : this->recent_logs_) {
        if (entry.seq > after_seq) {
            out.push_back(entry);
        }
    }
    return out;
}

void HatRunner::SetNotifyCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    this->notify_cb_ = std::move(cb);
}
