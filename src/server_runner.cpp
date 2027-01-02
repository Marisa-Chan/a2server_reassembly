#include "server_runner.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/fs_util.h"
#include "core/int_size.h"
#include "core/platform_compat.h"
#include "core/str_util.h"
#include "core/time_util.h"
#include "game_app.h"
#include "player.h"
#include "players_list.h"
#include "server.h"
#include "server_ui.h"
#include "unit.h"
#include "patch/config_new.h"
#include "patch/crash_filter.h"
#include "patch/ctl_handle.h"
#include "patch/flags.h"
#include "patch/hat_net.h"
#include "patch/map_rotation.h"
#include "patch/multiplayer_shop.h"
#include "patch/player_info.h"
#include "patch/solo.h"
#include "patch/tangar_log.h"

namespace {

constexpr size_t kMaxBufferedLogLines = 2000;
constexpr size_t kMaxMergedLogLines = 10000;

class NullServerUI : public IServerUI {
public:
    bool Create(MainWindow* /*owner*/, int32_t /*width*/, int32_t /*height*/) override { return true; }
    void Destroy() override {}
    void Show(int32_t /*cmd_show*/) override {}
    void Update() override {}
    bool IsWindowMinimized() const override { return false; }
    bool GetClientSize(int32_t* out_width, int32_t* out_height) const override {
        if (out_width != nullptr) {
            *out_width = 0;
        }
        if (out_height != nullptr) {
            *out_height = 0;
        }
        return false;
    }
    void* GetNativeHandle() const override { return nullptr; }
    void SetTitle(const char* /*text*/) override {}

    void RefreshStatus(const ServerStatusSnapshot& /*status*/) override {}
    void RefreshPlayers(const std::vector<ServerPlayerEntry>& /*players*/) override {}
    void RefreshSelectedPlayerDetails(const ServerPlayerDetails& /*details*/) override {}
    void AppendLogLine(const char* /*line_cp866*/, ServerLogCategory /*category*/) override {}
    void PostLogLine(const char* /*line_cp866*/, ServerLogCategory /*category*/) override {}
    void SetLogCategory(ServerLogCategory category) override { this->category_ = category; }
    ServerLogCategory GetLogCategory() const override { return this->category_; }

    int32_t GetSelectedPlayerIndex() const override { return -1; }

    void ShowControlsDialog() override {}
    void CloseControlsDialog() override {}
    void RefreshControlStates() override {}
    void OnShutdownComplete() override {}

    void WakeEventLoop() override {}
    bool HasPendingEvent() const override { return false; }
    bool NextEventIsMouseMove() const override { return false; }
    PumpEventResult PumpOneEvent(uint32_t* /*out_message*/, bool /*wait*/, bool /*dispatch_interrupt*/, bool* /*out_interrupted*/) override {
        return PumpEventResult::kNone;
    }

private:
    ServerLogCategory category_ = ServerLogCategory::kAll;
};

// Thread-safe bridge IServerUI used by MultiTenantHost for headless/multi-tenant
// runners: records title and log lines into the owning ServerRunner and
// optionally echoes tagged lines to stdout when running with a console.
class TenantBridgeUI : public NullServerUI {
public:
    explicit TenantBridgeUI(bool echo_console) : echo_console_(echo_console) {}

    void BindRunner(ServerRunner* runner) {
        this->runner_ = runner;
    }

    void SetTitle(const char* text) override {
        if (this->runner_ != nullptr && text != nullptr) {
            this->runner_->RecordTitle(text);
        }
    }

    void AppendLogLine(const char* line_cp866, ServerLogCategory category) override {
        this->PostLogLine(line_cp866, category);
    }

    void PostLogLine(const char* line_cp866, ServerLogCategory category) override {
        if (line_cp866 == nullptr) {
            return;
        }
        if (this->runner_ != nullptr) {
            this->runner_->RecordLogLine(category, line_cp866);
        }
        if (this->echo_console_) {
            static std::mutex s_stdout_mutex;
            std::lock_guard<std::mutex> lock(s_stdout_mutex);
            if (g_Director != nullptr && g_Director->multi_tenant) {
                std::printf("[srv=%u] %s\n",
                            static_cast<unsigned>(g_Director->config.ServerID),
                            line_cp866);
            } else {
                std::printf("%s\n", line_cp866);
            }
            std::fflush(stdout);
        }
    }

private:
    ServerRunner* runner_ = nullptr;
    bool echo_console_ = false;
};

} // namespace

