#include "game_app.h"
#include "director.h"
#include "cli.h"
#include "config.h"
#include "perf.h"
#ifdef A2CLIENT
#include "patch/client_config.h"
#include "patch/hat_client.h"
#include "patch/hotkeys.h"
#include "patch/itempng.h"
#include "patch/locale.h"
#include "patch/menu.h"
#include "patch/signs.h"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include "core/time_util.h"

#include "core/charset.h"
#include "core/dir_finder.h"
#include "core/fs_util.h"
#include "core/parse_util.h"
#include "core/platform_compat.h"
#include "core/text_file.h"

#include "server.h"
#include "server_runner.h"
#include "server_ui.h"
#ifdef _WIN32
#include "server_ui_win32.h"
#endif
#include "resource.h"
#include "file.h"
#include "table.h"
#include "item.h"
#include "player.h"
#include "util.h"
#ifdef A2CLIENT
#include "gameobj.h"
#include "main_window.h"
#include "sdl_platform.h"
#include "gfx.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_net.h"
#if A2_ENABLE_EFFECTS_HUD
#include "vis_effects.h"
#endif
#endif
#include "patch/config_new.h"
#include "patch/crash_filter.h"
#include "patch/tangar_log.h"
#ifndef A2CLIENT
#include "hat/hat_runner.h"
#include "patch/build_version.h"
#include "patch/ctl_handle.h"
#include "server_ui_web.h"
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
#include "patch/thresholds.h"
#endif
#if !defined(A2CLIENT) && defined(A2TANGAR_HAT) && defined(_WIN32)
#include "patch/server_icon.h"
#endif
#ifndef _WIN32
#include <atomic>
#include <csignal>
#include <thread>
#endif

GameApp GameApp::theApp;

char g_CdSpeed[256]; //6658f8
char g_resolution[256]; //665bf0
char g_InitialWorkingDir[1024]; //6654c0
char g_WorkingDir[1024]; //65fbc8

GameSettings g_settings; //660ec0
std::unordered_map<std::string, std::string> g_TunesMap; //660d80

uint32_t g_CmdLatency;
uint32_t g_CmdTimeout = 15000;
uint32_t g_CmdSafeVideo = 0;

#ifdef _WIN32
HWND g_MainWndHWND;
#endif
uint32_t g_IsCdPresent;
uint32_t g_EnableTrace;
uint32_t g_MapRevealed; //660f74

int32_t g_kbControlState; //660f40
int32_t g_kbShiftState; //660f44
int32_t g_kbMenuState; //660f48

uint32_t g_VideoOptionFlags;


std::string g_HelpStr;

TxtFile txt_main;
TxtFile txt_heropicture;
TxtFile txt_stats;
TxtFile txt_spells;
TxtFile txt_spell;
TxtFile txt_dialogs;
TxtFile txt_unitname;
TxtFile txt_building;
TxtFile txt_itemname;
TxtFile txt_npcnames;
TxtFile txt_cutscene;
TxtFile txt_cutpaths;
TxtFile txt_tunes;
TxtFile txt_patch;
TxtFile g_GlobalMapLocationHints; //660e88


#ifdef _WIN32
HANDLE g_AutoRunEvent;
#endif


DistortMap* g_DistortMap;       // 65fbbc
uint16_t g_DistTable[41][41];   // 660000
uint32_t g_CpuFeatureFlags;     // 660f84

int32_t g_EnableVideo = 1; //62f87c  client:5fb96c

#ifdef A2CLIENT
// 442386 (client: 444958)
void GameSettings::Init() {
    MainWindow* mwnd = GetMainWindow();
    this->pGameSpeed = &mwnd->game_speed;
    this->pFormationMode = &mwnd->vis_map_context->formation;
    this->pWimpyMode = &mwnd->vis_map_context->wimpy;
    this->pShowAllHitPoints = &mwnd->vis_map_context->show_hp;
    this->pShowFlyingHP = &mwnd->vis_map_context->flying_hp;
    this->pShadows = &g_Shadows;
    this->pLightning = &g_Lightning;
    this->pAnimation = &g_Animation;
    this->pMessageColors = &g_MessageColors;
}

// replaces 442420 (client: 4449f2) - reads from settings.conf instead of registry
void GameSettings::Load(SettingsStore& store) {
    store.GetInt32("GameSpeed", *this->pGameSpeed);
    store.GetInt32("FormationMode", *this->pFormationMode);
    store.GetInt32("WimpyMode", *this->pWimpyMode);
    store.GetInt32("ShowAllHitPoints", *this->pShowAllHitPoints);
    store.GetInt32("Smoothing", this->Smoothing);
    store.GetInt32("ShowFlyingHP", *this->pShowFlyingHP);
    store.GetInt32("ShowTimeFlow", this->ShowTimeFlow);
    store.GetInt32("TipsMode", this->TipsMode);
    store.GetInt32("AutoCasting", this->AutoCasting);
    store.GetInt32("Acknowledgement", this->Acknowledgement);
    store.GetInt32("Shadows", *this->pShadows);
    store.GetInt32("Lighting", *this->pLightning);
    store.GetInt32("Animation", *this->pAnimation);
    store.GetInt32("ClanNames", this->ClanNames);
    store.GetInt32("MessageColors", *this->pMessageColors);

    // Strip any stray upper bits left over from legacy registry values or
    // out-of-bounds VisCheckBoxGroup clicks so bit 0 matches truthiness.
    *this->pShowAllHitPoints &= 1;
    this->Smoothing &= 1;
    *this->pShowFlyingHP &= 1;
    this->ShowTimeFlow &= 1;
    this->TipsMode &= 1;
    this->Acknowledgement &= 1;
    *this->pShadows &= 1;
    *this->pLightning &= 1;
    *this->pAnimation &= 1;
    this->ClanNames &= 1;
    *this->pMessageColors &= 1;
}

// replaces 4421be (client: 444790) - writes to settings.conf instead of registry
void GameSettings::Save(SettingsStore& store) {
    store.SetInt32("GameSpeed", *this->pGameSpeed);
    store.SetInt32("FormationMode", *this->pFormationMode);
    store.SetInt32("WimpyMode", *this->pWimpyMode);
    store.SetInt32("ShowAllHitPoints", *this->pShowAllHitPoints);
    store.SetInt32("Smoothing", this->Smoothing);
    store.SetInt32("ShowFlyingHP", *this->pShowFlyingHP);
    store.SetInt32("ShowTimeFlow", this->ShowTimeFlow);
    store.SetInt32("TipsMode", this->TipsMode);
    store.SetInt32("AutoCasting", this->AutoCasting);
    store.SetInt32("Acknowledgement", this->Acknowledgement);
    store.SetInt32("Shadows", *this->pShadows);
    store.SetInt32("Lighting", *this->pLightning);
    store.SetInt32("Animation", *this->pAnimation);
    store.SetInt32("ClanNames", this->ClanNames);
    store.SetInt32("MessageColors", *this->pMessageColors);
}

// 4a9f90 (client: 4adfc0)
DistortMap::DistortMap(int32_t outer, int32_t inner) {
    int32_t radius = (int32_t)sqrt((double)(outer * outer - (outer - inner) * (outer - inner)));
    this->radius = radius;
    this->offsets = new int16_t * [radius];
    for (int32_t i = 0; i < radius; i++) {
        this->offsets[i] = new int16_t[radius * 2];
    }
    this->outer = outer;
    this->inner = inner;
    this->BuildScaleTable();
}

// 4aa04f (client: 4ae07f)
DistortMap::~DistortMap() {
    for (int32_t i = 0; i < this->radius; i++) {
        delete[] this->offsets[i];
    }
    delete[] this->offsets;
}

// 47619a (client: 479ee6)
void FreeDistortMap() {
    free(g_ItemNamePktData);
    g_ItemNamePktData = nullptr;
    if (g_DistortMap != nullptr) {
        delete g_DistortMap;
        g_DistortMap = nullptr;
    }
}

// 4aa0af (client: 4ae0df)
void DistortMap::BuildScaleTable() {
    // scale[i] = i / (outer * sin(atan(i / (outer - inner))))
    double* scale = new double[this->radius];
    memset(scale, 0, this->radius * 4);
    for (int32_t i = 0; i < this->radius; i++) {
        double angle = atan((double)i / (this->outer - this->inner));
        if (i == 0) {
            scale[0] = 1.0;
        } else {
            scale[i] = i / (this->outer * sin(angle));
        }
    }
    for (int32_t i = 0; i < this->radius; i++) {
        for (int32_t j = 0; j < this->radius; j++) {
            int32_t r = (int32_t)(sqrt((double)(i * i + j * j)) + 0.5);
            if (r < this->radius) {
                this->offsets[i][j * 2] = (int16_t)(int32_t)(i * scale[r] + 0.5);
                this->offsets[i][j * 2 + 1] = (int16_t)(int32_t)(j * scale[r] + 0.5);
            } else {
                this->offsets[i][j * 2] = (int16_t)i;
                this->offsets[i][j * 2 + 1] = (int16_t)j;
            }
        }
    }
    delete[] scale;
}

