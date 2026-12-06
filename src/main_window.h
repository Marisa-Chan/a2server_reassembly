#pragma once
#include <winsock2.h>
#include <windows.h>
#include "core/app_events.h"
#include "core/vec_util.h"
#include "core/str_util.h"
#include "core/geom.h"
#include "core/settings_store.h"
#include "vis_core.h"
#include "vis_fame.h"
#include "mouse.h"
#include "net.h"

class VisPlayingArea;
class LoadGameWindow;
class SaveGameWindow;
class VisChatBar;
class VisConfirmMenu;
class VisCharGen;
class VisCharInfo;
class VisCharSelect;
class VisConnectionDlg;
class VisCredits;
class VisDropGold;
class VisFameDocument;
class VisFameHall;
class VisGlobalMap;
class VisHatBrowserDlg;
class VisBagInventory;
class VisLogoWnd;
class VisMainMenu;
class VisMiniMap;
class VisNetMapSelection;
class VisOrderToolbar;
class VisRightPanel;
class VisShop;
class VisShopDruid;
class VisShopKaarg;
class VisSideStatus;
class VisSpellBook;
class VisStartGame;
class VisTav;
class VisTavDruid;
class VisTavKaarg;
class VisTown;
class VisTownDruid;
class VisTownKaarg;

// Session/join abort codes stored in g_GameStatusCode: 0x1000 | message id.
// The low byte selects the message: id < 11 -> TxtFile::AllLines[0xc0 + id]
// (main.txt), otherwise txt_patch.GetLine(id) (patch.txt). The server-side
// JOIN_ERROR and HAT_ERROR codes are dynamic and stay raw.
enum SessionError : int32_t {
    SESSION_ERROR_NO_MAP_FILE          = 0x1004, // "You do not have the current map file."
    SESSION_ERROR_SWITCHMAP_TIMEOUT    = 0x1005, // "Driver error. GM_SwitchMap packet has not arrived during 15 seconds."
    SESSION_ERROR_NO_PLAYER_LIST       = 0x1007, // "Server sent no player list."
    SESSION_ERROR_NO_LOGIN_CONFIRM     = 0x1008, // "Server sent no confirmation of character logging in."
    SESSION_ERROR_SERVER_NO_RESPONSE   = 0x1009, // "Server does not respond."
    SESSION_ERROR_CHAR_STILL_ON_SERVER = 0x100C, // "Your previous character still exists on this server..."
    SESSION_ERROR_HAT_CONNECTION_LOST  = 0x1011, // hat char-data transfer failed (patch.txt line 0x11)
    SESSION_ERROR_FLAG                 = 0x1000, // error flag ORed with the message id
    SESSION_ERROR_NONE                 = 0,      // no pending error
};
extern int32_t g_LButtonDown; //660f4c
extern int32_t g_SelCutsceneIndex; //660f88
extern SessionError g_GameStatusCode; //660f8c



bool LoadOrMigrateSettings(SettingsStore& store);
int32_t SaveSettings(); // 441b1e (client: 4440ed) - returns 1

enum SessionMode : int32_t {
    SESSION_SINGLEPLAYER = 0, // no network session (also the reset value on teardown)
    SESSION_CLIENT       = 1, // network client (EnterClientMode)
    SESSION_LOCAL_BATTLE = 2, // battle on the local machine: campaign missions, loaded saves
    SESSION_SERVER       = 3, // server / dedicated mode (EnterServerMode, StartHatDedicatedServer)
};

// MainWindow::dialogsMask bit flags: which fullscreen dialog/screen is currently
// shown. Each screen sets its bit on open (Show*Dialog) and clears it on close.
enum DialogMask : int32_t {
    DIALOG_MASK_INGAME        = 0x1,    // the game world / map is visible
    DIALOG_MASK_SHOP          = 0x2,    // shop dialog
    DIALOG_MASK_TAVERN        = 0x4,    // tavern dialog
    DIALOG_MASK_POPUP         = 0x8,    // popup screen (PopUpScreen)
    DIALOG_MASK_GLOBAL_MAP    = 0x10,   // global map screen
    DIALOG_MASK_CREDITS       = 0x40,   // credits screen
    DIALOG_MASK_MAIN_MENU     = 0x80,   // main menu
    DIALOG_MASK_LOGO          = 0x100,  // logo window
    DIALOG_MASK_CHARGEN       = 0x200,  // character creation pane
    DIALOG_MASK_CHAR_SELECT   = 0x400,  // character select screen
    DIALOG_MASK_START_GAME    = 0x800,  // start-game screen
    DIALOG_MASK_FAME_HALL     = 0x1000, // fame hall dialog
    DIALOG_MASK_VIDEO         = 0x2000, // Smacker cutscene playback (PlayVideo)
    DIALOG_MASK_FAME_HALL_DOC = 0x4000, // fame hall document viewer
    DIALOG_MASK_MSGBOX_LIST   = 0x8000, // message-box list (PopUpScreen(vis_msgbox_list))
    DIALOG_MASK_NONE          = 0,      // no fullscreen dialog shown
};