std::unique_ptr<IServerUI> CreateNullServerUI() {
    return std::make_unique<NullServerUI>();
}

ServerRunner::ServerRunner(const ServerRunnerOptions& options, IServerUI* ui)
    : options_(options),
      ui_(ui) {
    this->director_.multi_tenant = options.multi_tenant;
    this->director_.ui = ui;
    this->snapshot_.cfg_path = options.cfg_path;
}

ServerRunner::~ServerRunner() {
    ScopedDirector guard(&this->director_);
    this->TeardownServerSession();
    tangar_ctl::StopControlThread();
    tangar_hat::NetHatShutdown();
    ReleaseServerInstanceMutex();
    if (this->director_.ui == this->ui_) {
        this->director_.ui = nullptr;
    }
}

void ServerRunner::PostCommand(ControlCommand cmd) {
    if (!cmd) {
        return;
    }
    std::lock_guard<std::mutex> lock(this->command_mutex_);
    this->pending_commands_.push_back(std::move(cmd));
}

void ServerRunner::DrainCommands() {
    std::deque<ControlCommand> batch;
    {
        std::lock_guard<std::mutex> lock(this->command_mutex_);
        if (this->pending_commands_.empty()) {
            return;
        }
        batch.swap(this->pending_commands_);
    }

    for (ControlCommand& cmd : batch) {
        if (cmd) {
            cmd(this->controls_);
        }
    }
}

TenantUiSnapshot ServerRunner::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    return this->snapshot_;
}

std::vector<TenantLogEntry> ServerRunner::GetLogsSince(uint64_t after_seq) const {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    std::vector<TenantLogEntry> out;
    for (const TenantLogEntry& entry : this->recent_logs_) {
        if (entry.seq > after_seq) {
            out.push_back(entry);
        }
    }
    return out;
}

std::vector<TenantLogEntry> ServerRunner::GetChatLogsSince(uint64_t after_seq) const {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    std::vector<TenantLogEntry> out;
    for (const TenantLogEntry& entry : this->recent_chat_logs_) {
        if (entry.seq > after_seq) {
            out.push_back(entry);
        }
    }
    return out;
}

void ServerRunner::SetNotifyCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    this->notify_cb_ = std::move(cb);
}

void ServerRunner::SetAllLogCallback(std::function<void(uint32_t server_id, const std::string& line)> cb) {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    this->all_log_cb_ = std::move(cb);
}

void ServerRunner::SetChatLogCallback(std::function<void(uint32_t server_id, const std::string& line)> cb) {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
    this->chat_log_cb_ = std::move(cb);
}

void ServerRunner::RecordTitle(const std::string& title) {
    std::function<void()> cb;
    {
        std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
        this->snapshot_.title = title;
        cb = this->notify_cb_;
    }
    if (cb) {
        cb();
    }
}

void ServerRunner::RecordLogLine(ServerLogCategory category, const std::string& line) {
    std::function<void()> cb;
    std::function<void(uint32_t, const std::string&)> all_cb;
    std::function<void(uint32_t, const std::string&)> chat_cb;
    uint32_t server_id = 0;
    {
        std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
        TenantLogEntry entry;
        entry.seq = this->next_log_seq_++;
        entry.category = category;
        entry.text = line;
        this->recent_logs_.push_back(std::move(entry));
        if (this->recent_logs_.size() > kMaxBufferedLogLines) {
            this->recent_logs_.pop_front();
        }
        all_cb = this->all_log_cb_;
        if (category == ServerLogCategory::kChat) {
            TenantLogEntry chat_entry;
            chat_entry.seq = this->next_chat_log_seq_++;
            chat_entry.category = category;
            chat_entry.text = line;
            this->recent_chat_logs_.push_back(std::move(chat_entry));
            if (this->recent_chat_logs_.size() > kMaxBufferedLogLines) {
                this->recent_chat_logs_.pop_front();
            }
            chat_cb = this->chat_log_cb_;
        }
        server_id = this->snapshot_.server_id;
        cb = this->notify_cb_;
    }
    if (all_cb) {
        all_cb(server_id, line);
    }
    if (chat_cb) {
        chat_cb(server_id, line);
    }
    if (cb) {
        cb();
    }
}

