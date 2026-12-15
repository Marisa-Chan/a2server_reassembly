#pragma once

// Embeddable HAT server lifecycle facade for running redhat inside a host
// process (e.g. rea2st --hat) without leaking HAT internal headers or
// taking over process-global hooks.

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct HatLogEntry {
    uint64_t seq = 0;
    uint32_t level = 0;
    std::string text;
};

struct HatServerSummary {
    uint32_t server_id = 0;
    std::string name;
    std::string address;
    bool connected = false;
    bool active = false;
    std::string map_name;
    uint32_t player_count = 0;
    std::vector<std::string> player_names;
};

struct HatUiSnapshot {
    std::string cfg_path;
    std::string listen_address;
    uint16_t client_port = 0;
    uint16_t server_port = 0;
    std::string db_type;
    bool running = false;
    uint32_t total_players = 0;
    std::vector<HatServerSummary> servers;
};

struct HatRunnerOptions {
    std::string cfg_path = "redhat.cfg";
    bool echo_console = false;
    bool init_winsock = false;
};

class HatRunner {
public:
    explicit HatRunner(const HatRunnerOptions& options);
    ~HatRunner();

    HatRunner(const HatRunner&) = delete;
    HatRunner& operator=(const HatRunner&) = delete;

    // Synchronously parse redhat.cfg, open SQL DB, unlock logins, load/write
    // thresholds, restore relics if configured, and bind listening sockets.
    bool Initialize(std::string* error_out = nullptr);

    // Spawn the background HAT event-loop thread.
    bool Start();

    // Signal the HAT loop to exit (non-blocking).
    void RequestStop();

    // Wait for the HAT thread to stop and close sockets/database cleanly.
    void Wait();

    bool IsRunning() const { return this->running_.load(); }
    bool IsStopRequested() const { return this->stop_requested_.load(); }

    // Server config paths declared via `Config = "..."` inside [Server.N] sections
    // of redhat.cfg / redhat_servers.cfg (populated after Initialize()).
    std::vector<std::string> GetConfiguredServerConfigs() const;

    HatUiSnapshot GetSnapshot() const;
    std::vector<HatLogEntry> GetLogsSince(uint64_t after_seq) const;
    void SetNotifyCallback(std::function<void()> cb);

private:
    void ThreadMain();
    void RecordLog(uint32_t level, const std::string& formatted_line);
    void PublishSnapshot();

    HatRunnerOptions options_;
    bool initialized_ = false;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::thread thread_;

    mutable std::mutex state_mutex_;
    HatUiSnapshot snapshot_;
    uint64_t next_log_seq_ = 1;
    std::deque<HatLogEntry> recent_logs_;
    std::function<void()> notify_cb_;
};
