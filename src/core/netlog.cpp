#include "core/netlog.h"

#include <windows.h>

#include <cstring>

#include "core/fs_util.h"

namespace netlog {

namespace {

std::string ParseNetLogDirFromCommandLine() {
    const char* cli = GetCommandLineA();
    if (cli == nullptr) {
        return "";
    }
    const char* flag = std::strstr(cli, "--net-log=");
    if (flag != nullptr) {
        flag += std::strlen("--net-log=");
    } else {
        flag = std::strstr(cli, "--net-log ");
        if (flag == nullptr) {
            return "";
        }
        flag += std::strlen("--net-log ");
        while (*flag == ' ' || *flag == '\t') {
            ++flag;
        }
    }

    if (*flag == '"') {
        ++flag;
        const char* end = std::strchr(flag, '"');
        return end != nullptr ? std::string(flag, static_cast<size_t>(end - flag)) : std::string(flag);
    }

    std::string dir;
    while (*flag != '\0' && *flag != ' ' && *flag != '\t' && *flag != '"') {
        dir.push_back(*flag++);
    }
    return dir;
}

} // namespace

Sink::Sink(const char* filename, const char* session_label)
    : filename_(filename != nullptr ? filename : "net.log")
    , session_label_(session_label != nullptr ? session_label : "session") {
}

Sink::~Sink() {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->file_ != nullptr) {
        std::fclose(this->file_);
        this->file_ = nullptr;
    }
}

void Sink::SetPrefixTagFn(PrefixTagFn fn) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->prefix_tag_fn_ = fn;
}

void Sink::SetLogDirFn(LogDirFn fn) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->log_dir_fn_ = fn;
}

void Sink::OpenFileLocked() {
    if (this->tried_) {
        return;
    }
    this->tried_ = true;

    std::string dir = (this->log_dir_fn_ != nullptr) ? this->log_dir_fn_() : ParseNetLogDirFromCommandLine();
    if (dir.empty()) {
        return;
    }

    std::string path = dir + "\\" + this->filename_;
    size_t slash = path.find_last_of("\\/");
    if (slash != std::string::npos) {
        FsCreateDirectory(path.substr(0, slash).c_str());
    }

    this->file_ = std::fopen(path.c_str(), "a");
    if (this->file_ == nullptr) {
        return;
    }

    SYSTEMTIME tm = {};
    GetLocalTime(&tm);
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH - 1);
    std::fprintf(this->file_, "=== %s start %04u-%02u-%02u %02u:%02u:%02u pid=%lu exe=%s ===\n",
                 this->session_label_.c_str(),
                 tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond,
                 GetCurrentProcessId(), exe);
    std::fflush(this->file_);
}

void Sink::WritePrefixLocked(const char* dir) {
    SYSTEMTIME tm = {};
    GetLocalTime(&tm);
    std::string tag = (this->prefix_tag_fn_ != nullptr) ? this->prefix_tag_fn_() : "";
    if (!tag.empty()) {
        std::fprintf(this->file_, "[%02u:%02u:%02u.%03u] %s%-8s ",
                     tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds, tag.c_str(), dir);
    } else {
        std::fprintf(this->file_, "[%02u:%02u:%02u.%03u] %-8s ",
                     tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds, dir);
    }
}

void Sink::LogV(const char* dir, const char* fmt, va_list args) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->OpenFileLocked();
    if (this->file_ == nullptr) {
        return;
    }

    this->WritePrefixLocked(dir);
    std::vfprintf(this->file_, fmt, args);
    std::fputc('\n', this->file_);
    std::fflush(this->file_);
}

void Sink::LogF(const char* dir, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    this->LogV(dir, fmt, args);
    va_end(args);
}

void Sink::HexV(const char* dir, const void* data, size_t len, const char* fmt, va_list args) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->OpenFileLocked();
    if (this->file_ == nullptr) {
        return;
    }

    this->WritePrefixLocked(dir);
    std::vfprintf(this->file_, fmt, args);
    std::fprintf(this->file_, " (%u bytes)\n", static_cast<unsigned>(len));
    DumpHex(this->file_, static_cast<const uint8_t*>(data), len, kDefaultHexCap);
    std::fflush(this->file_);
}

void Sink::Hex(const char* dir, const void* data, size_t len, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    this->HexV(dir, data, len, fmt, args);
    va_end(args);
}

void Sink::WithLockedPrefix(const char* dir, const std::function<void(FILE*)>& fn) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->OpenFileLocked();
    if (this->file_ == nullptr) {
        return;
    }
    this->WritePrefixLocked(dir);
    fn(this->file_);
    std::fflush(this->file_);
}

void Sink::DumpHex(FILE* f, const uint8_t* data, size_t len, size_t cap) {
    size_t show = len < cap ? len : cap;
    for (size_t i = 0; i < show; i += 16) {
        std::fprintf(f, "             %04x  ", static_cast<unsigned>(i));
        for (size_t j = 0; j < 16; j++) {
            if (i + j < show) {
                std::fprintf(f, "%02x ", data[i + j]);
            } else {
                std::fputs("   ", f);
            }
        }
        std::fputs(" |", f);
        for (size_t j = 0; j < 16 && i + j < show; j++) {
            uint8_t c = data[i + j];
            std::fputc(c >= 0x20 && c < 0x7f ? c : '.', f);
        }
        std::fputs("|\n", f);
    }
    if (len > cap) {
        std::fprintf(f, "             ... (%u more bytes)\n", static_cast<unsigned>(len - cap));
    }
}

Sink& HatSink() {
    static Sink sink("hat.log", "hat session");
    return sink;
}

} // namespace netlog