bool ServerRunner::EnsureChrBaseDirectory(std::string* error_out) {
    return EnsureChrBaseDir(this->director_.server_config.chr_base, error_out);
}

bool ServerRunner::Initialize(std::string* error_out) {
    if (this->initialized_) {
        return true;
    }

    ScopedDirector guard(&this->director_);
    this->director_.multi_tenant = this->options_.multi_tenant;
    this->director_.ui = this->ui_;
    this->director_.ll_driver.keepalive = 0;

    if (this->options_.perf_enabled) {
        this->director_.server_perf.SetEnabled(true);
    }

    const std::string cfg = this->options_.cfg_path.empty() ? "server.cfg" : this->options_.cfg_path;
    int32_t ierr = ParseConfig(cfg.c_str());
    if (ierr != 0) {
        if (error_out != nullptr) {
            if (ierr < 1) {
                *error_out = "Error loading " + cfg + ".";
            } else {
                *error_out = StrFormat("Error in %s. Line %d.", cfg.c_str(), ierr);
            }
        }
        return false;
    }

    if (!this->director_.InitResources(error_out)) {
        return false;
    }

    if (!this->director_.LoadGameData(error_out)) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
        this->snapshot_.server_id = this->director_.server_config.server_id;
        this->snapshot_.default_shutdown_delay = static_cast<int32_t>(this->director_.server_config.shutdown_delay);
        this->snapshot_.cfg_path = cfg;
    }

    if (!this->EnsureChrBaseDirectory(error_out)) {
        return false;
    }

    if (!AcquireServerInstanceMutex(this->director_.server_config.server_id,
                                    this->director_.server_config.ip_address)) {
        if (error_out != nullptr) {
            *error_out = StrFormat(
                "Another server instance is already running (server_id=%u, ip_address=\"%s\").",
                this->director_.server_config.server_id,
                this->director_.server_config.ip_address.c_str());
        }
        return false;
    }

    tangar_ctl::StartControlThread();
    this->initialized_ = true;
    return true;
}

std::string ServerRunner::SelectCurrentMap() const {
    if (this->director_.server_config.gameType == GAME_TYPE_CAMPAIGN) {
        const CampaignRuntime& rt = this->director_.campaign;
        if (rt.in_mission && rt.active_mission_id > 0) {
            return StrFormat("%d.alm", rt.active_mission_id);
        }
        if (!this->options_.map_override.empty()) {
            return this->options_.map_override;
        }
        if (!this->director_.server_config.map_names.empty()) {
            return this->director_.server_config.map_names[0];
        }
        return rt.town_map_name;
    }
    if (!this->options_.map_override.empty()) {
        return this->options_.map_override;
    }
    const auto& maps = this->director_.server_config.map_names;
    if (maps.empty()) {
        return "";
    }
    uint32_t idx = this->director_.server_config.current_map_index;
    if (idx >= static_cast<uint32_t>(IntSize(maps))) {
        idx = 0;
    }
    return maps[idx];
}

