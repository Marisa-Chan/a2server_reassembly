#include "cli.h"
#include "config.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>

CliOptions g_Cli;

namespace {

std::string ToLowerAscii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

bool IsFlagNameChar(char c) {
    unsigned char uc = static_cast<unsigned char>(c);
    return std::isalnum(uc) != 0 || c == '-' || c == '_' || c == '?';
}

bool StartsWithCaseInsensitive(const std::string& s, const char* prefix) {
    size_t len = std::strlen(prefix);
    if (s.size() < len) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool EndsWithCaseInsensitive(const std::string& s, const char* suffix) {
    size_t len = std::strlen(suffix);
    if (s.size() < len) {
        return false;
    }
    size_t offset = s.size() - len;
    for (size_t i = 0; i < len; ++i) {
        if (std::tolower(static_cast<unsigned char>(s[offset + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

bool ParseInt32(const std::string& s, int32_t* out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    int64_t val = std::strtoll(s.c_str(), &end, 10);
    if (errno == ERANGE || end == s.c_str() || *end != '\0' || val < INT32_MIN || val > INT32_MAX) {
        return false;
    }
    *out = static_cast<int32_t>(val);
    return true;
}

bool ParseResolutionPair(const std::string& s, int32_t* out_w, int32_t* out_h) {
    size_t sep = s.find('x');
    if (sep == std::string::npos) {
        sep = s.find('X');
    }
    if (sep == std::string::npos || sep == 0 || sep + 1 >= s.size()) {
        return false;
    }
    int32_t w = 0;
    int32_t h = 0;
    if (!ParseInt32(s.substr(0, sep), &w) || !ParseInt32(s.substr(sep + 1), &h)) {
        return false;
    }
    if (w <= 0 || h <= 0) {
        return false;
    }
    *out_w = w;
    *out_h = h;
    return true;
}

struct ParsedToken {
    bool is_double_dash = false;
    std::string key_lower;
    bool has_inline_value = false;
    std::string inline_value;
};

// Split a leading-dash token into option name + optional inline value.
// Supports:
//   -flag / --flag
//   -flag=value / --flag=value
//   --res:WxH / -res:WxH
//   Legacy single-dash glued forms (from Windows CRT unquoting -cfg"..." etc.):
//     -cfg<path>, -map<name>, -ip<addr>, -name<str>,
//     -latency<digits>, -timeout<digits>, -delay<digits>, -protocol<digit>
ParsedToken SplitOptionToken(const char* raw) {
    ParsedToken tok;
    const char* p = raw + 1; // skip first '-'
    if (*p == '-') {
        tok.is_double_dash = true;
        ++p;
    }
    std::string body(p);

    // 1) Check for explicit `key=value` where `key` contains only valid flag name chars.
    size_t eq = body.find('=');
    if (eq != std::string::npos && eq > 0) {
        bool valid_key = true;
        for (size_t i = 0; i < eq; ++i) {
            if (!IsFlagNameChar(body[i])) {
                valid_key = false;
                break;
            }
        }
        if (valid_key) {
            tok.key_lower = ToLowerAscii(body.substr(0, eq));
            tok.has_inline_value = true;
            tok.inline_value = body.substr(eq + 1);
            return tok;
        }
    }

    // 2) Check for `--res:WxH` / `-res:WxH`.
    if (StartsWithCaseInsensitive(body, "res:")) {
        tok.key_lower = "res";
        tok.has_inline_value = true;
        tok.inline_value = body.substr(4);
        return tok;
    }

    // 3) Legacy single-dash glued forms (e.g., `-cfg"foo.cfg"` becomes `-cfgfoo.cfg` in argv).
    if (!tok.is_double_dash) {
        struct LegacyPrefix {
            const char* name;
            size_t len;
            bool digits_only;
        };
        static const LegacyPrefix kLegacyPrefixes[] = {
            {"cfg", 3, false},
            {"map", 3, false},
            {"ip", 2, false},
            {"name", 4, false},
            {"latency", 7, true},
            {"timeout", 7, true},
            {"delay", 5, true},
            {"protocol", 8, true},
#if A2_ENABLE_EFFECTS_HUD
            {"showeffects", 11, true},
#endif
        };
        for (const LegacyPrefix& lp : kLegacyPrefixes) {
            if (body.size() > lp.len && StartsWithCaseInsensitive(body, lp.name)) {
                std::string tail = body.substr(lp.len);
                if (lp.digits_only) {
                    bool all_digits = true;
                    for (char c : tail) {
                        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
                            all_digits = false;
                            break;
                        }
                    }
                    if (!all_digits) {
                        continue;
                    }
                }
                tok.key_lower = lp.name;
                tok.has_inline_value = true;
                tok.inline_value = tail;
                return tok;
            }
        }
    }

    tok.key_lower = ToLowerAscii(body);
    return tok;
}

bool ConsumeRequiredValue(int32_t argc, const char* const* argv, int32_t* index, const ParsedToken& tok, const char* display_name, std::string* out_value, std::vector<std::string>* warnings) {
    if (tok.has_inline_value) {
        if (tok.inline_value.empty()) {
            warnings->push_back(std::string("Missing value for ") + display_name);
            return false;
        }
        *out_value = tok.inline_value;
        return true;
    }
    if (*index + 1 >= argc || argv[*index + 1] == nullptr || argv[*index + 1][0] == '\0' ||
        argv[*index + 1][0] == '-') {
        warnings->push_back(std::string("Missing value for ") + display_name);
        return false;
    }
    ++(*index);
    *out_value = argv[*index];
    return true;
}

bool TryConsumeOptionalInt(
    int32_t argc,
    const char* const* argv,
    int32_t* index,
    const ParsedToken& tok,
    std::string* out_value) {
    if (tok.has_inline_value) {
        *out_value = tok.inline_value;
        return true;
    }
    if (*index + 1 < argc && argv[*index + 1] != nullptr) {
        int32_t dummy = 0;
        if (ParseInt32(argv[*index + 1], &dummy)) {
            ++(*index);
            *out_value = argv[*index];
            return true;
        }
    }
    return false;
}

void WarnUnexpectedValue(const ParsedToken& tok, const char* display_name, CliOptions* out) {
    if (tok.has_inline_value) {
        out->warnings.push_back(std::string("Option ") + display_name + " does not take a value");
    }
}

// Options shared between client and server executables.
bool ParseCommonOption(int32_t argc, const char* const* argv, int32_t* index, const ParsedToken& tok, CliOptions* out) {
    const std::string& k = tok.key_lower;

    if (k == "h" || k == "help" || k == "?") {
        out->help = true;
        return true;
    }
    if (k == "console") {
        WarnUnexpectedValue(tok, "-console", out);
        out->console = true;
        return true;
    }
    if (k == "net-log") {
        std::string dir;
        if (ConsumeRequiredValue(argc, argv, index, tok, "--net-log", &dir, &out->warnings)) {
            out->net_log_dir = dir;
        }
        return true;
    }
    if (k == "latency") {
        std::string val_str;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-latency", &val_str, &out->warnings)) {
            int32_t val = 0;
            if (!ParseInt32(val_str, &val)) {
                out->warnings.push_back("Invalid -latency value: " + val_str);
                out->latency_ms = 0;
            } else if (val != 0 && (val < 50 || val > 10000)) {
                out->warnings.push_back("Out-of-range -latency value (expected 50..10000): " + val_str);
                out->latency_ms = 0;
            } else {
                out->latency_ms = static_cast<uint32_t>(val);
            }
        }
        return true;
    }
    if (k == "timeout") {
        out->has_timeout = true;
        std::string val_str;
        if (TryConsumeOptionalInt(argc, argv, index, tok, &val_str)) {
            int32_t sec = 0;
            if (!ParseInt32(val_str, &sec) || sec <= 0 || sec > 120) {
                out->warnings.push_back("Out-of-range -timeout value (expected 1..120, using 15): " + val_str);
                sec = 15;
            }
            out->timeout_ms = static_cast<uint32_t>(sec) * 1000;
        } else {
            out->timeout_ms = 15000;
        }
        return true;
    }
    if (k == "cfg") {
        std::string path;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-cfg", &path, &out->warnings)) {
            out->cfg_path = path;
            out->cfg_paths.push_back(path);
            out->has_cfg = true;
        }
        return true;
    }
    if (k == "map") {
        std::string name;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-map", &name, &out->warnings)) {
            out->map_name = name;
            out->has_map = true;
        }
        return true;
    }
    if (k == "perf") {
        WarnUnexpectedValue(tok, "-perf", out);
        out->perf = true;
        return true;
    }
    if (k == "window") {
        WarnUnexpectedValue(tok, "-window", out);
        out->window = true;
        return true;
    }
    if (k == "headless") {
        WarnUnexpectedValue(tok, "--headless", out);
        out->headless = true;
        return true;
    }
    if (k == "saveonserver") {
        WarnUnexpectedValue(tok, "-saveonserver", out);
        out->save_on_server = true;
        return true;
    }
    if (k == "internetserver") {
        WarnUnexpectedValue(tok, "-internetserver", out);
        out->internet_server = true;
        return true;
    }

    return false;
}

#ifdef A2CLIENT
// Options accepted only by client executables (rea2cp / rea2ct).
bool ParseClientOption(int32_t argc, const char* const* argv, int32_t* index, const ParsedToken& tok, CliOptions* out) {
    const std::string& k = tok.key_lower;

    if (k == "delay") {
        out->has_delay = true;
        std::string val_str;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-delay", &val_str, &out->warnings)) {
            int32_t ms = 0;
            if (ParseInt32(val_str, &ms) && ms > 0 && ms <= 60000) {
                out->delay_ms = static_cast<uint32_t>(ms);
            } else {
                out->warnings.push_back("Out-of-range -delay value (expected 1..60000): " + val_str);
                out->delay_ms = 0;
            }
        }
        return true;
    }
    if (k == "original_menu" || k == "original-menu") {
        WarnUnexpectedValue(tok, "-original_menu", out);
        out->original_menu = true;
        return true;
    }
#if A2_ENABLE_EFFECTS_HUD
    if (k == "showeffects") {
        out->show_effects = true;
        std::string val_str;
        bool has_val = false;
        if (tok.has_inline_value) {
            val_str = tok.inline_value;
            has_val = true;
        } else if (*index + 1 < argc && argv[*index + 1] != nullptr) {
            const char* next = argv[*index + 1];
            bool all_digits = next[0] != '\0';
            for (const char* p = next; *p != '\0'; ++p) {
                if (std::isdigit(static_cast<unsigned char>(*p)) == 0) {
                    all_digits = false;
                    break;
                }
            }
            if (all_digits) {
                ++(*index);
                val_str = next;
                has_val = true;
            }
        }
        if (has_val) {
            bool valid = val_str.size() == 3;
            for (char c : val_str) {
                if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
                    valid = false;
                    break;
                }
            }
            if (valid) {
                int32_t pos = val_str[0] - '0';
                int32_t orient = val_str[1] - '0';
                int32_t align = val_str[2] - '0';
                if (pos >= 0 && pos <= 3 && orient >= 0 && orient <= 1 && align >= 0 && align <= 2) {
                    out->show_effects_position = pos;
                    out->show_effects_orientation = orient;
                    out->show_effects_align = align;
                } else {
                    valid = false;
                }
            }
            if (!valid) {
                out->warnings.push_back(
                    "Invalid -showeffects layout (expected 3 digits: position 0..3, orientation 0..1, alignment 0..2): " +
                    val_str);
            }
        }
        return true;
    }
#endif
    if (k == "a1_style" || k == "a1-style") {
        WarnUnexpectedValue(tok, "-a1_style", out);
        out->a1_style = true;
        return true;
    }
    auto parse_a1_bool = [&](int8_t* dst, const char* opt_name) -> bool {
        if (!tok.has_inline_value) {
            *dst = 1;
            return true;
        }
        std::string v = ToLowerAscii(tok.inline_value);
        if (v == "1" || v == "true" || v == "yes" || v == "on") {
            *dst = 1;
        } else if (v == "0" || v == "false" || v == "no" || v == "off") {
            *dst = 0;
        } else {
            out->warnings.push_back(std::string("Invalid boolean for ") + opt_name + ": " + tok.inline_value);
        }
        return true;
    };
    if (k == "a1_cursors" || k == "a1-cursors") {
        return parse_a1_bool(&out->a1_cursors, "-a1_cursors");
    }
    if (k == "a1_interface" || k == "a1-interface") {
        return parse_a1_bool(&out->a1_interface, "-a1_interface");
    }
    if (k == "a1_windows" || k == "a1-windows") {
        return parse_a1_bool(&out->a1_windows, "-a1_windows");
    }
    if (k == "a1_menu" || k == "a1-menu") {
        return parse_a1_bool(&out->a1_menu, "-a1_menu");
    }
    if (k == "a1_terrain" || k == "a1-terrain") {
        return parse_a1_bool(&out->a1_terrain, "-a1_terrain");
    }
    if (k == "a1_heal" || k == "a1-heal") {
        return parse_a1_bool(&out->a1_heal, "-a1_heal");
    }
    if (k == "a1_sfx" || k == "a1-sfx") {
        return parse_a1_bool(&out->a1_sfx, "-a1_sfx");
    }
    if (k == "a1_music_intro" || k == "a1-music-intro") {
        return parse_a1_bool(&out->a1_music_intro, "-a1_music_intro");
    }
    if (k == "a1_music" || k == "a1-music" || k == "a1_music_game" || k == "a1-music-game") {
        std::string mode_str;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-a1_music", &mode_str, &out->warnings)) {
            std::string v = ToLowerAscii(mode_str);
            if (v == "off" || v == "a2" || v == "false" || v == "0" || v == "no") {
                out->a1_music = 0;
            } else if (v == "a1" || v == "true" || v == "1" || v == "yes" || v == "on") {
                out->a1_music = 1;
            } else if (v == "mix" || v == "both") {
                out->a1_music = 2;
            } else {
                out->warnings.push_back("Invalid -a1_music mode (expected off, a1, or mix): " + mode_str);
            }
        }
        return true;
    }
    if (k == "presenter") {
        std::string name;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-presenter", &name, &out->warnings)) {
            out->presenter = name;
        }
        return true;
    }
    if (k == "hat") {
        std::string addr;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-hat", &addr, &out->warnings)) {
            if (addr.size() > 255) {
                addr.resize(255);
            }
            out->hat_address = addr;
        }
        return true;
    }
    if (k == "ip") {
        std::string addr;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-ip", &addr, &out->warnings)) {
            out->bind_ip = addr;
        }
        return true;
    }
    if (k == "640") {
        WarnUnexpectedValue(tok, "-640", out);
        out->has_resolution = true;
        out->res_width = 640;
        out->res_height = 480;
        return true;
    }
    if (k == "800") {
        WarnUnexpectedValue(tok, "-800", out);
        out->has_resolution = true;
        out->res_width = 800;
        out->res_height = 600;
        return true;
    }
    if (k == "1024") {
        WarnUnexpectedValue(tok, "-1024", out);
        out->has_resolution = true;
        out->res_width = 1024;
        out->res_height = 768;
        return true;
    }
    if (k == "res") {
        std::string res_str;
        if (ConsumeRequiredValue(argc, argv, index, tok, "--res", &res_str, &out->warnings)) {
            int32_t w = 0;
            int32_t h = 0;
            if (ParseResolutionPair(res_str, &w, &h)) {
                out->has_resolution = true;
                out->res_width = w;
                out->res_height = h;
            } else {
                out->warnings.push_back("Invalid --res value (expected WxH): " + res_str);
            }
        }
        return true;
    }
    if (k == "nomusic") {
        WarnUnexpectedValue(tok, "-nomusic", out);
        out->nomusic = true;
        return true;
    }
    if (k == "safevideo") {
        WarnUnexpectedValue(tok, "-safevideo", out);
        out->safevideo = true;
        return true;
    }
    if (k == "trace") {
        WarnUnexpectedValue(tok, "-trace", out);
        out->trace = true;
        return true;
    }
    if (k == "waitforever") {
        WarnUnexpectedValue(tok, "-waitforever", out);
        out->wait_forever = true;
        return true;
    }
    if (k == "protocol") {
        out->has_protocol = true;
        std::string val_str;
        if (TryConsumeOptionalInt(argc, argv, index, tok, &val_str)) {
            int32_t proto = -1;
            if (ParseInt32(val_str, &proto) && proto >= 0 && proto <= 4) {
                out->protocol = proto;
            } else {
                out->warnings.push_back("Invalid -protocol value (expected 0..4): " + val_str);
            }
        }
        return true;
    }
    if (k == "female") {
        WarnUnexpectedValue(tok, "-female", out);
        out->female = true;
        return true;
    }
    if (k == "mage") {
        WarnUnexpectedValue(tok, "-mage", out);
        out->mage = true;
        return true;
    }
    if (k == "name") {
        std::string name;
        if (ConsumeRequiredValue(argc, argv, index, tok, "-name", &name, &out->warnings)) {
            out->char_name = name;
        }
        return true;
    }
    if (k == "startserver") {
        WarnUnexpectedValue(tok, "-startserver", out);
        out->start_server = true;
        return true;
    }

    return false;
}
#else
// Options accepted only by dedicated server executables (rea2sp / rea2st).
bool ParseServerOption(int32_t argc, const char* const* argv, int32_t* index, const ParsedToken& tok, CliOptions* out) {
    const std::string& k = tok.key_lower;

    if (k == "hat") {
        out->run_hat = true;
        if (tok.has_inline_value) {
            out->hat_cfg_path = tok.inline_value;
        } else if (*index + 1 < argc && argv[*index + 1] != nullptr && argv[*index + 1][0] != '-') {
            ++(*index);
            out->hat_cfg_path = argv[*index];
        } else {
            out->hat_cfg_path = "redhat.cfg";
        }
        return true;
    }
    if (k == "no-hat" || k == "nohat") {
        WarnUnexpectedValue(tok, "--no-hat", out);
        out->no_hat = true;
        return true;
    }
    if (k == "web") {
        out->web_ui = true;
        std::string port_str;
        if (TryConsumeOptionalInt(argc, argv, index, tok, &port_str)) {
            int32_t port = 0;
            if (ParseInt32(port_str, &port) && port >= 1 && port <= 65535) {
                out->web_port = static_cast<uint16_t>(port);
            } else {
                out->warnings.push_back("Invalid --web port (expected 1..65535, using 8080): " + port_str);
                out->web_port = 8080;
            }
        }
        return true;
    }
    if (k == "web-bind" || k == "webbind") {
        std::string addr;
        if (ConsumeRequiredValue(argc, argv, index, tok, "--web-bind", &addr, &out->warnings)) {
            out->web_bind = addr;
            out->web_ui = true;
        }
        return true;
    }

    return false;
}
#endif

} // namespace

