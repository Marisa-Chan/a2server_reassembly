#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "director.h"
#include "server_controls.h"

class IServerUI;

struct ServerRunnerOptions {
    std::string cfg_path = "server.cfg";
    std::string map_override;
    bool multi_tenant = false;
    bool perf_enabled = false;
    bool echo_console = false;
};

struct TenantLogEntry {
    uint64_t seq = 0;
    ServerLogCategory category = ServerLogCategory::kAll;
    std::string text;
};

struct MergedTenantLogEntry {
    uint64_t seq = 0;
    uint32_t server_id = 0;
    std::string text;
};

// Thread-safe read-only snapshot published periodically by a running tenant so
// external UI/admin threads can inspect server state without locking sim ticks.
struct TenantUiSnapshot {
    uint32_t server_id = 0;
    int32_t default_shutdown_delay = 1;
    std::string cfg_path;
    std::string title;
    ServerStatusSnapshot status;
    std::vector<ServerPlayerEntry> players;
    std::unordered_map<uint16_t, ServerPlayerDetails> player_details;
    ServerControlState control_state;
};

// Self-contained dedicated server runner that drives a single Director without
// MainWindow, VisServerScreen, mouse/GDI/SDL, or Win32 message-loop coupling.
class ServerRunner {
public:
    using ControlCommand = std::function<void(ServerControls&)>;

    explicit ServerRunner(const ServerRunnerOptions& options, IServerUI* ui = nullptr);
    ~ServerRunner();

    ServerRunner(const ServerRunner&) = delete;
    ServerRunner& operator=(const ServerRunner&) = delete;

    Director& GetDirector() { return this->director_; }
    const Director& GetDirector() const { return this->director_; }
    ServerControls& GetControls() { return this->controls_; }
    const ServerRunnerOptions& GetOptions() const { return this->options_; }
    void SetSharedBaseDir(bool shared) { this->director_.shared_base_dir = shared; }

    // Parse config, validate/create ChrBase, acquire per-server instance mutex,
    // and start the tenant's control-directory watcher thread.
    bool Initialize(std::string* error_out = nullptr);

    // Run the full dedicated server loop (start -> load map -> tick -> reload -> shutdown).
    // Returns 0 on clean shutdown, non-zero on error.
    int Run();

    // Thread-safe graceful stop request.
    void RequestStop();

    // Thread-safe operator command queue (drained on this tenant's tick thread).
    void PostCommand(ControlCommand cmd);

    // Thread-safe read of the latest published UI snapshot.
    TenantUiSnapshot GetSnapshot() const;

    // Thread-safe read of buffered all-messages entries with seq > after_seq.
    std::vector<TenantLogEntry> GetLogsSince(uint64_t after_seq) const;

    // Thread-safe read of buffered player-chat entries with seq > after_seq.
    std::vector<TenantLogEntry> GetChatLogsSince(uint64_t after_seq) const;

    // Optional wake callback invoked whenever new logs or titles arrive.
    void SetNotifyCallback(std::function<void()> cb);

    // Optional callback invoked whenever any log line is recorded.
    void SetAllLogCallback(std::function<void(uint32_t server_id, const std::string& line)> cb);

    // Optional callback invoked whenever a player chat line is recorded.
    void SetChatLogCallback(std::function<void(uint32_t server_id, const std::string& line)> cb);

    // Called by the attached IServerUI bridge on title/log updates.
    void RecordTitle(const std::string& title);
    void RecordLogLine(ServerLogCategory category, const std::string& line);

    bool IsRunning() const { return this->running_.load(); }

private:
    bool EnsureChrBaseDirectory(std::string* error_out);
    bool StartServerSession();
    void TeardownServerSession();
    std::string SelectCurrentMap() const;
    void DrainCommands();
    bool StepTick();
    void RefreshUI();

    ServerRunnerOptions options_;
    Director director_;
    ServerControls controls_;
    IServerUI* ui_ = nullptr;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    bool initialized_ = false;
    bool should_exit_ = false;

    mutable std::mutex command_mutex_;
    std::deque<ControlCommand> pending_commands_;

    mutable std::mutex snapshot_mutex_;
    TenantUiSnapshot snapshot_;
    uint64_t next_log_seq_ = 1;
    std::deque<TenantLogEntry> recent_logs_;
    uint64_t next_chat_log_seq_ = 1;
    std::deque<TenantLogEntry> recent_chat_logs_;
    std::function<void()> notify_cb_;
    std::function<void(uint32_t, const std::string&)> all_log_cb_;
    std::function<void(uint32_t, const std::string&)> chat_log_cb_;
};

// Supervises one or more ServerRunner tenants on dedicated worker threads in a
// single process, sharing read-only game assets while keeping all mutable state
// isolated inside each tenant's Director.
class MultiTenantHost {
public:
    MultiTenantHost() = default;
    ~MultiTenantHost();

    MultiTenantHost(const MultiTenantHost&) = delete;
    MultiTenantHost& operator=(const MultiTenantHost&) = delete;

    // Register a new tenant (creates an internal thread-safe headless bridge UI
    // unless a custom IServerUI is provided).
    ServerRunner* AddTenant(const ServerRunnerOptions& options, IServerUI* custom_ui = nullptr);

    // Initialize all tenants sequentially (failing fast on config/mutex errors).
    bool InitializeAll(std::string* error_out = nullptr);

    // Spawn one worker thread per initialized tenant (calls InitializeAll if needed).
    bool StartAll(std::string* error_out = nullptr);

    // Set a wake callback on all registered tenants.
    void SetNotifyCallbackAll(std::function<void()> cb);

    // True if at least one tenant thread is still running.
    bool AnyRunning() const;

    // True if RequestStopAll() has been called (e.g. via Ctrl+C or window close).
    bool IsStopRequested() const;

    // Request graceful shutdown of every running tenant.
    void RequestStopAll(const char* reason = nullptr);

    // Best-effort emergency character save across all active tenants (for crash filter).
    void EmergencySaveAllTenants();

    // Block until all tenant threads exit. Returns 0 if every tenant exited cleanly.
    int WaitAll();

    size_t TenantCount() const { return this->tenants_.size(); }
    ServerRunner* GetTenant(size_t index) const;

    // Thread-safe read of merged server logs (all messages) across all tenants with seq > after_seq.
    std::vector<MergedTenantLogEntry> GetMergedServerLogsSince(uint64_t after_seq) const;

    // Thread-safe read of merged player chat entries across all tenants with seq > after_seq.
    std::vector<MergedTenantLogEntry> GetMergedChatLogsSince(uint64_t after_seq) const;

private:
    void RecordMergedServerLine(uint32_t server_id, const std::string& line);
    void RecordMergedChatLine(uint32_t server_id, const std::string& line);

    struct TenantSlot {
        std::unique_ptr<IServerUI> owned_ui;
        std::unique_ptr<ServerRunner> runner;
        std::thread thread;
        int exit_code = 0;
    };

    mutable std::mutex merged_logs_mutex_;
    uint64_t next_merged_server_seq_ = 1;
    std::deque<MergedTenantLogEntry> merged_server_logs_;
    uint64_t next_merged_chat_seq_ = 1;
    std::deque<MergedTenantLogEntry> merged_chat_logs_;
    std::vector<std::unique_ptr<TenantSlot>> tenants_;
    std::atomic<bool> stop_requested_{false};
};