bool ServerRunner::StartServerSession() {
    Printf("[tcp] ServerRunner (pid=%u, server_id=%u): initializing TCP/IP (ip_address=\"%s\", max_players=%u)",
           A2GetCurrentPid(),
           this->director_.server_config.server_id,
           this->director_.server_config.ip_address.c_str(),
           this->director_.server_config.max_players);

    int32_t reset_ok = this->director_.ll_driver.ResetProvider(PROVIDER_HAT_TCP);
    if (reset_ok == 0) {
        Printf("[tcp] ServerRunner: ResetProvider(PROVIDER_HAT_TCP) failed");
    }

    CLlAddress addr;
    std::strncpy(addr.address, this->director_.server_config.ip_address.c_str(), sizeof(addr.address) - 1);
    addr.address[sizeof(addr.address) - 1] = '\0';

    if (this->director_.ll_driver.StartServer(this->director_.server_config.max_players,
                                              this->director_.server_config.server_name.c_str(),
                                              &addr) == 0) {
        Printf("Error: Error initializing TCP/IP connection (pid=%u, server_id=%u, ip_address=\"%s\", max_players=%u, reset_provider=%d)",
               A2GetCurrentPid(),
               this->director_.server_config.server_id,
               this->director_.server_config.ip_address.c_str(),
               this->director_.server_config.max_players,
               reset_ok);
        return false;
    }

    // Re-arm the Tangar HAT control connection before starting the session
    // (Server::~Server sets ShuttingDown=true on map transitions).
    tangar_hat::NetHatPrepare();

    this->director_.server = new Server();
    if (this->director_.server->Start(0) != 0) {
        Printf("Error: Missing or invalid world.res (server_id=%u)", this->director_.server_config.server_id);
        this->TeardownServerSession();
        return false;
    }

    this->director_.password_manager.OpenFile("passbase.txt");

    if (this->director_.server_config.gameType == GAME_TYPE_CAMPAIGN) {
        CampaignRuntime& rt = this->director_.campaign;
        if (!this->director_.server_config.map_names.empty()) {
            rt.town_map_name = this->director_.server_config.map_names[0];
        }
        if (!rt.active) {
            ScenarioNewGame();
            rt.active = true;
            rt.current_town_id = 1;
        }
        rt.handling_mission_end = false;
        rt.player_respawn_ready_ms.clear();
        rt.mission_complete_notified = false;
        if (rt.pending_next_mission_id > 0) {
            rt.in_mission = true;
            rt.is_city = false;
            rt.active_mission_id = rt.pending_next_mission_id;
            rt.pending_next_mission_id = 0;
            ScenarioLocation* mloc = ScenarioFindLocation(1, rt.active_mission_id);
            if (mloc != nullptr) {
                ScenarioEnterLocation(mloc);
            }
            ScenarioSaveToBuffer(rt.mission_start_scenario_blob);
            rt.mission_quest_item_ids.clear();
            rt.mission_live_snapshots.clear();
            rt.inn_preview_count_by_player.clear();
            rt.player_last_activity_ms.clear();
            rt.main_player_votes.clear();
            rt.pending_fail_rollback = false;
            rt.pending_fail_deadline_ms = 0;
            rt.mission_had_players = false;
            rt.mission_empty_timer_active = false;
            rt.mission_empty_since_ms = 0;
            for (int32_t i = 0; i < 20; i++) {
                rt.merc_spawned_in_mission[i] = false;
            }
        } else {
            rt.in_mission = false;
            rt.is_city = true;
            rt.active_mission_id = 0;
            rt.ResetMissionRuntime();
            if (ScenarioIsTownAvailable(2) && rt.current_town_id < 2) {
                rt.current_town_id = 2;
            }
            ScenarioLocation* tloc = ScenarioFindLocation(2, rt.current_town_id);
            if (tloc != nullptr) {
                ScenarioEnterLocation(tloc);
            }
        }
    }

    std::string map_name = this->SelectCurrentMap();
    if (map_name.empty()) {
        Printf("Error: No map configured for server_id=%u", this->director_.server_config.server_id);
        this->TeardownServerSession();
        return false;
    }

    this->director_.server->map_loaded = 0;
    this->director_.server->LoadGame(map_name);
    this->director_.server->SetSpeed(this->director_.server_config.game_speed);
    return true;
}

void ServerRunner::TeardownServerSession() {
    {
        tangar_crash::ScopedCrashPhase phase("TeardownServerSession::server_dtor");
        if (this->director_.server != nullptr) {
            delete this->director_.server;
            this->director_.server = nullptr;
        }
    }

    {
        tangar_crash::ScopedCrashPhase phase("TeardownServerSession::ll_driver_close");
        this->director_.ll_driver.Close();
        this->director_.net_main.ProcessConnections();
    }

    {
        tangar_crash::ScopedCrashPhase phase("TeardownServerSession::hat_ll_driver_close");
        this->director_.hat_ll_driver.Close();
        this->director_.hat_connector.ProcessConnections();
        tangar_hat::NetHatShutdown();
    }

    // Clean per-map state so in-place map reloads start from a fresh slate.
    {
        tangar_crash::ScopedCrashPhase phase("TeardownServerSession::cleanup_state");
        this->director_.quest_map.Reset();
        this->director_.ResetDefaultShop();
        ClearShops();
        ClearStapleCells();
        this->director_.map_votes.clear();
        this->director_.screenshots.clear();
    }
}

