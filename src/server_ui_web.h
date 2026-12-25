#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

class HatRunner;
class MultiTenantHost;

// Embedded local HTTP server providing a browser-based operator UI for
// single-tenant, multi-tenant, and HAT+server dedicated runs.
// Uses standard sockets (Winsock on Windows, BSD sockets on POSIX) with zero
// Win32 UI dependencies.
class WebServerUI {
public:
    WebServerUI(MultiTenantHost& host,
                HatRunner* hat_runner,
                std::string bind_addr,
                uint16_t port);
    ~WebServerUI();

    WebServerUI(const WebServerUI&) = delete;
    WebServerUI& operator=(const WebServerUI&) = delete;

    // Bind listening socket and start the background HTTP accept loop.
    bool Start(std::string* error_out = nullptr);

    // Signal the background loop to exit and join its thread.
    void Stop();

    bool IsRunning() const { return this->running_.load(); }
    uint16_t GetPort() const { return this->bound_port_; }
    std::string GetUrl() const;

private:
    void ThreadMain();
    void HandleClient(uintptr_t client_socket_raw, const std::string& peer_addr);

    std::string HandleGetState() const;
    std::string HandleGetLogs(const std::string& query) const;
    std::string HandlePostAction(const std::string& body, const std::string& peer_addr, int32_t* out_status);

    MultiTenantHost& host_;
    HatRunner* hat_runner_ = nullptr;
    std::string bind_addr_;
    uint16_t requested_port_ = 8080;
    uint16_t bound_port_ = 0;

    uintptr_t listen_socket_ = ~static_cast<uintptr_t>(0);
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::thread thread_;
};