// 4aa29b (client: 4ae2cb)
void DistortMap::RenderDistort(int32_t x, int32_t y) {
    Rect clip;
    GetClipRect(&clip);
    uint16_t* surface = (uint16_t*)g_selDrawBitmap.lpSurface;

    for (int32_t i = this->radius - 1; i >= 0; i--) {
        for (int32_t j = this->radius - 1; j >= 0; j--) {
            int32_t off_x = this->offsets[i][j * 2];
            int32_t off_y = this->offsets[i][j * 2 + 1];
            Point pt(x + i, y + j);
            if (clip.PtInRect(pt)) {
                Point src_pt(x + off_x, y + off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y + j) * g_selDrawBitmap.dwWidth + (x + i);
                    int32_t src_idx = (y + off_y) * g_selDrawBitmap.dwWidth + (x + off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            Point pt2(x + i, y - j);
            if (clip.PtInRect(pt2)) {
                Point src_pt(x + off_x, y - off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y - j) * g_selDrawBitmap.dwWidth + (x + i);
                    int32_t src_idx = (y - off_y) * g_selDrawBitmap.dwWidth + (x + off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            Point pt3(x - i, y + j);
            if (clip.PtInRect(pt3)) {
                Point src_pt(x - off_x, y + off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y + j) * g_selDrawBitmap.dwWidth + (x - i);
                    int32_t src_idx = (y + off_y) * g_selDrawBitmap.dwWidth + (x - off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            Point pt4(x - i, y - j);
            if (clip.PtInRect(pt4)) {
                Point src_pt(x - off_x, y - off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y - j) * g_selDrawBitmap.dwWidth + (x - i);
                    int32_t src_idx = (y - off_y) * g_selDrawBitmap.dwWidth + (x - off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
        }
    }
}
#endif // A2CLIENT

// 475e7a (client: 479bc6)
void InitCpuAndDistTables() {
    // In vanilla, here they checked if `CPUID` was available, and if yes --- called it to check if MMX is supported.
    // We just hardcode the MMX flag to 1, because where would you get a non-MMX CPU nowadays?
    g_CpuFeatureFlags = 2;

    // Fill the squared-distance table over the 21x21 visible range
    for (int32_t i = 0; i <= 20; i++) {
        for (int32_t j = 0; j <= 20; j++) {
            uint16_t dist = (uint16_t)(i * i + j * j);
            g_DistTable[i + 20][j + 20] = dist;
            g_DistTable[i + 20][20 - j] = dist;
            g_DistTable[20 - i][j + 20] = dist;
            g_DistTable[20 - i][20 - j] = dist;
        }
    }

#ifdef A2CLIENT
    // LANG_fix_codepage hook (client 479D7A): force DOS codepage flag instead of reading main\id.
    g_isDosCP = 1;
#else
    // Read the codepage flag from the end of "main\id"
    char idbuf[80];
    memset(idbuf, 0, 80);
    {
        ResArchiveFile file;
        file.Open("main\\id", BinaryFile::kRead, NULL);
        file.Read(idbuf, file.GetLength());
        file.Close();
    }
    g_isDosCP = idbuf[strlen(idbuf) - 1] - '0';
#endif

#ifdef A2CLIENT
    g_DistortMap = new DistortMap(0x14, 0x10);

    RegFile reg("graphics\\units\\material.reg");
    for (int32_t i = 0; i < 16; i++) {
        std::string key;
        key = StrFormat("Material%d", i);
        std::string path = reg.GetValueString(key.c_str(), "Path", "heroes");
        g_CUnitMaterialSpritePaths.push_back(path);
    }
#endif
}


// 43a857 (client: 43cc47)
void __cdecl PostConsoleLine(const char* source) {
    PostConsoleLine(source, ServerLogCategory::kAll);
}

void PostConsoleLine(const char* source, ServerLogCategory category) {
    // redir_log (server 43A872) / CHAT_logStrings (client 4021FE): write to Tangar's timestamped log file.
    log_format("%s\n", source != nullptr ? source : "");
    if (source == nullptr) {
        return;
    }

    if (g_Director != nullptr && g_Director->ui != nullptr) {
        g_Director->ui->PostLogLine(source, category);
    }
#ifdef A2CLIENT
    else if (g_IsServer == 0) {
        MainWindow* mainWnd = GetMainWindow();
        if (!mainWnd || mainWnd->sessionMode != SESSION_SERVER) {
            return;
        }
        size_t len = strlen(source) + 1;
        char* buf = (char*)malloc(len);
        strcpy(buf, source);
        PostMainWindowMessage(MAIN_MSG_LOG_MESSAGE, reinterpret_cast<uintptr_t>(buf), static_cast<intptr_t>(category));
    }
#endif

    // Append to log file if configured.
    if (g_Director == nullptr || g_Director->server_config.log_file.empty()) {
        return;
    }

    TextFile file;
    if (!file.Open(g_Director->server_config.log_file.c_str(), TextFile::kAppend)) {
        return;
    }

    DateTime now = DateTime::Now();
    std::string timestamp = now.Format("%d.%m.%y %H:%M:%S ");
    file.WriteString(timestamp + source + "\n");
}

// 43aa23 (client: 43ce08)
void LogMessage(std::string message) {
    PostConsoleLine(message.c_str());
}

// 4758cd (client: 47961d)
void ReadFileToString(const char* fname, std::string* str) {

    ResArchiveFile f;
    f.Open(fname, BinaryFile::kRead);

    uint32_t len = f.GetLength();
    char* buf = (char *)malloc(len + 1);

    f.Read(buf, len);
    f.Close();

    buf[len] = 0;
    Cp1251ToCp866(buf, buf);

    *str = buf;

    free(buf);
}

// 476b21 (client: 47a86d)
void ParseTunes() {
    g_TunesMap.clear();
    for (int32_t i = 0; i < txt_tunes.GetCount(); i++) {
        std::string line(txt_tunes.GetLine(i));
        int32_t pos = StrFind(line, '=');
        std::string key = StrLeft(line, pos);
        std::string value = StrMid(line, pos + 1);
        g_TunesMap[(key).c_str()] = (value).c_str();
    }
#ifdef A2CLIENT
    if (tangar_cfg::GetA1MusicMode() == tangar_cfg::A1MusicMode::kMix) {
        const char* lang = tangar_cfg::z_russian ? "ru" : "en";
        std::string a1_tunes_path = StrFormat("data\\a1\\locale\\%s\\tunes.txt", lang);
        ResArchiveFile fil;
        if (FsIsRegularFile(a1_tunes_path.c_str()) && fil.Open(a1_tunes_path.c_str(), BinaryFile::kRead)) {
            uint32_t fsize = static_cast<uint32_t>(fil.GetLength());
            std::string buf(fsize, '\0');
            if (fsize > 0) {
                fil.Read(&buf[0], fsize);
            }
            fil.Close();
            size_t start = 0;
            while (start < buf.size()) {
                size_t end = buf.find('\n', start);
                if (end == std::string::npos) {
                    end = buf.size();
                }
                std::string line = buf.substr(start, end - start);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (!line.empty()) {
                    Cp1251ToCp866(line.c_str(), &line[0]);
                    int32_t pos = StrFind(line, '=');
                    if (pos > 0) {
                        std::string key = StrLeft(line, pos);
                        StrMakeLower(key);
                        std::string value = StrMid(line, pos + 1);
                        g_TunesMap[std::string("a1\\") + key] = value;
                    }
                }
                start = end + 1;
            }
        }
    }
#endif
}


// 4a4720 (client: 4a8090)
int32_t GetRandS16(int32_t range) {
    return static_cast<int32_t>((static_cast<int64_t>(A2Rand()) * range) / 32767) % range;
}

// 4f7188 (client: 4f8233)
int32_t ParseConfig(const char* fname) {
#ifndef A2CLIENT
    // Tangar config v2.0: the patched server replaces the stock parser
    // wholesale with the manager's ReadConfig (imp_ParseConfig takeover at
    // this address; the load_config hook at 482CCC only re-pushed the same
    // "server.cfg" argument, so nothing else is needed there). ReadConfig
    // also accepts the keys of a retail server.cfg (stock compatibility
    // block inside it), so an existing config keeps working.
    return ReadConfig(fname);
#else
    TextFile file;
    if (!file.Open(fname, TextFile::kRead)) {
        return -1;
    }

    std::string section_name;
    int32_t line_num = 1;

    while (file.GetPosition() < file.GetLength()) {
        std::string original_line;
        file.ReadString(original_line);

        std::string lowered(original_line);
        StrMakeLower(lowered);

        int semicolon_pos = StrFind(lowered, ';');
        int eq_pos = StrFind(lowered, '=');

        if (semicolon_pos >= 0 && eq_pos >= semicolon_pos) {
            eq_pos = -1;
        }

        if (semicolon_pos != -1) {
            lowered = StrLeft(lowered, semicolon_pos);
        }


        if (lowered.empty()) {
            line_num++;
            continue;
        }

        if (lowered[0] == '[') {
            // Section header
            lowered = StrMid(lowered, 1);
            StrTrimLeft(lowered);
            int close_bracket = StrFind(lowered, ']');
            if (close_bracket == -1) {
                return line_num;
            }
            lowered = StrLeft(lowered, close_bracket);
            StrTrimRight(lowered);
            section_name = lowered;
        } else if (section_name == "maps") {
            // Maps section
            StrTrimLeft(lowered);
            StrTrimRight(lowered);
            if (lowered.empty()) {
                continue; // Empty maps lines don't increment line_num (matches original)
            }
            if (eq_pos == -1) {
                g_Director->server_config.map_names.push_back(lowered);
                g_Director->server_config.map_durations.push_back(0x7FFFFFFF);
            } else {
                std::string temp(lowered);
                lowered = StrLeft(lowered, eq_pos);
                StrTrimRight(lowered);
                temp = StrMid(temp, eq_pos + 1);
                StrTrimLeft(temp);
                uint32_t map_dur_sec = 0x7FFFFFFFu;
                if (!temp.empty() && !ParseDurationSeconds(temp, 3600, &map_dur_sec)) {
                    return line_num;
                }
                g_Director->server_config.map_names.push_back(lowered);
                g_Director->server_config.map_durations.push_back(map_dur_sec);
            }
        } else if (eq_pos != -1 && section_name != "bannedplayers") {
            // Key=value line (not in bannedplayers section)
            std::string value_lowered = StrMid(lowered, eq_pos + 1);
            StrTrimLeft(value_lowered);
            StrTrimRight(value_lowered);

            std::string value_original = StrMid(original_line, eq_pos + 1);
            StrTrimLeft(value_original);
            StrTrimRight(value_original);

            int int_value = atoi(value_lowered.c_str());

            if (StrFind(lowered, "repopdelay") == 0 && section_name == "settings") {
                if (int_value < 20) { int_value = 20; }
                if (int_value > 500) { int_value = 500; }
                g_Director->server_config.repop_delay = int_value;
            } else if (StrFind(lowered, "logintimeout") == 0 && section_name == "settings") {
                if (int_value < 10) { int_value = 10; }
                if (int_value > 300) { int_value = 300; }
                g_Director->server_config.login_timeout = int_value;
            } else if (StrFind(lowered, "reconnectdelay") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 1; }
                g_Director->server_config.reconnect_delay = int_value;
            } else if (StrFind(lowered, "protocol") == 0 && section_name == "settings") {
                // Protocol setting is read but ignored.
            } else if (StrFind(lowered, "gametype") == 0 && section_name == "settings") {
                if (value_lowered == "cooperative") {
                    g_Director->server_config.gameType = GAME_TYPE_COOPERATIVE;
                } else if (value_lowered == "deathmatch") {
                    g_Director->server_config.gameType = GAME_TYPE_DEATHMATCH;
                } else if (value_lowered == "teamplay") {
                    g_Director->server_config.gameType = GAME_TYPE_TEAMPLAY;
                } else if (value_lowered == "arena") {
                    g_Director->server_config.gameType = GAME_TYPE_ARENA;
                } else {
                    return line_num;
                }
            } else if (StrFind(lowered, "gamespeed") == 0 && section_name == "settings") {
                if (int_value < 0 || int_value > 8) { int_value = 4; }
                g_Director->server_config.game_speed = int_value;
            } else if (StrFind(lowered, "logfile") == 0 && section_name == "settings") {
                g_Director->server_config.log_file = value_lowered;
            } else if (StrFind(lowered, "chrbase") == 0 && section_name == "settings") {
                g_Director->server_config.chr_base = value_lowered;
                int len = IntSize(g_Director->server_config.chr_base);
                if (len > 0 && (g_Director->server_config.chr_base.c_str())[len - 1] != '\\') {
                    g_Director->server_config.chr_base += '\\';
                }
            } else if (StrFind(lowered, "ipaddress2") == 0 && section_name == "settings") {
                g_Director->server_config.ip_address2 = value_lowered;
            } else if (StrFind(lowered, "ipaddress") == 0 && section_name == "settings") {
                g_Director->server_config.ip_address = value_lowered;
            } else if (StrFind(lowered, "hataddress") == 0 && section_name == "settings") {
                g_Director->server_config.hat_address = value_lowered;
            } else if (StrFind(lowered, "description") == 0 && section_name == "settings") {
                g_Director->server_config.server_name.clear();
                for (char c : value_original) {
                    if (c == '&' || c == '%' || c == '|' || c == '?' || (unsigned char)c >= 0x80) {
                        g_Director->server_config.server_name += '*';
                    } else {
                        g_Director->server_config.server_name += c;
                    }
                }
            } else if (StrFind(lowered, "serverid") == 0 && section_name == "settings") {
                g_Director->server_config.server_id = int_value;
            } else if (StrFind(lowered, "sayrange") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 255) { int_value = 255; }
                g_Director->server_config.chat_range = int_value;
            } else if (StrFind(lowered, "shoutdelay") == 0 && section_name == "settings") {
                if (int_value < 0) { int_value = 0; }
                g_Director->server_config.shout_delay = int_value;
            } else if (StrFind(lowered, "shutdowndelay") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 60) { int_value = 5; }
                g_Director->server_config.shutdown_delay = int_value;
            } else if (StrFind(lowered, "maxplayers") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 16) { int_value = 16; }
                g_Director->server_config.max_players = int_value;
            } else if (StrFind(lowered, "fraglimit") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0x7FFFFFFF; }
                g_Director->server_config.frag_limit = int_value;
            } else if (StrFind(lowered, "arenatimelimit") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0x7FFFFFFF; }
                g_Director->server_config.arena_time_limit = int_value;
            } else if (StrFind(lowered, "flagscore") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 1; }
                g_Director->server_config.flag_score = int_value;
            } else if (StrFind(lowered, "save") == 0 && section_name == "settings") {
                if (value_lowered == "client") {
                    g_Director->server_config.save_is_server = 0;
                } else if (value_lowered == "server") {
                    g_Director->server_config.save_is_server = 1;
                } else {
                    return line_num;
                }
            } else if (StrFind(lowered, "scaledmaps") == 0 && section_name == "settings") {
                if (value_lowered == "on") {
                    g_Director->server_config.map_range_check = 1;
                } else if (value_lowered == "off") {
                    g_Director->server_config.map_range_check = 0;
                } else {
                    return line_num;
                }
            } else if (StrFind(lowered, "alwaysloadsacks") == 0 && section_name == "settings") {
                if (value_lowered == "on") {
                    g_Director->server_config.always_load_sacks = 1;
                } else if (value_lowered == "off") {
                    g_Director->server_config.always_load_sacks = 0;
                } else {
                    return line_num;
                }
            } else if (StrFind(lowered, "treasureprobability") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0; }
                if (int_value > 100) { int_value = 100; }
                g_Director->server_config.treasure_probability = int_value;
            } else if ((StrFind(lowered, "astar_pathfinding") == 0 || StrFind(lowered, "astarpathfinding") == 0) && section_name == "settings") {
                if (value_lowered == "on" || value_lowered == "yes" || value_lowered == "y" || value_lowered == "true" || value_lowered == "1") {
                    g_Director->server_config.astar_pathfinding = true;
                } else if (value_lowered == "off" || value_lowered == "no" || value_lowered == "n" || value_lowered == "false" || value_lowered == "0") {
                    g_Director->server_config.astar_pathfinding = false;
                } else {
                    return line_num;
                }
#if A2_ENABLE_EFFECTS_HUD
            } else if ((StrFind(lowered, "send_effect_duration") == 0 || StrFind(lowered, "sendeffectduration") == 0) && section_name == "settings") {
                if (value_lowered == "on" || value_lowered == "yes" || value_lowered == "y" || value_lowered == "true" || value_lowered == "1") {
                    g_Director->server_config.send_effect_duration = true;
                } else if (value_lowered == "off" || value_lowered == "no" || value_lowered == "n" || value_lowered == "false" || value_lowered == "0") {
                    g_Director->server_config.send_effect_duration = false;
                } else {
                    return line_num;
                }
#endif
            } else {
                return line_num;
            }
        } else {
            // No '=' or section is "bannedplayers"
            if (section_name == "bannedips") {
                StrTrimLeft(lowered);
                StrTrimRight(lowered);
                g_Director->server_config.banned_ips.push_back(lowered);
            } else if (section_name == "bannedplayers") {
                StrTrimLeft(original_line);
                StrTrimRight(original_line);
                g_Director->server_config.banned_names.push_back(original_line);
            } else if (section_name == "reporttowww") {
                StrTrimLeft(lowered);
                StrTrimRight(lowered);
                g_Director->server_config.report_to_www.push_back(lowered);
            } else {
                StrTrimRight(lowered);
                if (!lowered.empty()) {
                    return line_num;
                }
            }
        }

        line_num++;
    }

    return 0;
#endif // A2CLIENT
}