void ServerRunner::RefreshUI() {
    if (this->director_.server == nullptr) {
        return;
    }

    ServerStatusSnapshot status = this->controls_.GetStatusSnapshot();
    std::vector<ServerPlayerEntry> players = this->controls_.GetHumanPlayers();
    std::unordered_map<uint16_t, ServerPlayerDetails> details_by_id;
    for (const ServerPlayerEntry& entry : players) {
        details_by_id[entry.player_id] = this->controls_.GetPlayerDetailsById(entry.player_id);
    }
    ServerControlState ctrl_state = this->controls_.GetControlState(!players.empty());

    {
        std::lock_guard<std::mutex> lock(this->snapshot_mutex_);
        this->snapshot_.server_id = this->director_.server_config.server_id;
        this->snapshot_.default_shutdown_delay = this->controls_.GetDefaultShutdownDelay();
        this->snapshot_.status = status;
        this->snapshot_.players = players;
        this->snapshot_.player_details = std::move(details_by_id);
        this->snapshot_.control_state = ctrl_state;
    }

    if (this->ui_ == nullptr) {
        return;
    }

    this->ui_->RefreshStatus(status);
    this->ui_->RefreshPlayers(players);

    int32_t selected_index = this->ui_->GetSelectedPlayerIndex();
    ServerPlayerDetails selected_details = this->controls_.GetPlayerDetailsByIndex(selected_index);
    this->ui_->RefreshSelectedPlayerDetails(selected_details);
    this->ui_->RefreshControlStates();
}

bool ServerRunner::StepTick() {
    Server* server = this->director_.server;
    if (server == nullptr) {
        return false;
    }

    this->DrainCommands();

    if (this->stop_requested_.load() && !server->shutdown_pending) {
        this->controls_.ShutdownNow();
    }

    uint32_t next_tick_time = static_cast<uint32_t>(server->last_tic_time)
        + static_cast<uint32_t>((server->game_tic_counter + 1) * server->game_tic_time);
    uint32_t current_time = GetTicksMs();

    if (server->last_tic_time != 0x7fffffff && static_cast<int32_t>(current_time - next_tick_time) >= 0) {
        if (server->game_tic_counter == 0) {
            server->last_tic_time = GetTicksMs();
        }

        server->game_tic_counter = (server->game_tic_counter + 1) & 0x0F;
        server->ServerTic();

        if (server->map_reload_requested) {
            server->map_reload_requested = false;
            return false;
        }

        if (server->game_tic_counter == 1) {
            this->RefreshUI();
            this->controls_.TickShutdownCountdown(server->game_tic_time * 16);

            if (server->shutdown_pending && server->FileList.empty()) {
                this->should_exit_ = true;
                if (this->ui_ != nullptr) {
                    this->ui_->OnShutdownComplete();
                }
                return false;
            }

            bool wait_for_campaign_reset = false;
            if (this->director_.server_config.gameType == GAME_TYPE_CAMPAIGN &&
                this->director_.campaign.reset_in_progress) {
                if (GetTicksMs() - this->director_.campaign.reset_requested_ms < 5000u) {
                    wait_for_campaign_reset = true;
                } else {
                    Printf("[campaign] Timed out waiting for HAT reset confirmation; resetting locally.");
                    CampaignRuntime& rt = this->director_.campaign;
                    rt.ResetForNewCampaign(0, 1);
                    ScenarioNewGame();
                    rt.active = true;
                    rt.loaded_from_hat = false;
                }
            }

            if (!wait_for_campaign_reset &&
                server->game_started != 0 &&
                this->director_.players != nullptr &&
                this->director_.players->CountHumanPlayers() == 0 &&
                server->FileList.empty()) {
                server->ProcessPlayers();
                return false;
            }

            server->map_elapsed_time += server->game_tic_time * 16;
            server->map_elapsed_time2 += server->game_tic_time * 16;

            uint32_t map_duration_sec = 0x7FFFFFFFu;
            if (!this->director_.server_config.map_durations.empty() &&
                this->director_.server_config.current_map_index < static_cast<uint32_t>(IntSize(this->director_.server_config.map_durations))) {
                map_duration_sec = this->director_.server_config.map_durations[this->director_.server_config.current_map_index];
            }

            if (map_duration_sec != 0x7FFFFFFFu) {
                int64_t target_time = static_cast<int64_t>(map_duration_sec) * 1000;
                int64_t time_diff = target_time - static_cast<int64_t>(server->map_elapsed_time);

#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                if (time_diff <= INT32_MAX && time_diff >= INT32_MIN) {
                    NotifyAboutMapRotation(static_cast<int32_t>(time_diff), server->game_tic_time);
                }
#else
                if (time_diff < 660000 && time_diff > 1000) {
                    int32_t tick_interval = server->game_tic_time * 16;
                    int32_t rem_ms = static_cast<int32_t>(time_diff);
                    if ((rem_ms % 60000) < tick_interval) {
                        if (this->director_.server_config.gameType == GAME_TYPE_COOPERATIVE ||
                            this->director_.server_config.gameType == GAME_TYPE_ARENA) {
                            this->director_.net_main.SendTeamNotify(0x0C, rem_ms / 1000, nullptr);
                        }
                    }
                    if (rem_ms < 60000 && (rem_ms % 15000) < tick_interval) {
                        if (this->director_.server_config.gameType == GAME_TYPE_COOPERATIVE ||
                            this->director_.server_config.gameType == GAME_TYPE_ARENA) {
                            this->director_.net_main.SendTeamNotify(0x0C, rem_ms / 1000, nullptr);
                        }
                    }
                }
#endif

                if (time_diff <= static_cast<int64_t>(server->game_tic_time) * 16 && server->game_started == 0) {
                    this->director_.server_config.current_map_index++;
                    int32_t size = IntSize(this->director_.server_config.map_durations);
                    if (size <= 0 || this->director_.server_config.current_map_index >= static_cast<uint32_t>(size)) {
                        this->director_.server_config.current_map_index = 0;
                    }

                    if (this->director_.server_config.gameType == GAME_TYPE_ARENA) {
                        server->SendArenaResults();
                    }

                    server->SignalGameStart(0);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                    MapRotation();
#endif
                    if (server->map_reload_requested) {
                        server->map_reload_requested = false;
                        return false;
                    }
                }
            }

            uint32_t timeout_threshold = this->director_.server_config.arena_time_limit * 60000;
            if (timeout_threshold <= static_cast<uint32_t>(server->map_elapsed_time2)) {
                if (this->director_.server_config.gameType == GAME_TYPE_ARENA && server->game_started == 0) {
                    server->ResetArenaRound(2);
                }
            }
        }

        int32_t desired_time = server->last_tic_time + (server->game_tic_counter + 1) * server->game_tic_time;
        int32_t sleep_time = desired_time - static_cast<int32_t>(GetTicksMs());
        if (sleep_time > 1) {
            SleepMs(sleep_time - 1);
        }
    } else {
        SleepMs(1);
    }

    this->director_.net_local.ProcessConnections();
    this->director_.net_main.ProcessConnections();
    return true;
}