// Convenience bit operators.
inline DialogMask operator|(DialogMask a, DialogMask b) { return (DialogMask)((int32_t)a | (int32_t)b); }
inline DialogMask operator&(DialogMask a, DialogMask b) { return (DialogMask)((int32_t)a & (int32_t)b); }
inline DialogMask operator~(DialogMask a) { return (DialogMask)~(int32_t)a; }
inline DialogMask& operator|=(DialogMask& a, DialogMask b) { a = a | b; return a; }
inline DialogMask& operator&=(DialogMask& a, DialogMask b) { a = a & b; return a; }


// MainWindow custom window messages (0x400..0x48E). Dispatched by the case
// labels in MainWindow::WindowProc; posted via PostMessage/SendMessage from
// all over the client. NOT the same id space as the CVisualObject::MsgProc
// codes (VIS_MSG_*) even where the numeric ranges overlap.
enum MainMsg : uint32_t {
    MAIN_MSG_MOUSE                   = 0x400, // forwarded to vis_root (mousept generated)
    MAIN_MSG_SHOW_INGAME_MENU        = 0x416, // IngameMenu popup
    MAIN_MSG_SHOW_LOAD_GAME          = 0x418, // LoadGameWindow popup
    MAIN_MSG_RESTART_CHAR_SETUP      = 0x419, // destroy server + BeginLocalCharacterSetup
    MAIN_MSG_SHOW_SAVE_GAME          = 0x41a, // SaveGameWindow popup
    MAIN_MSG_SHOW_GAME_OPTIONS       = 0x41b, // GameOptionsWindow popup
    MAIN_MSG_SHOW_END_MENU           = 0x41c, // EndGameMenu / ExitGameMenu popup
    MAIN_MSG_LEAVE_MISSION           = 0x41d, // leave current game (campaign/net/famehall branches)
    MAIN_MSG_TICK_TO_MAIN_MENU       = 0x41e, // ProcessPlayersTick then 0x421 (after load/mission-failed close)
    MAIN_MSG_SHOW_TOWN_MENU          = 0x41f, // TownMenuListDialog popup
    MAIN_MSG_SHOW_QUEST_OBJECTIVES   = 0x420, // quest objectives / hat player list popup
    MAIN_MSG_MAIN_MENU               = 0x421, // back to the main menu (ReturnToMainMenu)
    MAIN_MSG_SHOW_SOUND_PREFS        = 0x422, // SoundPreferencesDialog popup
    MAIN_MSG_NEW_CAMPAIGN            = 0x425, // ScenarioNewGame + InitNewCampaignSession
    MAIN_MSG_SHOW_CHAR_LOADER        = 0x426, // ShowCharacterLoaderDialog (return to char load)
    MAIN_MSG_SHOW_STARTUP_LOGO       = 0x427, // ShowStartupLogoDialog
    MAIN_MSG_SHOW_CREDITS            = 0x428, // ShowCreditsDialog
    MAIN_MSG_SHOW_FAME_HALL          = 0x429, // ShowFameHallDialog
    MAIN_MSG_SHOW_SHOP               = 0x42a, // ShowShopDialog(wParam = shop id)
    MAIN_MSG_SHOW_INN                = 0x42b, // ShowInnDialog(wParam, lParam)
    MAIN_MSG_SHOW_GLOBAL_MAP         = 0x42d, // ShowGlobalMapDialog (leaves current location)
    MAIN_MSG_SHOW_CURRENT_TOWN       = 0x42e, // ShowCurrentTownDialog
    MAIN_MSG_RUN_BOOTSTRAP           = 0x42f, // RunSessionBootstrap(0)
    MAIN_MSG_FAMEHALL_MISSION_INTRO  = 0x430, // VisConfirmMenu intro for a fame hall mission
    MAIN_MSG_SHOW_MISSION_FAILED     = 0x431, // VisMissionFailed popup (wParam = failure id)
    MAIN_MSG_TO_END_VIDEO            = 0x432, // forwards to MAIN_MSG_PLAY_END_VIDEO
    MAIN_MSG_SHOW_EVENT_DIALOG       = 0x433, // role-key dialog for event id wParam
    MAIN_MSG_SHOW_HELP               = 0x434, // help text popup
    MAIN_MSG_LOAD_DATA               = 0x435, // LoadData()
    MAIN_MSG_PLAY_END_VIDEO          = 0x436, // PlayVideo(0) then close
    MAIN_MSG_ADVANCE_LOGO            = 0x438, // logo window step (wParam = step)
    MAIN_MSG_SHOW_CUTSCENES          = 0x43b, // VisCutScenesDlg popup
    MAIN_MSG_SHOW_DIPLOMACY          = 0x43c, // VisDiplomacy popup
    MAIN_MSG_START_HAT_DEDICATED     = 0x440, // StartHatDedicatedServer
    MAIN_MSG_CONNECT_TO_SERVER       = 0x441, // WaitHatConnection / ConnectToServerAddress flow
    MAIN_MSG_AUTOSAVE                = 0x442, // AutosaveGame (wParam picks the autosave slot)
    MAIN_MSG_MODAL_SHOWN             = 0x443, // a modal screen appeared (popup bit + cursor)
    MAIN_MSG_CHILD_CLOSED            = 0x44c, // child screen closed (wParam = CVisualObject*)
    MAIN_MSG_SHOW_CONNECT_DLG        = 0x451, // VisConnectionDlg popup (network connect)
    MAIN_MSG_SHOW_NET_SESSIONS       = 0x452, // recreate DirectPlay + VisNetDlg popup
    MAIN_MSG_SHOW_TCP_SETTINGS       = 0x453, // VisNetTcpIp popup
    MAIN_MSG_SHOW_SERIAL_SETTINGS    = 0x454, // VisNetSerialSettings popup
    MAIN_MSG_SHOW_PHONE_BOOK         = 0x455, // VisNetPhoneBook popup
    MAIN_MSG_START_MISSION           = 0x457, // request map info + RunSessionBootstrap
    MAIN_MSG_SELECT_MAP              = 0x459, // VisNetMapSelection popup / -map cmdline
    MAIN_MSG_CLOSE_TIPS              = 0x45a, // close the tips dialog if present
    MAIN_MSG_SHOW_TIPS               = 0x45b, // VisTipsDialog for tip wParam
    MAIN_MSG_LEAVE_TO_NETWORK_MENU   = 0x45c, // tear down session, return to the network menu
    MAIN_MSG_LEAVE_BUILDING          = 0x45d, // leave building interior (singleplayer)
    MAIN_MSG_SHOW_FAME_HALL_DOC      = 0x463, // ShowFameHallDocDlg
    MAIN_MSG_CD_CHECK_FAILED         = 0x464, // "Incorrect CD..." prompt (no sender left in tree)
    MAIN_MSG_SERVER_RETURN           = 0x465, // return to main menu or quit prompt
    MAIN_MSG_TOGGLE_QUEST_STATUS     = 0x466, // show/hide VisQuestStatus / VisHatSession
    MAIN_MSG_ENTER_SCENARIO_LOCATION = 0x468, // enter town/location after a mission
    MAIN_MSG_LOG_MESSAGE             = 0x472, // log line (wParam = malloc'd string, freed by handler)
    MAIN_MSG_ENTER_CLIENT_MODE       = 0x47f, // EnterClientMode (serial/modem StartServer path)
    MAIN_MSG_ENTER_CLIENT_MODE2      = 0x482, // EnterClientMode (phone-book StartServer path)
    MAIN_MSG_QUIT                    = 0x486, // post WM_CLOSE (also sent by the sound thread)
    MAIN_MSG_SHOW_HAT_SERVER_LIST    = 0x487, // VisHatServerListDlg popup
    MAIN_MSG_CONNECT_DONE            = 0x488, // connect dialog finished (client roster / server setup)
    MAIN_MSG_SHOW_HAT_BROWSER        = 0x489, // VisHatBrowserDlg popup
    MAIN_MSG_CONNECT_ADDRESS         = 0x48d, // ConnectToServerAddress + join flow (client only)
    MAIN_MSG_SHOW_MISSION_END        = 0x48e, // mission end message (wParam = result line)
    MAIN_MSG_MUSIC_POSITION          = 0x467, // sound thread: track id + seconds (no WindowProc case in tree)
    MAIN_MSG_HAT_BROWSER_RESULT      = 0x48a, // posted by the hat browser flow (no WindowProc case in tree)
};


