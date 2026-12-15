#pragma once

// Shared opt-in network debug logger (--net-log=DIRECTORY).
// Each Sink writes to its own file under DIRECTORY (e.g. server.log, client.log,
// hat.log) with mutex serialization and best-effort error handling.

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>

namespace netlog {

class Sink {
public:
    using PrefixTagFn = std::string (*)();
    using LogDirFn = std::string (*)();

    static constexpr size_t kDefaultHexCap = 400;

    explicit Sink(const char* filename, const char* session_label = "session");
    ~Sink();

    Sink(const Sink&) = delete;
    Sink& operator=(const Sink&) = delete;

    void SetPrefixTagFn(PrefixTagFn fn);
    void SetLogDirFn(LogDirFn fn);

    void LogV(const char* dir, const char* fmt, va_list args);
    void LogF(const char* dir, const char* fmt, ...);
    void HexV(const char* dir, const void* data, size_t len, const char* fmt, va_list args);
    void Hex(const char* dir, const void* data, size_t len, const char* fmt, ...);

    // Invokes `fn(file)` while holding the sink mutex if logging is enabled,
    // after writing the standard timestamp/tag/dir prefix.
    void WithLockedPrefix(const char* dir, const std::function<void(FILE*)>& fn);

    static void DumpHex(FILE* f, const uint8_t* data, size_t len, size_t cap = kDefaultHexCap);

private:
    void OpenFileLocked();
    void WritePrefixLocked(const char* dir);

    std::string filename_;
    std::string session_label_;
    PrefixTagFn prefix_tag_fn_ = nullptr;
    LogDirFn log_dir_fn_ = nullptr;
    std::mutex mutex_;
    FILE* file_ = nullptr;
    bool tried_ = false;
};

// Shared HAT packet-logging sink (<dir>\hat.log).
Sink& HatSink();

} // namespace netlog
