#include "game_app.h"
#ifdef A2CLIENT_PATCH
#include "patch/client_config.h"
#ifdef A2TANGAR_HAT
#include "patch/hat_client.h"
#endif
#include "patch/locale.h"
#include "patch/signs.h"
#endif

#include <cmath>

#include "gameobj.h"
#include "server.h"
#include "main_window.h"
#include "resource.h"
#include "file.h"
#include "table.h"
#include "item.h"
#include "player.h"
#include "gfx.h"
#include "util.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_net.h"
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
#include "patch/config_new.h"
#include "patch/crash_filter.h"
#include "patch/tangar_log.h"
#endif
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
#include "patch/ctl_handle.h"
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
#include "patch/thresholds.h"
#endif
#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT) && !defined(A2CLIENT)
#include "patch/server_icon.h"
#endif

GameApp GameApp::theApp;

ServerConfig g_ServerConfig;

char g_CdSpeed[256]; //6658f8
char g_resolution[256]; //665bf0
char g_InitialWorkingDir[1024]; //6654c0
char g_WorkingDir[1024]; //65fbc8

GameSettings g_settings; //660ec0
CMapStringToString g_TunesMap; //660d80

uint32_t g_CmdLatency;
uint32_t g_CmdTimeout = 15000;
uint32_t g_CmdSafeVideo = 0;

HWND g_MainWndHWND;
uint32_t g_IsCdPresent;
uint32_t g_EnableTrace;
uint32_t g_MapRevealed; //660f74

int32_t g_kbControlState; //660f40
int32_t g_kbShiftState; //660f44
int32_t g_kbMenuState; //660f48

uint32_t g_VideoOptionFlags;


CString g_HelpStr;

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


HANDLE g_AutoRunEvent;


DistortMap* g_DistortMap;       // 65fbbc
PlayersList* g_PlayersList;     // 6cdb24
uint16_t g_DistTable[41][41];   // 660000
uint32_t g_CpuFeatureFlags;     // 660f84

GameDataRes g_GameDataRes; // 6d0668

int32_t g_EnableVideo = 1; //62f87c  client:5fb96c