struct SaveFileInfo {
    char title[256];
    char filename[256];

    // 43fa24 (client: 441e88)
    SaveFileInfo() {
        this->title[0] = 0;
        this->filename[0] = 0;
    }
};




struct UserShortcut {
    uint16_t kind;
    uint16_t item_id;
    uint32_t mods_size;
    uint8_t* mods;

    UserShortcut(); // 4971a0 (client: 49ac10)
    ~UserShortcut(); // 41e493 (client: 41fd13)

    void SetNull(); // 4971c0 (client: 49ac30)
    int ToBuffer(uint8_t** buf); // 41e5ed (client: 41fe6d)

    void SetSpell(short spell_id); // 41e323 (client: 41fba5)
    int32_t IsSpellShortcut(short spell_id); // 41e456 (client: 41fcd6)
    int32_t MatchesItem(TokenEntry* entry); // 41e3af (client: 41fc31)
    void SetItem(TokenEntry* entry); // 41e343 (client: 41fbc5)

    void WriteToFile(BinaryFile* f); // 41e4d3 (client: 41fd53)
    void ReadFromFile(BinaryFile* f); // 41e53b (client: 41fdbb)

    void LoadFromBuffer(uint8_t** buf); // 41e689 (client: 41ff09)
};



//60c2a8
class CGameSession {
public:
    CGameSession(); // 49248a (client: 496cd5)
    ~CGameSession(); // 4960f0 (client: 49a430)