void ParseCli(int32_t argc, const char* const* argv, CliOptions* out) {
    if (out == nullptr) {
        return;
    }
    *out = CliOptions{};

    if (argv == nullptr || argc <= 1) {
        return;
    }

    for (int32_t i = 1; i < argc; ++i) {
        const char* raw = argv[i];
        if (raw == nullptr || raw[0] == '\0') {
            continue;
        }

        if (raw[0] != '-') {
            std::string positional(raw);
#ifdef A2CLIENT
            if (EndsWithCaseInsensitive(positional, ".asl")) {
                out->has_asl = true;
                continue;
            }
#endif
            out->warnings.push_back("Ignoring unexpected argument: " + positional);
            continue;
        }

        if (raw[1] == '\0' || (raw[1] == '-' && raw[2] == '\0')) {
            continue;
        }

        ParsedToken tok = SplitOptionToken(raw);
        if (ParseCommonOption(argc, argv, &i, tok, out)) {
            continue;
        }
#ifdef A2CLIENT
        if (ParseClientOption(argc, argv, &i, tok, out)) {
            continue;
        }
#else
        if (ParseServerOption(argc, argv, &i, tok, out)) {
            continue;
        }
#endif
        out->warnings.push_back(std::string("Unknown option: ") + raw);
    }
}

