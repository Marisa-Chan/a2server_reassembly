#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "director.h"
#include "server_controls.h"

class IServerUI;

struct ServerRunnerOptions {
    std::string cfg_path = "server.cfg";
    std::string map_override;
    bool multi_tenant = false;
    bool perf_enabled = false;
};

// Self-contained dedicated server runner that drives a single Director without
// MainWindow, VisServerScreen, mouse/GDI/SDL, or Win32 message-loop coupling.
class ServerRunner {
public:
    explicit ServerRunner(const ServerRunnerOptions& options, IServerUI* ui = nullptr);
    ~ServerRunner();

    ServerRunner(const ServerRunner&) = delete;
    ServerRunner& operator=(const ServerRunner&) = delete;

    Director& GetDirector() { return this->director_; }
    const Director& GetDirector() const { return this->director_; }
    ServerControls& GetControls() { return this->controls_; }
    const ServerRunnerOptions& GetOptions() const { return this->options_; }

    // Parse config, validate/create ChrBase, acquire per-server instance mutex,
    // and start the tenant's control-directory watcher thread.
    bool Initialize(std::string* error_out = nullptr);

    // Run the full dedicated server loop (start -> load map -> tick -> reload -> shutdown).
    // Returns 0 on clean shutdown, non-zero on error.
    int Run();

    // Thread-safe graceful stop request.
    void RequestStop();

    bool IsRunning() const { return this->running_.load(); }

private:
    bool EnsureChrBaseDirectory(std::string* error_out);
    bool StartServerSession();
    void TeardownServerSession();
    std::string SelectCurrentMap() const;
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
};