    int32_t GetCharacterRosterCount(); // 438d10 (client: 43aaf0)
    void DeleteSelectedCharacter(); // 493cd8 (client: 4986a3)
    void LoadCharacterRosterEntry(int32_t idx); // 492c66 (client: 497585)
    void AutosaveCharacter(); // 4946e0 (client: 4991ec)
    void AutosaveTick(); // 4946ae (client: 49918c)

    std::string GetSelectedRosterPath(); // 420070 (client: 420ca0)
    void SaveKillStats(); // 494982 (client: 4994b7)

    int32_t GetSkillTier2() { return this->skill_tier2; }; // 420110 (client: 420b50)
    int32_t GetSkillTier1() { return this->skill_tier1; }; // 4200f0 (client: 420b30)

    int SubmitCharacterSetupAndWaitForSelectedUnit(); // 493ffe (client: 498ac8)
    void ResetCharacter(); // 493d8d (client: 498857)
    void ResetUnitClass(); // 494687 (client: 499165)
    void RecreateCUnit(); // 4941c0 (client: 498ca1)
    void SetCharacterStats(int32_t body, int32_t reaction, int32_t mind, int32_t spirit, int32_t main_sphere); // 494148 (client: 498c2a)


    void RefreshCharacterRosterFiles(int val); // 49265a (client: 496eb6)
    void InitializeNewCharacterSession(int tp, const char* name); // 493ab6 (client: 498483) - the binary takes a third, never read argument (both callers pass 0)
    void SetNameAndColor(char* name); // 49381c (client: 498167)
    void SaveShortcuts(); // 4948b2 (client: 4993e7)
public:
    int32_t gap_0x4 = 0;
    int32_t sessionKeyPart1 = 0;
    int32_t sessionKeyPart2 = 0;
    char character_name[32];
    int32_t flags = 0;
    int32_t type = 0;
    int32_t money = 0;
    int32_t monster_killed = 0;
    int32_t player_killed = 0;
    int32_t fragCount = 0;
    int32_t death_count = 0;
    int32_t body = 0;
    int32_t reaction = 0;
    int32_t mind = 0;
    int32_t spirit = 0;
    int32_t main_sphere = 0;
    int32_t face = 0;
    int32_t hat_id = 0;
    uint8_t gap_0x68[0x20] = { 0 };
    int32_t color = 0;
    UserShortcut shortcuts[9];
    std::vector<std::string> characterRosterNames;
    int32_t phased_in = 0;
    int32_t last_autosave_tick = 0;
    int32_t skill_tier1 = 1;
    int32_t skill_tier2 = 1;
    std::vector<HatCharId> characterRosterHatId;
    std::vector<HatCharId> hat_char_ids;
    int32_t gap_0x144 = 0;
    HatCharId hat_ticket = { 0 }; // 0x148
#ifdef A2CLIENT
    // client-only: the retail CGameSession is 0x190 bytes (server 0x17c) - the
    // pending .a2c download list sits after hat_ticket (client ctor 496cd5
    // writes 0x10 further than the server's 49248a)
    std::vector<HatCharId> pending_hat_downloads;
#endif
    std::vector<std::string> characterRosterFilePaths;
    int32_t selectedCharacterRosterFileIndex = -1;
    std::vector<uint16_t> word_array;
};

struct PhoneBook {
    std::string entry;
    std::string dial;
    std::vector<std::string> phones;

    void Load(SettingsStore& store); // replaces 43ce7d (client: 43f28d) - reads from settings.conf instead of registry
    void Save(SettingsStore& store); // replaces 43cf29 (client: 43f339) - writes to settings.conf instead of registry
};

struct HatSettings {
    std::string hatip;
    std::string hatprogip;
    int32_t ishat;
    std::string login;
    std::string password;
    int32_t deathmatch;
#ifdef A2CLIENT
    int32_t team; // client-only registry value "team"
#endif
    int32_t store;

    void Load(SettingsStore& store); // replaces 43d249 (client: 43f65a) - reads from settings.conf instead of registry
    void Save(SettingsStore& store); // replaces 43d51b (client: 43f95c) - writes to settings.conf instead of registry
};

struct NetSessionInfo {
    std::string gap_00;
    std::string gap_04;
    std::string key_capture_str;
    int32_t hat_id;
    int32_t internet_game;
    std::string connect_address;
};

struct DiplomacyEntry {
    char* name = nullptr;
    int32_t enemy = 0;
    int32_t ally = 0;
    int32_t see = 0;
    int32_t mute = 0;

