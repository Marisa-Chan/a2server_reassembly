#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "config.h"

struct CliOptions {
    // --- Common (client & server) ---
    bool help = false;              // -h, --help, -?
    bool console = false;           // -console, --console
    std::string net_log_dir;        // --net-log=<dir>, --net-log <dir>, -net-log ...

    uint32_t latency_ms = 0;        // -latency <ms> (valid: 50..10000, else 0)
    uint32_t timeout_ms = 15000;    // -timeout <sec> (valid: 1..120 -> ms; default 15000)
    bool has_timeout = false;       // true when -timeout was explicitly passed

    std::string cfg_path;           // -cfg <path>, -cfg=<path>, -cfg"<path>"
    std::vector<std::string> cfg_paths; // all -cfg paths in order (multi-tenant when size() > 1)
    bool has_cfg = false;

    std::string map_name;           // -map <name>, -map=<name>, -map"<name>"
    bool has_map = false;

    bool perf = false;              // -perf, --perf
    bool window = false;            // -window, --window
    bool headless = false;          // -headless, --headless (dedicated server without Win32 window)
    bool web_ui = false;            // --web [port], -web [port] (local HTTP web UI)
    uint16_t web_port = 8080;       // HTTP port for --web (default: 8080)
    std::string web_bind = "127.0.0.1"; // --web-bind <addr> (default: 127.0.0.1)
    bool run_hat = false;           // --hat [cfg], --hat=<cfg> (run embedded HAT)
    bool no_hat = false;            // --no-hat (disable auto-detecting redhat.cfg)
    std::string hat_cfg_path;       // HAT config path (defaults to redhat.cfg)
    bool save_on_server = false;    // -saveonserver
    bool internet_server = false;   // -internetserver

    // --- Client-specific (parsed only when A2CLIENT is defined) ---
    bool has_delay = false;         // -delay <ms> (auto-updater self-restart)
    uint32_t delay_ms = 0;          // valid: 1..60000

    bool original_menu = false;     // -original_menu, --original-menu
#if A2_ENABLE_EFFECTS_HUD
    bool show_effects = false;      // -showeffects (active spell effects overlay)
    int32_t show_effects_position = 0;    // 0=top, 1=bottom, 2=left, 3=right
    int32_t show_effects_orientation = 0; // 0=horizontal, 1=vertical
    int32_t show_effects_align = 0;       // 0=left/top, 1=center, 2=right/bottom
#endif
    bool a1_style = false;          // -a1_style, --a1-style (master preset)
    int8_t a1_cursors = -1;         // -a1_cursors[=true|false] (-1 = unset)
    int8_t a1_interface = -1;       // -a1_interface[=true|false]
    int8_t a1_windows = -1;         // -a1_windows[=true|false]
    int8_t a1_menu = -1;            // -a1_menu[=true|false]
    int8_t a1_terrain = -1;         // -a1_terrain[=true|false]
    int8_t a1_heal = -1;            // -a1_heal[=true|false]
    int8_t a1_sfx = -1;             // -a1_sfx[=true|false]
    int8_t a1_music_intro = -1;     // -a1_music_intro[=true|false]
    int8_t a1_music = -1;           // -a1_music <off|a1|mix> (-1 = unset, 0=off, 1=a1, 2=mix)
    std::string presenter;          // -presenter <name>, --presenter=<name>
    std::string hat_address;        // -hat <addr>, --hat=<addr> (max 255 chars)
    std::string bind_ip;            // -ip <addr>, -ip=<addr>, -ip"<addr>"

    bool has_resolution = false;    // -640, -800, -1024, --res:WxH, --res=WxH, -res WxH
    int32_t res_width = 0;
    int32_t res_height = 0;

    bool nomusic = false;           // -nomusic, --nomusic
    bool safevideo = false;         // -safevideo, --safevideo
    bool trace = false;             // -trace, --trace
    bool wait_forever = false;      // -waitforever

    bool has_protocol = false;      // -protocol, -protocol0..4, -protocol <0..4>
    int32_t protocol = -1;          // 0..4 when specified, else -1

    bool female = false;            // -female
    bool mage = false;              // -mage
    std::string char_name;          // -name <name>, -name=<name>, -name<name>

    bool start_server = false;      // -startserver (skip intro on non-Tangar client)
    bool has_asl = false;           // *.asl positional argument (skip intro)

    // Diagnostics recorded during parsing (unknown flags, missing/invalid values).
    std::vector<std::string> warnings;

    const char* EffectiveCfgPath() const {
        return this->has_cfg ? this->cfg_path.c_str() : "server.cfg";
    }

    bool IsMultiTenant() const {
        return this->cfg_paths.size() > 1;
    }
};

extern CliOptions g_Cli;

// Parse argv[1..argc-1] into `out` (resets `*out` first).
void ParseCli(int32_t argc, const char* const* argv, CliOptions* out);

// Parse process argv into `g_Cli`.
void InitCli(int32_t argc, const char* const* argv);

// Print supported command-line options for the current binary (client or server).
void PrintCliUsage(FILE* stream);

// Print any warnings recorded in `g_Cli.warnings` to `stream`.
void PrintCliWarnings(FILE* stream);
