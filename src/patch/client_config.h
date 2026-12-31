#pragma once

// Tangar client configuration, ported from a2mgr config.{h,cpp}. Parses
// allods2.cfg (new 2x format: "key value" lines) or allods2.conf (old 1x
// format: "key=value" lines). Only the knobs consumed by ported client
// features are carried; screenshots/PNG/net-key knobs return with those
// subsystems.

#include <cstdint>
#include <string>

class SettingsStore;

namespace tangar_cfg {

// Overlay toggles.
extern bool r_fps;
extern bool r_time;

// Maximum frame rate cap ("max_fps 60"; 0 = unlimited).
extern uint32_t max_fps;

// World-view scroll rate limiter (milliseconds between scroll steps; default 25).
extern uint32_t g_scrollintv;

// Language override: "russian" / "english" (z_lang_override == false -> auto from system).
extern bool z_lang_override;
extern bool z_russian;

// Stats-based server-level selection brackets in the HAT browser.
extern bool stats_based_level_selection;

// Forced game mode for the HAT connect dialog (0 = keep dropdown choice).
extern int32_t z_softcore;

// Load / save all client configuration properties in settings.conf (SettingsStore).
void LoadFromStore(const SettingsStore& store);
void SaveToStore(SettingsStore& store);

// One-time migration from legacy allods2.cfg / allods2.conf into settings.conf.
// Leaves the legacy file untouched and records migrated_allods2_cfg=1 in store.
// Returns true if store was modified and should be saved.
bool MigrateLegacyConfigIfNeeded(SettingsStore& store);

// Legacy parser for allods2.cfg / allods2.conf (used by migration).
void ParseConfig();

// Chat: prefix chat messages with their type (say/private/yell).
extern bool g_altchat;

// Screenshots: put screenshot files into the screenshots subdirectory.
extern bool z_screendir;

// Client logs: put log files into the logs subdirectory (default true).
extern bool z_logsdir;

// Start screen: heroes from the character files in the medallions of the main
// menu, and their highlight (default true; off by itself without the medallion images).
extern bool menu_medallions;

// Main menu: true when the original retail 8-button main menu was requested
// via -original_menu on the CLI (CLI-only).
bool IsOriginalMenu();

// Allods 1 (Rage of Mages) look-and-feel master preset and per-category overrides
// ("a1_style true" enables all categories by default; individual a1_* keys override it).
enum class A1MusicMode : int32_t {
    kOff = 0, // Stock A2 gameplay music (B00..B16)
    kA1  = 1, // Pure A1 gameplay music (B00..B11)
    kMix = 2, // All A2 tracks (B00..B16) + 4 unique A1 tracks (b02, b04, b06, b10)
};

extern bool a1_style;

// Raw tri-state overrides stored in settings.conf (-1 = inherit a1_style, 0 = off, 1 = on;
// for music: -1 = inherit, 0 = off/A2, 1 = A1, 2 = mix).
int8_t GetRawA1Cursors();
int8_t GetRawA1Interface();
int8_t GetRawA1Windows();
int8_t GetRawA1Menu();
int8_t GetRawA1Terrain();
int8_t GetRawA1Heal();
int8_t GetRawA1Sfx();
int8_t GetRawA1MusicIntro();
int8_t GetRawA1Music();

void SetRawA1Cursors(int8_t val);
void SetRawA1Interface(int8_t val);
void SetRawA1Windows(int8_t val);
void SetRawA1Menu(int8_t val);
void SetRawA1Terrain(int8_t val);
void SetRawA1Heal(int8_t val);
void SetRawA1Sfx(int8_t val);
void SetRawA1MusicIntro(int8_t val);
void SetRawA1Music(int8_t val);

bool IsA1Style();
bool IsA1Cursors();
bool IsA1Interface();
bool IsA1Windows();
bool IsA1Menu();
bool IsA1Terrain();
bool IsA1Heal();
bool IsA1Sfx();
bool IsA1MusicIntro();
A1MusicMode GetA1MusicMode();

// Automatically check and download client updates from GitHub before HAT login (default true).
extern bool autoupdate;

// Right-clicking on the map when no order mode is active deselects selected units (default true).
extern bool rclick_deselect;

// Show in-mission story dialog popups (default true; sign posts and town/inn dialogs always show).
extern bool mission_dialogs;

// Allow scrolling 8 tiles past the playable map edge with crumbled border tiles and black void (default false).
extern bool map_edge;

// Initialize Config::LogFile for the client ("logs\\allods2_DD-MM-YYYY[.pid].log"
// when z_logsdir is enabled, else "allods2[.pid].log") and write startup header.
void InitClientLogFile();

// Screen resolution from settings.conf (r_width / r_height when z_resolution == 2, else auto).
extern uint32_t r_width;
extern uint32_t r_height;
extern uint32_t z_resolution;

// Windowed mode from settings.conf ("window"), equivalent to the -window CLI flag.
extern bool window;

// True when windowed mode was requested via settings.conf or -window on the CLI.
bool IsWindowed();

// Video presenter name from settings.conf ("presenter", default "auto"),
// overridden by -presenter <name> / -presenter=<name> on the CLI.
const char* GetPresenter();
const std::string& GetConfiguredPresenter();
void SetConfiguredPresenter(const std::string& name);

// Resolve initial client resolution (settings.conf r_width/r_height or desktop
// smart default, overridden by -640/-800/-1024/--res:WxH CLI flags).
void GetResolution(int32_t* w, int32_t* h);

// HAT address from the -hat command-line argument (default "hat.rom2.ru", CLI-only).
const char* HatAddress();

// Relaunch the current client executable (with a short startup delay) and
// request clean shutdown of this instance.
bool RestartClient();

// Write a message to the in-game chat HUD (msglog.Add, 30s), falling back to
// LogMessage if the playing area is not yet constructed (zxmgr::WriteChat).
void WriteChat(const char* msg);

} // namespace tangar_cfg