// 442386 (client: 444958)
void GameSettings::Init() {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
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

// 442420 (client: 4449f2)
void GameSettings::Load(HKEY& rkey) {
    DWORD sz = 4;
    RegQueryValueExA(rkey, "GameSpeed", nullptr, nullptr, (LPBYTE)this->pGameSpeed, &sz);
    RegQueryValueExA(rkey, "FormationMode", nullptr, nullptr, (LPBYTE)this->pFormationMode, &sz);
    RegQueryValueExA(rkey, "WimpyMode", nullptr, nullptr, (LPBYTE)this->pWimpyMode, &sz);
    RegQueryValueExA(rkey, "ShowAllHitPoints", nullptr, nullptr, (LPBYTE)this->pShowAllHitPoints, &sz);
    RegQueryValueExA(rkey, "Smoothing", nullptr, nullptr, (LPBYTE)&g_settings.Smoothing, &sz);
    RegQueryValueExA(rkey, "ShowFlyingHP", nullptr, nullptr, (LPBYTE)this->pShowFlyingHP, &sz);
    RegQueryValueExA(rkey, "ShowTimeFlow", nullptr, nullptr, (LPBYTE)&g_settings.ShowTimeFlow, &sz);
    RegQueryValueExA(rkey, "TipsMode", nullptr, nullptr, (LPBYTE)&g_settings.TipsMode, &sz);
    RegQueryValueExA(rkey, "AutoCasting", nullptr, nullptr, (LPBYTE)&this->AutoCasting, &sz);
    RegQueryValueExA(rkey, "Acknowledgement", nullptr, nullptr, (LPBYTE)&this->Acknowledgement, &sz);
    RegQueryValueExA(rkey, "Shadows", nullptr, nullptr, (LPBYTE)this->pShadows, &sz);
    RegQueryValueExA(rkey, "Lighting", nullptr, nullptr, (LPBYTE)this->pLightning, &sz);
    RegQueryValueExA(rkey, "Animation", nullptr, nullptr, (LPBYTE)this->pAnimation, &sz);
    RegQueryValueExA(rkey, "ClanNames", nullptr, nullptr, (LPBYTE)&this->ClanNames, &sz);
    RegQueryValueExA(rkey, "MessageColors", nullptr, nullptr, (LPBYTE)this->pMessageColors, &sz);
}

// 4421be (client: 444790)
void GameSettings::Save(HKEY& rkey) {
    DWORD cbData = 4;

    RegSetValueExA(rkey, "GameSpeed", 0, REG_DWORD, (const BYTE*)this->pGameSpeed, cbData);
    RegSetValueExA(rkey, "FormationMode", 0, REG_DWORD, (const BYTE*)this->pFormationMode, cbData);
    RegSetValueExA(rkey, "WimpyMode", 0, REG_DWORD, (const BYTE*)this->pWimpyMode, cbData);
    RegSetValueExA(rkey, "ShowAllHitPoints", 0, REG_DWORD, (const BYTE*)this->pShowAllHitPoints, cbData);
    RegSetValueExA(rkey, "Smoothing", 0, REG_DWORD, (const BYTE*)&this->Smoothing, cbData);
    RegSetValueExA(rkey, "ShowFlyingHP", 0, REG_DWORD, (const BYTE*)this->pShowFlyingHP, cbData);
    RegSetValueExA(rkey, "ShowTimeFlow", 0, REG_DWORD, (const BYTE*)&this->ShowTimeFlow, cbData);
    RegSetValueExA(rkey, "TipsMode", 0, REG_DWORD, (const BYTE*)&this->TipsMode, cbData);
    RegSetValueExA(rkey, "AutoCasting", 0, REG_DWORD, (const BYTE*)&this->AutoCasting, cbData);
    RegSetValueExA(rkey, "Acknowledgement", 0, REG_DWORD, (const BYTE*)&this->Acknowledgement, cbData);
    RegSetValueExA(rkey, "Shadows", 0, REG_DWORD, (const BYTE*)this->pShadows, cbData);
    RegSetValueExA(rkey, "Lighting", 0, REG_DWORD, (const BYTE*)this->pLightning, cbData);
    RegSetValueExA(rkey, "Animation", 0, REG_DWORD, (const BYTE*)this->pAnimation, cbData);
    RegSetValueExA(rkey, "ClanNames", 0, REG_DWORD, (const BYTE*)&this->ClanNames, cbData);
    RegSetValueExA(rkey, "MessageColors", 0, REG_DWORD, (const BYTE*)this->pMessageColors, cbData);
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
    if (g_DistortMap != nullptr) {
        delete g_DistortMap;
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
    CRect clip;
    GetClipRect(&clip);
    uint16_t* surface = (uint16_t*)g_selDrawBitmap.lpSurface;

    for (int32_t i = this->radius - 1; i >= 0; i--) {
        for (int32_t j = this->radius - 1; j >= 0; j--) {
            int32_t off_x = this->offsets[i][j * 2];
            int32_t off_y = this->offsets[i][j * 2 + 1];
            CPoint pt(x + i, y + j);
            if (clip.PtInRect(pt)) {
                CPoint src_pt(x + off_x, y + off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y + j) * g_selDrawBitmap.dwWidth + (x + i);
                    int32_t src_idx = (y + off_y) * g_selDrawBitmap.dwWidth + (x + off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            CPoint pt2(x + i, y - j);
            if (clip.PtInRect(pt2)) {
                CPoint src_pt(x + off_x, y - off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y - j) * g_selDrawBitmap.dwWidth + (x + i);
                    int32_t src_idx = (y - off_y) * g_selDrawBitmap.dwWidth + (x + off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            CPoint pt3(x - i, y + j);
            if (clip.PtInRect(pt3)) {
                CPoint src_pt(x - off_x, y + off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y + j) * g_selDrawBitmap.dwWidth + (x - i);
                    int32_t src_idx = (y + off_y) * g_selDrawBitmap.dwWidth + (x - off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
            CPoint pt4(x - i, y - j);
            if (clip.PtInRect(pt4)) {
                CPoint src_pt(x - off_x, y - off_y);
                if (clip.PtInRect(src_pt)) {
                    int32_t dst_idx = (y - j) * g_selDrawBitmap.dwWidth + (x - i);
                    int32_t src_idx = (y - off_y) * g_selDrawBitmap.dwWidth + (x - off_x);
                    surface[dst_idx] = surface[src_idx];
                }
            }
        }
    }
}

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

#ifdef A2CLIENT_PATCH
    // LANG_fix_codepage hook (client 479D7A): force DOS codepage flag instead of reading main\id.
    g_isDosCP = 1;
#else
    // Read the codepage flag from the end of "main\id"
    char idbuf[80];
    memset(idbuf, 0, 80);
    {
        ResArchiveFile file;
        file.Open("main\\id", CFile::modeRead, NULL);
        file.Read(idbuf, file.GetLength());
        file.Close();
    }
    g_isDosCP = idbuf[strlen(idbuf) - 1] - '0';
#endif

    g_DistortMap = new DistortMap(0x14, 0x10);

    RegFile reg("graphics\\units\\material.reg");
    for (int32_t i = 0; i < 16; i++) {
        CString key;
        key.Format("Material%d", i);
        CString path = reg.GetValueString(key, "Path", "heroes");
        g_CUnitMaterialSpritePaths.Add(path);
    }
}


// 43a857 (client: 43cc47)
void __cdecl PostConsoleLine(const char* source) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // redir_log (server 43A872) / CHAT_logStrings (client 4021FE): write to Tangar's timestamped log file.
    log_format("%s\n", source != nullptr ? source : "");
#endif
    MainWindow* mainWnd = (MainWindow*)AfxGetMainWnd();
    if (!mainWnd || mainWnd->sessionMode != SESSION_SERVER) {
        return;
    }

    // Allocate a copy of source and post it to the main window (receiver frees).
    size_t len = strlen(source) + 1;
    char* buf = (char*)malloc(len);
    strcpy(buf, source);
    PostMessageA(g_MainWndHWND, MAIN_MSG_LOG_MESSAGE, (WPARAM)buf, 0);

    // Append to log file if configured.
    if (g_ServerConfig.log_file.IsEmpty()) {
        return;
    }

    CStdioFile file;
    if (!file.Open(g_ServerConfig.log_file, CFile::modeWrite | CFile::modeCreate | CFile::modeNoTruncate)) {
        return;
    }
    file.SeekToEnd();

    CTime now = CTime::GetCurrentTime();
    CString timestamp = now.Format("%d.%m.%y %H:%M:%S ");
    file.WriteString(timestamp + source + "\n");
}

// 43aa23 (client: 43ce08)
void LogMessage(CString message) {
    PostConsoleLine(message);
}

// 4758cd (client: 47961d)
void ReadFileToString(const char* fname, CString* str) {

    ResArchiveFile f;
    f.Open(fname, CFile::modeRead);

    uint32_t len = f.GetLength();
    char* buf = (char *)malloc(len + 1);

    f.Read(buf, len);
    f.Close();

    buf[len] = 0;
    CharToOemA(buf, buf);

    *str = buf;

    free(buf);
}

// 476b21 (client: 47a86d)
void ParseTunes() {
    for (int32_t i = 0; i < txt_tunes.GetCount(); i++) {
        CString line(txt_tunes.GetLine(i));
        int32_t pos = line.Find('=');
        CString key = line.Left(pos);
        CString value = line.Mid(pos + 1);
        g_TunesMap.SetAt(key, value);
    }
}


// 4a4720 (client: 4a8090)
int32_t GetRandS16(int32_t range) {
    return ((rand() * range) / 32767) % range;
}

// 4f7188 (client: 4f8233)
int32_t ParseConfig(const char* fname) {
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
    // Tangar config v2.0: the patched server replaces the stock parser
    // wholesale with the manager's ReadConfig (imp_ParseConfig takeover at
    // this address; the load_config hook at 482CCC only re-pushed the same
    // "server.cfg" argument, so nothing else is needed there). ReadConfig
    // also accepts the keys of a retail server.cfg (stock compatibility
    // block inside it), so an existing config keeps working.
    return ReadConfig(fname);
#else
    CStdioFile file;
    if (!file.Open(fname, CFile::modeRead, nullptr)) {
        return -1;
    }

    CString section_name;
    int32_t line_num = 1;

    while (file.GetPosition() < file.GetLength()) {
        CString original_line;
        file.ReadString(original_line);

        CString lowered(original_line);
        lowered.MakeLower();

        int semicolon_pos = lowered.Find(';');
        int eq_pos = lowered.Find('=');

        if (semicolon_pos >= 0 && eq_pos >= semicolon_pos) {
            eq_pos = -1;
        }

        if (semicolon_pos != -1) {
            lowered = lowered.Left(semicolon_pos);
        }


        if (lowered.IsEmpty()) {
            line_num++;
            continue;
        }

        if (lowered[0] == '[') {
            // Section header
            lowered = lowered.Mid(1);
            lowered.TrimLeft();
            int close_bracket = lowered.Find(']');
            if (close_bracket == -1) {
                return line_num;
            }
            lowered = lowered.Left(close_bracket);
            lowered.TrimRight();
            section_name = lowered;
        } else if (section_name == "maps") {
            // Maps section
            lowered.TrimLeft();
            lowered.TrimRight();
            if (lowered.GetLength() == 0) {
                continue; // Empty maps lines don't increment line_num (matches original)
            }
            if (eq_pos == -1) {
                g_ServerConfig.map_names.SetAtGrow(g_ServerConfig.map_names.GetSize(), lowered);
                g_ServerConfig.map_durations.SetAtGrow(g_ServerConfig.map_durations.GetSize(), 0x7FFFFFFF);
            } else {
                CString temp(lowered);
                lowered = lowered.Left(eq_pos);
                lowered.TrimRight();
                temp = temp.Mid(eq_pos + 1);
                temp.TrimLeft();
                g_ServerConfig.map_names.SetAtGrow(g_ServerConfig.map_names.GetSize(), lowered);
#ifdef A2CLIENT
                g_ServerConfig.map_durations.SetAtGrow(g_ServerConfig.map_durations.GetSize(), atoi(temp));
#else
                double d = atof(temp);
                g_ServerConfig.map_durations.SetAtGrow(g_ServerConfig.map_durations.GetSize(), d * 60.0);
#endif
            }
        } else if (eq_pos != -1 && section_name != "bannedplayers") {
            // Key=value line (not in bannedplayers section)
            CString value_lowered = lowered.Mid(eq_pos + 1);
            value_lowered.TrimLeft();
            value_lowered.TrimRight();

            CString value_original = original_line.Mid(eq_pos + 1);
            value_original.TrimLeft();
            value_original.TrimRight();

            int int_value = atoi(value_lowered);

            if (lowered.Find("repopdelay") == 0 && section_name == "settings") {
                if (int_value < 20) { int_value = 20; }
                if (int_value > 500) { int_value = 500; }
                g_ServerConfig.repop_delay = int_value;
            } else if (lowered.Find("logintimeout") == 0 && section_name == "settings") {
                if (int_value < 10) { int_value = 10; }
                if (int_value > 300) { int_value = 300; }
                g_ServerConfig.login_timeout = int_value;
            } else if (lowered.Find("reconnectdelay") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 1; }
                g_ServerConfig.reconnect_delay = int_value;
            } else if (lowered.Find("protocol") == 0 && section_name == "settings") {
                // Protocol setting is read but ignored.
            } else if (lowered.Find("gametype") == 0 && section_name == "settings") {
                if (value_lowered == "cooperative") {
                    g_ServerConfig.gameType = GAME_TYPE_COOPERATIVE;
                } else if (value_lowered == "deathmatch") {
                    g_ServerConfig.gameType = GAME_TYPE_DEATHMATCH;
                } else if (value_lowered == "teamplay") {
                    g_ServerConfig.gameType = GAME_TYPE_TEAMPLAY;
                } else if (value_lowered == "arena") {
                    g_ServerConfig.gameType = GAME_TYPE_ARENA;
                } else {
                    return line_num;
                }
            } else if (lowered.Find("gamespeed") == 0 && section_name == "settings") {
                if (int_value < 0 || int_value > 8) { int_value = 4; }
                g_ServerConfig.game_speed = int_value;
            } else if (lowered.Find("logfile") == 0 && section_name == "settings") {
                g_ServerConfig.log_file = value_lowered;
            } else if (lowered.Find("chrbase") == 0 && section_name == "settings") {
                g_ServerConfig.chr_base = value_lowered;
                int len = g_ServerConfig.chr_base.GetLength();
                if (len > 0 && ((LPCTSTR)g_ServerConfig.chr_base)[len - 1] != '\\') {
                    g_ServerConfig.chr_base += '\\';
                }
            } else if (lowered.Find("ipaddress2") == 0 && section_name == "settings") {
                g_ServerConfig.ip_address2 = value_lowered;
            } else if (lowered.Find("ipaddress") == 0 && section_name == "settings") {
                g_ServerConfig.ip_address = value_lowered;
            } else if (lowered.Find("hataddress") == 0 && section_name == "settings") {
                g_ServerConfig.hat_address = value_lowered;
            } else if (lowered.Find("description") == 0 && section_name == "settings") {
                g_ServerConfig.server_name.Empty();
                for (int i = 0; i < value_original.GetLength(); i++) {
                    char c = value_original[i];
                    if (c == '&' || c == '%' || c == '|' || c == '?' || (unsigned char)c >= 0x80) {
                        g_ServerConfig.server_name += '*';
                    } else {
                        g_ServerConfig.server_name += c;
                    }
                }
            } else if (lowered.Find("serverid") == 0 && section_name == "settings") {
                g_ServerConfig.server_id = int_value;
            } else if (lowered.Find("sayrange") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 255) { int_value = 255; }
                g_ServerConfig.chat_range = int_value;
            } else if (lowered.Find("shoutdelay") == 0 && section_name == "settings") {
                if (int_value < 0) { int_value = 0; }
                g_ServerConfig.shout_delay = int_value;
            } else if (lowered.Find("shutdowndelay") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 60) { int_value = 5; }
                g_ServerConfig.shutdown_delay = int_value;
            } else if (lowered.Find("maxplayers") == 0 && section_name == "settings") {
                if (int_value < 1 || int_value > 16) { int_value = 16; }
                g_ServerConfig.max_players = int_value;
            } else if (lowered.Find("fraglimit") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0x7FFFFFFF; }
                g_ServerConfig.frag_limit = int_value;
            } else if (lowered.Find("arenatimelimit") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0x7FFFFFFF; }
                g_ServerConfig.arena_time_limit = int_value;
            } else if (lowered.Find("flagscore") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 1; }
                g_ServerConfig.flag_score = int_value;
            } else if (lowered.Find("save") == 0 && section_name == "settings") {
                if (value_lowered == "client") {
                    g_ServerConfig.save_is_server = 0;
                } else if (value_lowered == "server") {
                    g_ServerConfig.save_is_server = 1;
                } else {
                    return line_num;
                }
            } else if (lowered.Find("scaledmaps") == 0 && section_name == "settings") {
                if (value_lowered == "on") {
                    g_ServerConfig.map_range_check = 1;
                } else if (value_lowered == "off") {
                    g_ServerConfig.map_range_check = 0;
                } else {
                    return line_num;
                }
            } else if (lowered.Find("alwaysloadsacks") == 0 && section_name == "settings") {
                if (value_lowered == "on") {
                    g_ServerConfig.always_load_sacks = 1;
                } else if (value_lowered == "off") {
                    g_ServerConfig.always_load_sacks = 0;
                } else {
                    return line_num;
                }
            } else if (lowered.Find("treasureprobability") == 0 && section_name == "settings") {
                if (int_value < 1) { int_value = 0; }
                if (int_value > 100) { int_value = 100; }
                g_ServerConfig.treasure_probability = int_value;
            } else {
                return line_num;
            }
        } else {
            // No '=' or section is "bannedplayers"
            if (section_name == "bannedips") {
                lowered.TrimLeft();
                lowered.TrimRight();
                g_ServerConfig.banned_ips.SetAtGrow(g_ServerConfig.banned_ips.GetSize(), lowered);
            } else if (section_name == "bannedplayers") {
                original_line.TrimLeft();
                original_line.TrimRight();
                g_ServerConfig.banned_names.SetAtGrow(g_ServerConfig.banned_names.GetSize(), original_line);
            } else if (section_name == "reporttowww") {
                lowered.TrimLeft();
                lowered.TrimRight();
                g_ServerConfig.report_to_www.SetAtGrow(g_ServerConfig.report_to_www.GetSize(), lowered);
            } else {
                lowered.TrimRight();
                if (lowered.GetLength() != 0) {
                    return line_num;
                }
            }
        }

        line_num++;
    }

    return 0;
#endif // A2SERVER_PATCH
}




