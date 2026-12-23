#include "utils.h"
#include "config.h"
#include "core/fs_util.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <mutex>

using namespace std;

bool FileExists(const string& filename)
{
    return FsIsRegularFile(filename.c_str());
}

bool Directory::Open(const string& what)
{
    this->Close();
    std::error_code ec;
    const std::filesystem::path dir_path(FsResolvePath(what));
    this->it = std::filesystem::directory_iterator(dir_path, ec);
    if (ec) {
        this->is_open = false;
        return false;
    }
    this->is_open = true;
    return true;
}

bool Directory::Read(DirectoryEntry& where)
{
    if (!this->is_open) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::directory_iterator end;
    while (this->it != end) {
        const std::string name = this->it->path().filename().string();
        this->it.increment(ec);
        if (ec) {
            this->Close();
            return false;
        }
        if (!name.empty() && name[0] == '.') {
            continue;
        }
        where.name = name;
        return true;
    }
    return false;
}

void Directory::Close()
{
    this->it = std::filesystem::directory_iterator();
    this->is_open = false;
}

Directory::~Directory()
{
    this->Close();
}

Directory::Directory()
{
    this->is_open = false;
}

namespace {

std::mutex g_hat_printf_mutex;
HatLogCallback g_hat_log_callback;
bool g_hat_echo_stdout = true;

void EmitHatLog(uint32_t level, const std::string& out)
{
    HatLogCallback cb;
    {
        std::lock_guard<std::mutex> lock(g_hat_printf_mutex);
        if (g_hat_echo_stdout) {
            std::fwrite(out.data(), 1, out.size(), stdout);
            std::fflush(stdout);
        }

        if (!Config::LogFile.empty()) {
            const std::string resolved_log = FsResolvePath(Config::LogFile);
            FsCreateParentDirectories(resolved_log);
            FILE* f_log = std::fopen(resolved_log.c_str(), "a");
            if (f_log != nullptr) {
                std::fwrite(out.data(), 1, out.size(), f_log);
                std::fclose(f_log);
            }
        }

        cb = g_hat_log_callback;
    }

    if (cb) {
        cb(level, out);
    }
}

} // namespace

void SetHatLogCallback(HatLogCallback cb, bool echo_stdout)
{
    std::lock_guard<std::mutex> lock(g_hat_printf_mutex);
    g_hat_log_callback = std::move(cb);
    g_hat_echo_stdout = echo_stdout;
}

namespace hat_detail {

void PrintfC(uint32_t level, const char* format, ...)
{
    if (Config::LogLevel < level || format == nullptr) {
        return;
    }

    va_list list;
    va_start(list, format);
    va_list copy;
    va_copy(copy, list);
    int needed = vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    if (needed < 0) {
        va_end(list);
        return;
    }
    std::string line(static_cast<size_t>(needed), '\0');
    vsnprintf(&line[0], static_cast<size_t>(needed) + 1, format, list);
    va_end(list);

    time_t t;
    struct tm* tm;
    time(&t);
    tm = localtime(&t);

    char ts[64];
    std::snprintf(ts, sizeof(ts), "[%2u.%02u.%04u %2u:%02u:%02u] ",
                  tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900,
                  tm->tm_hour, tm->tm_min, tm->tm_sec);
    EmitHatLog(level, std::string(ts) + line);
}

void PrintfTC(uint32_t level, const char* format, ...)
{
    if (Config::LogLevel < level || format == nullptr) {
        return;
    }

    va_list list;
    va_start(list, format);
    va_list copy;
    va_copy(copy, list);
    int needed = vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    if (needed < 0) {
        va_end(list);
        return;
    }
    std::string line(static_cast<size_t>(needed), '\0');
    vsnprintf(&line[0], static_cast<size_t>(needed) + 1, format, list);
    va_end(list);

    EmitHatLog(level, line);
}

} // namespace hat_detail