    DiplomacyEntry() = default; // C++ default ctor
    DiplomacyEntry(const char* _name, int e, int a, int s, int m); // 445a46 (client: 448117)
    ~DiplomacyEntry(); // 445aa9 (client: 44817a)

};


struct CLlNetSession;
struct AvailNetSession {
    std::string character_name;
    int32_t selected_row;
    CLlNetSession* sessions;
    int32_t num_sessions;
    int32_t selected_index;
};




// Server control dialog, resource 0x6b.
class ServerControlDialog {
public:
    HWND m_hWnd = nullptr;
    std::string shutdown_countdown_text;  // 0x278 (ID 0x400)
    std::string shutdown_delay_text;      // 0x27c (ID 0x3f9)

public:
    explicit ServerControlDialog(HWND parent_window = nullptr); // 4951bd (client: 499ca2)
    ~ServerControlDialog(); // 496900 (client: 49ae70)

    bool Create(HWND parent_window = nullptr);
    void DestroyWindow();
    void SetActiveWindow();
    void UpdateData(bool save_and_validate);
    void UpdateControlStates(); // 49585b (client: none) - update control states.

    static INT_PTR CALLBACK StaticDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // Message handlers
    void OnDestroy(); // 495439 (client: 499cf2) - ON_WM_DESTROY
    void OnSpeedDown(); // 49544c (client: 499d05) - ON_COMMAND 0x3f5
    void OnSpeedUp(); // 49549b (client: 499d2f) - ON_COMMAND 0x3f6
    void OnKickPlayer(); // 4954ea (client: 499d59)
    void OnClose(); // 4956d5 (client: 499ec7) - ON_WM_CLOSE
    void OnDisconnectHat(); // 495774 (client: none) - ON_COMMAND 0x3ff
    void OnShutdownNow(); // 4957ad (client: none) - ON_COMMAND 0x3f7
    void OnStartShutdownTimer(); // 4957e2 (client: none) - ON_COMMAND 0x3fb
    void OnCancelShutdownTimer(); // 49583e (client: none) - ON_COMMAND 0x3fe
};


#ifdef A2CLIENT
extern int32_t g_hat_selected_index; // client 62c9e8 — last hat-DM list selection (written by packet 0x44c path)
extern int32_t g_EnableMusic; // client 62c870 — music master switch, set by InitInstance/LoadData
extern int32_t g_InGame; // client 62c9d4 — in-game flag cleared on return to the main menu
#endif


enum class PumpEventResult {
    kNone,
    kDispatched,
    kQuit,
};

void PostMainWindowMessage(uint32_t message, uintptr_t wparam = 0, intptr_t lparam = 0);
bool PopQueuedMainWindowMessage(AppMessage& out);
void DropQueuedMainWindowMessage(uint32_t message, uintptr_t wparam);
bool HasQueuedMainWindowMessage();
void PostAppQuit(int32_t exit_code = 0);
bool IsAppQuitting();
int32_t GetAppQuitCode();
PumpEventResult PumpOneAppEvent(uint32_t* out_message = nullptr, bool dispatch_interrupt = true, bool* out_interrupted = nullptr);
PumpEventResult WaitAndPumpOneAppEvent(uint32_t* out_message = nullptr);

class MainWindow {
public:
    HWND m_hWnd = nullptr;

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    intptr_t WindowProc(uint32_t message, uintptr_t wParam, intptr_t lParam); // 486c6c (client: 48a969)
    intptr_t DispatchStandardMessage(uint32_t message, uintptr_t wParam, intptr_t lParam);
    intptr_t DispatchAppMessage(uint32_t message, uintptr_t wParam, intptr_t lParam);

    HWND GetSafeHwnd() const { return this != nullptr ? this->m_hWnd : nullptr; }
    bool IsDestroyed() const { return this->pending_delete || this->m_hWnd == nullptr; }
    int32_t PostMessageA(uint32_t msg, uintptr_t wParam = 0, intptr_t lParam = 0) {
        if (this->IsDestroyed()) {
            return 0;
        }
        PostMainWindowMessage(msg, wParam, lParam);
        return 1;
    }
    intptr_t SendMessageA(uint32_t msg, uintptr_t wParam = 0, intptr_t lParam = 0) {
        if (this->IsDestroyed()) {
            return 0;
        }
        return this->DispatchAppMessage(msg, wParam, lParam);
    }
    int32_t SetWindowTextA(const char* text);
    int32_t SetDlgItemTextA(int32_t id, const char* text) { return ::SetDlgItemTextA(this->m_hWnd, id, text); }
    int32_t ShowWindow(int32_t cmd);
    int32_t UpdateWindow();
    int32_t IsIconic() const;
    int32_t GetClientRect(LPRECT rc) const;
    int32_t GetClientRect(Rect* rc) const {
        RECT win_rc{};
        int32_t ok = this->GetClientRect(&win_rc);
        if (ok && rc != nullptr) {
            *rc = FromWinRect(win_rc);
        }
        return ok;
    }
    int32_t ClientToScreen(LPPOINT pt) const { return ::ClientToScreen(this->m_hWnd, pt); }
    int32_t ClientToScreen(Point* pt) const {
        if (pt == nullptr) {
            return 0;
        }
        POINT win_pt = ToWinPoint(*pt);
        int32_t ok = ::ClientToScreen(this->m_hWnd, &win_pt);
        if (ok) {
            *pt = FromWinPoint(win_pt);
        }
        return ok;
    }
    int32_t ScreenToClient(LPPOINT pt) const { return ::ScreenToClient(this->m_hWnd, pt); }
    int32_t ScreenToClient(Point* pt) const {
        if (pt == nullptr) {
            return 0;
        }
        POINT win_pt = ToWinPoint(*pt);
        int32_t ok = ::ScreenToClient(this->m_hWnd, &win_pt);
        if (ok) {
            *pt = FromWinPoint(win_pt);
        }
        return ok;
    }
    int32_t DestroyWindow();