int ServerRunner::Run() {
    tangar_crash::EnsureThreadStackGuarantee();
    ScopedDirector guard(&this->director_);
    if (!this->initialized_) {
        std::string err;
        if (!this->Initialize(&err)) {
            if (!err.empty()) {
                Printf("ServerRunner init error: %s", err.c_str());
                tangar_crash::LogHostEvent("Tenant init error (cfg=%s): %s",
                                           this->options_.cfg_path.c_str(), err.c_str());
            }
            return 1;
        }
    }

    this->running_.store(true);
    this->should_exit_ = false;

    int exit_code = 0;
    try {
        while (!this->should_exit_ && !this->stop_requested_.load()) {
            if (!this->StartServerSession()) {
                exit_code = 1;
                tangar_crash::LogHostEvent("Tenant server_id=%u failed StartServerSession",
                                           static_cast<unsigned>(this->director_.server_config.server_id));
                break;
            }

            while (this->StepTick()) {
            }

            const bool one_map = (this->director_.config.ServerFlags & SVF_ONEMAP) != 0;
            this->TeardownServerSession();

            if (one_map) {
                this->should_exit_ = true;
            }
        }
    } catch (const std::exception& ex) {
        exit_code = 1;
        std::string reason = StrFormat("Unhandled std::exception in ServerRunner::Run (server_id=%u): %s",
                                       static_cast<unsigned>(this->director_.server_config.server_id),
                                       ex.what());
        tangar_crash::LogHostEvent("%s", reason.c_str());
        tangar_crash::WriteDiagnostic(reason.c_str());
        this->TeardownServerSession();
    } catch (...) {
        exit_code = 1;
        std::string reason = StrFormat("Unhandled unknown C++ exception in ServerRunner::Run (server_id=%u)",
                                       static_cast<unsigned>(this->director_.server_config.server_id));
        tangar_crash::LogHostEvent("%s", reason.c_str());
        tangar_crash::WriteDiagnostic(reason.c_str());
        this->TeardownServerSession();
    }

    this->director_.config.ExitingCleanly = true;
    tangar_ctl::StopControlThread();
    ReleaseServerInstanceMutex();
    this->running_.store(false);
    tangar_crash::LogHostEvent("Tenant server_id=%u exited (rc=%d, should_exit=%d, stop_requested=%d)",
                               static_cast<unsigned>(this->director_.server_config.server_id),
                               exit_code,
                               this->should_exit_ ? 1 : 0,
                               this->stop_requested_.load() ? 1 : 0);
    return exit_code;
}