bool EnsureChrBaseDir(const std::string& chr_base, std::string* error_out) {
    if (chr_base.empty()) {
        if (error_out != nullptr) {
            *error_out = "Missing 'ChrBase' parameter in config file.";
        }
        return false;
    }

    std::string ffdir = FsResolvePath(StrLeft(chr_base, IntSize(chr_base) - 1));
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(ffdir.c_str(), ec);
    if (!ec && std::filesystem::exists(st)) {
        if (!std::filesystem::is_directory(st)) {
            if (error_out != nullptr) {
                *error_out = "Invalid ChrBase directory \"" + ffdir + "\"";
            }
            return false;
        }
    } else {
        if (!std::filesystem::create_directories(ffdir.c_str(), ec)) {
            if (error_out != nullptr) {
                *error_out = "ChrBase directory \"" + ffdir + "\" does not exist and can't be created";
            }
            return false;
        }
    }
    return true;
}

#ifndef A2CLIENT
static void LoadDefaultTextTables() {
    ReadFileToString("main\\text\\help.txt", &g_HelpStr);

    txt_main.LoadChunkFile("main\\text\\main.txt");
    txt_heropicture.LoadChunkFile("main\\text\\heropicture.txt");
    txt_stats.LoadChunkFile("main\\text\\stats.txt");
    txt_spells.LoadChunkFile("main\\text\\spells.txt");
    txt_spell.LoadChunkFile("main\\text\\spell.txt");
    txt_dialogs.LoadChunkFile("main\\text\\dialogs.txt");
    txt_unitname.LoadChunkFile("main\\text\\unitname.txt");
    txt_building.LoadChunkFile("main\\text\\building.txt");
    txt_itemname.LoadChunkFile("main\\text\\itemname.txt");
    txt_npcnames.LoadChunkFile("main\\text\\npcnames.txt");
    txt_cutscene.LoadChunkFile("main\\text\\cutscene.txt");
    txt_cutpaths.LoadChunkFile("main\\text\\cutpaths.txt");
    txt_tunes.LoadChunkFile("main\\text\\tunes.txt");
    txt_patch.LoadChunkFile("patch\\patch.txt");
}
#endif

