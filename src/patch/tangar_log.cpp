#include "tangar_log.h"
#include "../director.h"

#include "../core/charset.h"
#include "../game_app.h"
#include "../server_controls.h"
#include "../util.h"
#include "config_new.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>

// Writes one timestamped line to Config::LogFile (appended). Ported from
// srvmgr utils.cpp log_format; the KOI8/CP1251 output-encoding conversion
// is dropped (it only affected Cyrillic log text).
void log_format(const char* format, ...)
{
    char line[4096], l2[4096];
    va_list va;
    va_start(va, format);
    std::vsnprintf(line, sizeof(line) - 1, format, va);
    line[sizeof(line) - 1] = '\0';
    va_end(va);
#ifdef A2CLIENT
    if (g_isDosCP != 0) {
        Cp866ToCp1251(line, line);
    }
#endif
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t now_t = std::chrono::system_clock::to_time_t(now);
    struct tm local_tm{};
#ifdef _WIN32
    localtime_s(&local_tm, &now_t);
#else
    localtime_r(&now_t, &local_tm);
#endif
    std::snprintf(l2, sizeof(l2) - 1, "[%d.%.2d.%.4d %d:%.2d:%.2d.%.3d] %s",
                  local_tm.tm_mday, local_tm.tm_mon + 1, local_tm.tm_year + 1900,
                  local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec,
                  static_cast<int>(ms.count()), line);
    l2[sizeof(l2) - 1] = '\0';
    std::string log_path = (g_Director != nullptr)
        ? ResolveTenantPath(g_Director->config.LogFile, false)
        : std::string("server.log");
    std::filesystem::path log_p(log_path);
    if (log_p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(log_p.parent_path(), ec);
    }
    FILE* fp = fopen(log_path.c_str(), "a");
    if (fp != nullptr) {
        fprintf(fp, "%s", l2);
        fclose(fp);
    }
}

void LogString(const std::string& s)
{
    if (g_Director != nullptr && g_Director->config.ServerStarted) {
        PostConsoleLine(s.c_str());
    } else {
        log_format("%s\n", s.c_str());
    }
}

void Printf(const char* format, ...)
{
    char line[4096];
    va_list list;
    va_start(list, format);
    vsnprintf(line, sizeof(line) - 1, format, list);
    line[sizeof(line) - 1] = '\0';
    va_end(list);

    if (g_Director != nullptr && g_Director->config.ServerStarted) {
        PostConsoleLine(line);
    } else {
        log_format("%s\n", line);
    }
}

void PrintfChat(const char* format, ...)
{
    char line[4096];
    va_list list;
    va_start(list, format);
    vsnprintf(line, sizeof(line) - 1, format, list);
    line[sizeof(line) - 1] = '\0';
    va_end(list);

    if (g_Director != nullptr && g_Director->config.ServerStarted) {
        PostConsoleLine(line, ServerLogCategory::kChat);
    } else {
        log_format("%s\n", line);
    }
}
