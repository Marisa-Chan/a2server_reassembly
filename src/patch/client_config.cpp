// Ported from a2mgr config.cpp (ParseConfig2x / ParseConfig1x, trimmed to
// the knobs consumed by ported client features).

#include "client_config.h"
#include "../director.h"
#include "../cli.h"
#include "../core/fs_util.h"

#include <winsock2.h>
#include <windows.h>
#include <tlhelp32.h>

#include "../game_app.h"
#include "../ingame.h"
#include "../main_window.h"
#include "../vis_playing_area.h"
#include "config_new.h"
#include "hotkeys.h"
#include "tangar_log.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

namespace tangar_cfg {

bool r_fps = false;
bool r_time = false;
uint32_t max_fps = 0;
uint32_t g_scrollintv = 25;
uint32_t r_width = 640;
uint32_t r_height = 480;
uint32_t z_resolution = 0;
bool window = false;
bool z_lang_override = false;
bool z_russian = true;
bool stats_based_level_selection = true; // a2mgr default: on
bool z_screendir = true;
bool z_logsdir = true;
bool menu_medallions = true;
bool original_menu = false;
bool a1_style = false;
static int8_t cfg_a1_cursors = 1;
static int8_t cfg_a1_interface = 1;
static int8_t cfg_a1_windows = -1;
static int8_t cfg_a1_menu = 1;
static int8_t cfg_a1_terrain = -1;
static int8_t cfg_a1_heal = -1;
static int8_t cfg_a1_sfx = -1;
static int8_t cfg_a1_music_intro = -1;
static int8_t cfg_a1_music = 2; // -1 = inherit, 0 = off, 1 = a1, 2 = mix
bool autoupdate = true;
bool rclick_deselect = true;
bool map_edge = false;
bool g_altchat = false;
int32_t z_softcore = 0; // 0=off, 1=force softcore, 2=force sandbox (no config parse in a2mgr)
static std::string cfg_presenter = "auto";

namespace {

std::string TrimStr(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && isspace((unsigned char)s[a])) {
        a++;
    }
    while (b > a && isspace((unsigned char)s[b - 1])) {
        b--;
    }
    return s.substr(a, b - a);
}

std::vector<std::string> SplitSpaces(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (isspace((unsigned char)c)) {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) {
        out.push_back(cur);
    }
    return out;
}

bool StrToBool(const std::string& s) {
    std::string t;
    for (char c : s) {
        t += (char)tolower((unsigned char)c);
    }
    return t == "yes" || t == "true" || t == "1" || t == "on";
}

int8_t ParseA1MusicModeStr(const std::string& s) {
    std::string t;
    for (char c : s) {
        t += (char)tolower((unsigned char)c);
    }
    if (t == "off" || t == "a2" || t == "false" || t == "0" || t == "no") {
        return 0;
    }
    if (t == "a1" || t == "true" || t == "1" || t == "yes" || t == "on") {
        return 1;
    }
    if (t == "mix" || t == "both") {
        return 2;
    }
    return -1;
}

bool CheckInt(const std::string& s) {
    if (s.empty()) {
        return false;
    }
    for (char c : s) {
        if (!isdigit((unsigned char)c)) {
            return false;
        }
    }
    return true;
}

uint32_t StrToUInt(const std::string& s) {
    uint32_t v = 0;
    for (char c : s) {
        if (!isdigit((unsigned char)c)) {
            break;
        }
        v = v * 10 + (uint32_t)(c - '0');
    }
    return v;
}

void StripComment(std::string& wh) {
    size_t cw = wh.find_first_of("#;");
    if (cw != std::string::npos) {
        wh.erase(cw);
    }
    if (wh.empty()) {
        return;
    }
    cw = wh.find("//");
    if (cw != std::string::npos) {
        wh.erase(cw);
    }
}

void Parse2x(std::ifstream& f) {
    uint32_t r_widtho = r_width;
    uint32_t r_heighto = r_height;
    bool invalidwh = false;
    z_resolution = 0;

    std::string wh;
    while (std::getline(f, wh)) {
        wh = TrimStr(wh);
        if (wh.empty()) {
            continue;
        }
        StripComment(wh);
        if (wh.empty()) {
            continue;
        }

        std::vector<std::string> cmd = SplitSpaces(wh);
        if (cmd.empty() || cmd.size() > 2) {
            continue;
        }

        if (cmd[0] == "g_scrollspeed" && cmd.size() == 2 && CheckInt(cmd[1])) {
            uint32_t speed = StrToUInt(cmd[1]);
            if (speed > 100) {
                speed = 100;
            }
            g_scrollintv = 10 * (100 - speed);
        } else if (cmd[0] == "r_width" && cmd.size() == 2) {
            if (CheckInt(cmd[1])) {
                r_width = StrToUInt(cmd[1]);
                if (!invalidwh) {
                    z_resolution++;
                }
            } else {
                invalidwh = true;
            }
        } else if (cmd[0] == "r_height" && cmd.size() == 2) {
            if (CheckInt(cmd[1])) {
                r_height = StrToUInt(cmd[1]);
                if (!invalidwh) {
                    z_resolution++;
                }
            } else {
                invalidwh = true;
            }
        } else if (cmd[0] == "window") {
            window = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "r_fps") {
            r_fps = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "max_fps" && cmd.size() == 2 && CheckInt(cmd[1])) {
            max_fps = StrToUInt(cmd[1]);
        } else if (cmd[0] == "r_time") {
            r_time = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "z_screendir") {
            z_screendir = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "z_logsdir") {
            z_logsdir = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "g_altchat") {
            g_altchat = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "z_language" && cmd.size() == 2) {
            std::string lang;
            for (char c : cmd[1]) {
                lang += (char)tolower((unsigned char)c);
            }
            if (lang == "rus" || lang == "russian") {
                z_russian = true;
                z_lang_override = true;
            } else if (lang == "eng" || lang == "english") {
                z_russian = false;
                z_lang_override = true;
            } else {
                z_lang_override = false;
            }
        } else if (cmd[0] == "stats_based_level_selection") {
            stats_based_level_selection = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "menu_medallions") {
            menu_medallions = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "original_menu") {
            original_menu = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "a1_style") {
            a1_style = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "a1_cursors") {
            cfg_a1_cursors = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_interface") {
            cfg_a1_interface = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_windows") {
            cfg_a1_windows = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_menu") {
            cfg_a1_menu = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_terrain") {
            cfg_a1_terrain = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_heal") {
            cfg_a1_heal = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_sfx") {
            cfg_a1_sfx = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if (cmd[0] == "a1_music_intro") {
            cfg_a1_music_intro = ((cmd.size() == 2) ? StrToBool(cmd[1]) : true) ? 1 : 0;
        } else if ((cmd[0] == "a1_music" || cmd[0] == "a1_music_game") && cmd.size() == 2) {
            int8_t m = ParseA1MusicModeStr(cmd[1]);
            if (m >= 0) {
                cfg_a1_music = m;
            }
        } else if (cmd[0] == "presenter" && cmd.size() == 2) {
            cfg_presenter = cmd[1];
        } else if (cmd[0] == "autoupdate") {
            autoupdate = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "rclick_deselect") {
            rclick_deselect = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd[0] == "map_edge") {
            map_edge = (cmd.size() == 2) ? StrToBool(cmd[1]) : true;
        } else if (cmd.size() == 2 && cmd[0].compare(0, 6, "alias:") == 0) {
            std::string name = cmd[0].substr(6);
            std::string action = cmd[1];
            for (char& c : name) {
                c = (char)tolower((unsigned char)c);
            }
            for (char& c : action) {
                c = (char)tolower((unsigned char)c);
            }
            tangar_hotkeys::ParseAlias(name, action);
        }
    }

    if (z_resolution != 2) {
        invalidwh = true;
    }
    if (invalidwh) {
        r_width = r_widtho;
        r_height = r_heighto;
        z_resolution = 0;
    }
}

void Parse1x(std::ifstream& f) {
    std::string wh;
    while (std::getline(f, wh)) {
        wh = TrimStr(wh);
        size_t cw = wh.find_first_of('=');
        if (cw == std::string::npos) {
            continue;
        }

        std::string prm = TrimStr(wh.substr(0, cw));
        std::string val = TrimStr(wh.substr(cw + 1));

        if (prm == "scroll_inverval") {
            g_scrollintv = StrToUInt(val);
        } else if (prm == "show_fps") {
            r_fps = StrToBool(val);
        } else if (prm == "max_fps" && CheckInt(val)) {
            max_fps = StrToUInt(val);
        } else if (prm == "show_watches") {
            r_time = StrToBool(val);
        } else if (prm == "alt_chat") {
            g_altchat = StrToBool(val);
        } else if (prm == "window") {
            window = StrToBool(val);
        } else if (prm == "original_menu") {
            original_menu = StrToBool(val);
        } else if (prm == "a1_style") {
            a1_style = StrToBool(val);
        } else if (prm == "a1_cursors") {
            cfg_a1_cursors = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_interface") {
            cfg_a1_interface = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_windows") {
            cfg_a1_windows = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_menu") {
            cfg_a1_menu = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_terrain") {
            cfg_a1_terrain = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_heal") {
            cfg_a1_heal = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_sfx") {
            cfg_a1_sfx = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_music_intro") {
            cfg_a1_music_intro = StrToBool(val) ? 1 : 0;
        } else if (prm == "a1_music" || prm == "a1_music_game") {
            int8_t m = ParseA1MusicModeStr(val);
            if (m >= 0) {
                cfg_a1_music = m;
            }
        } else if (prm == "presenter" && !val.empty()) {
            cfg_presenter = val;
        } else if (prm == "autoupdate") {
            autoupdate = StrToBool(val);
        } else if (prm == "rclick_deselect") {
            rclick_deselect = StrToBool(val);
        } else if (prm == "map_edge") {
            map_edge = StrToBool(val);
        }
    }
}

} // namespace

bool IsWindowed() {
    return window || g_Cli.window;
}

bool IsOriginalMenu() {
    return original_menu || g_Cli.original_menu;
}

bool IsA1Style() {
    return a1_style || g_Cli.a1_style;
}

static bool ResolveA1Flag(int8_t cli_val, int8_t cfg_val) {
    if (cli_val >= 0) {
        return cli_val != 0;
    }
    if (cfg_val >= 0) {
        return cfg_val != 0;
    }
    return IsA1Style();
}

bool IsA1Cursors() {
    return ResolveA1Flag(g_Cli.a1_cursors, cfg_a1_cursors);
}

bool IsA1Interface() {
    return ResolveA1Flag(g_Cli.a1_interface, cfg_a1_interface);
}

bool IsA1Windows() {
    return ResolveA1Flag(g_Cli.a1_windows, cfg_a1_windows);
}

bool IsA1Menu() {
    return ResolveA1Flag(g_Cli.a1_menu, cfg_a1_menu);
}

bool IsA1Terrain() {
    return ResolveA1Flag(g_Cli.a1_terrain, cfg_a1_terrain);
}

bool IsA1Heal() {
    return ResolveA1Flag(g_Cli.a1_heal, cfg_a1_heal);
}

bool IsA1Sfx() {
    return ResolveA1Flag(g_Cli.a1_sfx, cfg_a1_sfx);
}

bool IsA1MusicIntro() {
    return ResolveA1Flag(g_Cli.a1_music_intro, cfg_a1_music_intro);
}

A1MusicMode GetA1MusicMode() {
    if (g_Cli.a1_music >= 0) {
        return static_cast<A1MusicMode>(g_Cli.a1_music);
    }
    if (cfg_a1_music >= 0) {
        return static_cast<A1MusicMode>(cfg_a1_music);
    }
    return IsA1Style() ? A1MusicMode::kA1 : A1MusicMode::kOff;
}

const char* GetPresenter() {
    if (!g_Cli.presenter.empty()) {
        return g_Cli.presenter.c_str();
    }
    return cfg_presenter.empty() ? "auto" : cfg_presenter.c_str();
}

void GetResolution(int32_t* w, int32_t* h) {
    if (g_Cli.has_resolution) {
        *w = g_Cli.res_width;
        *h = g_Cli.res_height;
        return;
    }

    *w = 640;
    *h = 480;

    if (z_resolution == 0) {
        DEVMODEA mode = {};
        mode.dmSize = sizeof(mode);
        EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &mode);
        if (mode.dmPelsWidth >= 1024 && mode.dmPelsHeight >= 768) {
            *w = 1024;
            *h = 768;
        } else if (mode.dmPelsWidth >= 800 && mode.dmPelsHeight >= 600) {
            *w = 800;
            *h = 600;
        }
    } else {
        *w = static_cast<int32_t>(r_width);
        *h = static_cast<int32_t>(r_height);
    }
}