    MainWindow(); // 4837e1 (client: 48750d)
    virtual ~MainWindow(); // 4961b0 (client: 49a500)

    void CreateUI(); // 484ab0 (client: 48874a)
    void LoadData(); // 483d64 (client: 487a00)
    int32_t LoadSettings(); // 441a03 (client: 443fd2) - returns 1 when loaded, 0 when settings could not be loaded

    void RemoteGameIdle(); // 48acac (client: 48eb54)
    void SingleGameTimedIdle(); // 48a543 (client: 48e7d0)
    void SingleGameIdle(); // 48a3a2 (client: 48e62f)

    void OnDestroy(); // 483ea8 (client: 487b44)
    int OnCreate(LPCREATESTRUCT lpCreateStruct); // 484022 (client: 487cbe)
    void OnPaint(); // 484a1a (client: 4886b4)
    int32_t OnSetCursor(HWND hwnd, uint32_t nHitTest, uint32_t message); // 486391 (client: 48a02a)
    void OnSetFocus(HWND old_wnd); // 4863c6 (client: 48a067)
    void OnKeyDown(uint32_t, uint32_t, uint32_t); // 4863f6 (client: 48a097)
    void OnSysKeyDown(uint32_t, uint32_t, uint32_t); // 486a2f (client: 48a72c)
    void OnKeyUp(uint32_t, uint32_t, uint32_t); // 486bb0 (client: 48a8ad)
    void OnSysKeyUp(uint32_t, uint32_t, uint32_t); // 486c25 (client: 48a922)
    void OnChar(uint32_t, uint32_t, uint32_t); // 48a35f (client: 48e5ec)
    void OnKillFocus(HWND new_wnd); // 48b01d (client: 48effb)
    void OnClose(); // 4949f9 (client: 499554)
    void OnSize(uint32_t, int32_t, int32_t); // 494e8e (client: 4999e9)
    void BeginShutdown(); // 495010 (client: none)
    void ShowServerControlDialog(); // 4950c0 (client: 499be9)
    void MarkHatSessionEnded(); // 495743 (client: none)
#ifndef A2CLIENT
    void OnSizing(uint32_t, LPRECT); // 495ab2 (client: none)
    void OnNcMouseMove(uint32_t, Point); // 495b9c (client: none)
    void OnNcLButtonDown(uint32_t, Point); // 495c6e (client: none)
#endif
    
public:
    void IdleLoop(); // 48a756 (client: 48e9d4) - Game loop tick processing function, called from GameApp::OnIdle when server is active.
    void ServerTickPump(); // 484259 (client: 487ef5)

    int SetSpeed(int speed); // 48dc02 (client: 492068)

    int32_t UpdateClipCursor(); // 48cbc8 (client: 490d52)

    void ReturnToMainMenu(); // 48d49b (client: 491619)

    void DestroyServer(); // 48cb3c (client: 490ce4)

    void UpdateMapRect(); // 48cbe2 (client: 490d6c)

    void ApplyCursorClip(); // 48cc87 (client: 490e11)

    void OpenConsoleInput(); // 4919c7 (client: 496227)
    void ProcessPlayersTick(); // 4919b1 (client: 49619e)

    void ShowRightPanelInfo(); // 485a41 (client: 4896db)
    void ClearVisualTree(); // 485aed (client: 489786)

    void ModalScreen(VisScreen* scr); // 494a31 (client: 49958c)

    void ResetItemCursor(); // 48cd44 (client: 490ece)

    void SetItemCursor(TokenEntry* entry, int32_t idx, const char* str, int32_t tab); // 48cca1 (client: 490e2b)

    void ClearDiplomacyEntries(); // 494a9e (client: 4995f9)
#ifdef A2CLIENT
    void SyncDiplomacyRoster();
    void SyncDiplomacyValues();
#endif

    void PlayDefaultMusic(); // 494c91 (client: 4997ec)