// 4823bd (client: 48626d)
BOOL GameApp::InitInstance() {
#ifdef A2CLIENT
    g_IsServer = 0;
#else
    g_IsServer = 1;
#endif
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    tangar_crash::SetExceptionFilter();
#endif

    const char* stmp = strstr(m_lpCmdLine, "-latency");
    if (stmp) {
        g_CmdLatency = atoi(stmp + 8);
        if (g_CmdLatency && (g_CmdLatency < 50 || g_CmdLatency > 10000)) {
            g_CmdLatency = 0;
        }
    }

    stmp = strstr(m_lpCmdLine, "-timeout");
    if (stmp) {
        g_CmdTimeout = atoi(stmp + 8);
        if (g_CmdTimeout == 0 || g_CmdTimeout > 120) {
            g_CmdTimeout = 15;
        }

        g_CmdTimeout *= 1000;
    }

#ifdef A2CLIENT_PATCH
    // Tangar a2mgr DllMain_Init: wait before video/window initialization after
    // an auto-updater self-restart ("-delay 4000").
    stmp = strstr(this->m_lpCmdLine, "-delay");
    if (stmp != nullptr && (stmp[6] == ' ' || stmp[6] == '\t')) {
        int32_t delay = atoi(stmp + 6);
        if (delay > 0 && delay <= 60000) {
            Sleep(static_cast<DWORD>(delay));
        }
    }
    tangar_cfg::ParseConfig();
    if (g_IsServer == 0 && !tangar_cfg::IsWindowed()) {
        SetProcessDPIAware();
    }
    tangar_cfg::InitClientLogFile();
#ifdef A2TANGAR_HAT
    tangar_client::CleanupOldUpdateFiles();
    bool had_cfg_before_bootstrap = (GetFileAttributesA("allods2.cfg") != INVALID_FILE_ATTRIBUTES);
    if (tangar_cfg::autoupdate) {
        if (!tangar_client::EnsureDataBootstrapped()) {
            Config::ExitingCleanly = true;
            return FALSE;
        }
    } else {
        log_format("[autoupdate] Disabled in config (autoupdate = false)\n");
    }
    if (!had_cfg_before_bootstrap && GetFileAttributesA("allods2.cfg") != INVALID_FILE_ATTRIBUTES) {
        tangar_cfg::ParseConfig();
    }
#endif
    tangar_locale::DecideLanguage();
    if (GetFileAttributesA("maps") == INVALID_FILE_ATTRIBUTES) {
        CreateDirectoryA("maps", nullptr);
    }
    if (tangar_cfg::z_screendir && GetFileAttributesA("screenshots") == INVALID_FILE_ATTRIBUTES) {
        CreateDirectoryA("screenshots", nullptr);
    }
#endif

    HKEY regkey;
    if (RegOpenKeyA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", &regkey) != ERROR_SUCCESS) {
        char buf[1024];
        sprintf(buf, "%s\\%s", "SOFTWARE", "1C");
        RegCreateKeyA(HKEY_LOCAL_MACHINE, buf, &regkey);
        strcat(buf, "\\Allods 2");
        RegCreateKeyA(HKEY_LOCAL_MACHINE, buf, &regkey);
    }
    RegCloseKey(regkey);

    RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", 0, KEY_READ, &regkey);

    DWORD bufsz = 255;
    if (RegQueryValueExA(regkey, "CDSPEED", NULL, NULL, (uint8_t*)g_CdSpeed, &bufsz) != ERROR_SUCCESS) {
        strcpy(g_CdSpeed, "-4x");
    }

    bufsz = 255;
    if (RegQueryValueExA(regkey, "RESOLUTION", NULL, NULL, (uint8_t*)g_resolution, &bufsz) != ERROR_SUCCESS) {
        strcpy(g_resolution, "-640");
    }

    GetCurrentDirectoryA(sizeof(g_InitialWorkingDir), g_InitialWorkingDir);

    char pathbuf[256];
    bufsz = 255;
    if (RegQueryValueExA(regkey, "INSTALLDIR", NULL, NULL, (uint8_t*)pathbuf, &bufsz) == ERROR_SUCCESS) {
        #if !defined(A2SERVER_PATCH) && !defined(A2CLIENT_PATCH)
        SetCurrentDirectoryA(pathbuf);
        #endif
    }

#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    uint32_t early_server_id = server_icon::InitProcessIdentity(m_lpCmdLine);
#endif

    MainWindow* mwnd = new MainWindow();

    m_pMainWnd = mwnd;

#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    server_icon::Apply(mwnd->m_hWnd, early_server_id);
#endif

    mwnd->ShowWindow(m_nCmdShow);

    g_MainWndHWND = mwnd->m_hWnd;

    if (g_IsServer == 0) {
        SetCursor(NULL);
    } else {
#ifdef A2CLIENT
        // client: 48626d loads the arrow cursor on demand here
        SetCursor(::LoadCursorA(0, IDC_ARROW));
#else
        SetCursor(mwnd->cursor_arrow);
#endif
    }

    GetCurrentDirectoryA(sizeof(g_WorkingDir), g_WorkingDir);

    char path[260];
    GetTempPathA(256, path);

    path[strlen(path) - 1] = 0;

    Resources::StaticAddPath(path);

    g_IsCdPresent = 1;

#if !defined(A2CLIENT_PATCH) && !defined(A2SERVER_PATCH)
    // No size reset here: the binary passes the size left by the INSTALLDIR query to the "CD"
    // query, so a longer CD value fails with ERROR_MORE_DATA and counts as "no CD".
    if (RegQueryValueExA(regkey, "CD", NULL, NULL, (uint8_t*)path, &bufsz) == ERROR_SUCCESS) {
        strcat(path, "\\");

        DWORD a, b, c;
        GetVolumeInformationA(path, pathbuf, 255, &a, &b, &c, NULL, 0);

        if (strcmp(pathbuf, "ROM2") != 0) {
            g_IsCdPresent = 0;
        }
        
        strcat(path, "Allods");

        try {
            Resources::StaticAddPath(path);
        } catch (CException* e) {
            e->Delete();
            g_IsCdPresent = 0;
        }
    } else {
        g_IsCdPresent = 0;
    }

#ifdef A2CLIENT
    g_IsCdPresent = 1; // always has CD for client, patch
#endif
#endif

    RegCloseKey(regkey);

    CTime tm = CTime::GetCurrentTime();

    Resources::StaticAddResFile("graphics.res");
    Resources::StaticAddResFile("main.res");
    Resources::StaticAddResFile("patch.res");
#ifdef A2CLIENT
    Resources::StaticAddResFile("world.res");
#elif defined(A2SERVER_PATCH)
    try {
        if (!Resources::TryStaticAddResFile("world_srv.res")) {
            Resources::StaticAddResFile("world.res");
        }
    } catch (CException* e) {
        e->Delete();
        Resources::StaticAddResFile("world.res");
    }
#else
    Resources::StaticAddResFile("world.res"); // the binary loads only this one
#endif
    try {
#ifdef A2SERVER_PATCH
        Resources::TryStaticAddResFile("music.res");
#else
        Resources::StaticAddResFile("music.res");
#endif
    } catch (CException* e) {
        g_SoundSettings.music_allowed = 0;
        g_IsCdPresent = 0;
        e->Delete();
    }
#ifdef A2CLIENT_PATCH
    // RES_loadDirectories CheckMusic (client 4867E6): disable music if data\music directory is absent.
    uint32_t music_attrib = GetFileAttributesA("data\\music");
    if (music_attrib == INVALID_FILE_ATTRIBUTES || (music_attrib & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        g_SoundSettings.music_allowed = 0;
    }
#else
    try {
#ifdef A2SERVER_PATCH
        Resources::TryStaticAddResFile("video.res");
#else
        Resources::StaticAddResFile("video.res");
#endif
    } catch (CException* e) {
        g_EnableVideo = 0;
        g_IsCdPresent = 0;
        e->Delete();
    }
#endif

    if (strstr(m_lpCmdLine, "-nomusic")) {
        g_SoundSettings.music_allowed = 0;
    }

    if (strstr(m_lpCmdLine, "-trace")) {
        g_EnableTrace = 1;
    }

    g_CLlDriver.keepalive = 0;

    Resources::StaticAddResFile("sfx.res");
    Resources::StaticAddResFile("movies.res");
    Resources::StaticAddResFile("scenario.res");
    try {
#ifdef A2SERVER_PATCH
        Resources::TryStaticAddResFile("speech.res");
#else
        Resources::StaticAddResFile("speech.res");
#endif
    } catch (CException* e) {
        e->Delete();
    }

    Resources::MarkSubstitutedFiles("update.lst");

    mwnd->UpdateClipCursor();

    InitCpuAndDistTables();

    mwnd->m_FameHall.ZeroFactors();
    mwnd->m_FameHall.SetDifficulty(1);
    mwnd->m_FameHall.AddTextDocument(1);

    g_VideoOptionFlags = 0;

    if (strstr(m_lpCmdLine, "-safevideo")) {
        g_CmdSafeVideo = 1;
    }

    stmp = strstr(m_lpCmdLine, "-cfg\"");
    if (stmp) {
        const char* qend = strchr(stmp + 5, '\"');
        if (qend) {
            CString confname(stmp + 5, qend - (stmp + 5));
            int32_t ierr = ParseConfig( confname );
            if (ierr != 0) {
                CString msg;
                if (ierr < 1) {
                    msg = "Error loading " + confname + ".";
                } else {
                    msg.Format("Error in %s. Line %d.", (const char*)confname, ierr);
                }

                AfxMessageBox(msg);
            }
        }
    } else {
        int32_t ierr = ParseConfig("server.cfg");
        if (ierr > 0) {
            CString msg;
            msg.Format("Error in server.cfg. Line %d.", ierr);

            AfxMessageBox(msg);
        }
    }

#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    server_icon::Apply(mwnd->m_hWnd, g_ServerConfig.server_id);
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    // DllMain LoadThresholds (srvmgr.cpp:2719-2756). thresholds.cfg is the
    // Tangar balance configuration: Tangar builds only.
    try {
        thresholds::thresholds.LoadFromFile(thresholds::THRESHOLDS_FILE);
    } catch (const thresholds::ParseException& error) {
        log_format("Loading thresholds failed: %s\n", error.what());
    }
#endif
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
    // DllMain StartControlThread (srvmgr.cpp:2769)
    tangar_ctl::StartControlThread();
#endif
#ifndef A2CLIENT
    if (g_ServerConfig.chr_base.IsEmpty()) {
        AfxMessageBox("Missing \'ChrBase\' parameter in config file.");
        exit(1);
    }

    CString ffdir = g_ServerConfig.chr_base.Left(g_ServerConfig.chr_base.GetLength() - 1);

    CFileFind fnd;
    if (fnd.FindFile(ffdir)) {
        fnd.FindNextFileA();

        if (!fnd.IsDirectory()) {
            CString msg = "Invalid ChrBase directory \"" + ffdir + "\"";
            AfxMessageBox(msg);
            exit(1);
        }
    } else {
        if (!CreateDirectoryA(ffdir, NULL)) {
            CString msg = "ChrBase directory \"" + ffdir + "\" does not exist and can't be created";
            AfxMessageBox(msg);
            exit(1);
        }
    }
    fnd.Close();
#endif

    if (!InitVideo()) {
        AfxMessageBox("Unable to initialize video");
        exit(1);
    }

#ifdef A2CLIENT_PATCH
    if (!tangar_cfg::IsWindowed() && !SetVideoMode()) {
#else
    if (strstr(m_lpCmdLine, "-window") == NULL && !SetVideoMode()) {
#endif
        AfxMessageBox("Unable to set video mode");
        exit(1);
    }

#ifdef A2CLIENT_PATCH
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
#endif

    ParseTunes();

    CFile ffame;
    if (!ffame.Open("famehall.dat", CFile::modeRead)) {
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
    OemToCharA(TxtFile::AllLines[0x96], wintext);
    mwnd->SetWindowText(wintext);

    g_GameDataRes.ParseWorldIn("World\\Data\\");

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
        if (strstr(m_lpCmdLine, "-startserver") == nullptr && strstr(m_lpCmdLine, "-cfg") == nullptr && strstr(m_lpCmdLine, ".asl") == nullptr) {
            if (mwnd->PlayIntroVideos())
                mwnd->PlayVideo(0);
        }
        mwnd->PostMessageA(MAIN_MSG_MAIN_MENU, 0, 0);
    }
#else
    mwnd->PostMessageA(MAIN_MSG_MAIN_MENU, 0, 0);
#endif

    g_AutoRunEvent = CreateEventA(NULL, TRUE, TRUE, "Allods 2 AutoRun");

    // Vanilla client checked the `scenario.dll` presence before proceeding with startup.
    // We have Scenario statically linked, so we skip the check.

    mwnd->input_locked = 0;

    ExperienceTable::InitTable();
    SetMessageColors(g_MessageColors);

    return TRUE;
}

#ifdef A2CLIENT_PATCH
int GameApp::Run() {
    if (g_IsServer != 0 || this->m_pMainWnd == nullptr) {
        return CWinApp::Run();
    }

    MSG* pMsg = AfxGetCurrentMessage();
    MSG next_msg;
    BOOL bIdle = TRUE;
    LONG lIdleCount = 0;
    uint32_t last_idle_ts = timeGetTime();

    for (;;) {
        if (this->m_pMainWnd == nullptr) {
            return this->ExitInstance();
        }

        while (bIdle && this->m_pMainWnd != nullptr && !::PeekMessage(pMsg, NULL, NULL, NULL, PM_NOREMOVE)) {
            if (!this->OnIdle(lIdleCount++)) {
                bIdle = FALSE;
            }
            last_idle_ts = timeGetTime();
        }

        if (this->m_pMainWnd == nullptr) {
            return this->ExitInstance();
        }

        int32_t pumped = 0;
        do {
            if (!this->PumpMessage()) {
                return this->ExitInstance();
            }

            if (this->m_pMainWnd == nullptr) {
                return this->ExitInstance();
            }

            if (this->IsIdleMessage(pMsg)) {
                bIdle = TRUE;
                lIdleCount = 0;
            }

            pumped++;

            if (!::PeekMessage(&next_msg, NULL, NULL, NULL, PM_NOREMOVE)) {
                break;
            }

            // High-polling-rate mice can keep WM_MOUSEMOVE pending continuously in
            // PeekMessage(PM_NOREMOVE), starving OnIdle() (world ticks, animations,
            // and g_mousept.Update()). Only run an idle frame mid-pump when the next
            // pending message is mouse movement — never while posted MAIN_MSG_*
            // transitions (e.g. MAIN_MSG_CHILD_CLOSED after VisScreen::DoClose) or
            // discrete input events remain queued.
            if (bIdle && (next_msg.message == WM_MOUSEMOVE || next_msg.message == WM_NCMOUSEMOVE)) {
                uint32_t now = timeGetTime();
                if (pumped >= 8 || now - last_idle_ts >= 8) {
                    if (!this->OnIdle(lIdleCount++)) {
                        bIdle = FALSE;
                    }
                    if (this->m_pMainWnd == nullptr) {
                        return this->ExitInstance();
                    }
                    last_idle_ts = timeGetTime();
                    pumped = 0;
                    if (!::PeekMessage(&next_msg, NULL, NULL, NULL, PM_NOREMOVE)) {
                        break;
                    }
                }
            }
        } while (true);
    }
}
#endif

// 4835b0 (client: 4872dc)
BOOL GameApp::OnIdle(LONG lCount) {
    static uint32_t idle_tick = 0;

    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    if (mwnd == nullptr) {
        return 0;
    }
#endif

    if (mwnd->sessionMode == SESSION_SERVER && g_Server) {
        mwnd->IdleLoop();
    } else if ((mwnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
        if (mwnd->serverBootstrapEnabled == 0 || !g_Server) {
            if (mwnd->vis_netmapsel && g_NetStru1_local.IsActive() == 0) {
                mwnd->vis_netmapsel->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
            }

            mwnd->vis_map_context->ProcessPackets(0);
        } else {
            uint32_t tick = GetTickCount();
            if (tick - idle_tick > 62) {
                g_Server->PumpNetwork();
                mwnd->vis_map_context->ProcessPackets(0);
                idle_tick = tick;
            }
        }

        if (mwnd->has_focus != 0) {
            if (ShouldRenderFrame()) {
                mwnd->vis_root->MsgProc(VIS_MSG_FRAME_TICK, 0, 0);
            } else {
                Sleep(1);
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
    g_NetStru1_local.ProcessConnections();
    g_NetStru1_main.ProcessConnections();
    g_mousept.Update();

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    if (AfxGetMainWnd() != nullptr && mwnd->vis_root != nullptr) {
        mwnd->vis_root->MsgProc(VIS_MSG_CURSOR_BLINK, 0, 0);
    }
#else
    mwnd->vis_root->MsgProc(VIS_MSG_CURSOR_BLINK, 0, 0);
#endif

    return 1;
}

// 4833f1 (client: 48711d)
int GameApp::ExitInstance() {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    Config::ExitingCleanly = true;
#endif
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
    tangar_ctl::StopControlThread();
#endif
    if (g_EnableTrace != 0) {
        g_NetStru1_main.WriteStatsLog("pkt.log");
    }

    CloseHandle(g_AutoRunEvent);

#ifdef A2CLIENT_PATCH
    tangar_signs::FreeSigns();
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
    FreeBrightnessLookup();

    char path[256];
    GetTempPathA(sizeof(path), path);

    CString fpath = path;
#ifdef A2CLIENT_PATCH
    fpath.AppendFormat("allods-%u-*.$$$", GetCurrentProcessId());
#else
    fpath += "allods-2-*.$$$";
#endif

    WIN32_FIND_DATAA fnd;
    HANDLE fhndl = FindFirstFileA(fpath, &fnd);
    if (fhndl != INVALID_HANDLE_VALUE) {
        while (true) {
            fpath = path;
            fpath += fnd.cFileName;

            DeleteFileA(fpath);

            if (FindNextFileA(fhndl, &fnd) == 0) {
                break;
            }
        }
    }
    FindClose(fhndl);

    return CWinApp::ExitInstance();
}



// 497490 (client: 49a8b0)
int IsLateCampaignMission() {
    return ScenarioGetVar(0x300) > 0x77;
}


// 5421e9 (client: 5296c9)
void SrandInit() {
    srand(timeGetTime());
}

// Returns rand() / 32767.0 in [0, 1].
// 5421fd (client: 5296dd) - returns rand()/RAND_MAX in [0,1)
double __cdecl Rand01() {
    return (double)rand() / 32767.0;
}

// Returns a uniform integer in [0, n].
// 542216 (client: 5296f6) - returns [0, n]
int32_t __cdecl Random0N(int32_t n) {
    if (n == 0) {
        return 0;
    }
    return (int32_t)(((int64_t)rand() * (n + 1)) / 0x8000);
}

// Returns a uniform integer in [1, n].
// 54223f (client: 52971f) - returns [1, n]
int32_t __cdecl Random1N(int32_t n) {
    return Random0N(n - 1) + 1;
}

// Pick a random (shape_id, material_id, item_data_id) combo from an equip table, skipping empty shape/material slots.
// 5498b8 (client: 52dcaf)
void __cdecl RollItemDataId(CArray<WorldEquip>* table, int32_t* shape_id, int32_t* material_id, int32_t* item_data_id, int32_t min_id) {
    while (true) {
        *item_data_id = Random0N(table->GetSize() - 1 - min_id) + min_id;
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
        *shape_id = Random0N(7);
    } while ((*table)[*item_data_id].shape_material_matrix.data()[*shape_id] == 0);

    do {
        *material_id = Random0N(0x10);
    } while (((*table)[*item_data_id].shape_material_matrix.data()[*shape_id] & (1 << *material_id)) == 0);
}

// Create item of given category in price range.
// 549372 (client: 52d7df) - create item of given category in price range
Item* __cdecl RollItemInPriceRange(CString category, int32_t min_price, int32_t max_price) {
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
                RollItemDataId(&g_GameDataRes.weapons, &shape_id, &material_id, &item_data_id, 2);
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

            RollItemDataId(&g_GameDataRes.armors, &shape_id, &material_id, &item_data_id, 3);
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

            RollItemDataId(&g_GameDataRes.shields, &shape_id, &material_id, &item_data_id, 1);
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

// 41d723 (client: 41efa5)
void __stdcall ShowRoleKeyDialog(const char* str) {
    MainWindow* wnd = (MainWindow*)AfxGetMainWnd();
    VisRoleKeyScreen* screen = new VisRoleKeyScreen(MAP_CHILD_ROLEKEY_SCREEN, 0x1E, 0x78, 0x262, 0x168, CString(str));
    if (screen->is_npc != 0) {
        screen->AddChild(new VisBitmap(MAP_CHILD_ROLEKEY_PORTRAIT, 0x1E, 0x36, 0x76, 0xA8, nullptr, 2));
        screen->AddChild(new VisMultiText(MAP_CHILD_ROLEKEY_TEXT, 0x80, 0x24, 0x1AC, 0xAC, "Nothing to say", g_font1, clrsh_ShockingBlack, 0));
    } else {
        screen->AddChild(new VisMultiText(MAP_CHILD_ROLEKEY_TEXT, 0x30, 0x24, 0x1AC, 0xAC, "Nothing to say", g_font1, clrsh_ShockingBlack, 0));
    }
    screen->AddChild(new VisButton(MAP_CHILD_ROLEKEY_BUTTON, 0xC8, 0xAC, 0x118, 0xC6, TxtFile::AllLines[0x4D], g_font1, clrsh_TechBlack, 0x470, 0, NULL));
    wnd->PopUpScreen(screen);
}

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

    strcat(buf, "\\game*.sav");

    _WIN32_FIND_DATAA fnd;
    HANDLE hFindFile = FindFirstFileA(buf, &fnd);
    if (hFindFile == INVALID_HANDLE_VALUE) {
        return 0;
    }

    FindClose(hFindFile);
    return 1;
}

// 43ea5b (client: 440ebf)
int __cdecl SaveListCompare(const void* data1, const void* data2) {
    return CompareFileTime(&((WIN32_FIND_DATAA*)data2)->ftLastWriteTime, &((WIN32_FIND_DATAA*)data1)->ftLastWriteTime);
}

// 43eaa0 (client: 440f04)
void __cdecl AppFindSavesList(CArray<WIN32_FIND_DATAA>* list, int p) {
    char buf[260];
    AppGetWorkingDir(260 - 1, buf);

    strcat(buf, "\\game*.sav");
    _WIN32_FIND_DATAA fnd;
    HANDLE hFindFile = FindFirstFileA(buf, &fnd);
    if (hFindFile == INVALID_HANDLE_VALUE) {
        return;
    }

    while (true) {
        if ((fnd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            if (p == 0) {
                if (strcmp(fnd.cFileName, "game9999.sav") != 0 && strcmp(fnd.cFileName, "game9998.sav") != 0) {
                    list->Add(fnd);
                }
            } else {
                list->Add(fnd);
            }
        }

        if (FindNextFileA(hFindFile, &fnd) == 0) {
            break;
        }
    }
    FindClose(hFindFile);

    
    if (list->GetSize() != 0) {
        qsort(list->GetData(), list->GetSize(), sizeof(WIN32_FIND_DATAA), SaveListCompare);
    }

}


// 59b753 (client: 56a603)
void LogWarning(const CString& msg) {
    CString str("WARNING! : ");
    str += msg;
    if (g_Server->multiplayer == 0) {
        g_NetStru1_main.AnnouncePlayerName(str, nullptr);
    } else {
        LogMessage(str);
    }
}

#ifdef A2SERVER_PATCH
// 5EB49E imp_LocalMessageBox hook (OnLocalMessageBox): suppress modal AfxMessageBox
// popups on the server and log them via Tangar Printf instead.
int GameApp::DoMessageBox(LPCTSTR lpszPrompt, UINT /*nType*/, UINT /*nIDPrompt*/) {
    Printf("Error: %s", lpszPrompt != nullptr ? lpszPrompt : "");
    tangar_crash::WriteDiagnostic(lpszPrompt != nullptr ? lpszPrompt : "MFC error box");
    return IDOK;
}
#endif

// 5e64bd - MFC AfxWinMain; the _a2WinMain@16 stdcall thunk (5d9d58) is folded in
extern "C" int32_t WINAPI a2WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int32_t nShowCmd) {
    int32_t exitCode = -1;

    CWinApp* pApp = AfxGetModuleState()->m_pCurrentWinApp;

    if (AfxWinInit(hInstance, hPrevInstance, lpCmdLine, nShowCmd)) {
        if (pApp->InitApplication()) {
            if (pApp->InitInstance()) {
                exitCode = pApp->Run();
            } else {
                if (pApp->m_pMainWnd != nullptr) {
                    pApp->m_pMainWnd->DestroyWindow();
                }
                exitCode = pApp->ExitInstance();
            }
        }
    }

    AfxWinTerm();
    return exitCode;
}