const char* HatAddress() {
    if (!g_Cli.hat_address.empty()) {
        return g_Cli.hat_address.c_str();
    }
    return "hat.rom2.ru";
}

void InitClientLogFile() {
    if (z_logsdir && !FsExists("logs")) {
        FsCreateDirectory("logs");
    }

    std::string wherelog = "allods2";
    if (z_logsdir) {
        time_t t = time(nullptr);
        struct tm tmv = {};
        if (localtime_s(&tmv, &t) == 0) {
            char buf[128] = {};
            _snprintf(buf, sizeof(buf) - 1, "logs\\allods2_%02u-%02u-%04u",
                      static_cast<unsigned>(tmv.tm_mday),
                      static_cast<unsigned>(tmv.tm_mon + 1),
                      static_cast<unsigned>(tmv.tm_year + 1900));
            wherelog = buf;
        } else {
            wherelog = "logs\\allods2";
        }
    }

    uint32_t self_pid = GetCurrentProcessId();
    char self_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, self_path, MAX_PATH);
    const char* self_base = strrchr(self_path, '\\');
    self_base = (self_base != nullptr) ? (self_base + 1) : self_path;

    uint32_t other_instances = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe = {};
        pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) {
            do {
                if (pe.th32ProcessID != self_pid && _stricmp(pe.szExeFile, self_base) == 0) {
                    other_instances++;
                }
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
    }

    if (other_instances != 0) {
        char pid_buf[32] = {};
        _snprintf(pid_buf, sizeof(pid_buf) - 1, ".%lu", static_cast<unsigned long>(self_pid));
        wherelog += pid_buf;
    }
    wherelog += ".log";

    bool pre_exists = FsExists(wherelog.c_str());
    g_Director->config.LogFile = wherelog;
    if (pre_exists) {
        FILE* fp = fopen(g_Director->config.LogFile.c_str(), "a");
        if (fp != nullptr) {
            fputc('\n', fp);
            fclose(fp);
        }
    }
    log_format("Rage of Mages II (v1.07)\n");
}

void ParseConfig() {
    std::ifstream f;
    bool oldfmt = false;
    f.open("allods2.cfg", std::ios::in);
    if (!f.is_open()) {
        f.open("allods2.conf", std::ios::in);
        if (!f.is_open()) {
            return;
        }
        oldfmt = true;
    }

    if (oldfmt) {
        Parse1x(f);
    } else {
        Parse2x(f);
    }

    f.close();
}

void WriteChat(const char* msg) {
    if (msg == nullptr) {
        return;
    }
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd != nullptr && main_wnd->vis_map_context != nullptr) {
        main_wnd->vis_map_context->msglog.Add(msg, clr_log_sblack, 30000);
    } else {
        LogMessage(std::string(msg));
    }
}

} // namespace tangar_cfg