    void ShowStartGameSetupForNewSession(); // 491b3e (client: 49639b)

    void OnChildScreenClosed(CVisualObject* obj); // 48b061 (client: 48f03f)
    int32_t ClientWaitErrCode(); // server: none (client: 4953b4)

    void ShowCharacterLoaderDialog(); // 48cff7 (client: 491181)
    void ShowCharInfoPane(); // 491a49 (client: 4962a9)
    void AutosaveGame(); // 48f905 (client: 493d5d)
    void EnterSinglePlayerMode(); // 4903d0 (client: 494822)
    void EnterServerMode(); // 491822 (client: 49600f)
    int StartServerSession(int mode); // 48ca7e (client: 490c26)
    void EnterClientMode(); // 4918ae (client: 49609b)

    void PlayVideo(int32_t vid_id); // 491f7d (client: 4967d2)

    void BeginLocalCharacterSetup(); // 48f79d (client: 493bf5)
    int GetSaveFileInBattle(); // 48de6f (client: 4922d2)
    int RunSessionBootstrap(int mode); // 48e502 (client: 492961)
    void ShowMainRightPanel(); // 485969 (client: 489603)
    void LoadObjectGfx(); // 47a5e6 (client: 47e4a0)
    void LoadStructureGfx(); // 47efdf (client: 482e99)
    void LoadProjectileGfx(); // 47e612 (client: 4824cc)
    void LoadSavegame(); // 48df44 (client: 4923a7)

    void UnloadMapAssets(); // 48f6f7 (client: 493b50)
    void UnloadObjectGfx(); // 47ad28 (client: 47ebe2)

    void UnloadTerrainTiles(); // 478130 (client: 47be70)

    void UnloadProjectileInfos(); // 47eab6 (client: 482970)
    void UnloadStructureInfos(); // 47f5e4 (client: 48349e)

    void ShowGlobalMapDialog(); // 48d34b (client: 4914c9)

    void InitNewCampaignSession(); // 48dd3a (client: 4921a0)

    void ShowStartupLogoDialog(); // 48dba0 (client: 492009)
    void ShowCreditsDialog(); // 48da66 (client: 491ecf)
    void ShowFameHallDialog(); // 48d096 (client: 49121d)
    void ShowShopDialog(uint32_t id); // 48cdce (client: 490f58)
    void ShowInnDialog(uint32_t id, int32_t interact_target); // 48d4da (client: 491943)

    void PopUpScreen(VisScreen* screen); // 48d26a (client: 4913eb) - popup screen
    void SendHatJoinName(std::string name); // server: none (client: 41be72)
    void SetMusicProc(void (*func)()) { this->music_update_proc = func; } // 45cc80 (client: 4606b0)

    void SetControlPositions(); // 484127 (client: 487dc3)

    void StartHatDedicatedServer(); // 49172d (client: 495dd8)

    void ShowCurrentTownDialog(); // 48d815 (client: 491c7e)
    int32_t WaitHatConnection(); // 490f6c (client: 49547a)
    int32_t ConnectToServerAddress(); // 491142 (client: 4958ac)
    int32_t WaitConnectionCharacterJoin(); // 49152f (client: 495c94)
    void ShowFameHallDocDlg(); // 48d125 (client: 4912a9)

    void SpawnScenarioMissionUnits(int32_t id, const std::vector<uint32_t>& array); // 50260a (client: 4fc408)
    int32_t RunModalLoopServer(); // 49057b (client: none)
    int32_t RunModalLoopClient(); // server: none (client: 4949cd)
#ifdef A2CLIENT
    int32_t ClientRefreshUpdateCharacters(); // server: none (client: 494f53)
#endif
    int32_t CheckWebVersion(const std::string& str); // 4e5466 (client: 4ea996)
    int32_t LeaveServerMode(); // 490eb3 (client: 4952fb)