void InitCli(int32_t argc, const char* const* argv) {
    ParseCli(argc, argv, &g_Cli);
}

void PrintCliUsage(FILE* stream) {
    if (stream == nullptr) {
        return;
    }
#ifdef A2CLIENT
    std::fprintf(stream,
        "Allods 2 Client options:\n"
        "  -h, --help                 Show this help and exit\n"
        "  -console, --console        Attach or open a debug console window\n"
        "  --net-log <dir>            Write network debug logs into <dir>\n"
        "  -window                    Run in windowed mode\n"
        "  -640 | -800 | -1024        Set screen resolution preset\n"
        "  --res:<W>x<H>              Set custom screen resolution (also --res=<W>x<H>)\n"
        "  -presenter <name>          Video presenter (auto, opengl, d3d11, d3d12, vulkan, software, rawgl3)\n"
        "  -original_menu             Use the original retail main menu\n"
#if A2_ENABLE_EFFECTS_HUD
        "  -showeffects[=<poa>]       Show active spell effects HUD overlay\n"
        "                             <poa>: position 0..3, orientation 0..1, alignment 0..2\n"
#endif
        "  -a1_style                  Enable all Allods 1 look-and-feel options (global preset)\n"
        "  -a1_cursors[=true|false]   Use Allods 1 mouse pointers\n"
        "  -a1_interface[=true|false] Use Allods 1 HUD, shop, tavern & chargen chrome\n"
        "  -a1_windows[=true|false]   Use Allods 1 in-game windows & dialogs (Esc/settings/popups)\n"
        "  -a1_menu[=true|false]      Use Allods 1 retail ring main menu\n"
        "  -a1_terrain[=true|false]   Use Allods 1 sand & water terrain tiles\n"
        "  -a1_heal[=true|false]      Use Allods 1 Heal spell icon (green leaf) & blue stars\n"
        "  -a1_sfx[=true|false]       Use Allods 1 non-voice SFX\n"
        "  -a1_music_intro[=true|false] Use Allods 1 menu & chargen music\n"
        "  -a1_music <off|a1|mix>     Gameplay music: off (A2), a1 (A1), or mix (A2 + 4 unique A1)\n"
        "  -hat <host[:port]>         HAT server address (default: hat.rom2.ru)\n"
        "  -delay <ms>                Startup delay in ms (1..60000)\n"
        "  -nomusic                   Disable music playback\n"
        "  -safevideo                 Enable safe video mode flag\n"
        "  -trace                     Enable playing-area trace output\n"
        "  -perf                      Enable server performance profiling\n"
        "  -latency <ms>              Simulated network latency in ms (50..10000)\n"
        "  -timeout <sec>             Network timeout in seconds (1..120, default 15)\n"
        "  -waitforever               Disable network timeout in singleplayer\n"
        "  -cfg <path>                Server config file path (default: server.cfg)\n"
        "  -map <name>                Auto-select map name when hosting\n"
        "  -ip <addr>                 Local bind IP for HAT dedicated host\n"
        "  -protocol [0..4]           Auto-select network protocol and hide dialog\n"
        "  -saveonserver              Disable local character save toggle on server screen\n"
        "  -internetserver            Same as -saveonserver\n"
        "  -female | -mage | -name <n> Default campaign character options\n"
        "  -startserver               Skip intro videos on non-Tangar builds\n");
#else
    std::fprintf(stream,
        "Allods 2 Dedicated Server options:\n"
        "  -h, --help                 Show this help and exit\n"
        "  -console, --console        Attach or open a debug console window\n"
        "  --headless                 Run without a Win32 control window\n"
        "  --web [port]               Serve local HTTP Web UI (default port: 8080; combine with -window to keep Win32 window)\n"
        "  --web-bind <addr>          Bind address for --web HTTP server (default: 127.0.0.1)\n"
        "  --hat [cfg]                Run embedded HAT server alongside tenant(s) (default: redhat.cfg; auto-enabled if redhat.cfg exists without server.cfg)\n"
        "  --no-hat                   Disable auto-detecting redhat.cfg in the executable directory\n"
        "  --net-log <dir>            Write network debug logs into <dir>\n"
        "  -cfg <path>                Server config file path (repeatable for multi-tenant; default: server.cfg)\n"
        "  -map <name>                Auto-select map name\n"
        "  -perf                      Enable server performance profiling\n"
        "  -latency <ms>              Simulated network latency in ms (50..10000)\n"
        "  -timeout <sec>             Network timeout in seconds (1..120, default 15)\n"
        "  -saveonserver              Disable local character save toggle\n"
        "  -internetserver            Same as -saveonserver\n");
#endif
}

void PrintCliWarnings(FILE* stream) {
    if (stream == nullptr || g_Cli.warnings.empty()) {
        return;
    }
    for (const std::string& w : g_Cli.warnings) {
        std::fprintf(stream, "[cli] %s\n", w.c_str());
    }
}
