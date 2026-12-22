#include "core/netlog.h"

#include <chrono>
#include <cstring>
#include <ctime>

#include "core/datetime.h"
#include "core/fs_util.h"
#include "core/platform_compat.h"

namespace netlog {

namespace {

struct LocalTimeParts {
    int32_t year = 0;
    int32_t month = 0;
    int32_t day = 0;
    int32_t hour = 0;
    int32_t minute = 0;
    int32_t second = 0;
    int32_t ms = 0;
};

LocalTimeParts GetLocalTimeParts() {
    const auto now = std::chrono::system_clock::now();
    const auto ms_total = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    const std::time_t secs = static_cast<std::time_t>(ms_total / 1000);
    const int32_t ms = static_cast<int32_t>(ms_total % 1000);
    const std::tm tm = DateTime(secs).ToLocalTm();
    LocalTimeParts out;
    out.year = tm.tm_year + 1900;
    out.month = tm.tm_mon + 1;
    out.day = tm.tm_mday;
    out.hour = tm.tm_hour;
    out.minute = tm.tm_min;
    out.second = tm.tm_sec;
    out.ms = (ms >= 0) ? ms : (ms + 1000);
    return out;
}

std::string ParseNetLogDirFromCommandLine() {
#ifdef _WIN32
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
#else
    // TODO: Wire HatSink().SetLogDirFn() from parsed CLI args (or parse /proc/self/cmdline on Linux)
    // once command-line handling is unified across redhat and rea2s.
    return "";
#endif
}

std::string GetExePath() {
    char exe[512] = {};
#ifdef _WIN32
    ::GetModuleFileNameA(nullptr, exe, sizeof(exe) - 1);
#else
    ssize_t n = ::readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
    }
#endif
    return exe;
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

    std::string path = dir + "/" + this->filename_;
    size_t slash = path.find_last_of("\\/");
    if (slash != std::string::npos) {
        FsCreateDirectory(path.substr(0, slash).c_str());
    }

    this->file_ = std::fopen(path.c_str(), "a");
    if (this->file_ == nullptr) {
        return;
    }

    const LocalTimeParts tm = GetLocalTimeParts();
    const std::string exe = GetExePath();
    std::fprintf(this->file_, "=== %s start %04d-%02d-%02d %02d:%02d:%02d pid=%u exe=%s ===\n",
                 this->session_label_.c_str(),
                 tm.year, tm.month, tm.day, tm.hour, tm.minute, tm.second,
                 A2GetCurrentPid(), exe.c_str());
    std::fflush(this->file_);
}

void Sink::WritePrefixLocked(const char* dir) {
    const LocalTimeParts tm = GetLocalTimeParts();
    std::string tag = (this->prefix_tag_fn_ != nullptr) ? this->prefix_tag_fn_() : "";
    if (!tag.empty()) {
        std::fprintf(this->file_, "[%02d:%02d:%02d.%03d] %s%-8s ",
                     tm.hour, tm.minute, tm.second, tm.ms, tag.c_str(), dir);
    } else {
        std::fprintf(this->file_, "[%02d:%02d:%02d.%03d] %-8s ",
                     tm.hour, tm.minute, tm.second, tm.ms, dir);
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