    void ShowNoCDIntro(); // 491d8a (client: 4965e4)
    int PlayIntroVideos(); // 492193 (client: 4969e3)

public:
    int32_t has_focus;
    int32_t console_active;
    void (*music_update_proc)();
    MusicPlayer* music_player;
    CVisualObject* vis_root;
    VisPlayingArea* vis_map_context; // 0xd0
    VisRightPanel* vis_right_panel; //0xd4
    VisMiniMap* vis_minimap;
    VisOrderToolbar* vis_ordertoolbar;
    VisCharInfo* vis_charinfo;
    VisSideStatus* vis_sidestatus;
    VisBagInventory* vis_invtype1;
    VisSpellBook* vis_spellbook;
    VisGlobalMap* vis_globalmap;
    VisMainMenu* vis_mainmenu;
    VisShop* vis_shop;
    VisShopDruid* vis_shopdruid;
    VisShopKaarg* vis_shopkaarg;
    VisTav* vis_tav;
    VisTavDruid* vis_tavdruid;
    VisTavKaarg* vis_tavkaarg;
    VisTown* vis_town;
    VisTownDruid* vis_towndruid;
    VisTownKaarg* vis_townkaarg;
    VisFameHall* vis_famehall;
    VisDropGold* vis_dropgold;
    VisScreen* vis_missionfailed;
    VisConfirmMenu* vis_2action;
    VisScreen* gap_0x12c;
    VisCredits* vis_credits;
    VisLogoWnd* vis_logownd;
    VisChatBar* vis_1200;
    LoadGameWindow* vis_loadgame;
    SaveGameWindow* vis_savegame;
    VisMessageBox* vis_msgbox;
    SaveFileInfo last_save_info;
    std::vector<DiplomacyEntry*>* diplomacy_entries;
    VisScreen* net_dialog;
    VisConnectionDlg* vis_connectiondlg;
    AvailNetSession net_sessions;
    int32_t last_protocol;
    VisCharGen* vis_chargen;
    VisCharSelect* vis_charsel;
    VisStartGame* vis_startgame; //0x374
    VisNetMapSelection* vis_netmapsel; // BigStruct1*
    VisHatBrowserDlg* vis_hatbrowser;
    PhoneBook phone_book; //380
    ComSettings com_settings; //39c
    std::string last_ip; //3b0
    HatSettings hat_settings; //3b4 (client build: 0x20 bytes — the "extra dword" is HatSettings::team)
    VisScreen* vis_serverscreen; // server 0x3d0 / client 0x3d4
    VisScreen* vis_cutscenes; // server 0x3d4 / client 0x3d8
    VisFameDocument* vis_famedocument; // server 0x3d8 / client 0x3dc
    VisScreen* vis_msgbox_list; // server 0x3dc / client 0x3e0
    NetSessionInfo net_session; // server 0x3e0 / client 0x3e4
    int32_t in_famehall_mission;
    int32_t mission_failed_reported;
    int32_t local_game;
    int32_t pending_game_mode;

    TokenEntry* drag_entry;
    int32_t drag_src_slot;
    int32_t drag_src_tab;
    CCursor* item_cursor;

    DialogMask dialogsMask;
    int32_t serverLoopCounter;
    int32_t game_tic_counter;
    int32_t gap_0x424;
    int32_t last_tic_time;
    int32_t game_tic_time;
    int32_t game_speed;
    int32_t gap_0x434;
    int32_t tick_anchor_time;
    int32_t gap_0x43c;
    int32_t gap_0x440;
    int32_t gap_0x444;
    int32_t unlimited_speed;
    int32_t gap_0x44c;
    int32_t last_event_id;
    int32_t inside_building;
    int32_t enter_ack_received;
    int32_t input_locked;
    int32_t app_initialized; // server 0x460 / client 0x464
#ifndef A2CLIENT
    int32_t gap_0x464; // server-only (client CGameSession follows directly)
#endif
    CGameSession m_GameSession; // 0x468 both (client class is 0x190: pending_hat_downloads)
#ifndef A2CLIENT
    int32_t gap_0x5e4; // server-only (client m_FameHall follows directly at 0x5f8)
#endif
    CFameHall m_FameHall; //5e8 / client 5f8
    std::string current_map_name; //620 / client 630
    int32_t shutdown_pending; //624 / client 634 — the client also uses this slot as the
    // hat player-list visibility flag (HatPlayerListWindow CreateContent/dtor write it)
#ifndef A2CLIENT
    // The retail client has no stored cursor handles: it loads cursors on demand
    // (client InitInstance calls LoadCursor(IDC_ARROW) instead of reading a field),
    // so these five fields are server-only.
    HCURSOR cursor_sizewe;
    HCURSOR cursor_sizens;
    HCURSOR cursor_sizenwse;
    HCURSOR cursor_sizenesw;
    HCURSOR cursor_arrow;
#endif
    int32_t serverBootstrapEnabled; //0x63c / client 0x638
    SessionMode sessionMode; //0x640 / client 0x63c
    RECT clip_cursor_rect; //0x644 / client 0x640
    HWND status_bar_hwnd = nullptr; //0x654 / client 0x650
    HWND log_list_box_hwnd = nullptr; //0x6d0 / client 0x6cc
    HWND players_list_box_hwnd = nullptr; //0x70c / client 0x708
    HWND server_info_label_hwnd = nullptr; //0x748 / client 0x744
    HWND map_status_label_hwnd = nullptr; //0x784 / client 0x780
    HWND command_edit_hwnd = nullptr; //0x7c0 / client 0x7bc
    ServerControlDialog* server_ctrl_dlg = nullptr; //0x7fc / client 0x7f8
    int32_t server_ctrl_shown = 0; //0x800 / client 0x7fc
#ifndef A2CLIENT
    int32_t gap_0x804; // server-only
#endif
    int32_t wndproc_depth = 0;
    bool pending_delete = false;
    bool leaving_server_mode = false;
};