#ifdef A2CLIENT
// 4823bd (client: 48626d)
int32_t GameApp::InitInstance() {
#ifdef A2CLIENT
    g_IsServer = 0;
#else
    g_IsServer = 1;
#endif
    tangar_crash::SetExceptionFilter();

    g_CmdLatency = g_Cli.latency_ms;
    g_CmdTimeout = g_Cli.timeout_ms;

#ifdef A2CLIENT
#if A2_ENABLE_EFFECTS_HUD
    g_VisEffectsEnabled = g_Cli.show_effects;
    g_VisEffectsPosition = g_Cli.show_effects_position;
    g_VisEffectsOrientation = g_Cli.show_effects_orientation;
    g_VisEffectsAlign = g_Cli.show_effects_align;
#endif
    // Tangar a2mgr DllMain_Init: wait before video/window initialization after
    // an auto-updater or settings-triggered self-restart ("-delay ...").
    if (g_Cli.delay_ms > 0) {
        SleepMs(g_Cli.delay_ms);
    }
    SettingsStore settings_store;
    LoadOrMigrateSettings(settings_store);
    tangar_cfg::LoadFromStore(settings_store);
    tangar_hotkeys::LoadAliases(settings_store);
    tangar_cfg::InitClientLogFile();
#ifdef A2TANGAR_HAT
    tangar_client::CleanupOldUpdateFiles();
    if (tangar_cfg::autoupdate) {
        if (!tangar_client::EnsureDataBootstrapped()) {
            g_Director->config.ExitingCleanly = true;
            return 0;
        }
    } else {
        log_format("[autoupdate] Disabled in config (autoupdate = false)\n");
    }
    if (tangar_cfg::MigrateLegacyConfigIfNeeded(settings_store)) {
        settings_store.SaveFile(kSettingsFileName);
        tangar_cfg::LoadFromStore(settings_store);
        tangar_hotkeys::LoadAliases(settings_store);
    }
#endif
    tangar_locale::DecideLanguage();
    if (!FsExists("maps")) {
        FsCreateDirectory("maps");
    }
    if (tangar_cfg::z_screendir && !FsExists("screenshots")) {
        FsCreateDirectory("screenshots");
    }
#else
    SettingsStore settings_store;
    LoadOrMigrateSettings(settings_store);
#endif

    if (!settings_store.GetStringBuf("CDSPEED", g_CdSpeed, sizeof(g_CdSpeed))) {
        strcpy(g_CdSpeed, "-4x");
    }

    if (!settings_store.GetStringBuf("RESOLUTION", g_resolution, sizeof(g_resolution))) {
        strcpy(g_resolution, "-640");
    }

    FsGetCurrentDir(g_InitialWorkingDir, sizeof(g_InitialWorkingDir));

#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    uint32_t early_server_id = server_icon::InitProcessIdentity(g_Cli.EffectiveCfgPath());
#endif

    MainWindow* mwnd = new MainWindow();

    this->main_window = mwnd;

#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    server_icon::Apply(mwnd->m_hWnd, early_server_id);
#endif

#ifdef _WIN32
    mwnd->ShowWindow(m_nCmdShow);

    g_MainWndHWND = mwnd->m_hWnd;

    if (g_IsServer == 0) {
        SetCursor(NULL);
    } else {
        SetCursor(::LoadCursorA(0, IDC_ARROW));
    }
#else
    mwnd->ShowWindow(SW_SHOWDEFAULT);
#endif

    FsGetCurrentDir(g_WorkingDir, sizeof(g_WorkingDir));

    char path[260];
    FsGetTempDir(path, sizeof(path));

    path[strlen(path) - 1] = 0;

    Resources::StaticAddPath(path);

    g_IsCdPresent = 1;

    Resources::StaticAddResFile("graphics.res");
    Resources::StaticAddResFile("main.res");
    Resources::StaticAddResFile("patch.res");
#ifdef A2CLIENT
    Resources::TryStaticAddResFile("locale.res");
    Resources::StaticAddResFile("world.res");
#else
    try {
        if (!Resources::TryStaticAddResFile("world_srv.res")) {
            Resources::StaticAddResFile("world.res");
        }
    } catch (const std::exception&) {
        Resources::StaticAddResFile("world.res");
    }
#endif
#ifdef A2CLIENT
    const bool has_music_res = Resources::TryStaticAddResFile("music.res");
    const bool has_music_dir = FsIsDirectory("data\\music");
    if (!has_music_dir && !has_music_res) {
        g_SoundSettings.music_allowed = 0;
    }
    Resources::TryStaticAddResFile("video.res");
#else
    try {
        Resources::TryStaticAddResFile("music.res");
    } catch (const std::exception&) {
        g_SoundSettings.music_allowed = 0;
        g_IsCdPresent = 0;
    }
    try {
        Resources::TryStaticAddResFile("video.res");
    } catch (const std::exception&) {
        g_EnableVideo = 0;
        g_IsCdPresent = 0;
    }
#endif

    if (g_Cli.nomusic) {
        g_SoundSettings.music_allowed = 0;
    }

    if (g_Cli.trace) {
        g_EnableTrace = 1;
    }

    if (g_Cli.perf) {
        g_Director->server_perf.SetEnabled(true);
    }

    g_Director->ll_driver.keepalive = 0;

    Resources::StaticAddResFile("sfx.res");
    Resources::StaticAddResFile("movies.res");
    Resources::StaticAddResFile("scenario.res");
    try {
#ifndef A2CLIENT
        Resources::TryStaticAddResFile("speech.res");
#else
        Resources::StaticAddResFile("speech.res");
#endif
    } catch (const std::exception&) {
    }

    Resources::MarkSubstitutedFiles("update.lst");

    mwnd->UpdateClipCursor();

    InitCpuAndDistTables();

    mwnd->m_FameHall.ZeroFactors();
    mwnd->m_FameHall.SetDifficulty(1);
    mwnd->m_FameHall.AddTextDocument(1);

    g_VideoOptionFlags = 0;

    if (g_Cli.safevideo) {
        g_CmdSafeVideo = 1;
    }

    if (g_Cli.has_cfg) {
        int32_t ierr = ParseConfig(g_Cli.cfg_path.c_str());
        if (ierr != 0) {
            std::string msg;
            if (ierr < 1) {
                msg = "Error loading " + g_Cli.cfg_path + ".";
            } else {
                msg = StrFormat("Error in %s. Line %d.", g_Cli.cfg_path.c_str(), ierr);
            }

            ShowMessageBox(msg.c_str());
        }
    } else {
        int32_t ierr = ParseConfig("server.cfg");
        if (ierr > 0) {
            std::string msg;
            msg = StrFormat("Error in server.cfg. Line %d.", ierr);

            ShowMessageBox(msg.c_str());
        }
    }

#ifndef A2CLIENT
    {
        std::string res_err;
        if (!g_Director->InitResources(&res_err)) {
            ShowMessageBox(res_err.c_str());
            exit(1);
        }
    }
#endif
#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    server_icon::Apply(mwnd->m_hWnd, g_Director->server_config.server_id);
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    // DllMain LoadThresholds (srvmgr.cpp:2719-2756). thresholds.cfg is the
    // Tangar balance configuration: Tangar builds only.
    try {
        thresholds::thresholds.LoadFromFile(thresholds::ResolveThresholdsFile());
    } catch (const thresholds::ParseException& error) {
        log_format("Loading thresholds failed: %s\n", error.what());
    }
#endif
#ifndef A2CLIENT
    // DllMain StartControlThread (srvmgr.cpp:2769)
    tangar_ctl::StartControlThread();
#endif
#ifndef A2CLIENT
    {
        std::string chr_err;
        if (!EnsureChrBaseDir(g_Director->server_config.chr_base, &chr_err)) {
            ShowMessageBox(chr_err.c_str());
            exit(1);
        }
    }
#endif

    if (!InitVideo()) {
        ShowMessageBox("Unable to initialize video");
        exit(1);
    }

#ifdef A2CLIENT
    if (!tangar_cfg::IsWindowed() && !SetVideoMode()) {
#else
    if (!g_Cli.window && !SetVideoMode()) {
#endif
        ShowMessageBox("Unable to set video mode");
        exit(1);
    }

#ifdef A2CLIENT
    // LANG_change_48626D (client 486C39): load text tables from the locale selected in DecideLanguage().
    ReadFileToString(tangar_locale::help, &g_HelpStr);

    txt_main.LoadChunkFile(tangar_locale::main_txt);
    txt_heropicture.LoadChunkFile(tangar_locale::heropicture);
    txt_stats.LoadChunkFile(tangar_locale::stats);
    txt_spells.LoadChunkFile(tangar_locale::spells);
    txt_spell.LoadChunkFile(tangar_locale::spell);
    txt_dialogs.LoadChunkFile(tangar_locale::dialogs);
    txt_unitname.LoadChunkFile(tangar_locale::unitname);
    txt_building.LoadChunkFile(tangar_locale::building);
    txt_itemname.LoadChunkFile(tangar_locale::itemname);
    txt_npcnames.LoadChunkFile(tangar_locale::npcnames);
    txt_cutscene.LoadChunkFile(tangar_locale::cutscene);
    txt_cutpaths.LoadChunkFile(tangar_locale::cutpaths);
    txt_tunes.LoadChunkFile(tangar_locale::tunes);
    txt_patch.LoadChunkFile(tangar_locale::patch_txt);
    tangar_signs::LoadSigns();
#else
    LoadDefaultTextTables();
#endif

    ParseTunes();

    DiskFile ffame;
    if (!ffame.Open("famehall.dat", BinaryFile::kRead)) {
        mwnd->m_FameHall.SeedDefaultEntries();
    } else {
        if (!ffame.GetLength()) {
            mwnd->m_FameHall.SeedDefaultEntries();
        } else {
            mwnd->m_FameHall.LoadEntries(&ffame);
        }

        ffame.Close();
    }

    char wintext[256];
    Cp866ToCp1251(TxtFile::AllLines[0x96], wintext);
    mwnd->SetWindowText(wintext);

    GetGameDataRes().ParseWorldIn("World\\Data\\");

    LoadItemNames();
    LoadFonts();
    mwnd->CreateUI();
    mwnd->LoadSettings();
    mwnd->app_initialized = 1;
    mwnd->LoadData();

    // client: 48626d — vanilla checked the CD before the main-menu message.
    // We have disabled the CD check.
#ifdef A2CLIENT
    if (g_IsCdPresent == 0) {
        mwnd->ShowNoCDIntro();
        mwnd->PostMessageA(MAIN_MSG_CD_CHECK_FAILED, 0, 0);
    }
    else {
#ifndef A2TANGAR_HAT
        if (!g_Cli.start_server && !g_Cli.has_cfg && !g_Cli.has_asl) {
            if (mwnd->PlayIntroVideos()) {
                mwnd->PlayVideo(0);
            }
        }
#endif
        mwnd->PostMessageA(MAIN_MSG_MAIN_MENU, 0, 0);
    }
#else
    mwnd->PostMessageA(MAIN_MSG_MAIN_MENU, 0, 0);
#endif

#ifdef _WIN32
    g_AutoRunEvent = CreateEventA(NULL, TRUE, TRUE, "Allods 2 AutoRun");
#endif

    // Vanilla client checked the `scenario.dll` presence before proceeding with startup.
    // We have Scenario statically linked, so we skip the check.

    mwnd->input_locked = 0;

    ExperienceTable::InitTable();
    SetMessageColors(g_MessageColors);

    return 1;
}

int GameApp::Run() {
    if (this->main_window == nullptr) {
        return this->ExitInstance();
    }

    bool bIdle = true;
    int32_t lIdleCount = 0;
    uint32_t last_idle_ts = GetTicksMs();

    auto is_idle_msg = [](uint32_t message) -> bool {
        if (message == WM_MOUSEMOVE || message == WM_NCMOUSEMOVE || message == WM_PAINT) {
            return false;
        }
        return true;
    };

    auto has_os_event = [this]() -> bool {
        if (SdlPlatformIsActive()) {
            return SdlPlatformHasPendingEvent();
        }
        if (this->main_window != nullptr && this->main_window->server_ui != nullptr) {
            return this->main_window->server_ui->HasPendingEvent();
        }
        return false;
    };

    auto next_os_event_is_mousemove = [this]() -> bool {
        if (SdlPlatformIsActive()) {
            return SdlPlatformNextEventIsMouseMove();
        }
        if (this->main_window != nullptr && this->main_window->server_ui != nullptr) {
            return this->main_window->server_ui->NextEventIsMouseMove();
        }
        return false;
    };

    for (;;) {
        if (this->main_window == nullptr || IsAppQuitting()) {
            return this->ExitInstance();
        }

        // Run idle frames while no app or OS event is pending.
        while (bIdle && this->main_window != nullptr && !IsAppQuitting() &&
               !HasQueuedMainWindowMessage() && !has_os_event()) {
            if (!this->OnIdle(lIdleCount++)) {
                bIdle = false;
            }
            last_idle_ts = GetTicksMs();
        }

        if (this->main_window == nullptr || IsAppQuitting()) {
            return this->ExitInstance();
        }

        int32_t pumped = 0;
        for (;;) {
            uint32_t msg_id = 0;
            PumpEventResult res = (pumped == 0)
                ? WaitAndPumpOneAppEvent(&msg_id)
                : PumpOneAppEvent(&msg_id);
            if (res == PumpEventResult::kQuit) {
                return this->ExitInstance();
            }
            if (res == PumpEventResult::kNone) {
                break;
            }

            if (this->main_window == nullptr || IsAppQuitting()) {
                return this->ExitInstance();
            }

            if (is_idle_msg(msg_id)) {
                bIdle = true;
                lIdleCount = 0;
            }

            pumped++;

            if (HasQueuedMainWindowMessage()) {
                continue;
            }

            if (!has_os_event()) {
                break;
            }

            if (bIdle && next_os_event_is_mousemove()) {
                uint32_t now = GetTicksMs();
                if (pumped >= 8 || now - last_idle_ts >= 8) {
                    if (!this->OnIdle(lIdleCount++)) {
                        bIdle = false;
                    }
                    if (this->main_window == nullptr || IsAppQuitting()) {
                        return this->ExitInstance();
                    }
                    last_idle_ts = GetTicksMs();
                    pumped = 0;
                    if (!HasQueuedMainWindowMessage() && !has_os_event()) {
                        break;
                    }
                }
            }
        }
    }
}

#ifdef A2CLIENT
void ReloadClientLanguage() {
    tangar_locale::DecideLanguage();

    // Free in exact reverse load order so TxtFile::AllLines indices stay consistent.
    txt_patch.Free();
    txt_tunes.Free();
    txt_cutpaths.Free();
    txt_cutscene.Free();
    txt_npcnames.Free();
    txt_itemname.Free();
    txt_building.Free();
    txt_unitname.Free();
    txt_dialogs.Free();
    txt_spell.Free();
    txt_spells.Free();
    txt_stats.Free();
    txt_heropicture.Free();
    txt_main.Free();

    ReadFileToString(tangar_locale::help, &g_HelpStr);

    txt_main.LoadChunkFile(tangar_locale::main_txt);
    txt_heropicture.LoadChunkFile(tangar_locale::heropicture);
    txt_stats.LoadChunkFile(tangar_locale::stats);
    txt_spells.LoadChunkFile(tangar_locale::spells);
    txt_spell.LoadChunkFile(tangar_locale::spell);
    txt_dialogs.LoadChunkFile(tangar_locale::dialogs);
    txt_unitname.LoadChunkFile(tangar_locale::unitname);
    txt_building.LoadChunkFile(tangar_locale::building);
    txt_itemname.LoadChunkFile(tangar_locale::itemname);
    txt_npcnames.LoadChunkFile(tangar_locale::npcnames);
    txt_cutscene.LoadChunkFile(tangar_locale::cutscene);
    txt_cutpaths.LoadChunkFile(tangar_locale::cutpaths);
    txt_tunes.LoadChunkFile(tangar_locale::tunes);
    txt_patch.LoadChunkFile(tangar_locale::patch_txt);

    tangar_signs::LoadSigns();
    ParseTunes();
    ReloadItemNames();
    tangar_locale::ReloadSettingsStrings();

    MainWindow* mwnd = GetMainWindow();
    if (mwnd != nullptr) {
        char wintext[256];
        Cp866ToCp1251(TxtFile::AllLines[0x96], wintext);
        mwnd->SetWindowText(wintext);
    }

#ifdef A2TANGAR_HAT
    tangar_menu::Free();
#endif
}
#endif

// 4835b0 (client: 4872dc)
int32_t GameApp::OnIdle(int32_t lCount) {
    static uint32_t idle_tick = 0;

    MainWindow* mwnd = GetMainWindow();
    if (mwnd == nullptr) {
        return 0;
    }

    if (mwnd->sessionMode == SESSION_SERVER && g_Director->server) {
        mwnd->IdleLoop();
    } else if ((mwnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
        if (mwnd->serverBootstrapEnabled == 0 || !g_Director->server) {
            if (mwnd->vis_netmapsel && g_Director->net_local.IsActive() == 0) {
                mwnd->vis_netmapsel->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
            }

            mwnd->vis_map_context->ProcessPackets(0);
        } else {
            uint32_t tick = GetTicksMs();
            if (tick - idle_tick > 62) {
                g_Director->server->PumpNetwork();
                mwnd->vis_map_context->ProcessPackets(0);
                idle_tick = tick;
            }
        }

        if (mwnd->has_focus != 0) {
            if (ShouldRenderFrame()) {
                mwnd->vis_root->MsgProc(VIS_MSG_FRAME_TICK, 0, 0);
            } else {
                SleepMs(1);
            }
        }

        g_mousept.Update();
    } else {
        if (mwnd->serverBootstrapEnabled == 0) {
            mwnd->RemoteGameIdle();
        } else if ((mwnd->dialogsMask & DIALOG_MASK_INGAME) != 0 && (mwnd->sessionMode != SESSION_LOCAL_BATTLE || (mwnd->dialogsMask & (DIALOG_MASK_FAME_HALL_DOC | DIALOG_MASK_POPUP)) == 0)) {
            if (mwnd->unlimited_speed == 0) {
                mwnd->SingleGameTimedIdle();
            } else {
                mwnd->SingleGameIdle();
            }
        }
    }
    g_Director->net_local.ProcessConnections();
    g_Director->net_main.ProcessConnections();
    g_mousept.Update();

    if (GetMainWindow() != nullptr && mwnd->vis_root != nullptr) {
        mwnd->vis_root->MsgProc(VIS_MSG_CURSOR_BLINK, 0, 0);
    }

    PresentFrameIfDirty(false);

    return 1;
}

// 4833f1 (client: 48711d)
int GameApp::ExitInstance() {
    g_Director->config.ExitingCleanly = true;
#ifndef A2CLIENT
    tangar_ctl::StopControlThread();
#endif
    if (g_EnableTrace != 0) {
        g_Director->net_main.WriteStatsLog("pkt.log");
    }

#ifdef _WIN32
    CloseHandle(g_AutoRunEvent);
#endif

#ifdef A2CLIENT
    tangar_signs::FreeSigns();
    tangar_menu::Free();
    TangarFreeItemSprites();
    tangar_client::FreePendingScreenshot();
#endif
    txt_patch.Free();
    txt_tunes.Free();
    txt_cutpaths.Free();
    txt_cutscene.Free();
    txt_npcnames.Free();
    g_GlobalMapLocationHints.Free();
    txt_itemname.Free();
    txt_building.Free();
    txt_unitname.Free();
    txt_dialogs.Free();
    txt_spell.Free();
    txt_spells.Free();
    txt_stats.Free();
    txt_heropicture.Free();
    txt_main.Free();

    StopGfxPresenter();
    UnloadGraphics();
    FreeDSound();
    FreeFontData();
    DeleteCursors();
    FreeDDraw();
    SdlPlatformShutdown();

    char path[256];
    FsGetTempDir(path, sizeof(path));

    std::string fpath = path;
#ifdef A2CLIENT
    fpath += StrFormat("allods-%u-*.$$$", A2GetCurrentPid());
#else
    fpath += "allods-2-*.$$$";
#endif

    for (const DirEntry& entry : FindMatchingFiles(fpath)) {
        FsRemoveFile(entry.path.c_str());
    }

    return 0;
}
#endif // A2CLIENT



// 497490 (client: 49a8b0)
int IsLateCampaignMission() {
    return ScenarioGetVar(0x300) > 0x77;
}


// 5421e9 (client: 5296c9)
void SrandInit() {
    A2Srand(GetTicksMs());
}

// Returns rand() / 32767.0 in [0, 1].
// 5421fd (client: 5296dd) - returns rand()/RAND_MAX in [0,1)
double __cdecl Rand01() {
    return (double)A2Rand() / 32767.0;
}

// Returns a uniform integer in [0, n].
// 542216 (client: 5296f6) - returns [0, n]
int32_t __cdecl Random0N(int32_t n) {
    if (n <= 0) {
        return 0;
    }
    return (int32_t)(((int64_t)A2Rand() * (n + 1)) / 0x8000);
}

// Returns a uniform integer in [1, n].
// 54223f (client: 52971f) - returns [1, n]
int32_t __cdecl Random1N(int32_t n) {
    return Random0N(n - 1) + 1;
}

// Pick a random (shape_id, material_id, item_data_id) combo from an equip table, skipping empty shape/material slots.
// 5498b8 (client: 52dcaf)
void __cdecl RollItemDataId(std::vector<WorldEquip>* table, int32_t* shape_id, int32_t* material_id, int32_t* item_data_id, int32_t min_id) {
    while (true) {
        *item_data_id = Random0N(IntSize(*table) - 1 - min_id) + min_id;
        bool has_material = false;
        for (int32_t i = 0; i < 7; i++) {
            if ((*table)[*item_data_id].shape_material_matrix[i] != 0) {
                has_material = true;
            }
        }
        if (has_material) {
            break;
        }
    }

    do {
        *shape_id = Random0N(6);
    } while ((*table)[*item_data_id].shape_material_matrix[*shape_id] == 0);

    do {
        *material_id = Random0N(15);
    } while (((*table)[*item_data_id].shape_material_matrix[*shape_id] & (1 << *material_id)) == 0);
}

// Create item of given category in price range.
// 549372 (client: 52d7df) - create item of given category in price range
Item* __cdecl RollItemInPriceRange(std::string category, int32_t min_price, int32_t max_price) {
    Item* item = nullptr;
    if (max_price - min_price < 10) {
        return nullptr;
    }

    int32_t attempts = 0;
    int32_t shape_id, material_id, item_data_id;

    if (category == "Weapon") {
        while (true) {
            delete item;
            item = nullptr;

            do {
                RollItemDataId(&GetGameDataRes().weapons, &shape_id, &material_id, &item_data_id, 2);
            } while (item_data_id == 0xD || item_data_id == 0xE);
            item = new Weapon(shape_id, material_id, item_data_id);

            if (attempts++ > 50) {
                return item;
            }

            if (min_price <= item->worth && item->worth <= max_price) {
                return item;
            }
        }
    }

    if (category == "Armor") {
        while (true) {
            delete item;
            item = nullptr;

            RollItemDataId(&GetGameDataRes().armors, &shape_id, &material_id, &item_data_id, 3);
            item = new Armor(shape_id, material_id, item_data_id);

            if (attempts++ > 50) {
                return item;
            }

            if (min_price <= item->worth && item->worth <= max_price) {
                return item;
            }
        }
    }

    if (category == "Shield") {
        while (true) {
            delete item;
            item = nullptr;

            RollItemDataId(&GetGameDataRes().shields, &shape_id, &material_id, &item_data_id, 1);
            item = new Shield(shape_id, material_id, item_data_id);

            if (attempts++ > 50) {
                return item;
            }

            if (min_price <= item->worth && item->worth <= max_price) {
                return item;
            }
        }
    }

    if (category == "Potion" && max_price >= 500) {
        while (true) {
            delete item;
            item = new Item(item_slot::magic_item, Random0N(12) + 1);

            if (attempts++ > 20) {
                return item;
            }
            if (item->worth >= min_price && item->worth <= max_price) {
                return item;
            }
        }
    }

    return RollRandomItem(min_price, max_price);
}

#ifdef A2CLIENT
// 41d723 (client: 41efa5)
void __stdcall ShowRoleKeyDialog(const char* str) {
    MainWindow* wnd = GetMainWindow();
    VisRoleKeyScreen* screen = new VisRoleKeyScreen(MAP_CHILD_ROLEKEY_SCREEN, 0x1E, 0x78, 0x262, 0x168, std::string(str));
    if (screen->is_npc != 0) {
        screen->AddChild(new VisBitmap(MAP_CHILD_ROLEKEY_PORTRAIT, 0x1E, 0x36, 0x76, 0xA8, nullptr, 2));
        screen->AddChild(new VisMultiText(MAP_CHILD_ROLEKEY_TEXT, 0x80, 0x24, 0x1AC, 0xAC, "Nothing to say", g_font1, clrsh_ShockingBlack, 0));
    } else {
        screen->AddChild(new VisMultiText(MAP_CHILD_ROLEKEY_TEXT, 0x30, 0x24, 0x1AC, 0xAC, "Nothing to say", g_font1, clrsh_ShockingBlack, 0));
    }
    screen->AddChild(new VisButton(MAP_CHILD_ROLEKEY_BUTTON, 0xC8, 0xAC, 0x118, 0xC6, TxtFile::AllLines[0x4D], g_font1, clrsh_TechBlack, 0x470, 0, NULL));
    wnd->PopUpScreen(screen);
}
#endif // A2CLIENT

// Create a random item (level = min value, max_gold = max value).
// 5499a6 (client: 52dd92)
Item* __cdecl RollRandomItem(int32_t level, int32_t max_gold) {
    double roll = Rand01();
    const char* category;
    if (roll < 0.4) {
        category = "Weapon";
    } else if (roll < 0.65) {
        category = "Armor";
    } else if (roll < 0.8) {
        category = "Shield";
    } else {
        category = "Potion";
    }
    return RollItemInPriceRange(category, level, max_gold);
}


// 4761dd (client: 479f29)
int32_t __cdecl AppGetWorkingDir(int maxchar, char* buf) {
    int ln = strlen(g_WorkingDir);
    if (ln > maxchar) {
        ln = maxchar;
    }

    strncpy(buf, g_WorkingDir, ln);
    buf[ln] = 0;
    return ln;
}

// 440d96 (client: 4431fd)
int __cdecl AppHasAnySaveFile() {
    char buf[260];
    AppGetWorkingDir(260 - 1, buf);
    std::string pattern = std::string(buf) + "\\game*.sav";
    return FindMatchingFiles(pattern).empty() ? 0 : 1;
}

// replaces 43eaa0 (client: 440f04) - uses DirEntry
void __cdecl AppFindSavesList(std::vector<DirEntry>* list, int p) {
    char buf[260];
    AppGetWorkingDir(260 - 1, buf);
    std::string pattern = std::string(buf) + "\\game*.sav";

    for (const DirEntry& entry : FindMatchingFiles(pattern)) {
        if (!entry.is_directory) {
            if (p == 0) {
                if (entry.filename != "game9999.sav" && entry.filename != "game9998.sav") {
                    list->push_back(entry);
                }
            } else {
                list->push_back(entry);
            }
        }
    }

    if (!list->empty()) {
        std::sort(list->begin(), list->end(), [](const DirEntry& a, const DirEntry& b) {
            return b.last_write_time < a.last_write_time;
        });
    }
}


// 59b753 (client: 56a603)
void LogWarning(const std::string& msg) {
    std::string str("WARNING! : ");
    str += msg;
    if (g_Director->server->multiplayer == 0) {
        g_Director->net_main.AnnouncePlayerName(str, nullptr);
    } else {
        LogMessage(str);
    }
}

#ifdef A2CLIENT
MainWindow* GetMainWindow() {
    return GameApp::theApp.main_window;
}
#endif

int ShowMessageBox(const char* text, uint32_t type, uint32_t /*help_id*/) {
#ifndef A2CLIENT
    (void)type;
    Printf("Error: %s", text != nullptr ? text : "");
    tangar_crash::WriteDiagnostic(text != nullptr ? text : "Error box");
    return 1;
#else
    SdlPlatformShowMessageBox("Allods 2", text != nullptr ? text : "", type);
    return IDOK;
#endif
}

#ifndef A2CLIENT
namespace {

MultiTenantHost* g_ActiveMultiTenantHost = nullptr;
HatRunner* g_ActiveHatRunner = nullptr;

#ifdef _WIN32
const char* ConsoleCtrlTypeName(DWORD ctrl_type) {
    switch (ctrl_type) {
    case CTRL_C_EVENT: return "CTRL_C_EVENT";
    case CTRL_BREAK_EVENT: return "CTRL_BREAK_EVENT";
    case CTRL_CLOSE_EVENT: return "CTRL_CLOSE_EVENT";
    case CTRL_LOGOFF_EVENT: return "CTRL_LOGOFF_EVENT";
    case CTRL_SHUTDOWN_EVENT: return "CTRL_SHUTDOWN_EVENT";
    default: return "UNKNOWN";
    }
}

BOOL WINAPI MultiTenantConsoleCtrlHandler(DWORD ctrl_type) {
    const char* name = ConsoleCtrlTypeName(ctrl_type);
    tangar_crash::LogHostEvent("MultiTenantConsoleCtrlHandler received %s (%lu)",
                               name, static_cast<unsigned long>(ctrl_type));

    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT ||
        ctrl_type == CTRL_CLOSE_EVENT || ctrl_type == CTRL_SHUTDOWN_EVENT) {
        std::printf("Stopping server, saving players...\n");
        std::fflush(stdout);
        if (g_ActiveMultiTenantHost != nullptr && g_ActiveMultiTenantHost->TenantCount() > 0) {
            g_ActiveMultiTenantHost->RequestStopAll(name);
        } else if (g_ActiveHatRunner != nullptr) {
            g_ActiveHatRunner->RequestStop();
        }
        if (ctrl_type == CTRL_CLOSE_EVENT || ctrl_type == CTRL_SHUTDOWN_EVENT) {
            // Give tenants and HAT time to flush player saves before Windows terminates on handler return.
            for (int32_t i = 0; i < 45; ++i) {
                const bool tenants_alive = (g_ActiveMultiTenantHost != nullptr && g_ActiveMultiTenantHost->AnyRunning());
                const bool hat_alive = (g_ActiveHatRunner != nullptr && g_ActiveHatRunner->IsRunning());
                if (!tenants_alive && !hat_alive) {
                    break;
                }
                SleepMs(100);
            }
        }
        return TRUE;
    }
    return FALSE;
}
#else
std::atomic<bool> g_PosixStopRequested{false};

void PosixSignalHandler(int /*sig*/) {
    g_PosixStopRequested.store(true);
}
#endif

void InitSharedDedicatedServerData(const std::vector<std::string>& cfgs, bool skip_thresholds_load = false) {
    g_CmdLatency = g_Cli.latency_ms;
    g_CmdTimeout = g_Cli.timeout_ms;
    g_EnableTrace = g_Cli.trace ? 1 : 0;
    g_IsCdPresent = 1;
    g_VideoOptionFlags = 0;

    FsGetCurrentDir(g_InitialWorkingDir, sizeof(g_InitialWorkingDir));
    FsGetCurrentDir(g_WorkingDir, sizeof(g_WorkingDir));

    // If base .res archives do not live next to the executable (e.g. exe is in a parent
    // directory hosting Server1..ServerN), add the first tenant's directory as a fallback
    // search path so shared main.res / patch.res / scenario.res can still be mounted.
    if (!FsIsRegularFile("main.res")) {
        for (const std::string& cfg : cfgs) {
            std::error_code ec;
            std::filesystem::path parent = std::filesystem::absolute(std::filesystem::path(cfg), ec)
                .lexically_normal().parent_path();
            if (!parent.empty()) {
                std::string dir = NormalizeDirectoryPath(parent.string());
                if (!dir.empty() && FsIsRegularFile((dir + "\\main.res").c_str())) {
                    Resources::StaticAddPath(dir.c_str());
                    break;
                }
            }
        }
    }

    char path[260] = {};
    FsGetTempDir(path, sizeof(path));
    size_t plen = strlen(path);
    if (plen > 0) {
        path[plen - 1] = 0;
    }
    Resources::StaticAddPath(path);

    Resources::TryStaticAddResFile("graphics.res");
    if (!Resources::TryStaticAddResFile("main.res")) {
        throw FileException(FileException::kFileNotFound);
    }
    if (!Resources::TryStaticAddResFile("patch.res")) {
        throw FileException(FileException::kFileNotFound);
    }
    if (!Resources::TryStaticAddResFile("world_srv.res")) {
        Resources::TryStaticAddResFile("world.res");
    }
    Resources::TryStaticAddResFile("scenario.res");
    Resources::MarkSubstitutedFiles("update.lst");

    InitCpuAndDistTables();
    ExperienceTable::InitTable();

#ifdef A2TANGAR_HAT
    if (!skip_thresholds_load) {
        try {
            thresholds::thresholds.LoadFromFile(thresholds::ResolveThresholdsFile());
        } catch (const thresholds::ParseException& error) {
            log_format("Loading thresholds failed: %s\n", error.what());
        }
    }
#else
    (void)skip_thresholds_load;
#endif

    LoadDefaultTextTables();
    ParseTunes();
}

void CleanupSharedDedicatedServerData() {
    txt_patch.Free();
    txt_tunes.Free();
    txt_cutpaths.Free();
    txt_cutscene.Free();
    txt_npcnames.Free();
    g_GlobalMapLocationHints.Free();
    txt_itemname.Free();
    txt_building.Free();
    txt_unitname.Free();
    txt_dialogs.Free();
    txt_spell.Free();
    txt_spells.Free();
    txt_stats.Free();
    txt_heropicture.Free();
    txt_main.Free();
    free(g_ItemNamePktData);
    g_ItemNamePktData = nullptr;
}

int RunHeadlessOrMultiTenantServer(int nCmdShow) {
    (void)nCmdShow;
    g_IsServer = 1;
    tangar_crash::SetMultiTenantMode(true);
    tangar_crash::SetExceptionFilter();

    A2SocketStartup();

    const bool run_hat = g_Cli.run_hat;
#ifdef _WIN32
    const bool use_web = g_Cli.web_ui;
    const bool use_window = !g_Cli.headless && (!use_web || g_Cli.window);
    // In GUI window mode without -console/--web, detach any parent cmd/PowerShell
    // console inherited via InitGuiConsole() so closing or pressing Ctrl+C in the
    // launching terminal cannot deliver CTRL_CLOSE_EVENT/CTRL_C_EVENT to the server.
    if (use_window && !g_Cli.console && !use_web && GetConsoleWindow() != nullptr) {
        tangar_crash::LogHostEvent("Window mode: detaching inherited parent console to prevent terminal close/Ctrl+C shutdowns");
        FreeConsole();
    }
    const bool console_attached = (GetConsoleWindow() != nullptr);
    const bool echo_console = g_Cli.console || (!use_window && !use_web && console_attached);
#else
    const bool use_web = g_Cli.web_ui || !g_Cli.headless;
    const bool use_window = false;
    const bool console_attached = true;
    const bool echo_console = g_Cli.console || !use_web;
#endif

    tangar_crash::LogHostEvent("All-in-one host starting (version=%s, hat=%d, window=%d, web=%d, headless=%d, console_attached=%d)",
                               (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown",
                               run_hat ? 1 : 0,
                               use_window ? 1 : 0,
                               use_web ? 1 : 0,
                               g_Cli.headless ? 1 : 0,
                               console_attached ? 1 : 0);

    std::unique_ptr<HatRunner> hat;
    if (run_hat) {
        HatRunnerOptions hat_opts;
        hat_opts.cfg_path = g_Cli.hat_cfg_path.empty() ? "redhat.cfg" : g_Cli.hat_cfg_path;
        hat_opts.echo_console = echo_console;
        hat_opts.init_winsock = false; // A2SocketStartup already called above
        hat = std::make_unique<HatRunner>(hat_opts);

        std::string hat_error;
        if (!hat->Initialize(&hat_error)) {
            std::fprintf(stderr, "Failed to start HAT: %s\n", hat_error.c_str());
            std::fflush(stderr);
#ifdef _WIN32
            if (use_window) {
                ::MessageBoxA(nullptr, hat_error.c_str(), "Allods 2 HAT", MB_OK | MB_ICONERROR);
            }
#endif
            A2SocketCleanup();
            return 1;
        }
        hat->Start();
    }

    std::vector<std::string> cfgs = g_Cli.cfg_paths;
    if (cfgs.empty() && hat != nullptr) {
        cfgs = hat->GetConfiguredServerConfigs();
    }
    if (cfgs.empty() && (!run_hat || FsIsRegularFile("server.cfg"))) {
        cfgs.push_back("server.cfg");
    }

    const bool is_multi = cfgs.size() > 1;
#if defined(A2TANGAR_HAT) && defined(_WIN32)
    if (use_window && !run_hat && cfgs.size() == 1) {
        server_icon::InitProcessIdentity(cfgs[0].c_str());
    }
#endif

    bool shared_data_loaded = false;
    if (!cfgs.empty()) {
        InitSharedDedicatedServerData(cfgs, run_hat);
        shared_data_loaded = true;
    }

#ifdef _WIN32
    if (echo_console && GetConsoleWindow() != nullptr) {
        std::string title;
        if (run_hat) {
            title = StrFormat("Allods 2 HAT + Server (%zu instance%s)", cfgs.size(), cfgs.size() == 1 ? "" : "s");
        } else if (is_multi) {
            title = StrFormat("Allods 2 Multi-Tenant Server (%zu instances)", cfgs.size());
        } else {
            title = "Allods 2 Dedicated Server (headless)";
        }
        SetConsoleTitleA(title.c_str());
    }
#endif

    MultiTenantHost host;
    for (const std::string& cfg : cfgs) {
        ServerRunnerOptions opts;
        opts.cfg_path = cfg;
        opts.map_override = g_Cli.has_map ? g_Cli.map_name : "";
        opts.multi_tenant = is_multi;
        opts.perf_enabled = g_Cli.perf;
        opts.echo_console = echo_console;
        host.AddTenant(opts);
    }

    std::string init_error;
    if (!cfgs.empty() && !host.StartAll(&init_error)) {
        std::fprintf(stderr, "Failed to start server: %s\n", init_error.c_str());
        std::fflush(stderr);
#ifdef _WIN32
        if (use_window) {
            ::MessageBoxA(nullptr, init_error.c_str(), "Allods 2 Server", MB_OK | MB_ICONERROR);
        }
#endif
        if (hat != nullptr) {
            hat->RequestStop();
            hat->Wait();
        }
        if (shared_data_loaded) {
            CleanupSharedDedicatedServerData();
        }
        A2SocketCleanup();
        return 1;
    }

    g_ActiveMultiTenantHost = &host;
    g_ActiveHatRunner = hat.get();
    tangar_crash::SetEmergencySaveAllCallback([&host]() {
        host.EmergencySaveAllTenants();
    });
    tangar_crash::LogHostEvent("All-in-one host running (%zu tenant(s), hat=%d)",
                               host.TenantCount(), run_hat ? 1 : 0);
#ifdef _WIN32
    if (console_attached) {
        SetConsoleCtrlHandler(&MultiTenantConsoleCtrlHandler, TRUE);
    }
#else
    g_PosixStopRequested.store(false);
    std::signal(SIGINT, &PosixSignalHandler);
    std::signal(SIGTERM, &PosixSignalHandler);
    std::atomic<bool> signal_watcher_done{false};
    std::thread signal_watcher([&]() {
        while (!signal_watcher_done.load()) {
            if (g_PosixStopRequested.exchange(false)) {
                std::printf("Stopping server, saving players...\n");
                std::fflush(stdout);
                if (host.TenantCount() > 0) {
                    host.RequestStopAll("POSIX SIGINT/SIGTERM");
                } else if (hat != nullptr) {
                    hat->RequestStop();
                }
            }
            SleepMs(50);
        }
    });
#endif

    std::unique_ptr<WebServerUI> web_ui;
    if (use_web) {
        web_ui = std::make_unique<WebServerUI>(host, hat.get(), g_Cli.web_bind, g_Cli.web_port);
        std::string web_error;
        if (!web_ui->Start(&web_error)) {
            std::fprintf(stderr, "Failed to start Web UI: %s\n", web_error.c_str());
            std::fflush(stderr);
#ifdef _WIN32
            if (use_window) {
                ::MessageBoxA(nullptr, web_error.c_str(), "Allods 2 Web UI", MB_OK | MB_ICONERROR);
            }
#endif
            host.RequestStopAll("Web UI startup failure");
            host.WaitAll();
            tangar_crash::SetEmergencySaveAllCallback(nullptr);
#ifdef _WIN32
            if (console_attached) {
                SetConsoleCtrlHandler(&MultiTenantConsoleCtrlHandler, FALSE);
            }
#else
            signal_watcher_done.store(true);
            signal_watcher.join();
#endif
            g_ActiveHatRunner = nullptr;
            g_ActiveMultiTenantHost = nullptr;
            if (hat != nullptr) {
                hat->RequestStop();
                hat->Wait();
            }
            if (shared_data_loaded) {
                CleanupSharedDedicatedServerData();
            }
            A2SocketCleanup();
            return 1;
        }
        const std::string web_url = web_ui->GetUrl();
#ifdef _WIN32
        if (!use_window && GetConsoleWindow() != nullptr) {
            std::string title = StrFormat("Allods 2 Server - %s", web_url.c_str());
            SetConsoleTitleA(title.c_str());
        }
#endif
        std::printf("Allods 2 Dedicated Server (%s)\n",
                    (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");
        std::printf("Web UI available at: %s\n", web_url.c_str());
        if (!use_window) {
            std::printf("Press Ctrl+C to stop the server cleanly.\n");
        }
        std::fflush(stdout);
    }

    int rc = 0;
#ifdef _WIN32
    if (use_window) {
        rc = RunMultiTenantWin32Window(host, nCmdShow, hat.get());
    } else
#endif
    if (!cfgs.empty()) {
        rc = host.WaitAll();
    } else if (hat != nullptr) {
        hat->Wait();
    }

    tangar_crash::SetEmergencySaveAllCallback(nullptr);
#ifdef _WIN32
    if (console_attached) {
        SetConsoleCtrlHandler(&MultiTenantConsoleCtrlHandler, FALSE);
    }
#else
    signal_watcher_done.store(true);
    signal_watcher.join();
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
#endif
    g_ActiveHatRunner = nullptr;
    g_ActiveMultiTenantHost = nullptr;

    // Shut down HAT only after every tenant has exited and returned its characters.
    if (hat != nullptr) {
        hat->RequestStop();
        hat->Wait();
    }

    if (web_ui != nullptr) {
        web_ui->Stop();
    }

    if (shared_data_loaded) {
        CleanupSharedDedicatedServerData();
    }
    A2SocketCleanup();
    tangar_crash::LogHostEvent("All-in-one host exiting cleanly (rc=%d)", rc);
    return rc;
}

#ifdef A2TANGAR_HAT
bool HasAlmExtension(const std::filesystem::path& p) {
    std::string ext = p.extension().string();
    if (ext.size() != 4) {
        return false;
    }
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext == ".alm";
}

std::vector<std::string> ScanDefaultMaps() {
    std::vector<std::string> maps;
    std::error_code ec;
    if (!std::filesystem::is_directory("maps", ec)) {
        return maps;
    }

    std::filesystem::recursive_directory_iterator it(
        "maps",
        std::filesystem::directory_options::skip_permission_denied,
        ec);
    std::filesystem::recursive_directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        if (!it->is_regular_file(entry_ec) || entry_ec) {
            continue;
        }
        if (!HasAlmExtension(it->path())) {
            continue;
        }
        std::string rel = it->path().lexically_normal().string();
        std::replace(rel.begin(), rel.end(), '/', '\\');
        if (rel.size() >= 2 && rel[0] == '.' && rel[1] == '\\') {
            rel.erase(0, 2);
        }
        if (rel.find_first_of("=#;\r\n") != std::string::npos) {
            continue;
        }
        maps.push_back(std::move(rel));
    }

    std::sort(maps.begin(), maps.end());
    return maps;
}

bool GenerateDefaultTangarConfigs() {
    std::error_code ec;
    const bool has_game_data = FsIsRegularFile("main.res") || std::filesystem::is_directory("main", ec);
    if (!has_game_data) {
        return false;
    }

    if (!FsIsRegularFile("server1.cfg")) {
        std::ofstream srv_out("server1.cfg", std::ios::out | std::ios::trunc);
        if (!srv_out.is_open()) {
            return false;
        }

        srv_out << "# Auto-generated default configuration for ReA2 dedicated server.\n"
                << "# Edit as needed and restart rea2st.exe.\n\n"
                << "[Settings]\n"
                << "# 1=Easy, 2=Kids, 3=Nival, 4=Medium, 5=Hard, 6=Nightmare\n"
                << "ServerID = 1\n"
                << "Description = \"Local Server #1\"\n"
                << "GameType = cooperative\n"
                << "MaxPlayers = 16\n"
                << "LogFile = \"logs\\server1.log\"\n\n"
                << "[Network]\n"
                << "ProtocolVersion = 20\n"
                << "IPAddress = \"127.0.0.1:8001\"\n"
                << "HatAddress = \"127.0.0.1:7999\"\n\n"
                << "[Maps]\n";

        std::vector<std::string> maps = ScanDefaultMaps();
        if (!maps.empty()) {
            srv_out << "# Format: <map_path> = <duration> (e.g. 1h, 30m, 90s; bare number = hours)\n";
            for (const std::string& map_path : maps) {
                srv_out << map_path << " = 1h\n";
            }
        } else {
            srv_out << "# Put .alm map files into the maps\\ folder and list them here:\n"
                    << "# maps\\your_map.alm = 1h\n";
        }
        srv_out.close();
        if (!srv_out) {
            return false;
        }
    }

    if (!FsIsRegularFile("redhat.cfg")) {
        std::ofstream hat_out("redhat.cfg", std::ios::out | std::ios::trunc);
        if (!hat_out.is_open()) {
            return false;
        }

        hat_out << "# Auto-generated default configuration for ReA2 HAT server.\n"
                << "# Edit as needed and restart rea2st.exe.\n\n"
                << "[Settings.Base]\n"
                << "ControlDirectory = \"ctl\"\n"
                << "ControlRescanDelay = 2000\n"
                << "LogFile = \"logs\\redhat.log\"\n"
                << "LogLevel = 9\n"
                << "UseSHA1 = true\n"
                << "AutoRegister = true\n"
                << "HatID = 1000\n\n"
                << "[Settings.Network]\n"
                << "HatAddress = \"127.0.0.1:8000\"\n"
                << "IntHatAddress = \"127.0.0.1:7999\"\n"
                << "ProtocolVersion = 20\n\n"
                << "[Settings.Status]\n"
                << "PathPlayernum = \"playernum.txt\"\n"
                << "PathStatus = \"playerstat.xml\"\n\n"
                << "[Settings.SQL]\n"
                << "# SQLite database file (tables are created automatically on startup).\n"
                << "# For MySQL set Type = \"mysql\" along with Server, Login, Password, Database.\n"
                << "Type = \"sqlite\"\n"
                << "Database = \"redhat.db\"\n\n"
                << "[Settings.Version]\n"
                << "# Leave ExecutableCRC / LibraryCRC unset to accept any client build locally.\n"
                << "# To enforce client verification, set comma-separated hex CRCs here.\n\n"
                << "[Servers]\n"
                << "server1.cfg\n";
        hat_out.close();
        if (!hat_out) {
            return false;
        }
    }

    return true;
}
#endif // A2TANGAR_HAT

} // namespace
#endif // !A2CLIENT

int GameApp::RunDedicatedServer() {
#ifndef A2CLIENT
#ifdef A2TANGAR_HAT
    if (!g_Cli.run_hat && !g_Cli.no_hat && !g_Cli.has_cfg &&
        !FsIsRegularFile("redhat.cfg") && !FsIsRegularFile("server.cfg")) {
        GenerateDefaultTangarConfigs();
    }
#endif
    if (!g_Cli.run_hat && !g_Cli.no_hat && !g_Cli.has_cfg &&
        FsIsRegularFile("redhat.cfg") && !FsIsRegularFile("server.cfg")) {
        g_Cli.run_hat = true;
        g_Cli.hat_cfg_path = "redhat.cfg";
    }
#ifdef _WIN32
    return RunHeadlessOrMultiTenantServer(this->m_nCmdShow);
#else
    return RunHeadlessOrMultiTenantServer(0);
#endif
#else
    return 1;
#endif
}

#ifdef _WIN32
int GameApp::WinMainRun(HINSTANCE hInstance, int nCmdShow) {
    this->m_hInstance = hInstance;
    this->m_nCmdShow = nCmdShow;

#ifndef A2CLIENT
    return this->RunDedicatedServer();
#else
    if (this->InitInstance()) {
        return this->Run();
    }
    if (this->main_window != nullptr) {
        this->main_window->DestroyWindow();
    }
    return this->ExitInstance();
#endif
}

int GameAppWinMain(HINSTANCE hInstance, int nCmdShow) {
    return GameApp::theApp.WinMainRun(hInstance, nCmdShow);
}
#endif

int GameAppMain() {
#ifndef A2CLIENT
    return GameApp::theApp.RunDedicatedServer();
#else
    if (GameApp::theApp.InitInstance()) {
        return GameApp::theApp.Run();
    }
    if (GameApp::theApp.main_window != nullptr) {
        GameApp::theApp.main_window->DestroyWindow();
    }
    return GameApp::theApp.ExitInstance();
#endif
}
