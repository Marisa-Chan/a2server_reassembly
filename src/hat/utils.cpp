#include "utils.h"
#include "config.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>

using namespace std;

bool FileExists(const string& filename)
{
    ifstream f_temp;
    f_temp.open(filename.c_str(), ios::in | ios::binary);
    if (!f_temp.is_open()) {
        return false;
    }
    f_temp.close();
    return true;
}

bool Directory::Open(const string& what)
{
    this->Close();
    this->directory = opendir(what.c_str());
    if (!this->directory) {
        return false;
    }
    return true;
}

bool Directory::Read(DirectoryEntry& where)
{
    if (!this->directory) {
        return false;
    }
    struct dirent* dp = readdir(this->directory);
    if (!dp) {
        return false;
    }
    if (dp->d_name[0] == '.') {
        return this->Read(where);
    }
    where.name.assign(dp->d_name);
    return true;
}

void Directory::Close()
{
    if (this->directory) {
        closedir(this->directory);
    }
    this->directory = NULL;
}

Directory::~Directory()
{
    this->Close();
}

Directory::Directory()
{
    this->directory = NULL;
}

namespace {

std::mutex g_hat_printf_mutex;
HatLogCallback g_hat_log_callback;
bool g_hat_echo_stdout = true;

void EmitHatLog(unsigned long level, const std::string& out)
{
    HatLogCallback cb;
    {
        std::lock_guard<std::mutex> lock(g_hat_printf_mutex);
        if (g_hat_echo_stdout) {
            std::fwrite(out.data(), 1, out.size(), stdout);
            std::fflush(stdout);
        }

        if (!Config::LogFile.empty()) {
            std::error_code ec;
            std::filesystem::path log_p(Config::LogFile);
            if (log_p.has_parent_path()) {
                std::filesystem::create_directories(log_p.parent_path(), ec);
            }
            FILE* f_log = std::fopen(Config::LogFile.c_str(), "a");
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

void PrintfC(unsigned long level, const char* format, ...)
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

void PrintfTC(unsigned long level, const char* format, ...)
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