void ServerRunner::RequestStop() {
    this->stop_requested_.store(true);
}

// ============================================================================
// MultiTenantHost
// ============================================================================

MultiTenantHost::~MultiTenantHost() {
    this->RequestStopAll("MultiTenantHost::~MultiTenantHost");
    this->WaitAll();
}

ServerRunner* MultiTenantHost::AddTenant(const ServerRunnerOptions& options, IServerUI* custom_ui) {
    auto slot = std::make_unique<TenantSlot>();
    IServerUI* ui = custom_ui;
    TenantBridgeUI* bridge = nullptr;
    if (ui == nullptr) {
        auto owned = std::make_unique<TenantBridgeUI>(options.echo_console);
        bridge = owned.get();
        ui = bridge;
        slot->owned_ui = std::move(owned);
    }

    slot->runner = std::make_unique<ServerRunner>(options, ui);
    if (bridge != nullptr) {
        bridge->BindRunner(slot->runner.get());
    }
    slot->runner->SetAllLogCallback([this](uint32_t server_id, const std::string& line) {
        this->RecordMergedServerLine(server_id, line);
    });
    slot->runner->SetChatLogCallback([this](uint32_t server_id, const std::string& line) {
        this->RecordMergedChatLine(server_id, line);
    });

    ServerRunner* raw = slot->runner.get();
    this->tenants_.push_back(std::move(slot));
    return raw;
}

bool MultiTenantHost::InitializeAll(std::string* error_out) {
    // Detect tenants sharing the same config directory so default filenames
    // like server_state.dat can be disambiguated per tenant without breaking
    // per-directory layouts (e.g. Server1\server.cfg + Server2\server.cfg).
    std::vector<std::string> dirs;
    dirs.reserve(this->tenants_.size());
    for (const auto& slot : this->tenants_) {
        const std::string& raw_cfg = slot->runner->GetOptions().cfg_path;
        std::string cfg = raw_cfg.empty() ? "server.cfg" : raw_cfg;
        std::error_code ec;
        std::filesystem::path parent = std::filesystem::absolute(std::filesystem::path(cfg), ec)
            .lexically_normal().parent_path();
        std::string dir = parent.empty() ? NormalizeDirectoryPath(GetExeDirectory())
                                         : NormalizeDirectoryPath(parent.string());
        dirs.push_back(dir);
    }

    for (size_t i = 0; i < this->tenants_.size(); ++i) {
        bool shared = false;
        for (size_t j = 0; j < this->tenants_.size(); ++j) {
            if (i != j && _stricmp(dirs[i].c_str(), dirs[j].c_str()) == 0) {
                shared = true;
                break;
            }
        }
        this->tenants_[i]->runner->SetSharedBaseDir(shared);
    }

    for (auto& slot : this->tenants_) {
        std::string err;
        if (!slot->runner->Initialize(&err)) {
            if (error_out != nullptr) {
                *error_out = err;
            }
            return false;
        }
    }
    return true;
}

bool MultiTenantHost::StartAll(std::string* error_out) {
    if (!this->InitializeAll(error_out)) {
        return false;
    }

    for (auto& slot : this->tenants_) {
        TenantSlot* raw_slot = slot.get();
        slot->thread = std::thread([raw_slot]() {
            raw_slot->exit_code = raw_slot->runner->Run();
        });
    }
    return true;
}

void MultiTenantHost::SetNotifyCallbackAll(std::function<void()> cb) {
    for (auto& slot : this->tenants_) {
        if (slot->runner) {
            slot->runner->SetNotifyCallback(cb);
        }
    }
}

bool MultiTenantHost::AnyRunning() const {
    for (const auto& slot : this->tenants_) {
        if (slot->runner && slot->runner->IsRunning()) {
            return true;
        }
    }
    return false;
}

bool MultiTenantHost::IsStopRequested() const {
    return this->stop_requested_.load();
}

void MultiTenantHost::RequestStopAll(const char* reason) {
    const bool first = !this->stop_requested_.exchange(true);
    if (first) {
        tangar_crash::LogHostEvent("MultiTenantHost::RequestStopAll triggered (reason=%s, tenants=%zu)",
                                   reason != nullptr ? reason : "unspecified",
                                   this->tenants_.size());
    }
    for (auto& slot : this->tenants_) {
        if (slot->runner) {
            slot->runner->RequestStop();
        }
    }
}

namespace {

#ifdef _WIN32
__declspec(noinline) bool SaveSingleTenantCharactersSEH(Director* dir) {
    if (dir == nullptr) {
        return false;
    }
    Director* prev = g_Director;
    g_Director = dir;
    bool ok = false;
    __try {
        if (dir->config.MapLoaded && dir->server != nullptr && dir->players != nullptr) {
            for (auto it = dir->players->list.begin(); it != dir->players->list.end();) {
                Player* player = *it++;
                if (player == nullptr || player->is_ai != 0 || player->main_unit == nullptr) {
                    continue;
                }
                dir->server->SaveCharacter(player->main_unit);
            }
            ok = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    g_Director = prev;
    return ok;
}
#endif

} // namespace

void MultiTenantHost::EmergencySaveAllTenants() {
#ifdef _WIN32
    for (const auto& slot : this->tenants_) {
        if (!slot || !slot->runner) {
            continue;
        }
        Director* dir = &slot->runner->GetDirector();
        SaveSingleTenantCharactersSEH(dir);
    }
#endif
}

int MultiTenantHost::WaitAll() {
    int rc = 0;
    for (auto& slot : this->tenants_) {
        if (slot->thread.joinable()) {
            slot->thread.join();
        }
        if (slot->exit_code != 0) {
            rc = slot->exit_code;
        }
    }
    return rc;
}

ServerRunner* MultiTenantHost::GetTenant(size_t index) const {
    if (index >= this->tenants_.size()) {
        return nullptr;
    }
    return this->tenants_[index]->runner.get();
}

void MultiTenantHost::RecordMergedServerLine(uint32_t server_id, const std::string& line) {
    std::lock_guard<std::mutex> lock(this->merged_logs_mutex_);
    MergedTenantLogEntry entry;
    entry.seq = this->next_merged_server_seq_++;
    entry.server_id = server_id;
    entry.text = line;
    this->merged_server_logs_.push_back(std::move(entry));
    if (this->merged_server_logs_.size() > kMaxMergedLogLines) {
        this->merged_server_logs_.pop_front();
    }
}

std::vector<MergedTenantLogEntry> MultiTenantHost::GetMergedServerLogsSince(uint64_t after_seq) const {
    std::lock_guard<std::mutex> lock(this->merged_logs_mutex_);
    std::vector<MergedTenantLogEntry> out;
    for (const MergedTenantLogEntry& entry : this->merged_server_logs_) {
        if (entry.seq > after_seq) {
            out.push_back(entry);
        }
    }
    return out;
}

void MultiTenantHost::RecordMergedChatLine(uint32_t server_id, const std::string& line) {
    std::lock_guard<std::mutex> lock(this->merged_logs_mutex_);
    MergedTenantLogEntry entry;
    entry.seq = this->next_merged_chat_seq_++;
    entry.server_id = server_id;
    entry.text = line;
    this->merged_chat_logs_.push_back(std::move(entry));
    if (this->merged_chat_logs_.size() > kMaxMergedLogLines) {
        this->merged_chat_logs_.pop_front();
    }
}

std::vector<MergedTenantLogEntry> MultiTenantHost::GetMergedChatLogsSince(uint64_t after_seq) const {
    std::lock_guard<std::mutex> lock(this->merged_logs_mutex_);
    std::vector<MergedTenantLogEntry> out;
    for (const MergedTenantLogEntry& entry : this->merged_chat_logs_) {
        if (entry.seq > after_seq) {
            out.push_back(entry);
        }
    }
    return out;
}
