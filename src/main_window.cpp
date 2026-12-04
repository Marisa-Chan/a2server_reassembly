#include "main_window.h"
#include "patch/netlog.h"
#ifdef A2CLIENT_PATCH
#include "patch/client_config.h"
#include "patch/hat_client.h"
#include "patch/hotkeys.h"
#include "patch/locale.h"
#include "patch/signs.h"
#endif
#include <ctime>
#include <cstdio>
#include <timeapi.h>
#include "smacker_player.h"
#include "game_app.h"
#include "net.h"
#include "players_list.h"
#include "server.h"
#include <stdio.h>

#include "mouse.h"
#include "ingame.h"
#include "player_file.h"
#include "packet.h"
#include "player.h"
#include "unit.h"
#include "building.h"
#include "buildings_list.h"
#include "resource.h"
#include "map_stuff.h"
#include "gfx.h"
#include "file.h"
#include "inventory.h"
#include "group.h"
#include "world.h"
#include <wininet.h>

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
#include "patch/config_new.h"
#include "patch/tangar_log.h"
#endif
#ifdef A2SERVER_PATCH
#include "patch/build_version.h"
#include "patch/kick_char.h"
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
#include "patch/map_rotation.h"
#endif
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_menu.h"
#include "vis_char.h"
#include "vis_inventory.h"
#include "vis_shop.h"
#include "vis_tavern.h"
#include "vis_town.h"
#include "vis_net.h"
#include "vis_worldmap.h"
#include "vis_hat.h"

uint32_t g_RemoteTimestamp = 0;
int32_t g_SelCutsceneIndex = 0;
int32_t g_LButtonDown; //660f4c
uint32_t g_using_vxd = 1; // 62fa9c
CDWordArray g_DeferredEventIds;

CRect vis_scr_rect; //65fb88
int32_t g_MainmenuDisableMask = 0; // 665cf8 write-only in a2serv6.exe (client twin 631768)
#ifdef A2CLIENT
int32_t g_hat_selected_index = 0; //62c9e8
int32_t g_InGame = 0; //62c9d4
#endif

#ifdef A2CLIENT_PATCH
static bool s_nonclient_activate = false;
static bool s_in_size_move = false;

static bool IsWindowedClientMode() {
    return g_IsServer == 0;
}

static bool ShouldClipCursorToClient(MainWindow* wnd) {
    if (wnd->has_focus == 0) {
        return false;
    }
    if (tangar_cfg::IsWindowed() && (s_nonclient_activate || s_in_size_move)) {
        return false;
    }
    return true;
}

static LPARAM ScaleMouseLParam(LPARAM lParam) {
    POINT pt;
    pt.x = static_cast<int16_t>(LOWORD(lParam));
    pt.y = static_cast<int16_t>(HIWORD(lParam));
    CPoint lpt = PhysicalToLogicalPoint(pt);
    return static_cast<LPARAM>((lpt.x & 0xFFFF) | ((lpt.y & 0xFFFF) << 16));
}

static bool GetClientScreenRect(MainWindow* wnd, RECT* out_rect) {
    if (wnd == nullptr || wnd->GetSafeHwnd() == nullptr || wnd->IsIconic()) {
        return false;
    }
    CRect rc;
    wnd->GetClientRect(&rc);
    if (rc.IsRectEmpty()) {
        return false;
    }
    POINT tl = { rc.left, rc.top };
    POINT br = { rc.right, rc.bottom };
    wnd->ClientToScreen(&tl);
    wnd->ClientToScreen(&br);
    out_rect->left = tl.x;
    out_rect->top = tl.y;
    out_rect->right = br.x;
    out_rect->bottom = br.y;
    return true;
}

struct DiplomacyEntryMeta {
    uint32_t player_id;
    uint8_t baseline_flags;
};

static CArray<DiplomacyEntryMeta> s_diplomacy_meta;

static constexpr uint8_t DIPLO_OUTGOING_MASK = DIPLO_WAR | DIPLO_ALLIANCE | DIPLO_MUTE | DIPLO_VISION_SHARE;

static uint8_t PackDiplomacyEntryFlags(const DiplomacyEntry* entry) {
    uint8_t flags = 0;
    if (entry->enemy != 0) {
        flags |= DIPLO_WAR;
    }
    if (entry->ally != 0) {
        flags |= DIPLO_ALLIANCE;
    }
    if (entry->see != 0) {
        flags |= DIPLO_VISION_SHARE;
    }
    if (entry->mute != 0) {
        flags |= DIPLO_MUTE;
    }
    return flags;
}
#endif



// 495033 (client: 499b5c)
ServerListBox::ServerListBox() = default;

// 495052 (client: 499b7b)
ServerListBox::~ServerListBox() = default;

// 49506e (client: 499b97)
const AFX_MSGMAP* ServerListBox::GetMessageMap() const {
    return &ServerListBox::messageMap;
}

//60bfa8
AFX_DATADEF const AFX_MSGMAP ServerListBox::messageMap =
{ &CListBox::GetThisMessageMap, &ServerListBox::_messageEntries[0] };

const AFX_MSGMAP_ENTRY ServerListBox::_messageEntries[] =
{
    {WM_KEYDOWN, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&ServerListBox::OnKeyDown},
    {WM_LBUTTONDBLCLK, 0, 0, 0, AfxSig_vwp, (AFX_PMSG)&ServerListBox::OnLButtonDblClk},
    {0, 0, 0, 0, AfxSig_end, (AFX_PMSG)0 }
};

// 49507e (client: 499ba7)
void ServerListBox::OnKeyDown(UINT, UINT, UINT) {
    this->Default();
}

// 49509f (client: 499bc8)
void ServerListBox::OnLButtonDblClk(UINT, CPoint) {
    this->Default();
}












// 494ec0 (client: 499a1b)
ServerCommandEdit::ServerCommandEdit() = default;
// 494edf (client: 499a3a)
ServerCommandEdit::~ServerCommandEdit() = default;

// 494efb (client: 499a56)
const AFX_MSGMAP* ServerCommandEdit::GetMessageMap() const {
    return &ServerCommandEdit::messageMap;
}

//60bf70
AFX_DATADEF const AFX_MSGMAP ServerCommandEdit::messageMap =
{ &CEdit::GetThisMessageMap, &ServerCommandEdit::_messageEntries[0] };

const AFX_MSGMAP_ENTRY ServerCommandEdit::_messageEntries[] =
{
    {WM_KEYDOWN, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&ServerCommandEdit::OnKeyDown},
    {0, 0, 0, 0, AfxSig_end, (AFX_PMSG)0}
};

// 494f0b (client: 499a66)
void ServerCommandEdit::OnKeyDown(UINT nChar, UINT nRepcnt, UINT nFlags) {
    this->Default();

    if (nChar == VK_RETURN) {
        CString txt;
        CWnd::GetWindowText(txt);

        char buf[1024];
        CharToOemA(txt, buf);

#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
        Printf("<server>: %s", buf);
        if (buf[0] != '#') {
            CString msg;
            msg.Format("<server>: %s", buf);
            g_NetStru1_main.AnnouncePlayerName(msg, nullptr);
        } else if (g_Server != nullptr) {
#ifdef A2TANGAR_HAT
            g_Server->CheatCommand(nullptr, CString(buf));
#else
            // The retail cheat interpreter dereferences the player, so a console
            // command runs as the local host player - the one the retail rules
            // give the admin commands. Without one (dedicated server) it is logged
            // and dropped.
            Player* console_player = nullptr;
            for (POSITION it = g_NetStru1_main.active_connects.GetHeadPosition(); it != nullptr;) {
                NetClientPeer* cli = g_NetStru1_main.active_connects.GetNext(it);
                if (cli->is_local_player != 0 && g_PlayersList != nullptr) {
                    console_player = g_PlayersList->FindById(cli->player_id);
                    break;
                }
            }
            if (console_player != nullptr) {
                g_Server->CheatCommand(console_player, CString(buf));
            } else {
                Printf("Console command ignored, there is no local player to run it as: %s", buf);
            }
#endif
        }
#else
        g_NetStru1_main.AnnouncePlayerName(buf, nullptr);

        LogMessage(buf);
#endif

        SetSel(0xffff0000);
    }
}
















// 4951bd (client: 499ca2)
ServerControlDialog::ServerControlDialog(CWnd* parent_window)
    : CDialog(0x6b, parent_window) {
}

// 496900 (client: 49ae70)
ServerControlDialog::~ServerControlDialog() {
}


//60bff8
AFX_DATADEF const AFX_MSGMAP ServerControlDialog::messageMap =
{ &CDialog::GetThisMessageMap, &ServerControlDialog::_messageEntries[0] };

const AFX_MSGMAP_ENTRY ServerControlDialog::_messageEntries[] =
{
    { WM_DESTROY, 0, 0, 0, AfxSig_vv, (AFX_PMSG)&ServerControlDialog::OnDestroy },
    { WM_COMMAND, CN_COMMAND, 0x3f5, 0x3f5, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnSpeedDown},
    { WM_COMMAND, CN_COMMAND, 0x3f6, 0x3f6, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnSpeedUp},
    { WM_COMMAND, CN_COMMAND, 0x3f4, 0x3f4, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnKickPlayer},
    { WM_CLOSE, 0, 0, 0, AfxSig_vv, (AFX_PMSG)&ServerControlDialog::OnClose },
    { WM_COMMAND, CN_COMMAND, 0x3ff, 0x3ff, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnDisconnectHat},
    { WM_COMMAND, CN_COMMAND, 0x3f7, 0x3f7, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnShutdownNow},
    { WM_COMMAND, CN_COMMAND, 0x3fb, 0x3fb, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnStartShutdownTimer},
    { WM_COMMAND, CN_COMMAND, 0x3fe, 0x3fe, AfxSigCmd_v, (AFX_PMSG)&ServerControlDialog::OnCancelShutdownTimer},
    {0, 0, 0, 0, AfxSig_end, (AFX_PMSG)0 }
};

// 4952fa (client: 499cc9)
void ServerControlDialog::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x3f9, this->shutdown_delay_edit);
    DDX_Control(pDX, 0x400, this->shutdown_countdown_label);
    DDX_Control(pDX, 0x3f6, this->speed_up_btn);
    DDX_Control(pDX, 0x3f5, this->speed_down_btn);
    DDX_Control(pDX, 0x3f4, this->kick_player_btn);
    DDX_Control(pDX, 0x3f7, this->shutdown_now_btn);
    DDX_Control(pDX, 0x3ff, this->disconnect_hat_btn);
    DDX_Control(pDX, 0x3fb, this->start_shutdown_btn);
    DDX_Control(pDX, 0x3fe, this->cancel_shutdown_btn);
    DDX_Text(pDX, 0x400, this->shutdown_countdown_text);
    DDX_Text(pDX, 0x3f9, this->shutdown_delay_text);
    DDV_MaxChars(pDX, this->shutdown_delay_text, 2);
}

// 495429 (client: 499ce2)
const AFX_MSGMAP* ServerControlDialog::GetMessageMap() const {
    return &ServerControlDialog::messageMap;
}

// 495439 (client: 499cf2) - ON_WM_DESTROY
void ServerControlDialog::OnDestroy() {
    CWnd::OnDestroy();
}

// 49544c (client: 499d05) - ON_COMMAND 0x3f5
void ServerControlDialog::OnSpeedDown() {
    MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();
    if (main_wnd->SetSpeed(main_wnd->game_speed - 1)) {
        g_ServerConfig.game_speed = main_wnd->game_speed;
        g_NetStru1_main.SendGameInfo(g_ServerConfig.game_speed, nullptr);
    }
}

// 49549b (client: 499d2f) - ON_COMMAND 0x3f6
void ServerControlDialog::OnSpeedUp() {
    MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();
    if (main_wnd->SetSpeed(main_wnd->game_speed + 1)) {
        g_ServerConfig.game_speed = main_wnd->game_speed;
        g_NetStru1_main.SendGameInfo(g_ServerConfig.game_speed, nullptr);
    }
}

// 4956d5 (client: 499ec7) - ON_WM_CLOSE
void ServerControlDialog::OnClose() {
    MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();
    main_wnd->server_ctrl_shown = 0;
    this->UpdateData(1);

    int32_t minutes = atoi(this->shutdown_delay_text);
    if (minutes > 0 && minutes < 100) {
        g_ServerConfig.shutdown_delay = minutes;
    }

    this->Default();
    this->DestroyWindow();
}

// 495774 (client: none) - ON_COMMAND 0x3ff
void ServerControlDialog::OnDisconnectHat() {
    if (g_Server != nullptr && !g_HatLLDriver.IsListen()) {
        g_Server->hat_disconnect_tick = 1;
    }
    this->UpdateControlStates();
}

// 4957ad (client: none) - ON_COMMAND 0x3f7
void ServerControlDialog::OnShutdownNow() {
    MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();
    g_Server->KickAllPlayers();
    main_wnd->shutdown_pending = 1;
    this->UpdateControlStates();
}

// 4957e2 (client: none) - ON_COMMAND 0x3fb
void ServerControlDialog::OnStartShutdownTimer() {
    this->UpdateData(1);

    int32_t minutes = atoi(this->shutdown_delay_text);
    if (minutes > 0 && minutes < 100) {
        g_ServerConfig.shutdown_delay = minutes;
        g_ShutdownIn = minutes * 60000;
    }
    this->UpdateControlStates();
}

// 49583e (client: none) - ON_COMMAND 0x3fe
void ServerControlDialog::OnCancelShutdownTimer() {
    g_ShutdownIn = 0x7fffffff;
    this->UpdateControlStates();
}

// 49585b (client: none) - update control states.
void ServerControlDialog::UpdateControlStates() {
    MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();

    if (g_Server == nullptr) {
        this->shutdown_now_btn.EnableWindow(0);
        this->start_shutdown_btn.EnableWindow(0);
        this->shutdown_delay_edit.EnableWindow(0);
        this->cancel_shutdown_btn.EnableWindow(0);
        this->speed_down_btn.EnableWindow(0);
        this->speed_up_btn.EnableWindow(0);
        this->kick_player_btn.EnableWindow(0);
        this->disconnect_hat_btn.EnableWindow(0);
        return;
    }

    int32_t enable = 0;
    if (!g_HatLLDriver.IsListen() && g_Server->hat_disconnect_tick != 1) {
        enable = 1;
    }
    this->disconnect_hat_btn.EnableWindow(enable);

    this->kick_player_btn.EnableWindow(main_wnd->players_list_box.GetCurSel() != -1);
    this->speed_down_btn.EnableWindow(g_Server->has_world_state);
    this->speed_up_btn.EnableWindow(g_Server->has_world_state);
    this->shutdown_now_btn.EnableWindow(main_wnd->shutdown_pending == 0);
    this->shutdown_delay_edit.EnableWindow(g_ShutdownIn == 0x7FFFFFFF);
    this->cancel_shutdown_btn.EnableWindow(g_ShutdownIn < 0x7FFFFFFF);

    this->UpdateData(1);

    int32_t minutes = atoi(this->shutdown_delay_text);
    this->start_shutdown_btn.EnableWindow(g_ShutdownIn == 0x7FFFFFFF && minutes > 0 && minutes < 100);

    if (g_ShutdownIn == 0x7FFFFFFF) {
        this->shutdown_countdown_text = "";
    } else {
        this->shutdown_countdown_text.Format("T-%d:%02d", g_ShutdownIn / 60000, (g_ShutdownIn / 1000) % 60);
    }

    this->UpdateData(0);
}

// 4954ea (client: 499d59)
void ServerControlDialog::OnKickPlayer() {
    if (g_Server == nullptr) {
        return;
    }

    MainWindow* main_window = (MainWindow*)AfxGetMainWnd();
    CString unused;

    int target_index = main_window->players_list_box.GetCurSel();
    int index = 0;

    Player* selected = nullptr;

    Listerator<Player> it;
    Player* player = it.Begin(g_PlayersList->list);
    while (player != nullptr) {
        if (player->is_ai == 0) {
            if (index == target_index) {
                selected = player;
                break;
            }
            ++index;
        }

        player = it.GetNext();
    }

    player = selected;
    if (player == nullptr) {
        return;
    }

    LogMessage("Player " + player->name + " kicked from server");

#ifndef A2SERVER_PATCH
    NetClientPeer* node = g_NetStru1_main.GetClientByPlayerID(player->player_id);
    if (node == nullptr) {
        return;
    }

    g_NetStru1_main.DisconnectClient(node);
    g_NetStru1_main.ProcessConnections();
    g_NetStru1_main.AnnouncePlayer(player);

    player->drop_deadline_tick16 = g_Server->tick16 - 1;

    g_PlayersList->ProcessPlayerTimeouts();
#else
    KickPlayer(player);
#endif
}



// 483d54 (client: 4879f0)
const AFX_MSGMAP* MainWindow::GetMessageMap() const {
    return &MainWindow::messageMap;
}

AFX_DATADEF const AFX_MSGMAP MainWindow::messageMap =
{ &CFrameWnd::GetThisMessageMap, &MainWindow::_messageEntries[0] };

const AFX_MSGMAP_ENTRY MainWindow::_messageEntries[] =
{
    {WM_DESTROY, 0, 0, 0, AfxSig_vv, (AFX_PMSG)&MainWindow::OnDestroy},
    {WM_CREATE, 0, 0, 0, AfxSig_is, (AFX_PMSG)&MainWindow::OnCreate},
    {WM_PAINT, 0, 0, 0, AfxSig_vv, (AFX_PMSG)&MainWindow::OnPaint},
    {WM_SETCURSOR, 0, 0, 0, AfxSig_bWww, (AFX_PMSG)&MainWindow::OnSetCursor},
    {WM_SETFOCUS, 0, 0, 0, AfxSig_vW, (AFX_PMSG)&MainWindow::OnSetFocus},
    {WM_KEYDOWN, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnKeyDown},
    {WM_KEYDOWN, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnKeyDown},
    {WM_SYSKEYDOWN, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnSysKeyDown},
    {WM_KEYUP, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnKeyUp},
    {WM_SYSKEYUP, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnSysKeyUp},
    {WM_CHAR, 0, 0, 0, AfxSig_vwww, (AFX_PMSG)&MainWindow::OnChar},
    {WM_KILLFOCUS, 0, 0, 0, AfxSig_vW, (AFX_PMSG)&MainWindow::OnKillFocus},
    {WM_CLOSE, 0, 0, 0, AfxSig_vv, (AFX_PMSG)&MainWindow::OnClose},
    {WM_SIZE, 0, 0, 0, AfxSig_vwii, (AFX_PMSG)&MainWindow::OnSize},
    {WM_COMMAND, CN_COMMAND, 0x9c4e, 0x9c4e, AfxSigCmd_v, (AFX_PMSG)&MainWindow::BeginShutdown},
    {WM_COMMAND, CN_COMMAND, 0x9c4f, 0x9c4f, AfxSigCmd_v, (AFX_PMSG)&MainWindow::ShowServerControlDialog},
#ifndef A2CLIENT
    {WM_COMMAND, CN_COMMAND, 0x9c50, 0x9c50, AfxSigCmd_v, (AFX_PMSG)&MainWindow::MarkHatSessionEnded},
    {WM_SIZING, 0, 0, 0, AfxSig_vwSIZING, (AFX_PMSG)&MainWindow::OnSizing},
    {WM_NCMOUSEMOVE, 0, 0, 0, AfxSig_vwp, (AFX_PMSG)&MainWindow::OnNcMouseMove},
    {WM_NCLBUTTONDOWN, 0, 0, 0, AfxSig_vwp, (AFX_PMSG)&MainWindow::OnNcLButtonDown},
#endif

    {0, 0, 0, 0, AfxSig_end, (AFX_PMSG)0}
};

// 486a2f (client: 48a72c)
void MainWindow::OnSysKeyDown(UINT key, UINT repeat, UINT flags) {
    if (this->input_locked == 0) {
        if (key == VK_F10) {
            this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
            this->Default();
            g_mousept.ForceDisableHint();
            return;
        }

        if (key == VK_MENU) {
            g_kbMenuState = 1;
        }

        if ((flags & 0x2000) != 0) {
            if (key >= '1' && key <= '9') {
                g_kbMenuState = 1;
                this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
            } else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) {
                g_kbMenuState = 1;
                this->vis_root->MsgProc(WM_KEYDOWN, key - (VK_NUMPAD0 - '0'), 0);
            } else if (key == 'S') {
                SaveScreenshot();
            } else if (key > 'A' && key < 'Z' && (this->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                this->vis_map_context->SendHotkeyBroadcast(key - 'A');
            }
        }
    }

    this->Default();
    g_mousept.ForceDisableHint();
}

// 483ea8 (client: 487b44)
void MainWindow::OnDestroy() {
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        ClipCursor(nullptr);
    }
#endif
    if (g_IsServer != 0 && this->server_ctrl_dlg != nullptr) {
        this->server_ctrl_dlg->DestroyWindow();
        delete this->server_ctrl_dlg;
        this->server_ctrl_dlg = nullptr;
    }

    CFile file;
    if (file.Open("famehall.dat", CFile::modeCreate | CFile::modeWrite, nullptr) != 0) {
        this->m_FameHall.SaveEntries(&file);
        file.Close();
    }

    if ((this->dialogsMask & DIALOG_MASK_INGAME) != 0) {
        this->vis_map_context->ResetWorldState(1);
        this->UnloadMapAssets();
        this->DestroyServer();
    }

    UnloadUnitGfxFiles();
    UnloadAllSfx();
    SaveSettings();
    this->DestroyServer();
    this->ClearVisualTree();

    if (this->music_player != nullptr) {
        delete this->music_player;
    }

    AfxPostQuitMessage(0); // Force post WM_QUIT

    CFrameWnd::OnDestroy();
}

// 494c91 (client: 4997ec)
void MainWindow::PlayDefaultMusic() {
    if (g_SoundSettings.music_allowed != 0) {
        CStringArray* plist = new CStringArray();
        plist->Add("music\\B00.wav");
        plist->Add("music\\B01.wav");
        plist->Add("music\\B02.wav");
        plist->Add("music\\B03.wav");
        plist->Add("music\\B04.wav");
        plist->Add("music\\B05.wav");
        plist->Add("music\\B06.wav");
        plist->Add("music\\B07.wav");
        plist->Add("music\\B08.wav");
        plist->Add("music\\B09.wav");
        plist->Add("music\\B10.wav");
        plist->Add("music\\B11.wav");
        plist->Add("music\\B12.wav");
        plist->Add("music\\B13.wav");
        plist->Add("music\\B14.wav");
        plist->Add("music\\B15.wav");
        plist->Add("music\\B16.wav");
        this->music_player->SetPlayList(*plist);
        delete plist;

        if (this->vis_map_context->my_unit != nullptr) {
            UpdatePositionalMusic(this->vis_map_context->my_unit->x_pos, this->vis_map_context->my_unit->y_pos);
        }

        if (g_CurrentMusicTrack >= 0) {
            this->music_player->StartPlayTrack(g_CurrentMusicTrack);
        }

        this->music_player->Play();
    }
}

// 490f6c (client: 49547a)
int32_t MainWindow::WaitHatConnection() {
    uint32_t start_time = timeGetTime();
    g_GameStatusCode = SESSION_ERROR_NONE;

#ifdef A2CLIENT
    g_NetStru1_local.SendHatConnectServer( *(HatCharId*)&m_GameSession.sessionKeyPart1,
        m_GameSession.body, m_GameSession.reaction, m_GameSession.mind, m_GameSession.spirit,
        m_GameSession.main_sphere, m_GameSession.face | m_GameSession.type,
        m_GameSession.color, m_GameSession.character_name ,net_session.connect_address);
#endif 

    while (true) {
        MSG msg;
        if (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                return 0;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_NetStru1_local.GetClientsPktNum() != 0) {
            break;
        }

        if (g_CmdTimeout < timeGetTime() - start_time) {
            VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(0x12), nullptr, 0);
            this->ModalScreen(mbox);
#ifndef A2CLIENT
            this->PostMessage(WM_CLOSE, 0, 0);
#endif
            return 0;
        }

        g_mousept.Update();
    }

#ifdef A2CLIENT
    if (this->vis_map_context->ProcessPackets(SERVER_TICK) == 0) {
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, g_GameStatusCode == 0 ? txt_patch.GetLine(0x11) : txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0);
        this->ModalScreen(mbox);
        return 0;
    }

    bool has_id = false;
    HatCharId key_id;
    key_id.id1 = m_GameSession.sessionKeyPart1;
    key_id.id2 = m_GameSession.sessionKeyPart2;

    for (int i = 0; i < m_GameSession.characterRosterHatId.GetSize(); i++) {
        if (m_GameSession.characterRosterHatId[i].id == key_id.id) {
            has_id = true;
            break;
        }
    }

    if (!has_id) {
        m_GameSession.characterRosterHatId.Add(key_id);
        m_GameSession.hat_char_ids.Add(key_id);
    }

    if (g_GameStatusCode != 0) {
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0);
        this->ModalScreen(mbox);
        return 0;
    }
#else
    if (this->vis_map_context->ProcessPackets(SERVER_TICK) == 0) {
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(0x11), nullptr, 0);
        this->ModalScreen(mbox);
        this->PostMessage(WM_CLOSE, 0, 0);
        return 0;
    }
#endif
    return 1;
}

// 494a9e (client: 4995f9)
void MainWindow::ClearDiplomacyEntries() {
    for (int32_t i = 0; i < this->diplomacy_entries->GetSize(); i++) {
        DiplomacyEntry* entry = (*this->diplomacy_entries)[i];
        if (entry != nullptr) {
            delete entry;
        }
    }
    this->diplomacy_entries->RemoveAll();
#ifdef A2CLIENT_PATCH
    s_diplomacy_meta.RemoveAll();
    if (this->vis_map_context == nullptr || this->vis_map_context->my_main_unit == nullptr) {
        return;
    }
#endif

    for (int32_t i = 0; i < this->vis_map_context->map_players.GetSize(); i++) {
        MapPlayerData* mpd = this->vis_map_context->map_players[i];
        if (mpd != nullptr && (mpd->flags & 1) == 0) {
#ifdef A2CLIENT_PATCH
            if (mpd->index >= this->vis_map_context->my_main_unit->diplomacy.GetSize()) {
                this->vis_map_context->my_main_unit->diplomacy.SetAtGrow(mpd->index, 0);
            }
#endif
            uint16_t dipl_flags = this->vis_map_context->my_main_unit->diplomacy[mpd->index];
            DiplomacyEntry* entry = new DiplomacyEntry(mpd->name, (dipl_flags & DIPLO_WAR) != 0, (dipl_flags & DIPLO_ALLIANCE) != 0, (dipl_flags & DIPLO_VISION_SHARE) != 0, (dipl_flags & DIPLO_MUTE) != 0);
            this->diplomacy_entries->Add(entry);
#ifdef A2CLIENT_PATCH
            DiplomacyEntryMeta meta;
            meta.player_id = mpd->index;
            meta.baseline_flags = dipl_flags & DIPLO_OUTGOING_MASK;
            s_diplomacy_meta.Add(meta);
#endif
        }
    }
}

#ifdef A2CLIENT_PATCH
void MainWindow::SyncDiplomacyRoster() {
    if (this->vis_msgbox == nullptr) {
        this->ClearDiplomacyEntries();
        return;
    }
    if (this->vis_map_context == nullptr || this->vis_map_context->my_main_unit == nullptr) {
        return;
    }

    bool changed = false;
    int32_t expected_idx = 0;
    for (int32_t i = 0; i < this->vis_map_context->map_players.GetSize(); i++) {
        MapPlayerData* mpd = this->vis_map_context->map_players[i];
        if (mpd != nullptr && (mpd->flags & 1) == 0) {
            if (expected_idx >= s_diplomacy_meta.GetSize() ||
                expected_idx >= this->diplomacy_entries->GetSize() ||
                s_diplomacy_meta[expected_idx].player_id != mpd->index ||
                strcmp((*this->diplomacy_entries)[expected_idx]->name, mpd->name) != 0) {
                changed = true;
                break;
            }
            expected_idx++;
        }
    }
    if (!changed && expected_idx != s_diplomacy_meta.GetSize()) {
        changed = true;
    }
    if (!changed) {
        return;
    }

    VisListBoxDiplomacy* listbox = (VisListBoxDiplomacy*)this->vis_msgbox->FindChild(2);
    if (listbox != nullptr) {
        listbox->WriteRadioState();
    }

    CArray<DiplomacyEntry*> new_entries;
    CArray<DiplomacyEntryMeta> new_meta;

    for (int32_t i = 0; i < this->vis_map_context->map_players.GetSize(); i++) {
        MapPlayerData* mpd = this->vis_map_context->map_players[i];
        if (mpd == nullptr || (mpd->flags & 1) != 0) {
            continue;
        }
        if (mpd->index >= this->vis_map_context->my_main_unit->diplomacy.GetSize()) {
            this->vis_map_context->my_main_unit->diplomacy.SetAtGrow(mpd->index, 0);
        }

        int32_t found = -1;
        for (int32_t j = 0; j < s_diplomacy_meta.GetSize() && j < this->diplomacy_entries->GetSize(); j++) {
            if (s_diplomacy_meta[j].player_id == mpd->index &&
                strcmp((*this->diplomacy_entries)[j]->name, mpd->name) == 0) {
                found = j;
                break;
            }
        }

        if (found >= 0) {
            DiplomacyEntry* prev = (*this->diplomacy_entries)[found];
            new_entries.Add(new DiplomacyEntry(mpd->name, prev->enemy, prev->ally, prev->see, prev->mute));
            new_meta.Add(s_diplomacy_meta[found]);
        } else {
            uint16_t dipl_flags = this->vis_map_context->my_main_unit->diplomacy[mpd->index];
            new_entries.Add(new DiplomacyEntry(mpd->name, (dipl_flags & DIPLO_WAR) != 0, (dipl_flags & DIPLO_ALLIANCE) != 0, (dipl_flags & DIPLO_VISION_SHARE) != 0, (dipl_flags & DIPLO_MUTE) != 0));
            DiplomacyEntryMeta meta;
            meta.player_id = mpd->index;
            meta.baseline_flags = dipl_flags & DIPLO_OUTGOING_MASK;
            new_meta.Add(meta);
        }
    }

    for (int32_t i = 0; i < this->diplomacy_entries->GetSize(); i++) {
        delete (*this->diplomacy_entries)[i];
    }
    this->diplomacy_entries->Copy(new_entries);
    s_diplomacy_meta.Copy(new_meta);

    this->vis_msgbox->ReadData(&this->diplomacy_entries);
    this->vis_msgbox->Redraw();
}

void MainWindow::SyncDiplomacyValues() {
    if (this->vis_msgbox == nullptr) {
        this->ClearDiplomacyEntries();
        return;
    }
    if (this->vis_map_context == nullptr || this->vis_map_context->my_main_unit == nullptr) {
        return;
    }

    VisListBoxDiplomacy* listbox = (VisListBoxDiplomacy*)this->vis_msgbox->FindChild(2);
    if (listbox == nullptr) {
        return;
    }

    int32_t count = listbox->enemy_radios->GetSize();
    if (s_diplomacy_meta.GetSize() < count) {
        count = s_diplomacy_meta.GetSize();
    }
    if (this->diplomacy_entries->GetSize() < count) {
        count = this->diplomacy_entries->GetSize();
    }

    for (int32_t j = 0; j < count; j++) {
        uint32_t pid = s_diplomacy_meta[j].player_id;
        if (pid >= this->vis_map_context->my_main_unit->diplomacy.GetSize()) {
            continue;
        }

        uint8_t new_srv = this->vis_map_context->my_main_unit->diplomacy[pid] & DIPLO_OUTGOING_MASK;
        uint8_t base = s_diplomacy_meta[j].baseline_flags;
        if (new_srv == base) {
            continue;
        }

        DiplomacyEntry* entry = (*this->diplomacy_entries)[j];
        listbox->enemy_radios->ElementAt(j)->WriteData(&entry->enemy);
        listbox->ally_radios->ElementAt(j)->WriteData(&entry->ally);
        listbox->see_radios->ElementAt(j)->WriteData(&entry->see);
        listbox->mute_radios->ElementAt(j)->WriteData(&entry->mute);
        uint8_t cur_ui = PackDiplomacyEntryFlags(entry);

        constexpr uint8_t stance_mask = DIPLO_WAR | DIPLO_ALLIANCE;
        if ((new_srv & stance_mask) != (base & stance_mask) && (cur_ui & stance_mask) == (base & stance_mask)) {
            entry->enemy = (new_srv & DIPLO_WAR) != 0;
            entry->ally = (new_srv & DIPLO_ALLIANCE) != 0;
            listbox->enemy_radios->ElementAt(j)->ReadData(&entry->enemy);
            listbox->ally_radios->ElementAt(j)->ReadData(&entry->ally);
            listbox->enemy_radios->ElementAt(j)->Redraw();
            listbox->ally_radios->ElementAt(j)->Redraw();
        }
        if ((new_srv & DIPLO_VISION_SHARE) != (base & DIPLO_VISION_SHARE) && (cur_ui & DIPLO_VISION_SHARE) == (base & DIPLO_VISION_SHARE)) {
            entry->see = (new_srv & DIPLO_VISION_SHARE) != 0;
            listbox->see_radios->ElementAt(j)->ReadData(&entry->see);
            listbox->see_radios->ElementAt(j)->Redraw();
        }
        if ((new_srv & DIPLO_MUTE) != (base & DIPLO_MUTE) && (cur_ui & DIPLO_MUTE) == (base & DIPLO_MUTE)) {
            entry->mute = (new_srv & DIPLO_MUTE) != 0;
            listbox->mute_radios->ElementAt(j)->ReadData(&entry->mute);
            listbox->mute_radios->ElementAt(j)->Redraw();
        }

        s_diplomacy_meta[j].baseline_flags = new_srv;
    }
}
#endif

// 49152f  client 495c94
// 49152f (client: 495c94)
int32_t MainWindow::WaitConnectionCharacterJoin() {
    if (this->vis_map_context->SendEnterGameAndWait() == 0) {
        VisMessageBoxWithList* mbox;
        if ((g_GameStatusCode & 0xff) < 0xB) {
            mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, TxtFile::AllLines[(g_GameStatusCode & 0xff) + 0xC0], nullptr, 0);
        } else {
            mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0);
        }
        this->ModalScreen(mbox);

#ifndef A2CLIENT
        this->PostMessage(WM_CLOSE, 0, 0);
#endif
        return 0;
    }
#ifndef A2CLIENT
    if (this->m_GameSession.phased_in == 0) {
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x1ac, 0x252, TxtFile::AllLines[0xD2], nullptr, 4);
        this->ModalScreen(mbox);
        if (mbox->GetCloseCode() != VIS_MSG_BOX_OK) {
            this->PostMessage(WM_CLOSE, 0, 0);
            return 0;
        }
    }
    this->PostMessage(MAIN_MSG_START_MISSION, 0, 0);
#endif
    return 1;
}

// 48d815 (client: 491c7e)
void MainWindow::ShowCurrentTownDialog() {
    CStringArray* plist = new CStringArray();
#ifdef A2CLIENT_PATCH
    ReadFileToString(tangar_locale::town, &g_MissionText);
#else
    ReadFileToString("main\\text\\town.txt", &g_MissionText);
#endif
    g_Cursors[0x1a]->Use();
    this->ShowRightPanelInfo();

    int loc_id = ScenarioGetCurrentLocation()->GetId();
    if (loc_id == 1) {
        plist->Add("music\\b14.wav");
        this->vis_root->AddChild(this->vis_town);
        this->vis_town->DoOpen();
    } else if (loc_id == 2) {
        plist->Add("music\\b16.wav");
        this->vis_root->AddChild(this->vis_townkaarg);
        this->vis_townkaarg->DoOpen();
    } else if (loc_id == 3) {
        plist->Add("music\\b15.wav");
        this->vis_root->AddChild(this->vis_towndruid);
        this->vis_towndruid->DoOpen();
    }

    this->vis_root->Redraw();
    this->app_initialized = 0;

    if (g_SoundSettings.music_allowed != 0) {
        if (this->music_player->GetPlaylist().GetSize() == 0 || this->music_player->GetPlaylist()[0] != (*plist)[0]) {
            this->music_player->SetPlayList(*plist);
        }
        this->music_player->Play();
    }

    delete plist;
    g_Cursors[0]->Use();
}

// 491142 (client: 4958ac)
int32_t MainWindow::ConnectToServerAddress() {
#ifdef A2CLIENT
    this->serverBootstrapEnabled = 0;
#endif
    LockBackSurface();
    FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, txt_patch.GetLine(0x7e), CGameFont::ALIGN_CENTER, clrsh_ShockingBlack, 1);
    UnlockBackSurface();
    FlushScreen();

    g_CLlDriver.Close();
    this->sessionMode = SESSION_SINGLEPLAYER;

    CLlAddress addr;
    strcpy(addr.address, "0.0.0.0");
    netlog::logf("EVT", "connecting to game server addr='%s' char='%s'",
                 (const char*)this->net_session.connect_address,
                 (const char*)this->m_GameSession.character_name);
    int32_t result = g_CLlDriver.PrepareForConnect(this->net_session.connect_address, &addr);
    if (result != 0) {
        result = g_CLlDriver.Connect(this->m_GameSession.character_name, nullptr);
    }
    netlog::logf("EVT", "game server connect result=%d", result);

    if (result == 0) {
        g_CLlDriver.Close();
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(3), nullptr, 0);
        this->ModalScreen(mbox);
#ifndef A2CLIENT
        this->PostMessage(WM_CLOSE, 0, 0);
#endif
        return 0;
    }

    g_NetStru1_local.ProcessConnections();
#ifdef A2CLIENT
    g_NetStru1_local.SendServerConnectHatTicket(this->m_GameSession.hat_ticket, 0);
#endif
    uint32_t start_time = timeGetTime();
    g_GameStatusCode = SESSION_ERROR_NONE;

    while (true) {
        MSG msg;
        if (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                return 0;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_NetStru1_local.GetClientsPktNum() != 0) {
#ifdef A2CLIENT
            if (this->vis_map_context->ProcessPackets(JOIN_DONE) == 0) {
#else
            if (this->vis_map_context->ProcessPackets(SERVER_TICK) == 0) {
#endif
                VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0);
                this->ModalScreen(mbox);
#ifndef A2CLIENT
                this->PostMessage(WM_CLOSE, 0, 0);
#endif
                return 0;
            }
            return 1;
        }

        if (g_CmdTimeout < timeGetTime() - start_time) {
            break;
        }
        g_mousept.Update();
    }

    VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(0), nullptr, 0);
    this->ModalScreen(mbox);
#ifndef A2CLIENT
    this->PostMessage(WM_CLOSE, 0, 0);
#endif
    return 0;
}

// 4863f6 client 48a097
// 4863f6 (client: 48a097)
void MainWindow::OnKeyDown(UINT key, UINT repeat, UINT flags) {
    if (this->input_locked == 0) {
#ifdef A2CLIENT_PATCH
        // Tangar INFO_fps stopwatch: a Right Shift keydown (VK_SHIFT while the right
        // shift is physically held) freezes the running stopwatch, or toggles it off/on
        // (restarting the timer). The key still falls through to the retail switch.
        if (tangar_cfg::r_stopwatch && key == VK_SHIFT && (GetAsyncKeyState(VK_RSHIFT) & 0x8000)) {
            if (tangar_cfg::show_stopwatch && tangar_cfg::show_stopwatch_frozen == 0) {
                tangar_cfg::show_stopwatch_frozen = (uint32_t)difftime(time(NULL), (time_t)tangar_cfg::stopwatch_start);
            } else {
                tangar_cfg::show_stopwatch = !tangar_cfg::show_stopwatch;
                tangar_cfg::show_stopwatch_frozen = 0;
                tangar_cfg::stopwatch_start = (int64_t)time(NULL);
            }
        }
#endif
#ifdef A2CLIENT_PATCH
        // Tangar top_level_key (48a0de): custom hotkeys and non-top-level
        // aliases go to the standard in-game handler; top-level aliases
        // (help/diplomacy) dispatch straight into the F1/F3 case bodies.
        {
            int32_t dispatch = tangar_hotkeys::TopLevelKeyDispatch((int32_t)key);
            if (dispatch == -1) {
                this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
                return;
            }
            if (dispatch == VK_F1) {
                this->PostMessage(MAIN_MSG_SHOW_HELP, 0, 0);
                return;
            }
            if (dispatch == VK_F3) {
                if (this->sessionMode == SESSION_LOCAL_BATTLE) {
                    if (this->dialogsMask == DIALOG_MASK_INGAME || this->dialogsMask == 0) {
                        this->PostMessage(MAIN_MSG_SHOW_LOAD_GAME, 0, 0);
                    }
                } else if (this->dialogsMask == DIALOG_MASK_INGAME
#ifdef A2CLIENT
                    && (net_session.internet_game == 0 || hat_settings.ishat == 0 || hat_settings.deathmatch == 0 || hat_settings.deathmatch == 3)
#endif
                          ) {
                    this->PostMessage(MAIN_MSG_SHOW_DIPLOMACY, 0, 0);
                }
                return;
            }
        }
#endif
        switch (key) {
        case VK_BACK:
        case VK_TAB:
        case VK_RETURN:
        case VK_SPACE:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_END:
        case VK_HOME:
        case VK_LEFT:
        case VK_UP:
        case VK_RIGHT:
        case VK_DOWN:
        case VK_INSERT:
        case VK_DELETE:
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
        case VK_F4:
        case VK_F5:
        case VK_F6:
        case VK_F7:
        case VK_F8:
        case VK_F9:
        case VK_F11:
        case VK_F12:
        case VK_OEM_3:
            this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
            break;

        case VK_SHIFT:
            g_kbShiftState = 1;
            break;

        case VK_CONTROL:
            g_kbControlState = 1;
            break;

        case VK_PAUSE:
            if (this->sessionMode == SESSION_LOCAL_BATTLE && this->dialogsMask == DIALOG_MASK_INGAME) {
                VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x20, 0x30, 0x260, 0x1b0, TxtFile::AllLines[0x77], nullptr, 0);
                this->PopUpScreen(mbox);
            }
            break;

        case VK_ESCAPE:
#ifdef A2CLIENT_PATCH
            // CHAT_fixEscape (client 48A0F7): close active chat console instead of opening menu.
            if (this->console_active != 0 && this->vis_1200 != nullptr) {
                this->vis_1200->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
                break;
            }
#endif
            if (this->dialogsMask == DIALOG_MASK_INGAME) {
                this->PostMessage(MAIN_MSG_SHOW_INGAME_MENU, 0, 0);
                if (this->sessionMode != SESSION_LOCAL_BATTLE) {
                    this->m_GameSession.AutosaveCharacter();
                }
            } else if (this->dialogsMask == 0) {
                if (!this->net_session.key_capture_str.IsEmpty()) {
                    this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
                } else if (this->sessionMode == SESSION_LOCAL_BATTLE) {
                    this->PostMessage(MAIN_MSG_SHOW_TOWN_MENU, 0, 0);
                }
            } else {
                this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
            }
            break;

        case VK_NUMPAD0:
        case VK_NUMPAD1:
        case VK_NUMPAD2:
        case VK_NUMPAD3:
        case VK_NUMPAD4:
        case VK_NUMPAD5:
        case VK_NUMPAD6:
        case VK_NUMPAD7:
        case VK_NUMPAD8:
        case VK_NUMPAD9:
            this->vis_root->MsgProc(WM_KEYDOWN, key - (VK_NUMPAD0 - '0'), 0);
            break;

        case VK_ADD:
            if (g_kbControlState == 0) {
                if (this->sessionMode != SESSION_SINGLEPLAYER && this->dialogsMask == DIALOG_MASK_INGAME) {
                    if (this->SetSpeed(this->game_speed + 1) == 0) {
                        this->vis_map_context->msglog.AddWithCheck(TxtFile::AllLines[this->game_speed + 0x6c], clr_log_sblack, 5000);
                    } else {
                        g_NetStru1_main.AnnouncePlayerName(TxtFile::AllLines[this->game_speed + 0x6c], nullptr);
                    }
                }
            } else {
                this->unlimited_speed = 1;
            }
            break;

        case VK_SUBTRACT:
            if (g_kbControlState == 0) {
                if (this->sessionMode != SESSION_SINGLEPLAYER && this->dialogsMask == DIALOG_MASK_INGAME) {
                    if (this->SetSpeed(this->game_speed - 1) == 0) {
                        this->vis_map_context->msglog.AddWithCheck(TxtFile::AllLines[this->game_speed + 0x6c], clr_log_sblack, 5000);
                    } else {
                        g_NetStru1_main.AnnouncePlayerName(TxtFile::AllLines[this->game_speed + 0x6c], nullptr);
                    }
                }
            } else {
                this->unlimited_speed = 0;
                this->tick_anchor_time = timeGetTime();
                this->game_tic_counter = 0;
                this->gap_0x43c = 0;
            }
            break;

        case VK_F1:
            this->PostMessage(MAIN_MSG_SHOW_HELP, 0, 0);
            break;

        case VK_F2:
            if ((this->dialogsMask == DIALOG_MASK_INGAME || this->dialogsMask == 0) && this->sessionMode == SESSION_LOCAL_BATTLE) {
                this->PostMessage(MAIN_MSG_SHOW_SAVE_GAME, 0, 0);
            }

#ifdef A2CLIENT
            if (this->dialogsMask == DIALOG_MASK_INGAME && net_session.internet_game != 0 && hat_settings.ishat != 0 && hat_settings.deathmatch == 3){
                this->PostMessage(MAIN_MSG_SHOW_QUEST_OBJECTIVES, 0, 0);
            }
#endif
            break;

        case VK_F3:
            if (g_kbShiftState == 0 || g_kbControlState == 0) {
                if (this->sessionMode == SESSION_LOCAL_BATTLE) {
                    if (this->dialogsMask == DIALOG_MASK_INGAME || this->dialogsMask == 0) {
                        this->PostMessage(MAIN_MSG_SHOW_LOAD_GAME, 0, 0);
                    }
                } else if (this->dialogsMask == DIALOG_MASK_INGAME
#ifdef A2CLIENT
                    && (net_session.internet_game == 0 || hat_settings.ishat == 0 || hat_settings.deathmatch == 0 || hat_settings.deathmatch == 3)
#endif
                           ) {
                    this->PostMessage(MAIN_MSG_SHOW_DIPLOMACY, 0, 0);
                }
            }
            break;

        default:
            if (key >= 'A' && key <= 'Z') {
                this->vis_root->MsgProc(WM_KEYDOWN, key, 0);
            }
            break;
        }
    }

    this->Default();
    g_mousept.ForceDisableHint();
}

// 495010 (client: none)
void MainWindow::BeginShutdown() {
#ifndef A2CLIENT
    g_Server->KickAllPlayers();
    this->shutdown_pending = 1;
#else
    PostMessage(WM_CLOSE, 0, 0);
#endif
}

// 4863c6 (client: 48a067)
void MainWindow::OnSetFocus(CWnd* pOldWnd) {
    this->has_focus = 1;
    g_kbMenuState = 0;
    CFrameWnd::OnSetFocus(pOldWnd);
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        this->ApplyCursorClip();
    }
#endif
}

// 48cc87 (client: 490e11)
void MainWindow::ApplyCursorClip() {
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        if (!ShouldClipCursorToClient(this)) {
            return;
        }
        GetClientScreenRect(this, &this->clip_cursor_rect);
    }
#endif
    ClipCursor(&this->clip_cursor_rect);
}

// 48b01d (client: 48effb)
void MainWindow::OnKillFocus(CWnd* pNewWnd) {
    this->Default();
    this->has_focus = 0;
    g_kbMenuState = 0;
    g_kbControlState = 0;
    g_kbShiftState = 0;
#ifdef A2CLIENT_PATCH
    g_LButtonDown = 0;
    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
    }
    if (IsWindowedClientMode()) {
        s_nonclient_activate = false;
        s_in_size_move = false;
        ClipCursor(nullptr);
    }
#endif
}

// 4949f9 (client: 499554)
void MainWindow::OnClose() {
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        ClipCursor(nullptr);
    }
#endif
    this->ProcessPlayersTick();
    this->dialogsMask = DIALOG_MASK_NONE;
    g_Cursors[0]->Use();
    FreeDistortMap();
    CFrameWnd::OnClose();
}

// 495743 (client: none)
void MainWindow::MarkHatSessionEnded() {
    if (g_Server != nullptr) {
        if (g_HatLLDriver.IsListen() == 0) {
            g_Server->hat_disconnect_tick = 1;
        }
    }
}

// 494e8e (client: 4999e9)
void MainWindow::OnSize(UINT nType, int cx, int cy) {
    CFrameWnd::OnSize(nType, cx, cy);
    if (g_IsServer != 0) {
        this->SetControlPositions();
    }
}

// 486391 (client: 48a02a)
BOOL MainWindow::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message) {
    if (g_IsServer == 0) {
#ifdef A2CLIENT_PATCH
        if (tangar_cfg::IsWindowed() && nHitTest != HTCLIENT) {
            return CFrameWnd::OnSetCursor(pWnd, nHitTest, message);
        }
#endif
        SetCursor((HCURSOR)nullptr);
    } else {
#ifdef A2CLIENT
        SetCursor(LoadCursor(0, IDC_ARROW));
#else
        SetCursor(this->cursor_arrow);
#endif
    }
    return 1;
}

// 486c25 (client: 48a922)
void MainWindow::OnSysKeyUp(UINT key, UINT repeat, UINT flags) {
    if (this->input_locked == 0 && key == VK_MENU) {
        g_kbMenuState = 0;
    }
    this->Default();
    g_mousept.ForceDisableHint();
}

// 48a35f (client: 48e5ec)
void MainWindow::OnChar(UINT ch, UINT repeat, UINT flags) {
    this->vis_root->MsgProc(WM_CHAR, ch, 0);
    this->Default();
}

// 4919c7 (client: 496227)
void MainWindow::OpenConsoleInput() {
    this->vis_map_context->full_redraw_requested = 1;
    this->vis_map_context->AddChild(this->vis_1200);
    this->vis_1200->RepositionAboveDialogs();
    this->vis_1200->DoOpen();
    this->vis_root->Redraw();
    this->console_active = 1;
}

// 478130 (client: 47be70)
void MainWindow::UnloadTerrainTiles() {
    LoadTerrainTiles(0);
    if (g_TerDirtBmp != nullptr) {
        delete g_TerDirtBmp;
        g_TerDirtBmp = nullptr;
    }
}

// 486bb0 (client: 48a8ad)
void MainWindow::OnKeyUp(UINT key, UINT repeat, UINT flags) {
    if (this->input_locked == 0) {
        if (key == VK_SHIFT) {
            g_kbShiftState = 0;
        } else if (key == VK_CONTROL) {
            g_kbControlState = 0;
        } else if (key == VK_MENU) {
            g_kbMenuState = 0;
        }
    }
    this->Default();
    g_mousept.ForceDisableHint();
}

// client: 490ce4 — no CHlDriver/hat-connector teardown after Close()
// 48cb3c (client: 490ce4)
void MainWindow::DestroyServer() {
    if (g_Server != nullptr) {
        delete g_Server;
        g_Server = nullptr;
    }

    g_CLlDriver.Close();
#ifndef A2CLIENT
    g_NetStru1_main.ProcessConnections();
    g_HatLLDriver.Close();
    CHlDriver::HatConnector.ProcessConnections();
#endif

    this->tick_anchor_time = 0x7fffffff;
    this->last_tic_time = 0x7fffffff;
}

// 48d125 (client: 4912a9)
void MainWindow::ShowFameHallDocDlg() {
    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
        this->ApplyCursorClip();
    }

    g_Cursors[0x1a]->Use();
    this->vis_root->AddChild(this->vis_famedocument);
    this->vis_famedocument->DoOpen();
    this->vis_root->Redraw();
    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_FAME_HALL_DOC;
    g_Cursors[0]->Use();
}

// 494a31 (client: 49958c)
void MainWindow::ModalScreen(VisScreen* scr) {
    this->PopUpScreen(scr);

    MSG msg;
    for (;;) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
        int32_t gm = GetMessageA(&msg, nullptr, 0, 0);
        if (gm <= 0) {
            if (gm == 0) {
                PostQuitMessage(msg.wParam);
            }
            return;
        }
#else
        if (GetMessageA(&msg, nullptr, 0, 0) == 0) {
            return;
        }
#endif
        if (msg.message == MAIN_MSG_CHILD_CLOSED) {
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        g_mousept.Update();
    }

    this->PostMessage(MAIN_MSG_CHILD_CLOSED, (WPARAM)scr, 0);
}

// 48cbe2 (client: 490d6c)
void MainWindow::UpdateMapRect() {
    CRect rect(*this->vis_map_context->GetRect());

    if (this->vis_map_context->IsBookOpen() != 0) {
        rect.BottomRight().y = this->vis_spellbook->GetRect().TopLeft().y;
    } else if (this->vis_map_context->IsBagOpen() != 0) {
        rect.BottomRight().y = this->vis_invtype1->GetRect().TopLeft().y;
    }

#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        if (this->has_focus == 0) {
            return;
        }
        rect = LogicalToPhysicalRect(rect);
        RECT wnd_rc;
        if (GetClientScreenRect(this, &wnd_rc)) {
            rect.OffsetRect(wnd_rc.left, wnd_rc.top);
        }
    }
#endif
    ClipCursor(rect);
}

#ifndef A2CLIENT
// 495b9c (client: none)
void MainWindow::OnNcMouseMove(UINT nHitTest, CPoint point) {
    switch (nHitTest) {
    case 4:
    case 0xd:
    case 0x11:
        SetCursor(this->cursor_sizenwse);
        break;
    default:
        SetCursor(this->cursor_arrow);
        break;
    case 10:
    case 0xb:
        SetCursor(this->cursor_sizewe);
        break;
    case 0xc:
    case 0xf:
        SetCursor(this->cursor_sizens);
        break;
    case 0xe:
    case 0x10:
        SetCursor(this->cursor_sizenesw);
        break;
    }

    this->Default();
}
#endif

// 48cca1 (client: 490e2b)
void MainWindow::SetItemCursor(TokenEntry* entry, int32_t idx, const char* str, int32_t tab) {
    this->item_cursor = new CCursor(str, 0x28, 0x28, 1000000000);
    this->drag_src_slot = idx;
    this->drag_src_tab = tab;
    this->drag_entry = entry;
}

// 484a1a (client: 4886b4)
void MainWindow::OnPaint() {
    if (g_ddraw != nullptr) {
        CRect rect;
        CPaintDC dc(this);
        rect = dc.m_ps.rcPaint;
#ifdef A2CLIENT_PATCH
        if (g_IsServer == 0) {
            rect = PhysicalToLogicalRect(rect);
        }
#endif
        FlushRect(rect.left, rect.top, rect.right, rect.bottom);
    } else if (g_IsServer != 0) {
        this->Default();
    }
}

#ifndef A2CLIENT
// 495ab2 (client: none)
void MainWindow::OnSizing(UINT nSide, LPRECT rect) {
    switch (nSide) {
    case 1:
    case 2:
        SetCursor(this->cursor_sizewe);
        break;
    case 3:
    case 6:
        SetCursor(this->cursor_sizens);
        break;
    case 4:
    case 8:
        SetCursor(this->cursor_sizenwse);
        break;
    case 5:
    case 7:
        SetCursor(this->cursor_sizenesw);
        break;
    }

    if (rect->right - rect->left < 0x110) {
        rect->right = rect->left + 0x110;
    }
    if (rect->bottom - rect->top < 0x1ae) {
        rect->bottom = rect->top + 0x1ae;
    }
}
#endif

// 4950c0 (client: 499be9)
void MainWindow::ShowServerControlDialog() {
    if (this->server_ctrl_dlg == nullptr) {
        this->server_ctrl_dlg = new ServerControlDialog(nullptr);
    }

    if (this->server_ctrl_shown == 0) {
        this->server_ctrl_dlg->Create(MAKEINTRESOURCE(0x6b), nullptr);
        this->server_ctrl_dlg->shutdown_delay_text.Format("%d", g_ServerConfig.shutdown_delay);
        this->server_ctrl_dlg->UpdateData(0);
    } else {
        this->server_ctrl_dlg->SetActiveWindow();
    }

    this->server_ctrl_shown = 1;
    this->server_ctrl_dlg->UpdateControlStates();
}

// 4919b1 client 49619e
// 4919b1 (client: 49619e)
void MainWindow::ProcessPlayersTick() {
#ifndef A2CLIENT
    g_Server->ProcessPlayers();
#else
    if ((sessionMode == SESSION_LOCAL_BATTLE || sessionMode == SESSION_CLIENT) && g_Server && (dialogsMask & DIALOG_MASK_INGAME) != 0)
        g_Server->ProcessPlayers();

    if (g_NetStru1_local.IsActive() && sessionMode != SESSION_SERVER)
        vis_map_context->ResetWorldState(1);

    if ((dialogsMask & DIALOG_MASK_INGAME) != 0)
        UnloadMapAssets();
#endif
}

// 485aed (client: 489786)
void MainWindow::ClearVisualTree() {
    this->vis_right_panel->RemoveAllChilds();
    this->vis_root->RemoveAllChilds();
    this->vis_map_context->RemoveAllChilds();

    delete this->vis_root;
    this->vis_root = nullptr;

    delete this->vis_right_panel;

    this->vis_tav->RemoveChild(this->vis_charinfo);
    this->vis_shop->RemoveChild(this->vis_charinfo);
    this->vis_tavdruid->RemoveChild(this->vis_charinfo);
    this->vis_shopdruid->RemoveChild(this->vis_charinfo);
    this->vis_tavkaarg->RemoveChild(this->vis_charinfo);
    this->vis_shopkaarg->RemoveChild(this->vis_charinfo);
    this->vis_chargen->RemoveChild(this->vis_charinfo);

    delete this->vis_charinfo;
    delete this->vis_sidestatus;
    delete this->vis_ordertoolbar;
    delete this->vis_minimap;
    delete this->vis_map_context;
    delete this->vis_invtype1;
    delete this->vis_spellbook;
    delete this->vis_shop;
    delete this->vis_shopdruid;
    delete this->vis_shopkaarg;
    delete this->vis_globalmap;
    delete this->vis_mainmenu;
    delete this->vis_tav;
    delete this->vis_tavdruid;
    delete this->vis_tavkaarg;
    delete this->vis_chargen;
    delete this->vis_charsel;
    delete this->vis_startgame;
    delete this->vis_dropgold;
    delete this->vis_town;
    delete this->vis_towndruid;
    delete this->vis_townkaarg;
    delete this->vis_credits;
    delete this->vis_logownd;
    delete this->vis_1200;
    delete this->vis_famehall;
    delete this->vis_famedocument;
}

// 484022 (client: 487cbe)
int MainWindow::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CFrameWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    if (g_IsServer != 0) {
        this->status_bar.Create(this, 0x50008200, 0xe801);

        CRect rect;
        this->log_list_box.Create(0x50600040, rect, this, 0x7dde);
        // The original passed a pointer to 4 uninitialized bytes at 665d20 as the initial text.
        this->server_info_label.Create("", 0x5040000c, rect, this, 0x7ddf);
        this->map_status_label.Create("Map not loaded", 0x50400000, rect, this, 0x7de0);
        this->command_edit.Create(0x50400480, rect, this, 0x7de1);
        this->players_list_box.Create(0x50700040, rect, this, 0x7de2);
    }

    return 0;
}

#ifndef A2CLIENT
// 495c6e (client: none)
void MainWindow::OnNcLButtonDown(UINT nHitTest, CPoint point) {
    switch (nHitTest) {
    case 4:
    case 0xd:
    case 0x11:
        SetCursor(this->cursor_sizenwse);
        break;
    default:
        SetCursor(this->cursor_arrow);
        break;
    case 10:
    case 0xb:
        SetCursor(this->cursor_sizewe);
        break;
    case 0xc:
    case 0xf:
        SetCursor(this->cursor_sizens);
        break;
    case 0xe:
    case 0x10:
        SetCursor(this->cursor_sizenesw);
        break;
    }

    this->Default();
}
#endif


// 4837e1 (client: 48750d)
MainWindow::MainWindow() {
    this->diplomacy_entries = new CArray<DiplomacyEntry*>; //avoid struct with only one this field

    this->vis_root = nullptr;
#ifdef A2CLIENT_PATCH
    this->has_focus = 0;
#endif

    CPoint resolution;

    if (g_IsServer == 0) {
#ifdef A2CLIENT_PATCH
        // VIDEO_checkVideoMode hook (487679): resolve from allods2.cfg
        // (r_width/r_height) or desktop smart default, then CLI (-640/-800/-1024/--res:WxH).
        int32_t res_w = 640;
        int32_t res_h = 480;
        tangar_cfg::GetResolution(&res_w, &res_h);
        resolution.x = res_w;
        resolution.y = res_h;
#else
        const char* cmdline = afxCurrentWinApp->m_lpCmdLine;

        if (strstr(cmdline, "-800")) {
            resolution.x = 800;
            resolution.y = 600;
        } else if (strstr(cmdline, "-1024")) {
            resolution.x = 1024;
            resolution.y = 768;
        } else if (strstr(cmdline, "-640")) {
            resolution.x = 640;
            resolution.y = 480;
        } else if(strstr(g_resolution, "-800")) {
            resolution.x = 800;
            resolution.y = 600;
        } else if (strstr(g_resolution, "-1024")) {
            resolution.x = 1024;
            resolution.y = 768;
        } else {
            resolution.x = 640;
            resolution.y = 480;
        }
#endif
    } else {
        resolution.x = 640;
        resolution.y = 480;
    }

    g_ScreenSize.right = resolution.x;
    g_ScreenSize.bottom = resolution.y;

    vis_scr_rect.left = (resolution.x - 640) / 2;
    vis_scr_rect.right = resolution.x - (resolution.x - 640) / 2;
    vis_scr_rect.top = (resolution.y - 480) / 2;
    vis_scr_rect.bottom = resolution.y - (resolution.y - 480) / 2;

    if (g_IsServer == 0) {
#ifdef A2CLIENT_PATCH
        HICON wnd_icon = tangar_cfg::IsWindowed()
            ? LoadIconA(AfxGetInstanceHandle(), MAKEINTRESOURCEA(109))
            : nullptr;
        const char* cls = AfxRegisterWndClass(CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, NULL, NULL, wnd_icon);
        if (tangar_cfg::IsWindowed()) {
            g_DisplaySize.SetRect(0, 0, resolution.x, resolution.y);
            DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
            RECT win_rc = { 0, 0, resolution.x, resolution.y };
            AdjustWindowRectEx(&win_rc, style, FALSE, 0);
            int32_t win_w = win_rc.right - win_rc.left;
            int32_t win_h = win_rc.bottom - win_rc.top;
            RECT work_rc = {};
            int32_t win_x = 0;
            int32_t win_y = 0;
            if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &work_rc, 0)) {
                win_x = work_rc.left + ((work_rc.right - work_rc.left) - win_w) / 2;
                win_y = work_rc.top + ((work_rc.bottom - work_rc.top) - win_h) / 2;
                if (win_x < work_rc.left) {
                    win_x = work_rc.left;
                }
                if (win_y < work_rc.top) {
                    win_y = work_rc.top;
                }
            }
            CFrameWnd::Create(cls, "Allods", style, CRect(win_x, win_y, win_x + win_w, win_y + win_h), NULL, 0, 0, NULL);
            this->ModifyStyleEx(WS_EX_CLIENTEDGE, 0, SWP_FRAMECHANGED);
            this->SetWindowPos(nullptr, win_x, win_y, win_w, win_h, SWP_NOZORDER | SWP_NOACTIVATE);
        } else {
            int32_t disp_w = GetSystemMetrics(SM_CXSCREEN);
            int32_t disp_h = GetSystemMetrics(SM_CYSCREEN);
            g_DisplaySize.SetRect(0, 0, disp_w > 0 ? disp_w : resolution.x, disp_h > 0 ? disp_h : resolution.y);
            CFrameWnd::Create(cls, "Allods", WS_POPUP, g_DisplaySize, NULL, 0, 0, NULL);
            this->ModifyStyleEx(WS_EX_CLIENTEDGE, 0, SWP_FRAMECHANGED);
            this->SetWindowPos(nullptr, 0, 0, g_DisplaySize.right, g_DisplaySize.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
        }
#else
        const char* cls = AfxRegisterWndClass(CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, NULL, NULL, NULL);
        CFrameWnd::Create(cls, "Allods", WS_POPUP, CRect(0, 0, resolution.x, resolution.y), NULL, 0, 0, NULL);
#endif
    } else {
        CFrameWnd::LoadFrame(0x65, WS_TILEDWINDOW, NULL, NULL);
#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT) && !defined(A2CLIENT)
        if (CMenu* menu = this->GetMenu()) {
            menu->AppendMenuA(MF_STRING | MF_GRAYED | MF_DISABLED, 0, g_BuildVersion);
            this->DrawMenuBar();
        }
#endif
        SetWindowPos(0, 0, 0, resolution.x, resolution.y, SWP_NOREPOSITION | SWP_NOMOVE);
        this->SetControlPositions();
#ifndef A2CLIENT
        ModifyStyle(0, 0, 0);
#endif
    }

    this->server_ctrl_dlg = 0;
    this->server_ctrl_shown = 0;
    this->music_player = nullptr;
    this->drag_entry = nullptr;
    this->drag_src_slot = -1;
    this->item_cursor = nullptr;
    this->music_update_proc = nullptr;
    this->dialogsMask = DIALOG_MASK_NONE;
    this->gap_0x44c = 0;
    this->game_speed = 4;
    this->tick_anchor_time = 0x7fffffff;
    this->last_tic_time = 0x7fffffff;
    this->unlimited_speed = 0;
    this->serverBootstrapEnabled = 0;
    this->pending_game_mode = 0;
    this->vis_msgbox = nullptr;
    this->inside_building = 0;
    this->net_dialog = nullptr;
    this->vis_msgbox_list = nullptr;
    this->vis_netmapsel = nullptr;
    this->vis_hatbrowser = nullptr;
    this->vis_map_context = nullptr;

    this->net_session.key_capture_str.Empty();
    this->net_session.gap_00.Empty();
    this->net_session.hat_id = 0;
    this->net_session.internet_game = 0;

    this->shutdown_pending = 0;

#ifndef A2CLIENT
    // the client class has no stored cursor handles (loaded on demand instead)
    this->cursor_sizewe = LoadCursorA(0, IDC_SIZEWE);
    this->cursor_sizens = LoadCursorA(0, IDC_SIZENS);
    this->cursor_sizenwse = LoadCursorA(0, IDC_SIZENWSE);
    this->cursor_sizenesw = LoadCursorA(0, IDC_SIZENESW);
    this->cursor_arrow = LoadCursorA(0, IDC_ARROW);
#endif
}


// 4961b0 (client: 49a500)
MainWindow::~MainWindow() {
    delete this->diplomacy_entries;
}


// 484ab0 (client: 48874a)
void MainWindow::CreateUI() {
    this->vis_root = new CVisualObject(0, 0, 0, g_ScreenSize.right, g_ScreenSize.bottom, nullptr);
    this->vis_map_context = new VisPlayingArea(0, 0, g_ScreenSize.right - 160, g_ScreenSize.bottom);
    this->vis_right_panel = new VisRightPanel(MAP_CHILD_RIGHT_PANEL, g_ScreenSize.right - 160, 0, g_ScreenSize.right, g_ScreenSize.bottom);
    this->vis_minimap = new VisMiniMap(MAP_CHILD_MINIMAP, 0, 0, 160, 158);
    this->vis_ordertoolbar = new VisOrderToolbar(MAP_CHILD_ORDER_TOOLBAR, 0, 158, 160, 238);
    this->vis_charinfo = new VisCharInfo(MAP_CHILD_CHAR_INFO, 0, 238, 160, 480);
    this->vis_sidestatus = new VisSideStatus(MAP_CHILD_SIDE_STATUS, 0, 480, 160, g_ScreenSize.bottom);
    this->vis_invtype1 = new VisBagInventory(MAP_CHILD_BAG, 0, this->vis_map_context->GetRect().bottom - 90, g_ScreenSize.right - 160, this->vis_map_context->GetRect().bottom);

    this->vis_spellbook = new VisSpellBook(MAP_CHILD_SPELL_BOOK, 0, this->vis_map_context->GetRect().bottom - 90, g_ScreenSize.right - 160, this->vis_map_context->GetRect().bottom);
    this->vis_spellbook->MsgProc(VIS_MSG_SHORTCUT_RELEASE, 0, 0);

    this->vis_shop = new VisShop(1000, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_shopdruid = new VisShopDruid(1000, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_shopkaarg = new VisShopKaarg(1000, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_globalmap = new VisGlobalMap(1050, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_mainmenu = new VisMainMenu(1090, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_tav = new VisTav(1100, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_tavdruid = new VisTavDruid(1100, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_tavkaarg = new VisTavKaarg(1100, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_town = new VisTown(1020, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_towndruid = new VisTownDruid(1020, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_townkaarg = new VisTownKaarg(1020, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_credits = new VisCredits(1110, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_logownd = new VisLogoWnd(1200, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_chargen = new VisCharGen(1110, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_charsel = new VisCharSelect(1120, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_startgame = new VisStartGame(1126, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_famehall = new VisFameHall(1200, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_famedocument = new VisFameDocument(1210, vis_scr_rect.left, vis_scr_rect.top, vis_scr_rect.right, vis_scr_rect.bottom);
    this->vis_1200 = new VisChatBar(1200, 0, 0, g_ScreenSize.right - 160, 30);

    this->console_active = 0;

    this->vis_dropgold = new VisDropGold(1000000000, 100, g_ScreenSize.bottom - 200);

    this->vis_shop->OnCreate();
    this->vis_shopdruid->OnCreate();
    this->vis_shopkaarg->OnCreate();
    this->vis_tav->OnCreate();
    this->vis_tavdruid->OnCreate();
    this->vis_tavkaarg->OnCreate();
}

// 483d64 (client: 487a00)
void MainWindow::LoadData() {

    g_ter_tiles.fill(nullptr);
    LoadCursors();
    LoadGraphics();
    LoadVfxData();
    LoadGameSounds();
    g_Cursors[CURSOR_DEFAULT]->Use();
    g_mousept.ShowMouse();

    if (InitSound(AfxGetMainWnd()->m_hWnd, 16) != 0) {
        g_SoundSettings.music_allowed = 0;
    }

    this->music_player = new MusicPlayer(g_isLowMemory == 0 ? 0xac000 : 0x56000);
    this->music_player->SetVolume(g_SoundSettings.mus_pos);
}

// 43ce7d (client: 43f28d)
void PhoneBook::Load(HKEY& rkey) {
    DWORD sz = 4;
    int32_t num = 0;
    RegQueryValueExA(rkey, "phonebooksize", nullptr, nullptr, (LPBYTE)&num, &sz);

    for (int32_t i = 0; i < num; i++) {
        char name[64];
        sprintf(name, "phone%d", i);

        char data[64];
        sz = sizeof(data);
        RegQueryValueExA(rkey, name, nullptr, nullptr, (LPBYTE)data, &sz);
        this->phones.Add(data);
    }
}

// 43cf29 (client: 43f339)
void PhoneBook::Save(HKEY& rkey) {
    char data[64];
    char name[64];
    int32_t count = this->phones.GetSize();

    RegSetValueExA(rkey, "phonebooksize", 0, REG_DWORD, (const BYTE*)&count, 4);

    for (int32_t i = 0; i < count; i++) {
        strcpy(data, this->phones[i]);
        sprintf(name, "phone%d", i);
        RegSetValueExA(rkey, name, 0, REG_SZ, (const BYTE*)data, strlen(data) + 1);
    }
}

// 43d249 (client: 43f65a)
void HatSettings::Load(HKEY& rkey) {
    char buf[256];

    DWORD sz = 255;
    buf[0] = '\0';
    RegQueryValueExA(rkey, "hatip", nullptr, nullptr, (LPBYTE)buf, &sz);

    this->hatip = buf;
    if (this->hatip.IsEmpty()) {
        this->hatip = txt_patch.GetLine(118);
    }

#ifdef A2CLIENT_PATCH
    // Tangar HATENT_url_text (43F738): the hat address comes from the -hat
    // command line (default "hat.rom2.ru"); the registry value is ignored.
    this->hatprogip = tangar_cfg::HatAddress();
#else
    buf[0] = '\0';
    sz = 255;
    RegQueryValueExA(rkey, "hatprogip", nullptr, nullptr, (LPBYTE)buf, &sz);

    this->hatprogip = buf;
    if (this->hatprogip.IsEmpty()) {
        this->hatprogip = txt_patch.GetLine(119);
    }
#endif

    buf[0] = '\0';
    sz = 255;
    RegQueryValueExA(rkey, "login", nullptr, nullptr, (LPBYTE)buf, &sz);

    this->login = XorRegString(buf);

    buf[0] = '\0';
    sz = 255;
    RegQueryValueExA(rkey, "password", nullptr, nullptr, (LPBYTE)buf, &sz);

    this->password = XorRegString(buf);

    sz = 4;
#ifdef A2CLIENT_PATCH
    // p10lck.xck (43f895, 43f8b6): lock client to HAT mode (ishat = 1, ignore registry)
    this->ishat = 1;
#else
    this->ishat = 0;
    RegQueryValueExA(rkey, "ishat", nullptr, nullptr, (LPBYTE)&this->ishat, &sz);
#endif

    this->deathmatch = 0;
    RegQueryValueExA(rkey, "deathmatch", nullptr, nullptr, (LPBYTE)&this->deathmatch, &sz);

    this->store = 1;
    RegQueryValueExA(rkey, "store", nullptr, nullptr, (LPBYTE)&this->store, &sz);
#ifdef A2CLIENT
    this->team = 0;
    RegQueryValueExA(rkey, "team", nullptr, nullptr, (LPBYTE)&this->team, &sz);
#endif
}

// 43d51b (client: 43f95c)
void HatSettings::Save(HKEY& rkey) {
    char buf[256];
    DWORD cbData;

    strcpy(buf, this->hatip);
    RegSetValueExA(rkey, "hatip", 0, REG_SZ, (const BYTE*)buf, strlen(buf) + 1);

    strcpy(buf, this->hatprogip);
    RegSetValueExA(rkey, "hatprogip", 0, REG_SZ, (const BYTE*)buf, strlen(buf) + 1);

    cbData = 4;
    RegSetValueExA(rkey, "ishat", 0, REG_DWORD, (const BYTE*)&this->ishat, cbData);
#ifdef A2CLIENT_PATCH
    // Tangar GUI_softcoreSaveSwitch (43FA41): when the dialog left PvP (0) and
    // config forces a mode, persist the forced mode instead.
    {
        int32_t dm_value = this->deathmatch;
        if (dm_value == 0 && tangar_cfg::z_softcore != 0) {
            dm_value = (tangar_cfg::z_softcore == 2) ? 4 : 2;
        }
        RegSetValueExA(rkey, "deathmatch", 0, REG_DWORD, (const BYTE*)&dm_value, 4);
    }
#else
    RegSetValueExA(rkey, "deathmatch", 0, REG_DWORD, (const BYTE*)&this->deathmatch, cbData);
#endif
    RegSetValueExA(rkey, "store", 0, REG_DWORD, (const BYTE*)&this->store, cbData);
#ifdef A2CLIENT
    RegSetValueExA(rkey, "team", 0, REG_DWORD, (const BYTE*)&this->team, cbData);
#endif

    if (this->store != 0) {
        strcpy(buf, XorRegString(this->login));
    } else {
        buf[0] = '\0';
    }
    RegSetValueExA(rkey, "login", 0, REG_SZ, (const BYTE*)buf, strlen(buf) + 1);

    if (this->store != 0) {
        strcpy(buf, XorRegString(this->password));
    } else {
        buf[0] = '\0';
    }
    RegSetValueExA(rkey, "password", 0, REG_SZ, (const BYTE*)buf, strlen(buf) + 1);
}


#ifdef A2CLIENT_PATCH
// A2CLIENT_PATCH deviation from the retail client: the retail binaries are
// manifest-less, so Windows applies UAC registry virtualization to their
// HKLM\SOFTWARE\1C\Allods 2 access - reads merge the per-user VirtualStore copy
// over the raw hive, writes land in the VirtualStore. Our build carries a UAC
// manifest (no virtualization), so replicate that here: prefer the VirtualStore
// copy for reads (SaveSettings writes the full value set, so when it exists it
// is complete), and save there when HKLM is not writable - plain HKLM needs
// elevation, which is why the in-game "save settings" never persisted anything
// before.
static const char* VIRTUALSTORE_SETTINGS_KEY =
    "Software\\Classes\\VirtualStore\\MACHINE\\SOFTWARE\\WOW6432Node\\1C\\Allods 2";
#endif

// 441a03 (client: 443fd2)
int32_t MainWindow::LoadSettings() {
    g_settings.Init();
    this->last_protocol = 0;
    this->com_settings.Reset();

    HKEY regkey;
#ifdef A2CLIENT_PATCH
    if (RegOpenKeyExA(HKEY_CURRENT_USER, VIRTUALSTORE_SETTINGS_KEY, 0, KEY_READ, &regkey) != 0) {
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", 0, KEY_READ, &regkey) != 0) {
            return 0;
        }
    }
#else
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", 0, KEY_READ, &regkey) != 0) {
        return 0;
    }
#endif

    g_SoundSettings.Load(regkey);
    g_settings.Load(regkey);

    DWORD sz = 4;
    this->last_protocol = 0;
    RegQueryValueExA(regkey, "lastprotocol", nullptr, nullptr, (LPBYTE)&this->last_protocol, &sz); //inline 43d091

    this->phone_book.Load(regkey);

    this->com_settings.Load(regkey); //43d02e

    char buf[256];
    sz = 255;
    buf[0] = 0;
    RegQueryValueExA(regkey, "lastip", nullptr, nullptr, (LPBYTE)buf, &sz); //inline 43d0f5
    this->last_ip = buf;

    this->hat_settings.Load(regkey);

    sz = 4;
    RegQueryValueExA(regkey, "Using VxD", nullptr, nullptr, (LPBYTE)&g_using_vxd, &sz);
    if (g_using_vxd == 0) {
        g_using_vxd = 1;
    }

    RegCloseKey(regkey);
    return 1;
}


// 441b1e (client: 4440ed)
int32_t SaveSettings() {
    HKEY regkey;
#ifdef A2CLIENT_PATCH
    // A2CLIENT_PATCH deviation: write where a virtualized retail build would
    // (HKLM when elevated, otherwise the per-user VirtualStore copy).
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", 0, KEY_WRITE, &regkey) != 0) {
        if (RegCreateKeyExA(HKEY_CURRENT_USER, VIRTUALSTORE_SETTINGS_KEY, 0, nullptr, REG_OPTION_NON_VOLATILE,
                            KEY_WRITE, nullptr, &regkey, nullptr) != 0) {
            return 0;
        }
    }
#else
    RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\1C\\Allods 2", 0, KEY_READ, &regkey);
#endif

    g_SoundSettings.Save(regkey);
    g_settings.Save(regkey);

    MainWindow* wnd = (MainWindow*)AfxGetMainWnd();

    RegSetValueExA(regkey, "lastprotocol", 0, REG_DWORD, (const BYTE*)&wnd->last_protocol, 4); //inline 43d0cd
    wnd->phone_book.Save(regkey);
    RegSetValueExA(regkey, "comportsettings", 0, REG_BINARY, (const BYTE*)&wnd->com_settings, 0x14); //inline 43d069

    char buf[256];
    strcpy(buf, wnd->last_ip);
    RegSetValueExA(regkey, "lastip", 0, REG_SZ, (const BYTE*)buf, strlen(buf) + 1); //inline 43d14a

    wnd->hat_settings.Save(regkey);

    RegSetValueExA(regkey, "Using VxD", 0, REG_DWORD, (const BYTE*)&g_using_vxd, 4);
    RegCloseKey(regkey);
    return 1;
}


// 484127 (client: 487dc3)
void MainWindow::SetControlPositions() {
    CRect r;
    GetClientRect(&r);
    this->map_status_label.SetWindowPos(NULL, 0, 0, r.right, 40, SWP_NOREPOSITION);
    this->players_list_box.SetWindowPos(NULL, 0, 40, 200, 240, SWP_NOREPOSITION);

    CRect rl2;
    this->players_list_box.GetClientRect(&rl2);
    rl2.bottom += 6;

    this->server_info_label.SetWindowPos(NULL, 200, 40, r.right - 200, rl2.bottom, SWP_NOREPOSITION);
    this->log_list_box.SetWindowPos(NULL, 0, rl2.bottom + 40, r.right, r.bottom - rl2.bottom - 80, SWP_NOREPOSITION);

    CRect rl1;
    this->log_list_box.GetClientRect(&rl1);
    rl1.bottom += 6;

    this->command_edit.SetWindowPos(NULL, 0, rl2.bottom + 40 + rl1.bottom, r.right, r.bottom - rl2.bottom - rl1.bottom - 60, SWP_NOREPOSITION);
}


#ifndef A2CLIENT
// Game loop tick processing function
// Called from GameApp::OnIdle when server is active
// 48a756 (client: 48e9d4) - Game loop tick processing function, called from GameApp::OnIdle when server is active.
void MainWindow::IdleLoop() {
#ifndef A2SERVER_PATCH
    try {
#endif
        g_mousept.Update();

        // Calculate next tick time
        uint32_t next_tick_time = static_cast<uint32_t>(this->last_tic_time)
            + static_cast<uint32_t>((this->game_tic_counter + 1) * this->game_tic_time);
        DWORD current_time = GetTickCount();

#ifdef A2SERVER_PATCH
        if (this->last_tic_time != 0x7fffffff && static_cast<int32_t>(current_time - next_tick_time) >= 0) {
#else
        if (next_tick_time <= current_time) {
#endif
            // Initialize timestamp on first tick
            if (this->game_tic_counter == 0) {
                this->last_tic_time = GetTickCount();
            }
            
            // Increment and wrap tick counter (0-15)
            this->game_tic_counter = (this->game_tic_counter + 1) & 0x0F;
            
            // Process server
            g_Server->ServerTic();
            
            g_mousept.Update();
            
            // Server mode processing (g_IsServer != 0 means server mode)
            if (g_IsServer != 0 && this->game_tic_counter == 1) {
                // Process network packets?
                this->ServerTickPump();
                    
                // Server shutdown notifications (message 0x0D).
                if (g_ShutdownIn != 0x7FFFFFFF) {
                    if (g_ShutdownIn < 6000000 && g_ShutdownIn > 1000) { // > 1 second
                        int32_t tick_interval = this->game_tic_time * 16;
                        if ((g_ShutdownIn % 60000) < tick_interval) {
                            if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
                                g_NetStru1_main.SendTeamNotify(0x0D, g_ShutdownIn / 1000, nullptr);
                            }
                        }

                        if (g_ShutdownIn < 60000) {
                            int32_t tick_interval = this->game_tic_time * 16;
                            if ((g_ShutdownIn % 15000) < tick_interval) {
                                if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
                                    g_NetStru1_main.SendTeamNotify(0x0D, g_ShutdownIn / 1000, nullptr);
                                }
                            }
                        }
                    }
                        
                    int32_t tick_interval = this->game_tic_time * 16;
                    g_ShutdownIn -= tick_interval;
                        
                    if (g_ShutdownIn < 0) {
                        g_ShutdownIn = 0;
                        g_Server->KickAllPlayers();
                        this->shutdown_pending = 1;
                    }
                }
                
                if (this->server_ctrl_shown != 0) {
                    this->server_ctrl_dlg->UpdateControlStates();
                }
                
                // Check if should shut down.
                if (this->shutdown_pending != 0) {
                    if (g_Server->FileList.GetSize() == 0) {
                        PostMessage(WM_CLOSE, 0, 0);
                    }
                }
                
                if (g_Server->game_started != 0) {
                    if (g_PlayersList->CountHumanPlayers() == 0) {
                        if (g_Server->FileList.GetSize() == 0) {
                            g_Server->ProcessPlayers();

                            this->vis_serverscreen->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                            return;
                        }
                    }
                }
                
                g_Server->map_elapsed_time += this->game_tic_time * 16;
                g_Server->map_elapsed_time2 += this->game_tic_time * 16;

                int32_t map_duration = g_ServerConfig.map_durations.GetAt(g_ServerConfig.current_map_index);
                
                // Send "map will change soon" notifications (message 0x0C).
                if (map_duration != 0x7FFFFFFF) {
                    int32_t target_time = map_duration * 60000;
                    int32_t time_diff = target_time - g_Server->map_elapsed_time;
                    
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                    // notify_about_map_rotation hook (48AA87): includes 1s notices for final 10s.
                    NotifyAboutMapRotation(time_diff, this->game_tic_time);
#else
                    if (time_diff < 660000 && time_diff > 1000) {
                        int32_t tick_interval = this->game_tic_time * 16;
                        
                        if ((time_diff % 60000) < tick_interval) {
                            if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE || g_ServerConfig.gameType == GAME_TYPE_ARENA) {
                                g_NetStru1_main.SendTeamNotify(0x0C, time_diff / 1000, nullptr);
                            }
                        }
                        
                        if (time_diff < 60000) {
                            if ((time_diff % 15000) < tick_interval) {
                                if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE || g_ServerConfig.gameType == GAME_TYPE_ARENA) {
                                    g_NetStru1_main.SendTeamNotify(0x0C, time_diff / 1000, nullptr);
                                }
                            }
                        }
                    }
#endif
                    
                    // Check if map should change now.
                    if (time_diff <= (this->game_tic_time * 16)) {
                        if (g_Server->game_started == 0) {
                            g_ServerConfig.current_map_index++;
                            
                            int32_t size = g_ServerConfig.map_durations.GetSize();
                            if (g_ServerConfig.current_map_index >= size) {
                                g_ServerConfig.current_map_index = 0;
                            }
                            
                            if (g_ServerConfig.gameType == GAME_TYPE_ARENA) {
                                g_Server->SendArenaResults();
                            }
                            
                            g_Server->SignalGameStart(0);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                            // map_rotation hook (48ABA4)
                            MapRotation();
#endif

                            return;
                        }
                    }
                }
                
                // Some kind of timeout? (48abc7: JA - an unsigned compare, so the
                // 0x7FFFFFFF "no limit" value never fires)
                uint32_t timeout_threshold = g_ServerConfig.arena_time_limit * 60000;
                if (timeout_threshold <= (uint32_t)g_Server->map_elapsed_time2) {
                    if (g_ServerConfig.gameType == GAME_TYPE_ARENA) {
                        if (g_Server->game_started == 0) {
                            g_Server->ResetArenaRound(2);
                        }
                    }
                }
            }
            
            // Client mode processing (g_IsServer == 0 means client mode).
            if (g_IsServer == 0) {
                if (this->has_focus != 0) {
                    if (this->vis_serverscreen != nullptr) {
                        if (this->game_tic_counter == 1) {
                            this->vis_serverscreen->Redraw();
                        }
                    }
                }
            }
            
            // Calculate sleep time for timing control
            int32_t desired_time = this->last_tic_time + (this->game_tic_counter + 1) * this->game_tic_time;
            int32_t sleep_time = desired_time - GetTickCount();
            
            if (sleep_time > 1) {
                Sleep(sleep_time - 1);
            }
#ifdef A2SERVER_PATCH
        } else {
            Sleep(1);
#endif
        }
        
        g_mousept.Update();
#ifndef A2SERVER_PATCH
    } catch (...) {
        _exit(-1);
    }
#endif
}
#else
// 48a756 (client: 48e9d4) - Game loop tick processing function, called from GameApp::OnIdle when server is active.
void MainWindow::IdleLoop() {
    g_mousept.Update();

    while (last_tic_time + game_tic_time * (game_tic_counter + 1) <= timeGetTime()) {
        if (game_tic_counter == 0)
            last_tic_time = timeGetTime();

        game_tic_counter = (game_tic_counter + 1) & 0xf;

        g_Server->ServerTic();
        g_mousept.Update();

        if (g_IsServer != 0 && game_tic_counter == 1)
            ServerTickPump();

        if (g_IsServer == 0 && has_focus != 0 && vis_serverscreen && game_tic_counter == 1)
            vis_serverscreen->Redraw();

        if (g_Server->tick > g_ServerConfig.map_durations[g_ServerConfig.current_map_index] * 57600) {
            g_ServerConfig.current_map_index++;
            if (g_ServerConfig.current_map_index >= g_ServerConfig.map_durations.GetSize())
                g_ServerConfig.current_map_index = 0;
            vis_serverscreen->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            break;
        }
    }
    g_mousept.Update();
}
#endif


// 484259 (client: 487ef5)
void MainWindow::ServerTickPump() {
    if (!g_Server) {
        return;
    }

    int32_t sredne = 0;
    if (g_Server->tic16) {
        sredne = g_Server->total_ms / g_Server->tic16 / 10;
    }

    char buf[2560];

    if (g_Server->object_lists->sack_list) {
        CString str;
        str.Format(txt_patch.GetLine(66), g_PlayersList->CountHumanPlayers(),
                                            g_ServerUnits->unit_list.GetCount(),
                                            g_Server->object_lists->building_list->GetCount(),
                                            g_Server->object_lists->units_list->unit_list.GetCount(),
                                            g_Server->object_lists->sack_list->list.GetCount(),
                                            g_Server->last_window_ms / 10,
                                            sredne,
                                            (const char*)this->current_map_name,
                                            txt_main.GetLine(108 + this->game_speed));
        OemToCharA(str, buf);
        SetDlgItemText(0x7de0, buf);
    }

    CString t;
    int sel = this->players_list_box.GetCurSel();
    if (sel >= 0) {
        this->players_list_box.GetText(sel, t);
    }

    this->players_list_box.ResetContent();

    for (POSITION it = g_PlayersList->list.GetHeadPosition(); it; ) {
        Player* pl = g_PlayersList->list.GetNext(it);
        if (pl->is_ai == 0) {
            CString s = pl->name;
            if (pl->is_logged_in == 0) {
                s = "(-)" + s;
            }
            OemToCharA(s, buf);
            this->players_list_box.AddString(buf);
        }
    }

    // Unconditional (484534): with nothing selected before the refill the empty string selects
    // the first entry.
    this->players_list_box.SelectString(0, t);

    sel = this->players_list_box.GetCurSel();

    Player* selpl = nullptr;
    
    if (sel >= 0) {
        int i = 0;
        for (POSITION it = g_PlayersList->list.GetHeadPosition(); it; ) {
            Player* pl = g_PlayersList->list.GetNext(it);
            if (pl->is_ai == 0) {
                if (i == sel) {
                    selpl = pl;
                    break;
                }
                i++;
            }
        }
    }

    if (!selpl) {
        SetDlgItemText(0x7ddf, "");
    } else {
        CString local_a54;
        CString local_a44;
        CString stat1;
        CString stat2;

        NetClientPeer* con = g_NetStru1_main.GetClientByPlayerID(selpl->player_id);
        if (con) {
            uint32_t conid = con->GetUid();
            if (g_CLlDriver.GetProvider() == PROVIDER_HAT_TCP) {
                con = g_NetStru1_main.GetClientByLowUid(conid & 0x3fff);
                local_a54 = con->str;
                local_a44 = con->buf;
            }
            ConnStatInfo* stat;
            if (g_NetStru1_main.client_stat.Lookup(conid, stat)) {
                stat1.Format("%d:%02d:%02d", stat->time / 3600, (stat->time % 3600) / 60, stat->time % 60);

                int bs = 0;
                if (stat->time) {
                    bs = stat->total_bytes / stat->time;
                }

                stat2.Format("%d/%d/%d", stat->cur_bs, bs, stat->max_bs);
            }
        }

        int32_t xpos = 0;
        int32_t ypos = 0;
        if (selpl->main_unit) {
            xpos = selpl->main_unit->position->GetX();
            ypos = selpl->main_unit->position->GetY();
        }
        CString txt;
        txt.Format(txt_patch.GetLine(67),
            (const char*)selpl->name, "\n",
            (const char*)local_a54, "\n",
            (const char*)local_a44, "\n",
            selpl->hat_player_id, selpl->flags, "\n",
            (int16_t)selpl->player_id, "\n",
            selpl->monster_kills, "\n",
            selpl->player_kills, "\n",
            selpl->frags, "\n",
            selpl->deaths, "\n",
            selpl->money, "\n",
            xpos, ypos, "\n",
            (const char*)stat1, "\n",
            (const char*)stat2);

        OemToCharA(txt, buf);
        SetDlgItemText(0x7ddf, buf);
    }
}


// 48dc02 (client: 492068)
int MainWindow::SetSpeed(int speed) {
    int32_t old_speed = this->game_speed;

    if (speed < 0) {
        speed = 0;
    }
  
    if (speed > 8) {
        speed = 8;
    }

    this->game_speed = speed;

    int ticks_per_second = 16;
    switch (this->game_speed) {
    case 0:
        ticks_per_second = 8;
        break;
    case 1:
        ticks_per_second = 10;
        break;
    case 2:
        ticks_per_second = 12;
        break;
    case 3:
        ticks_per_second = 14;
        break;
    case 4:
        ticks_per_second = 16;
        break;
    case 5:
        ticks_per_second = 20;
        break;
    case 6:
        ticks_per_second = 24;
        break;
    case 7:
        ticks_per_second = 28;
        break;
    case 8:
        ticks_per_second = 32;
    }

    this->game_tic_time = 1000 / ticks_per_second;
    this->game_tic_counter = 0;
    this->gap_0x43c = 0;
    this->tick_anchor_time = timeGetTime();
    this->last_tic_time = timeGetTime(); //GetTickCount??
    this->gap_0x440 = 0;
    return old_speed != this->game_speed;
}



// 48cbc8 (client: 490d52)
BOOL MainWindow::UpdateClipCursor() {
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        if (GetClientScreenRect(this, &this->clip_cursor_rect)) {
            if (ShouldClipCursorToClient(this)) {
                return ClipCursor(&this->clip_cursor_rect);
            }
            return TRUE;
        }
    }
#endif
    return GetClipCursor(&this->clip_cursor_rect);
}



#ifdef A2CLIENT
// 48d49b (client: 491619)
void MainWindow::ReturnToMainMenu() {
    this->net_session.internet_game = 0;
    this->net_session.connect_address.Empty();
    this->net_session.hat_id = 0;

    this->m_FameHall.ZeroFactors();

    this->vis_map_context->objects.RemoveAll();
    if (this->vis_map_context->my_unit != nullptr) {
        delete this->vis_map_context->my_unit;
        this->vis_map_context->my_unit = nullptr;
    }
    g_Cursors[CURSOR_WAIT]->Use();

    CVisualObject* elm = this->vis_root->FindChild(0x3fc);
    if (elm) {
        elm->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
    }

    this->ShowRightPanelInfo();

    // the disable bit 0x10 turns the Load button off when no save files exist
    this->vis_mainmenu->disable_mask = g_MainmenuDisableMask | (AppHasAnySaveFile() != 0 ? 0 : 0x10);

    this->vis_root->AddChild(this->vis_mainmenu);
    this->vis_mainmenu->DoOpen();
    this->vis_root->Redraw();
    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_MAIN_MENU;
    this->DestroyServer();

    g_Cursors[CURSOR_SELECT]->Use();

    if (g_SoundSettings.music_allowed != 0) {
        CStringArray menu_list;
        menu_list.Add("music\\menu.wav");
        if (this->music_player->GetPlaylistSize() == 0 ||
            strcmp(this->music_player->GetPlaylistEntry(0), menu_list[0]) != 0) {
            this->music_player->SetPlayList(menu_list);
        }
        this->music_player->Play();
    }

    elm = this->vis_map_context->FindChild(MAP_CHILD_QUEST_STATUS);
    if (elm) {
        this->vis_map_context->RemoveChild(elm);
        delete elm;
    }

    g_InGame = 0;
}
#else
// 48d49b (client: 491619)
void MainWindow::ReturnToMainMenu()
{

    net_session.internet_game = 0;
    net_session.connect_address.Empty();
    DestroyServer();
    PostMessage(MAIN_MSG_START_HAT_DEDICATED, 0, 0);
}
#endif


// 485a41 (client: 4896db)
void MainWindow::ShowRightPanelInfo() {
    this->vis_right_panel->RemoveAllChilds();
    this->vis_right_panel->AddChild(this->vis_charinfo);

    this->vis_root->RemoveAllChilds();
    this->vis_root->AddChild(this->vis_map_context);
    this->vis_root->AddChild(this->vis_right_panel);

    this->dialogsMask &= ~DIALOG_MASK_INGAME;

    this->vis_right_panel->MsgProc(VIS_MSG_SET_MAP_CONTEXT, (uint32_t)this->vis_map_context, 0);
}


// 438d10 (client: 43aaf0)
int32_t CGameSession::GetCharacterRosterCount() {
    return this->characterRosterNames.GetSize();
}


// 48cd44 (client: 490ece)
void MainWindow::ResetItemCursor() {
    if (!this->drag_entry) {
        return;
    }

    if (this->item_cursor) {
        delete this->item_cursor;
    }

    this->item_cursor = nullptr;
    this->drag_entry = nullptr;
    this->drag_src_slot = -1;
    this->drag_src_tab = -1;
}


// 445a46 (client: 448117)
DiplomacyEntry::DiplomacyEntry(const char* _name, int e, int a, int s, int m) {
    this->name = new char[strlen(_name) + 1];
    strcpy(this->name, _name);
    this->enemy = e;
    this->ally = a;
    this->see = s;
    this->mute = m;
}

// 445aa9 (client: 44817a)
DiplomacyEntry::~DiplomacyEntry() {
    if (this->name) {
        delete this->name;
    }
}

// 48b061 (client: 48f03f)
void MainWindow::OnChildScreenClosed(CVisualObject* obj) {
    this->app_initialized = 1;

    this->vis_root->RemoveChild(obj);

    this->vis_map_context->full_redraw_requested = 1;

    if (obj == this->vis_shop || obj == this->vis_shopdruid || obj == this->vis_shopkaarg) {
        this->vis_map_context->SendShopClose();
        this->vis_map_context->UpdateSelectionState();
        if (this->sessionMode != SESSION_LOCAL_BATTLE) {
            this->PlayDefaultMusic();
        }
    } else if (obj == this->vis_1200) {
        this->vis_map_context->RemoveChild(this->vis_1200);

        if (this->vis_1200->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {

            CString str;
            this->vis_1200->WriteData(&str);
#ifdef A2CLIENT_PATCH
            // CHAT_getMessageLast (client 48F167): swallow '/'-prefixed client commands.
            if (!str.IsEmpty() && str[0] == '/') {
                str.Empty();
            }
#endif
            if (!str.IsEmpty()) {
                if (str[0] == '=') {
                    this->vis_map_context->SendChatPacket(str.Mid(1), CHAT_TYPE_YELL, 0);
                } else if (str[0] == '-') {
                    int32_t val = this->vis_1200->GetMatchPlayerIndex();
                    if (val == -1) {
                        this->vis_map_context->SendChatPacket(str.Mid(1), CHAT_TYPE_ALLIES, 0);
                    } else {
                        this->vis_map_context->SendChatPacket(str.Mid(this->vis_1200->GetMatchNameLength()), CHAT_TYPE_PRIVATE, val);
                    }
                } else {
                    this->vis_map_context->SendChatPacket(str, CHAT_TYPE_REGULAR, 0);
                }
            }
        }
    } else if (obj == this->vis_logownd) {
        this->dialogsMask &= ~DIALOG_MASK_LOGO;
    } else if (obj == this->vis_famedocument) {
        this->dialogsMask &= ~DIALOG_MASK_FAME_HALL_DOC;
    } else if (obj == this->vis_famehall) {
        this->dialogsMask &= ~DIALOG_MASK_FAME_HALL;
        PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
    } else if (obj == this->vis_mainmenu) {
        this->dialogsMask &= ~DIALOG_MASK_MAIN_MENU;
    } else if (obj == this->vis_town || obj == this->vis_towndruid || obj == this->vis_townkaarg)
    {}
    else if (obj == this->vis_tav || obj == this->vis_tavdruid || obj == this->vis_tavkaarg) {
        if (this->sessionMode != SESSION_LOCAL_BATTLE) {
            this->PlayDefaultMusic();
        }

        this->dialogsMask &= ~DIALOG_MASK_TAVERN;
        this->vis_map_context->UpdateSelectionState();
    } else if (obj == this->vis_chargen) { //charget 2step
        this->dialogsMask &= ~DIALOG_MASK_CHARGEN;

        if (this->vis_chargen->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
            this->ShowStartGameSetupForNewSession();
        } else {
            this->m_GameSession.flags |= 4;
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
            // Starting stats on the chargen screen are visual-only; send 34-34-34-34
            // to satisfy hat's CL_EnterServer validation (each >= 15, sum <= 136).
            this->m_GameSession.body = 34;
            this->m_GameSession.reaction = 34;
            this->m_GameSession.mind = 34;
            this->m_GameSession.spirit = 34;
#endif

            if (this->sessionMode == SESSION_LOCAL_BATTLE) {
                this->vis_map_context->ConnectAndJoinSession();
                this->m_GameSession.SubmitCharacterSetupAndWaitForSelectedUnit();

                CharacterClassCode cls(static_cast<uint8_t>(this->m_GameSession.type));
                ScenarioSetVar(0x308, cls.is_mage != 0);
                ScenarioSetVar(0x30d, cls.is_female != 0);

                if (g_Server) {
                    g_Server->SetDifficulty(this->m_FameHall.GetDifficulty() + 1);
                }

                PostMessage(MAIN_MSG_SHOW_CURRENT_TOWN, 0, 0);
            } else {
                this->m_GameSession.ResetCharacter();

                if (this->net_session.internet_game == 0) {
                    PostMessage(MAIN_MSG_SHOW_CONNECT_DLG, 0, 0);
                } else {
                    PostMessage(MAIN_MSG_SHOW_HAT_BROWSER, 0, 0);
                }
            }
        }
    } else if (obj == this->vis_startgame) { // chargen 1step
        this->dialogsMask &= ~DIALOG_MASK_START_GAME;

        if (this->vis_startgame->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
            if (!this->vis_map_context->objects.IsEmpty()) {
                this->vis_map_context->objects.RemoveAll();

                CUnit *uni = this->vis_map_context->GetMyUnit();
                if (uni) {
                    delete uni;
                }

                this->vis_map_context->SetMyUnit(nullptr);
            }

            if (this->sessionMode == SESSION_LOCAL_BATTLE) {
                PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            } else {
                this->ShowCharacterLoaderDialog();
            }
        } else {
#ifdef A2CLIENT
            int32_t dododo = 0;
            if (this->hat_settings.ishat != 0 && this->net_session.internet_game != 0) {
                dododo = ClientWaitErrCode();
                if (dododo == -1) {
                    this->vis_msgbox_list = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0x2000);
                    ModalScreen(this->vis_msgbox_list);
                    g_CLlDriver.Close();
                    PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
                }
                if (dododo > 0) {
                    this->vis_msgbox_list = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(dododo), nullptr, 0x2000);
                    ModalScreen(this->vis_msgbox_list);
                    ShowStartGameSetupForNewSession();
                }
            }
            if (dododo == 0) 
#endif
            {
                CString name = this->vis_startgame->GetName();
                strcpy(this->m_GameSession.character_name, name);

                CString clan = this->vis_startgame->GetClan();
#ifdef A2CLIENT
                this->m_GameSession.color = 0;
#endif
                if (!clan.IsEmpty()) {
                    int pos = clan.Find(':');
                    if (pos != -1) {
                        clan = clan.Mid(pos + 1);

                        this->m_GameSession.color = atoi(clan);

                        if (this->m_GameSession.color < 1 || this->m_GameSession.color > 16) {
                            this->m_GameSession.color = 0;
                        }

                        clan = this->vis_startgame->GetClan().Left(pos);
                    }
                }

                if (!clan.IsEmpty()) {
                    strcat(this->m_GameSession.character_name, "|");
                    strcat(this->m_GameSession.character_name, clan);
                }

                this->m_FameHall.SetDifficulty(this->vis_startgame->GetSelectedDifficulty());

                CharacterClassCode cls;
                cls.class_index = static_cast<uint8_t>(this->vis_startgame->GetSelectedPortraitPlayerType());
                this->m_GameSession.type = cls.raw;

                name = this->vis_startgame->GetName();
                strncpy(this->vis_map_context->GetMyUnit()->unit_name, name, 12);

                name = this->vis_startgame->GetClan();
                strncpy(this->vis_map_context->GetMyUnit()->clan_name, name, 12);

                this->m_GameSession.ResetUnitClass();
                this->ShowCharInfoPane();
            }
        }
    } else if (obj == this->vis_charsel) {
        this->dialogsMask &= ~DIALOG_MASK_CHAR_SELECT;

        if (this->vis_charsel->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
#ifdef A2CLIENT
            if (this->net_session.internet_game == 0) {
                PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            } else {
                g_CLlDriver.Close();
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            }
#else
            if (!this->net_session.key_capture_str.IsEmpty()) {
                PostMessage(WM_CLOSE, 0, 0);
            } else {
                PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            }
#endif
        } else if ((this->m_GameSession.flags & 4) == 0) {
            this->ShowStartGameSetupForNewSession();
        } else if (this->net_session.internet_game == 0) {
            PostMessage(MAIN_MSG_SHOW_CONNECT_DLG, 0, 0);
        } else {
            PostMessage(MAIN_MSG_SHOW_HAT_BROWSER, 0, 0);
        }
    } else if (obj == this->vis_globalmap) {
        this->dialogsMask &= ~DIALOG_MASK_GLOBAL_MAP;
    } else if (obj == this->vis_credits) {
        this->dialogsMask &= ~DIALOG_MASK_CREDITS;

        if (IsLateCampaignMission() == 0) {
            CWnd::PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else {
            CWnd::PostMessage(MAIN_MSG_SHOW_FAME_HALL, 0, 0);
        }
    } else if (obj == this->vis_dropgold) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        this->tick_anchor_time = timeGetTime();
        this->game_tic_counter = 0;
        this->gap_0x43c = 0;
    } else if (obj == this->gap_0x12c) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->gap_0x12c->GetCloseCode() == VIS_MSG_BOX_OK) {
            this->vis_map_context->ResetWorldState(1);
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else {
            PostMessage(MAIN_MSG_SHOW_CURRENT_TOWN, 0, 0);
        }

        delete this->gap_0x12c;
        this->gap_0x12c = nullptr;
    } else if (obj == this->vis_savegame) { //save game
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_savegame->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            this->AutosaveGame();
        }

        if (this->dialogsMask == DIALOG_MASK_INGAME && this->serverBootstrapEnabled != 0) {
            this->tick_anchor_time = timeGetTime();
            this->game_tic_counter = 0;
            this->gap_0x43c = 0;
        }

        delete this->vis_savegame;
        this->vis_savegame = nullptr;
    } else if (obj == this->vis_loadgame) { //load game
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        int32_t code = this->vis_loadgame->GetCloseCode();
        if (code == VIS_MSG_HIDE_SCREEN) {
            PostMessage(MAIN_MSG_RESTART_CHAR_SETUP, 0, 0);
        } else if (g_Server == nullptr) {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else if (this->last_event_id == 0xff) {
            PostMessage(MAIN_MSG_TICK_TO_MAIN_MENU, 0, 0);
        }

        if (this->dialogsMask == DIALOG_MASK_INGAME && this->serverBootstrapEnabled != 0) {
            this->tick_anchor_time = timeGetTime();
            this->game_tic_counter = 0;
            this->gap_0x43c = 0;
        }

        delete this->vis_loadgame;
        this->vis_loadgame = nullptr;

        if (code == VIS_MSG_HIDE_SCREEN) {
            return;
        }
    } else if (obj == this->net_dialog) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        int32_t code = this->net_dialog->GetCloseCode();

        if (code == VIS_MSG_NET_JOIN) {
            this->serverBootstrapEnabled = 0;
            this->EnterSinglePlayerMode();
        } else if (code == VIS_MSG_NET_CLOSE_SERVER) {
            this->EnterServerMode();
        } else if (code == VIS_MSG_NET_CREATE) {
            this->EnterClientMode();
        } else {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        }
            
        delete this->net_dialog;
        this->net_dialog = nullptr;
        return;
    } else if (obj == this->vis_connectiondlg) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_connectiondlg->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
            if (this->sessionMode == SESSION_SERVER) {
                PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            } else {
                this->ShowCharacterLoaderDialog();
            }
        }

        delete this->vis_connectiondlg;
        this->vis_connectiondlg = nullptr;
        return;
    } else if (obj == this->vis_netmapsel) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_netmapsel->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
            this->vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
            PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
        } else {
            PostMessage(MAIN_MSG_START_MISSION, 0, 0);
        }
        
        delete this->vis_netmapsel;
        this->vis_netmapsel = nullptr;
        return;
    } else if (obj == this->vis_hatbrowser) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_hatbrowser->GetCloseCode() == VIS_MSG_CLOSE_SCREEN) {
            if (this->hat_settings.ishat == 0) {
                this->vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
                this->ShowCharacterLoaderDialog();
            } else if (g_CLlDriver.IsListen()) {
                this->ShowCharacterLoaderDialog();
            } else {
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            }
        } else if (this->hat_settings.ishat == 0) {
            g_NetStru1_local.SetLLDriver(&g_CLlDriver);
            g_CLlDriver.SetHlDriver(&g_NetStru1_local);
            g_CLlDriver.ResetProvider(PROVIDER_DP_TCPIP);
            PostMessage(MAIN_MSG_SHOW_NET_SESSIONS, 0, 0);
        } else {
            PostMessage(MAIN_MSG_CONNECT_TO_SERVER, 0, 0);
        }
        
        delete this->vis_hatbrowser;
        this->vis_hatbrowser = nullptr;
        return;
    } else if (obj == this->vis_serverscreen) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;
        this->dialogsMask = DIALOG_MASK_NONE;

        if (this->vis_serverscreen->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        }

        delete this->vis_serverscreen;
        this->vis_serverscreen = nullptr;
    } else if (obj == this->vis_msgbox) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        int32_t code = this->vis_msgbox->GetCloseCode();

        this->vis_msgbox = nullptr;

        if (code == VIS_MSG_HIDE_SCREEN) {
#ifdef A2CLIENT_PATCH
            if (this->vis_map_context != nullptr && this->vis_map_context->my_main_unit != nullptr) {
                int32_t count = this->diplomacy_entries->GetSize();
                if (s_diplomacy_meta.GetSize() < count) {
                    count = s_diplomacy_meta.GetSize();
                }
                for (int32_t j = 0; j < count; j++) {
                    uint32_t pid = s_diplomacy_meta[j].player_id;
                    DiplomacyEntry* visdp = (*this->diplomacy_entries)[j];
                    if (pid >= this->vis_map_context->map_players.GetSize()) {
                        continue;
                    }
                    MapPlayerData* mp = this->vis_map_context->map_players[pid];
                    if (mp == nullptr || (mp->flags & 1) != 0 || strcmp(visdp->name, mp->name) != 0) {
                        continue;
                    }
                    if (mp->index >= this->vis_map_context->my_main_unit->diplomacy.GetSize()) {
                        this->vis_map_context->my_main_unit->diplomacy.SetAtGrow(mp->index, 0);
                    }

                    uint16_t dpl = this->vis_map_context->my_main_unit->diplomacy[mp->index] & (DIPLO_THEY_WAR | DIPLO_THEY_ALLIED | DIPLO_SHARED_VISION);
                    dpl |= PackDiplomacyEntryFlags(visdp);
                    this->vis_map_context->my_main_unit->diplomacy[mp->index] = dpl;
                }

                this->vis_map_context->my_main_unit->diplomacy.SetAtGrow(
                    this->vis_map_context->my_main_unit->index,
                    DIPLO_THEY_ALLIED | DIPLO_VISION_SHARE | DIPLO_SHARED_VISION | DIPLO_ALLIANCE);
                this->vis_map_context->SendDiplomacyState();
            }
#else
            int j = 0;
            for (int i = 0; i < this->vis_map_context->map_players.GetSize(); i++) {
                MapPlayerData* mp = this->vis_map_context->map_players[i];
                if (mp != nullptr && (mp->flags & 1) == 0) {
                    DiplomacyEntry* visdp = (*this->diplomacy_entries)[j];

                    uint16_t dpl = this->vis_map_context->my_main_unit->diplomacy[mp->index] & (DIPLO_THEY_WAR | DIPLO_THEY_ALLIED | DIPLO_SHARED_VISION);

                    if (visdp->enemy != 0) {
                        dpl |= 1;
                    }

                    if (visdp->ally != 0) {
                        dpl |= 2;
                    }

                    if (visdp->see != 0) {
                        dpl |= 0x10;
                    }

                    if (visdp->mute != 0) {
                        dpl |= 4;
                    }

                    this->vis_map_context->my_main_unit->diplomacy[mp->index] = dpl;

                    this->vis_map_context->my_main_unit->diplomacy[this->vis_map_context->my_main_unit->index] = (DIPLO_THEY_ALLIED | DIPLO_VISION_SHARE | DIPLO_SHARED_VISION | DIPLO_ALLIANCE);

                    j++;
                }
            }

            this->vis_map_context->SendDiplomacyState();
#endif
        }

        delete obj;
    } else if (obj == this->vis_cutscenes) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_cutscenes->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            g_SelCutsceneIndex = ((VisListBox*)this->vis_cutscenes->FindChild(2))->GetSelectedIndex();
            this->PlayVideo(g_SelCutsceneIndex);
            PostMessage(MAIN_MSG_SHOW_CUTSCENES, 0, 0);
        } else {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        }

        delete this->vis_cutscenes;
        this->vis_cutscenes = nullptr; // MUST BE DONE? WAT?
    } else if (obj == this->vis_missionfailed) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->vis_missionfailed->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            PostMessage(MAIN_MSG_TICK_TO_MAIN_MENU, 0, 0);
        } else {
            PostMessage(MAIN_MSG_SHOW_LOAD_GAME, 0, 0);
        }

        delete this->vis_missionfailed;
        this->vis_missionfailed = nullptr; // MUST BE DONE? WAT?
    } else if (obj == this->vis_msgbox_list) {
        this->dialogsMask &= ~DIALOG_MASK_MSGBOX_LIST;

        delete this->vis_msgbox_list;
        this->vis_msgbox_list = nullptr; // MUST BE DONE? WAT?

        if ((this->dialogsMask & DIALOG_MASK_INGAME) == 0) {
            this->vis_root->cursor_over_obj_last = this->vis_root->FindChild(1020);
        }
    } else if ((this->dialogsMask & DIALOG_MASK_POPUP) != 0) {
        this->dialogsMask &= ~DIALOG_MASK_POPUP;

        if (this->dialogsMask == DIALOG_MASK_INGAME && this->sessionMode == SESSION_LOCAL_BATTLE) {
            this->tick_anchor_time = timeGetTime();
            this->game_tic_counter = 0;
            this->gap_0x43c = 0;
        }

        delete obj;
    }

    if (this->dialogsMask == DIALOG_MASK_MAIN_MENU) {
        g_Cursors[CURSOR_SELECT]->Use();
    }

    this->vis_right_panel->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);

    if (this->dialogsMask != DIALOG_MASK_INGAME || this->vis_map_context->scenario != nullptr) {
        this->vis_root->Redraw();
    }

    if (this->dialogsMask == DIALOG_MASK_INGAME && g_DeferredEventIds.GetSize() != 0) {
        PostMessage(MAIN_MSG_SHOW_EVENT_DIALOG, g_DeferredEventIds[0], 0);
        g_DeferredEventIds.RemoveAt(0);
    }
}


// server: none (client: 4953b4)
int32_t MainWindow::ClientWaitErrCode() {
    g_GameStatusCode = SESSION_ERROR_NONE;

    int32_t starttime = GetTickCount();
    while (!g_GameStatusCode) {
        MSG msg;
        if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                return -1;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_CmdTimeout < GetTickCount() - starttime) {
            return -1;
        }
        g_mousept.Update();

        if (g_NetStru1_local.GetClientsPktNum()) {
            if (vis_map_context->ProcessPackets(100) == 0) {
                return -1;
            }
        }
    }
    return (g_GameStatusCode & 0xff) - 0x18;
}

// 48cff7 (client: 491181)
void MainWindow::ShowCharacterLoaderDialog() {
    g_Cursors[CURSOR_WAIT]->Use();

    this->vis_charinfo->info_mode = 1;
    this->vis_root->AddChild(this->vis_charsel);

    this->vis_charsel->DoOpen();

    this->dialogsMask |= DIALOG_MASK_CHAR_SELECT;
    
    this->vis_root->Redraw();

    this->app_initialized = 0;

    g_Cursors[CURSOR_DEFAULT]->Use();
    return;
}


// 491a49 (client: 4962a9)
void MainWindow::ShowCharInfoPane() {
    g_Cursors[CURSOR_WAIT]->Use();

    this->vis_charinfo->info_mode = 1;

    this->vis_right_panel->MsgProc(VIS_MSG_SET_MAP_CONTEXT, (uint32_t)this->vis_map_context, 0);
    
    this->vis_map_context->GetMyUnit()->SetSelected(1); // select

    this->vis_map_context->UpdateSelectionState();

    this->vis_root->AddChild(this->vis_chargen);
    this->vis_chargen->DoOpen();

    this->vis_root->Redraw();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_CHARGEN;

    g_Cursors[CURSOR_DEFAULT]->Use();
}




// 48f905 (client: 493d5d)
void MainWindow::AutosaveGame() {
    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
        CString local_2a4 = this->last_save_info.filename;
        g_Server->SaveGame(&local_2a4);

        this->tick_anchor_time = timeGetTime();
        this->game_tic_counter = 0;
        this->gap_0x43c = 0;

        CFile local_13c;
        local_13c.Open(this->last_save_info.filename, CFile::modeReadWrite);
        local_13c.Seek(0, CFile::end);
        local_13c.Write(this->last_save_info.title, 0x100);
        
        int inbattle = this->dialogsMask & DIALOG_MASK_INGAME;

        RegFile local_180;
        local_180.SetInt("CurrentState", "InBattle", inbattle);
        local_180.SetString("Character", "Name", this->m_GameSession.character_name);
        local_180.SetInt("GameOptions", "Wimpy", this->vis_map_context->wimpy);
        local_180.SetInt("GameOptions", "ShowHP", this->vis_map_context->show_hp);
        local_180.SetInt("GameOptions", "FlyingHP", this->vis_map_context->flying_hp);
        local_180.SetInt("GameOptions", "Formation", this->vis_map_context->formation);
        local_180.SetInt("GameOptions", "Speed", this->game_speed);
        local_180.SetInt("GameOptions", "ShowTimeFlow", g_settings.ShowTimeFlow);
        local_180.SetInt("View", "X", this->vis_map_context->view_x);
        local_180.SetInt("View", "Y", this->vis_map_context->view_y);

        local_180.SetInt("SpellBook", "IsOpen", this->vis_map_context->IsBookOpen());
        local_180.SetInt("SpellBook", "Pressed", this->vis_spellbook->pressed);

        CArray<uint32_t> local_25c;
        local_180.SetInt32Array("SpellBook", "Shortcuts", local_25c);

        CArray<uint16_t> local_12c;
        CArray<uint16_t> local_248[10];

        if (!this->vis_map_context->objects.IsEmpty()) {
            for (POSITION pos = this->vis_map_context->objects.GetStartPosition(); pos != nullptr;) {
                uint16_t key;
                CGameObject* obj;

                this->vis_map_context->objects.GetNextAssoc(pos, key, obj);

                if (obj->IsSelected() != 0) {
                    local_12c.Add(key);
                }

                for (int i = 0; i < 10; i++) {
                    if (obj->IsInControlGroup(i) != 0) {
                        local_248[i].Add(key);
                    }
                }
            }
        }

        local_180.SetInt16Array("Objects", "Selection", local_12c);

        char buf[256];

        for (int i = 0; i < 10; i++) {
            if (local_248[i].GetSize() != 0) {
                sprintf(buf, "Group%d", i);
                local_180.SetInt16Array("Objects", buf, local_248[i]);
            }
        }

        local_180.SetInt("Inventory", "IsOpen", this->vis_map_context->IsBagOpen());

        if (inbattle) {
            CArray<uint16_t> local_27c;

            local_180.SetInt("Projectiles", "FreeIndex", this->vis_map_context->next_projectile_id);

            if (!this->vis_map_context->projectiles.IsEmpty()) {
                for (POSITION pos = this->vis_map_context->projectiles.GetStartPosition(); pos != nullptr;) {
                    uint16_t key;
                    CGameObject* obj;
                    this->vis_map_context->projectiles.GetNextAssoc(pos, key, obj);

                    local_27c.Add(key);

                    sprintf(buf, "Prj%d", key);

                    local_180.SetInt(buf, "x", obj->x_pos);
                    local_180.SetInt(buf, "y", obj->y_pos);
                    local_180.SetInt(buf, "z", obj->z_pos);
                    local_180.SetInt(buf, "picture", obj->typeId);
                    local_180.SetInt(buf, "dir", obj->dir);
                    local_180.SetInt(buf, "phase", obj->phase);
                    local_180.SetInt(buf, "lastaction", obj->last_action);
                    local_180.SetInt(buf, "action", (int8_t)obj->action);
                    local_180.SetInt(buf, "actiondir", obj->action_dir);
                    local_180.SetInt(buf, "actiontarget", obj->action_target);
                    local_180.SetInt(buf, "actionx", obj->action_x);
                    local_180.SetInt(buf, "actiony", obj->action_y);
                    local_180.SetInt(buf, "actionz", obj->action_z);
                    local_180.SetInt(buf, "actionphase", obj->action_phase);
                    local_180.SetInt(buf, "actionsegments", obj->action_segments);
                    local_180.SetInt(buf, "actionspell", obj->action_spell);
                }
            }
            local_180.SetInt16Array("Projectiles", "IDs", local_27c);
        }

        if (inbattle) {
            CArray<uint32_t> local_2a0;

            uint16_t* land = this->vis_map_context->scenario->GetLandscape();
            int numcells = this->vis_map_context->scenario->GetWidth() * this->vis_map_context->scenario->GetHeight();

            uint16_t state = *land & 0x8000;
            local_180.SetInt("Fog", "FirstState", state);

            int idx = 0;
            int num = 1;
            while (true) {
                idx++;
                land++;

                if (idx >= numcells) {
                    local_2a0.Add(num);
                    break;
                }
                
                if (state == (*land & 0x8000)) {
                    num++;
                } else {
                    state = *land & 0x8000;
                    local_2a0.Add(num);
                    num = 1;
                }
            }

            local_180.SetInt32Array("Fog", "Data", local_2a0);
        }

        local_180.WriteToFile(&local_13c);

        this->m_FameHall.SaveDocuments(&local_13c);

        ScenarioSave(&local_13c);

        for (int i = 0; i < 9; i++) {
            this->m_GameSession.shortcuts[i].WriteToFile(&local_13c);
        }

        local_13c.Close();
    } else {
        this->vis_map_context->SendPlayerName(this->last_save_info.filename);
    }
}


// 4903d0 (client: 494822)
void MainWindow::EnterSinglePlayerMode() {

    this->sessionMode = SESSION_SINGLEPLAYER;

    g_NetStru1_local.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_local);

    LPTSTR cmdline = afxCurrentWinApp->m_lpCmdLine;

    if (strstr(cmdline, "-waitforever")) {
        g_CLlDriver.SetTimeout(-1);
    }

    if (strstr(cmdline, "-timeout")) {
        g_CLlDriver.SetTimeout(g_CmdTimeout);
    }

    if (this->vis_map_context->ConnectAndJoinSession() == 0) {
        g_CLlDriver.Close();
        PostMessage(MAIN_MSG_LEAVE_MISSION, 0, 0);
    } else {
        if (this->m_GameSession.phased_in == 0) {
            VisMessageBoxWithList* mwnd = new VisMessageBoxWithList(1, 64, 100, 428, 594, TxtFile::AllLines[210], nullptr, 4);
            this->ModalScreen(mwnd);

            if (mwnd->GetCloseCode() != VIS_MSG_BOX_OK) {
                PostMessage(MAIN_MSG_LEAVE_MISSION, 0, 0);
                return;
            }
        }

        if (this->inside_building == 0) {
            PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
        } else {
            PostMessage(MAIN_MSG_START_MISSION, 0, 0);
        }
    }
}

// 491822 (client: 49600f)
void MainWindow::EnterServerMode() {
    this->sessionMode = SESSION_SERVER;

    g_NetStru1_main.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_main);

    if (g_CLlDriver.GetProvider() == PROVIDER_DP_TCPIP || g_CLlDriver.GetProvider() == PROVIDER_IPX) {
        g_CLlDriver.StartServer(g_ServerConfig.max_players, this->m_GameSession.character_name, nullptr);
    }

    this->StartServerSession(0);

    PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
}

// 48ca7e (client: 490c26)
int MainWindow::StartServerSession(int mode) {
    g_DeferredEventIds.RemoveAll();

    g_Server = new Server();
    if (g_Server->Start(mode) == 0) {
        this->serverBootstrapEnabled = 1;
        return 0;
    } else {
        this->serverBootstrapEnabled = 0;
        return 1;
    }
}


// 4918ae (client: 49609b)
void MainWindow::EnterClientMode() {

    this->sessionMode = SESSION_CLIENT;

    g_NetStru1_main.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_main);

    LPTSTR cmdline = afxCurrentWinApp->m_lpCmdLine;

    if (strstr(cmdline, "-timeout")) {
        g_CLlDriver.SetTimeout(g_CmdTimeout);
    }

    if (g_CLlDriver.GetProvider() == PROVIDER_DP_TCPIP || g_CLlDriver.GetProvider() == PROVIDER_IPX) {
        g_CLlDriver.StartServer(g_ServerConfig.max_players, this->m_GameSession.character_name, nullptr);
    }

    this->StartServerSession(this->sessionMode);

    if (this->vis_map_context->ConnectAndJoinSession() == 0) {
        this->vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
    } else {
        PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
    }
}


// 491f7d (client: 4967d2)
void MainWindow::PlayVideo(int32_t vid_id) {
    // Retail gated the whole body on a CD-present flag (0062f87c) that a
    // catch handler cleared when the video directory was missing; we run
    // without a CD (same call as MAIN_MSG_SHOW_CUTSCENES above).

    this->music_player->OnEndTrack();

    if (!g_EnableVideo)
        return;

    this->dialogsMask |= DIALOG_MASK_VIDEO;
    bool prepare_screen = true;
    g_using_vxd = g_using_vxd | (1u << (vid_id & 0x1f));
    SaveSettings();

    for (int32_t i = 1; i < 100; i++) {
        char path[128];
        sprintf(path, "video\\%s\\%02d.smk", txt_cutpaths.GetLine(vid_id), i);

        ResArchiveFile file;
        if (file.Open(path, CFile::modeRead, nullptr) != 0) {
            if (prepare_screen) {
                g_mousept.Update();
                g_mousept.HideMouse();
                LockBackSurface();
                FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
                UnlockBackSurface();
                FlushScreen();
                prepare_screen = false;
            }

            file.Close();

            if (PlaySmackerVideo(this->GetSafeHwnd(), path) == 0) {
                break;
            }
        }
    }

    this->dialogsMask &= ~DIALOG_MASK_VIDEO;
    if (!prepare_screen) {
        g_mousept.ShowMouse();
    }

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();
}


// 486c6c (client: 48a969)
LRESULT MainWindow::WindowProc(UINT message, WPARAM wParam, LPARAM lParam) {
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode() && tangar_cfg::IsWindowed()) {
        if (message == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_KEYMENU) {
            return 0;
        }
        if (message == WM_MOUSEACTIVATE) {
            s_nonclient_activate = (LOWORD(lParam) != HTCLIENT);
            if (s_nonclient_activate) {
                ClipCursor(nullptr);
            }
        } else if (message == WM_NCLBUTTONDOWN) {
            s_nonclient_activate = true;
            ClipCursor(nullptr);
        } else if (message == WM_ENTERSIZEMOVE) {
            s_in_size_move = true;
            s_nonclient_activate = true;
            ClipCursor(nullptr);
        } else if (message == WM_EXITSIZEMOVE) {
            s_in_size_move = false;
        }
    }
#endif

    switch (message) {
    default:
#ifdef A2CLIENT_PATCH
        if (message >= WM_KEYDOWN && this->vis_root && vis_root->MsgProc(message, wParam, lParam) != 0) {
#else
        if (this->vis_root && vis_root->MsgProc(message, wParam, lParam) != 0) {
#endif
            return DefWindowProc(message, wParam, lParam);
        }
        break;

    case WM_KEYDOWN:
        break;
    case WM_KEYUP:
        if (this->vis_root) {
            vis_root->MsgProc(WM_KEYUP, wParam, lParam);
        }
        break;
    case WM_MOUSEMOVE:
        if (this->vis_root) {
#ifdef A2CLIENT_PATCH
            if (vis_root->MsgProc(WM_MOUSEMOVE, wParam, ScaleMouseLParam(lParam)) != 0) {
                SetLogicalCursorPos(g_mousept.GetX(), g_mousept.GetY());
            }
#else
            if (vis_root->MsgProc(WM_MOUSEMOVE, wParam, lParam) != 0) {
                SetCursorPos(g_mousept.GetX(), g_mousept.GetY());
            }
#endif
        }

        g_mousept.ResetUserMsgTimer();
        break;

    case WM_LBUTTONDOWN:
#ifdef A2CLIENT_PATCH
        if (IsWindowedClientMode() && this->has_focus != 0 && g_mousept.GetSelectState() == 0) {
            s_nonclient_activate = false;
            s_in_size_move = false;
            this->ApplyCursorClip();
        }
        if (this->vis_root) {
            vis_root->MsgProc(message, wParam, ScaleMouseLParam(lParam));
        }
#else
        if (this->vis_root) {
            vis_root->MsgProc(message, wParam, lParam);
        }
#endif
        g_mousept.ResetUserMsgTimer();
        g_mousept.ForceDisableHint();
        g_LButtonDown = 1;
        break;

    case WM_LBUTTONUP:
        if (this->vis_root) {
#ifdef A2CLIENT_PATCH
            vis_root->MsgProc(message, wParam, ScaleMouseLParam(lParam));
#else
            vis_root->MsgProc(message, wParam, lParam);
#endif
        }
        g_mousept.ResetUserMsgTimer();
        g_mousept.ForceDisableHint();
        g_LButtonDown = 0;
        break;

    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_RBUTTONDBLCLK:
#ifdef A2CLIENT_PATCH
        if (message == WM_RBUTTONDOWN && IsWindowedClientMode() && this->has_focus != 0 && g_mousept.GetSelectState() == 0) {
            s_nonclient_activate = false;
            s_in_size_move = false;
            this->ApplyCursorClip();
        }
        if (this->vis_root) {
            vis_root->MsgProc(message, wParam, ScaleMouseLParam(lParam));
        }
#else
        if (this->vis_root) {
            vis_root->MsgProc(message, wParam, lParam);
        }
#endif
        g_mousept.ResetUserMsgTimer();
        g_mousept.ForceDisableHint();
        break;

    case MAIN_MSG_MOUSE:
        if (this->vis_root) {
            vis_root->MsgProc(VIS_MSG_MOUSE, wParam, lParam);
        }
        g_mousept.ForceDisableHint();
        break;

    case MAIN_MSG_SHOW_INGAME_MENU:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->PopUpScreen(new IngameMenu(1, 100, 60, 440, 400, nullptr, 0, CRect(0, 0, 240, 40)));
        }
        break;

    case MAIN_MSG_SHOW_LOAD_GAME:
        this->last_save_info.title[0] = 0;
        this->last_save_info.filename[0] = 0;
        this->vis_loadgame = new LoadGameWindow(1, 100, 30, 600, 450, 0, &this->last_save_info);
        this->PopUpScreen(this->vis_loadgame);
        break;

    case MAIN_MSG_RESTART_CHAR_SETUP:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->ProcessPlayersTick();
        }

        this->DestroyServer();

        if (this->dialogsMask == 0 && vis_root->FindChild(1020) != nullptr) {
            this->vis_map_context->ResetWorldState(1);

            ScenarioLocation* cur_location = ScenarioGetCurrentLocation();
            if (cur_location != nullptr) {
                int loc_type = cur_location->GetId();
                if (loc_type == 1) {
                    this->vis_town->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                } else if (loc_type == 2) {
                    this->vis_townkaarg->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                } else if (loc_type == 3) {
                    this->vis_towndruid->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                }
            }
        }
        this->BeginLocalCharacterSetup();
        break;

    case MAIN_MSG_SHOW_SAVE_GAME:
        if (this->dialogsMask == DIALOG_MASK_INGAME || this->dialogsMask == 0) {
            this->last_save_info.title[0] = 0;
            this->last_save_info.filename[0] = 0;
            this->vis_savegame = new SaveGameWindow(1, 100, 30, 600, 450, 0, &this->last_save_info);
            this->PopUpScreen(this->vis_savegame);
        }
        break;

    case MAIN_MSG_SHOW_GAME_OPTIONS:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->PopUpScreen(new GameOptionsWindow(1, 20, 0, 620, 480));
        }
        break;

    case MAIN_MSG_SHOW_END_MENU:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->PopUpScreen(new EndGameMenu(1, 100, 100, 440, 340, nullptr, 0, CRect(0, 0, 300, 50), this->in_famehall_mission));
        } else if (this->dialogsMask == 0) {
            this->PopUpScreen(new ExitGameMenu(1, 100, 100, 440, 340, CRect(0, 0, 300, 70)));
        }
        break;

    case MAIN_MSG_LEAVE_MISSION:
        if (this->sessionMode == SESSION_CLIENT || this->sessionMode == SESSION_SERVER) {
            if (this->sessionMode == SESSION_CLIENT) {
                this->vis_map_context->ResetWorldState(0);
            } else {
                this->vis_map_context->ResetWorldState(1);
            }

            if ((this->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                this->UnloadMapAssets();
            }
            
            g_Server->ProcessPlayers();
            PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
        } else if (this->sessionMode == SESSION_SINGLEPLAYER) {
#ifdef A2CLIENT
            if (net_session.internet_game == 0 || hat_settings.ishat == 0 || hat_settings.deathmatch != 0) {
                vis_map_context->ResetWorldState(1);
                if ((dialogsMask & DIALOG_MASK_INGAME) != 0)
                    UnloadMapAssets();

                g_CLlDriver.Close();
                tick_anchor_time = 0x7fffffff;
                last_tic_time = 0x7fffffff;
                CWnd::PostMessage(MAIN_MSG_SHOW_NET_SESSIONS, 0, 0);
            }
            else {
                vis_map_context->SendGroupStopAfk();
            }
#else
            this->vis_map_context->ResetWorldState(1);

            if ((this->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                this->UnloadMapAssets();
            }

            g_CLlDriver.Close();

            this->tick_anchor_time = 0x7fffffff;
            this->last_tic_time = 0x7fffffff;

            PostMessage(MAIN_MSG_SHOW_NET_SESSIONS, 0, 0);
#endif
        } else if (this->in_famehall_mission == 0) {
            this->ProcessPlayersTick();
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else {
            this->m_FameHall.AddMissionElapsedTime(g_Server->tick / 16);
            this->vis_map_context->CleanupCompletedMissionMapState();

            if ((this->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                this->UnloadMapAssets();
            }
            
            if (g_Server) {
                g_Server->ProcessPlayers();
            }
            
            this->ShowRightPanelInfo();

            this->vis_globalmap->SetTravelOrigin(ScenarioGetCurrentLocation()->rect.TopLeft());

            int32_t loc;
            int32_t local_894 = ScenarioLeaveLocation(&loc);

            CDWordArray local_8ac;
            int32_t var = ScenarioGetVar(0x305);
            if (var != 0) {
                local_8ac.Add(var);
                g_Server->DespawnScenarioUnits(ScenarioGetVar(0x300), local_8ac);
                this->vis_map_context->ProcessPackets(0);
            }

            if (loc > -1) {
                this->PlayVideo(loc);
            }

            if (IsLateCampaignMission() == 0) {
                if (local_894 != 0) {
                    this->vis_map_context->SendAdjustPlayerGoldAction(local_894);
                }

                if (ScenarioIsTownAvailable(0) == 0) {
                    CList<ScenarioLocation*>* locs = ScenarioGetAvailableLocations();
                    ScenarioEnterLocation(locs->GetHead());
                    PostMessage(MAIN_MSG_ENTER_SCENARIO_LOCATION, 0, 0);
                } else {
                    this->vis_globalmap->umoirMapMode = 0;
                    this->ShowGlobalMapDialog();
                }
            } else {
                this->m_FameHall.SubmitScore();
                this->vis_map_context->ResetWorldState(1);
                PostMessage(MAIN_MSG_SHOW_CREDITS, 0 ,0);
            }
        }
        break;

    case MAIN_MSG_TICK_TO_MAIN_MENU:
        ProcessPlayersTick();
        PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        break;

    case MAIN_MSG_SHOW_TOWN_MENU:
        this->PopUpScreen(new TownMenuListDialogVisualObject(1, 100, 100, 440, 340, CRect(0, 0, 240, 40)));
        break;

    case MAIN_MSG_SHOW_QUEST_OBJECTIVES:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
#ifdef A2CLIENT
            if (net_session.internet_game != 0 && hat_settings.ishat != 0 && hat_settings.deathmatch == 3)
                PopUpScreen(new HatPlayerListWindow(1, 20, 0, 620, 500, &vis_map_context->hat_name_list, 0));
            else
#endif
            this->PopUpScreen(new QuestObjectivesHeaderDialogVisualObject(1, 20, 0, 620, 500));
        }
        break;

    case MAIN_MSG_MAIN_MENU:
        if (this->dialogsMask == 0) {
            this->ReturnToMainMenu();
        }
        break;

    case MAIN_MSG_SHOW_SOUND_PREFS:
        if (this->dialogsMask == DIALOG_MASK_INGAME || (this->dialogsMask == 0 && g_Server != nullptr)) {
            this->PopUpScreen(new SoundPreferencesDialogVisualObject(1, 100, 30, 640, 450, nullptr, &g_SoundSettings));
        } else if (this->dialogsMask == 0) {
            PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
        }
        break;

    case MAIN_MSG_NEW_CAMPAIGN:
#ifdef A2CLIENT_PATCH
        ReadFileToString(tangar_locale::town, &g_MissionText);
#else
        ReadFileToString("main\\text\\town.txt", &g_MissionText);
#endif
        ScenarioNewGame();
        this->serverLoopCounter = 0;
        this->serverBootstrapEnabled = 1;
        this->InitNewCampaignSession();
        this->m_FameHall.ZeroFactors();
        this->vis_globalmap->RebuildScenarioLocations();
        this->m_FameHall.SetDifficulty(1);

        if (this->sessionMode == SESSION_SERVER) {
            PostMessage(MAIN_MSG_RUN_BOOTSTRAP, 0, 0);
        } else {
            this->m_GameSession.RefreshCharacterRosterFiles(1);
            this->m_GameSession.InitializeNewCharacterSession(0, nullptr);
            this->ShowStartGameSetupForNewSession();
        }
        break;

    case MAIN_MSG_SHOW_CHAR_LOADER:
#ifdef A2CLIENT_PATCH
        ReadFileToString(tangar_locale::town, &g_MissionText);
#else
        ReadFileToString("main\\text\\town.txt", &g_MissionText);
#endif
        this->serverLoopCounter = 0;
        this->sessionMode = SESSION_SINGLEPLAYER;
#ifdef A2CLIENT
        if (this->net_session.internet_game == 0 || this->hat_settings.ishat == 0) {
            this->m_GameSession.hat_char_ids.RemoveAll();
        }
#endif
        this->ShowCharacterLoaderDialog();
        break;

    case MAIN_MSG_SHOW_STARTUP_LOGO:
        this->ShowStartupLogoDialog();
        this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_STEP, 1, 0);
        this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_TIMEOUT, 4000, 0);
        vis_root->Redraw();
        break;

    case MAIN_MSG_SHOW_CREDITS:
        this->ShowCreditsDialog();
        break;

    case MAIN_MSG_SHOW_FAME_HALL:
        this->ShowFameHallDialog();
        break;

    case MAIN_MSG_SHOW_SHOP:
        if (this->dialogsMask == 0 || (this->sessionMode < SESSION_LOCAL_BATTLE && this->dialogsMask == DIALOG_MASK_INGAME)) {
            this->ShowShopDialog(wParam);
        }
        break;

    case MAIN_MSG_SHOW_INN:
        if (this->dialogsMask == 0 || (this->sessionMode < SESSION_LOCAL_BATTLE && this->dialogsMask == DIALOG_MASK_INGAME)) {
            this->ShowInnDialog(wParam, lParam);
        }
        break;

    case MAIN_MSG_SHOW_GLOBAL_MAP: {
        this->vis_globalmap->umoirMapMode = 0;
        ScenarioLocation* cloc = ScenarioGetCurrentLocation();
        if (cloc->GetKind() == 2) {
            this->vis_globalmap->SetTravelOrigin(cloc->GetRect().TopLeft());

            int32_t loc = -1;
            ScenarioLeaveLocation(&loc);

            if (loc > -1) {
                this->PlayVideo(loc);
            }

            if (cloc->GetId() == 1) {
                this->vis_globalmap->umoirMapMode = 1;
            }
        }
        this->ShowGlobalMapDialog();
    }
        break;

    case MAIN_MSG_SHOW_CURRENT_TOWN:
        this->ShowCurrentTownDialog();
        break;

    case MAIN_MSG_RUN_BOOTSTRAP:
        this->RunSessionBootstrap(0);
        break;

    case MAIN_MSG_FAMEHALL_MISSION_INTRO:
        if (IsLateCampaignMission() == 0) {
            this->in_famehall_mission = 1;

            CRect local_8d0(128, 200, 512, 380);
            CRect local_8c0(local_8d0.Width() / 8, local_8d0.Height() - 120, local_8d0.Width() * 7 / 8, local_8d0.Height() - 96);
            this->vis_2action = new VisConfirmMenu(1, local_8d0.left, local_8d0.top, local_8d0.right, local_8d0.bottom, TxtFile::AllLines[140], local_8c0);
            this->PopUpScreen(this->vis_2action);
            if (!g_SfxArray[sfx_id::victory]->FindPlayingChannel()) {
                g_SfxArray[sfx_id::victory]->Play(g_SoundSettings.sfx_pos, 0, 0, 220);
            }
        } else {
            this->in_famehall_mission = 1;
            PostMessage(MAIN_MSG_LEAVE_MISSION, 0, 0);
        }
        break;

    case MAIN_MSG_SHOW_MISSION_FAILED:
        if (this->mission_failed_reported == 0 && this->sessionMode == SESSION_LOCAL_BATTLE) {
            this->mission_failed_reported = 1;
            this->vis_missionfailed = new VisMissionFailed(1, 32, 100, 608, 380, g_MissionFailures[wParam - 2]);
            this->PopUpScreen(this->vis_missionfailed);

            if (!g_SfxArray[sfx_id::defeat]->FindPlayingChannel()) {
                g_SfxArray[sfx_id::defeat]->Play(g_SoundSettings.sfx_pos, 0, 0, 220);
            }
        }
        break;

    case MAIN_MSG_TO_END_VIDEO:
        PostMessage(MAIN_MSG_PLAY_END_VIDEO, 0, 0);
        break;

    case MAIN_MSG_SHOW_EVENT_DIALOG:
        this->last_event_id = wParam;

        if (this->last_event_id == 255) {
            PostMessage(MAIN_MSG_SHOW_MISSION_FAILED, lParam, 0);
        } else if (this->last_event_id == 254) {
            if (!g_SfxArray[sfx_id::defeat]->FindPlayingChannel()) {
                g_SfxArray[sfx_id::defeat]->Play(g_SoundSettings.sfx_pos, 0, 0, 220);
            }
        } else if (this->last_event_id == 253) {
            if (!g_SfxArray[sfx_id::victory]->FindPlayingChannel()) {
                g_SfxArray[sfx_id::victory]->Play(g_SoundSettings.sfx_pos, 0, 0, 220);
            }
        } else if (this->last_event_id == 250) {
            if (!g_SfxArray[sfx_id::victory]->FindPlayingChannel()) {
                g_SfxArray[sfx_id::victory]->Play(g_SoundSettings.sfx_pos, 0, 0, 220);
            }
            this->vis_map_context->msglog.Add(txt_patch.GetLine(97), clr_log_sblack, 30000);
        } else if ((this->dialogsMask & DIALOG_MASK_POPUP) == 0) {
#ifdef A2CLIENT_PATCH
            if (this->sessionMode != SESSION_LOCAL_BATTLE && tangar_signs::ShowSignDialog(this, this->last_event_id)) {
                break;
            }
#endif
            CString local_850;
            local_850.Format("event%d", this->last_event_id);
            ShowRoleKeyDialog(local_850);
        } else {
            g_DeferredEventIds.Add(this->last_event_id);
        }
        break;

    case MAIN_MSG_SHOW_HELP:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->PopUpScreen(new VisMessageBoxWithList(1, 32, 48, 608, 432, g_HelpStr, nullptr, 0));
        }
        break;

    case MAIN_MSG_LOAD_DATA:
        this->LoadData();
        break;

    case MAIN_MSG_PLAY_END_VIDEO:
        this->PlayVideo(0);
        PostMessage(WM_CLOSE, 0, 0);
        break;

    case MAIN_MSG_ADVANCE_LOGO:
        switch (wParam) {
        case 0:
        case 1:
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_STEP, wParam + 1, 0);
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_TIMEOUT, 4000, 0);
            vis_root->Redraw();
            break;

        case 2:
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_STEP, wParam + 1, 0);
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_TIMEOUT, 6000, 0);
            vis_root->Redraw();
            this->LoadData();
            break;

        case 3:
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_STEP, wParam + 1, 0);
            this->vis_logownd->MsgProc(VIS_MSG_LOGO_SET_TIMEOUT, 30000, 0);
            vis_root->Redraw();
            break;

        case 4:
            this->vis_logownd->DoClose(VIS_MSG_HIDE_SCREEN);
            vis_root->RemoveChild(this->vis_logownd);
            this->dialogsMask &= ~DIALOG_MASK_LOGO;
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            break;

        case 5:
            this->vis_logownd->DoClose(VIS_MSG_HIDE_SCREEN);
            vis_root->RemoveChild(this->vis_logownd);
            this->dialogsMask &= ~DIALOG_MASK_LOGO;
            PostMessage(WM_CLOSE, 0, 0);
            break;

        case 6:
        case 7:
        case 8:
        case 9:
            this->vis_logownd->DoClose(VIS_MSG_HIDE_SCREEN);
            vis_root->RemoveChild(this->vis_logownd);
            this->dialogsMask &= ~DIALOG_MASK_LOGO;
            PostMessage(MAIN_MSG_NEW_CAMPAIGN, 0, 0);
            break;
        }
        break;

    case MAIN_MSG_SHOW_CUTSCENES:
        // original binaries guard this with a CD-present check (0062f87c,
        // cleared by a catch handler around PlayVideo); removed - no CD drives
        if (!g_EnableVideo) {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        }
        else {
            CStringArray local_934;
            for (int i = 0; i < 32; i++) {
                if ((g_using_vxd & (1 << i)) != 0) {
                    local_934.Add(txt_cutscene.GetLine(i));
                }
            }
            this->vis_cutscenes = new VisCutScenesDlg(17, 100, 30, 540, 450, local_934);
            this->PopUpScreen(this->vis_cutscenes);
        }
        break;

    case MAIN_MSG_SHOW_DIPLOMACY:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->ClearDiplomacyEntries();
            // The original passes the address of the array pointer so the dialog
            // re-reads the current array on every ReadData (see VisDiplomacy::diplomacy).
#ifdef A2CLIENT_PATCH
            // long_dip.txt (48b423): taller diplomacy dialog (height 480 -> 592)
            this->vis_msgbox = new VisDiplomacy(1, 10, 0, 630, 592, (const CArray<DiplomacyEntry*>*)&this->diplomacy_entries);
#else
            this->vis_msgbox = new VisDiplomacy(1, 10, 0, 630, 480, (const CArray<DiplomacyEntry*>*)&this->diplomacy_entries);
#endif
            this->PopUpScreen(this->vis_msgbox);
        }
        break;

    case MAIN_MSG_START_HAT_DEDICATED:
        this->StartHatDedicatedServer();
        break;

    case MAIN_MSG_CONNECT_TO_SERVER:
        if (this->WaitHatConnection() == 0) {
            if (g_CLlDriver.IsListen() == 0) {
                CWnd::PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            } else {
                CWnd::PostMessage(MAIN_MSG_SHOW_HAT_BROWSER, 0, 0);
            }
        } else {
#ifndef A2CLIENT
            if (this->ConnectToServerAddress() == 0) {
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            } else {
                this->WaitConnectionCharacterJoin();
            }
#else
            PostMessage(MAIN_MSG_CONNECT_ADDRESS, 0, 0);
#endif
        }
        break;

    case MAIN_MSG_AUTOSAVE:
        if (wParam == 0) {
            strcpy(this->last_save_info.title, txt_patch.GetLine(55));
        } else {
            strcpy(this->last_save_info.title, txt_patch.GetLine(95));
        }
        sprintf(this->last_save_info.filename, "game%d.sav", 9999 - wParam);
        this->AutosaveGame();
        this->tick_anchor_time = timeGetTime();
        this->game_tic_counter = 0;
        this->gap_0x43c = 0;
        break;

    case MAIN_MSG_MODAL_SHOWN:
        this->dialogsMask |= DIALOG_MASK_POPUP;
        g_Cursors[CURSOR_DEFAULT]->Use();
        break;

    case MAIN_MSG_CHILD_CLOSED:
        this->OnChildScreenClosed((CVisualObject*)wParam);  // FIXME
        break;

    case MAIN_MSG_SHOW_CONNECT_DLG:
#ifndef A2CLIENT
        // client: 48a969 has no phone-dial prologue here
        if (this->net_session.key_capture_str.IsEmpty() == 0) {
            this->WaitConnectionCharacterJoin();
        } else 
#endif
        if (this->dialogsMask == 0) {
            this->music_player->OnEndTrack();
            if (!IsDplayAvail) {
                this->ModalScreen(new VisMessageBoxWithList(1, 100, 100, 540, 380, TxtFile::AllLines[152], nullptr, 0));
                PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
            } else {

                this->vis_connectiondlg = new VisConnectionDlg(1, 0, 0, 640, 350, &this->last_protocol);
                this->PopUpScreen(this->vis_connectiondlg);

                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol0")) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(0);
                }
                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol1")) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(1);
                }
                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol2")) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(2);
                }
                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol3")) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(3);
                }
                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol4")) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(4);
                }

                if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol")) {
                    this->vis_connectiondlg->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                }

                if (g_ServerConfig.protocol > -1 && g_ServerConfig.protocol < 2) {
                    ((VisListBox*)this->vis_connectiondlg->FindChild(2))->SetSelectedIndex(g_ServerConfig.protocol);
                    this->vis_connectiondlg->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                }
            }
        }
        break;

    case MAIN_MSG_SHOW_NET_SESSIONS:
        if (g_CLlDriver.GetProvider() == PROVIDER_IPX) {
            g_CLlDriver.RecreateDp();
            g_CLlDriver.PrepareForConnect("", nullptr);
        } else {
            if (g_CLlDriver.GetProvider() == PROVIDER_DP_TCPIP) {
                g_CLlDriver.RecreateDp();

                CLlAddress* addresses;
                int num;
                g_CLlDriver.EnumAddresses(&addresses, &num);

                g_CLlDriver.PrepareForConnect(this->net_session.connect_address, nullptr);
            }
        }

        if (this->sessionMode == SESSION_SERVER) {
            this->EnterServerMode();
        } else {
            this->net_dialog = new VisNetDlg(1, 0, 30, 640, 450, &this->net_sessions);
            this->PopUpScreen(this->net_dialog);
        }
        break;

    case MAIN_MSG_SHOW_TCP_SETTINGS:
        this->PopUpScreen( new VisNetTcpIp(1, 0, 100, 640, 300, &this->last_ip) );
        if (strstr(afxCurrentWinApp->m_lpCmdLine, "-protocol") != nullptr) {
            PostMessage(0x445, 0, 0);
        }
        if (g_ServerConfig.protocol > -1) {
            PostMessage(0x445, 0, 0);
        }
        break;

    case MAIN_MSG_SHOW_SERIAL_SETTINGS:
        this->PopUpScreen(new VisNetSerialSettings(1, 100, 0, 540, 480, &this->com_settings));
        break;

    case MAIN_MSG_SHOW_PHONE_BOOK:
        this->PopUpScreen(new VisNetPhoneBook(1, 0, 100, 640, 400, &this->phone_book));
        break;

    case MAIN_MSG_START_MISSION:
        if (this->sessionMode != SESSION_SERVER) {
            if (this->sessionMode == SESSION_SINGLEPLAYER) {
                g_GameStatusCode = SESSION_ERROR_NONE;
                this->enter_ack_received = 0;
                this->vis_map_context->SendRequestMapInfo();

                while (this->enter_ack_received == 0) {
                    if (g_NetStru1_local.GetClientsPktNum() == 0) {
                        uint32_t ticks = GetTickCount();
                        if (abs((int32_t)(ticks - g_RemoteTimestamp)) > 1000) {
                            g_NetStru1_local.SendServerTickFlush(1, 0);
                            g_RemoteTimestamp = ticks;
                        }
                    } else {
                        this->vis_map_context->ProcessPackets(SERVER_TICK);
                    }

                    MSG msg;
                    if (PeekMessageA(&msg, NULL, 0, 0, 1) != 0) {
                        if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                            PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                            return 0;
                        }

                        TranslateMessage(&msg);
                        DispatchMessageA(&msg);
                    }

                    g_mousept.Update();

                    if (GetAsyncKeyState(VK_ESCAPE) < 0) {
                        g_GameStatusCode = SESSION_ERROR_CHAR_STILL_ON_SERVER;
                        PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
                        return 0;
                    }

                    if (g_GameStatusCode) {
                        this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
                        PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
                        break;
                    }
                }
            }

            if (this->m_GameSession.SubmitCharacterSetupAndWaitForSelectedUnit() == 0) {
                if ((g_GameStatusCode & 0xff) < 11) {
                    this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, TxtFile::AllLines[192 + (g_GameStatusCode & 0xff)], nullptr, 0));
                } else {
                    this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
                }
                PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
                break;
            }
        }

        if (this->RunSessionBootstrap(0) == 0) {
            if ((g_GameStatusCode & 0xff) < 11) {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, TxtFile::AllLines[192 + (g_GameStatusCode & 0xff)], nullptr, 0));
            } else {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
            }
            PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
        }
        break;
        
    case MAIN_MSG_SELECT_MAP: {
        char* token = strstr(afxCurrentWinApp->m_lpCmdLine, "-map\"");
        if (!token) {
            if (g_ServerConfig.map_names.GetSize() == 0) {
                this->vis_netmapsel = new VisNetMapSelection(1, 0, -64, 640, 480, &this->current_map_name);
                this->PopUpScreen(this->vis_netmapsel);
            } else {
                this->current_map_name = g_ServerConfig.map_names[g_ServerConfig.current_map_index];
                PostMessage(MAIN_MSG_START_MISSION, 0, 0);
            }
        } else {
            this->current_map_name = token + 5;
            int nidx = this->current_map_name.Find('"');
            if (nidx != 0) {
                this->current_map_name = this->current_map_name.Left(nidx);
            }

            PostMessage(MAIN_MSG_START_MISSION, 0, 0);
        }
    }
        break;


    case MAIN_MSG_CLOSE_TIPS: {
        CVisualObject* local_96c = this->vis_map_context->FindChild(MAP_CHILD_TIPS_DIALOG);
        if (!local_96c) {
            vis_root->MsgProc(message, wParam, lParam);
        } else {
            this->vis_map_context->RemoveChild(local_96c);
            delete local_96c;
        }
    }
        break;

    case MAIN_MSG_SHOW_TIPS:
        if (g_settings.TipsMode != 0) {
            CString tip;
            MissionGetTips(wParam, &tip);

            CVisualObject* local_960 = this->vis_map_context->FindChild(MAP_CHILD_TIPS_DIALOG);
            if (local_960) {
                this->vis_map_context->RemoveChild(local_960);
                delete local_960;
            }

            this->vis_map_context->AddChild(new VisTipsDialog(MAP_CHILD_TIPS_DIALOG, 10, 20, 370, 188, tip));
        }
        break;

    case MAIN_MSG_LEAVE_TO_NETWORK_MENU:
        // client: 48a969 has no phone-dial prologue here (and its trailing
        // IsDplayAvail stub call in the PROVIDER_DP_TCPIP path is a pure no-op, dropped)
#ifndef A2CLIENT
        if (this->net_session.key_capture_str.IsEmpty() == 0) {
            PostMessage(WM_CLOSE, 0, 0);
        } else 
#endif
        if (this->sessionMode == SESSION_SINGLEPLAYER || this->sessionMode == SESSION_CLIENT) {
            if (this->dialogsMask & DIALOG_MASK_POPUP) {
                vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
            }

            if (this->dialogsMask & DIALOG_MASK_SHOP) {
                vis_root->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            }

            if (this->dialogsMask & DIALOG_MASK_TAVERN) {
                vis_root->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            }
            
            this->vis_map_context->ResetWorldState(1);

            if (this->dialogsMask & DIALOG_MASK_INGAME) {
                this->UnloadMapAssets();
            }
            
            this->DestroyServer();

            int32_t provider = g_CLlDriver.GetProvider();
#ifdef A2CLIENT
            if (provider == PROVIDER_HAT_TCP) { // hat TCP provider, client-only
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            } else
#endif
            if (provider == PROVIDER_SERIAL) {
                PostMessage(MAIN_MSG_SHOW_SERIAL_SETTINGS, 0, 0);
            } else if (provider == PROVIDER_MODEM) {
                PostMessage(MAIN_MSG_SHOW_PHONE_BOOK, 0, 0);
            } else {
                PostMessage(MAIN_MSG_SHOW_NET_SESSIONS, 0, 0);
            }
        } else if (this->sessionMode == SESSION_SERVER) {
            if (g_CLlDriver.GetProvider() == PROVIDER_DP_TCPIP) {
                PostMessage(MAIN_MSG_SHOW_TCP_SETTINGS, 0, 0);
                this->DestroyServer();
            } else {
                PostMessage(MAIN_MSG_SHOW_CONNECT_DLG, 0, 0);
                this->DestroyServer();
            }
        }
        break;

    case MAIN_MSG_LEAVE_BUILDING:
        if (this->sessionMode == SESSION_SINGLEPLAYER) {
            this->vis_map_context->ResetWorldState(0);
            if (this->dialogsMask & DIALOG_MASK_INGAME) {
                this->UnloadMapAssets();
            }
            PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
        }
        break;

    case MAIN_MSG_SHOW_FAME_HALL_DOC:
        if (this->dialogsMask == DIALOG_MASK_INGAME) {
            this->ShowFameHallDocDlg();
        }
        break;

    case MAIN_MSG_CD_CHECK_FAILED: {
        VisMessageBoxWithList* msgbox = new VisMessageBoxWithList(1, 100, 100, 540, 480, TxtFile::AllLines[151], nullptr, 1);
        this->ModalScreen(msgbox);

        if (msgbox->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            g_MainmenuDisableMask = 0x35;
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else {
            PostMessage(WM_CLOSE, 0, 0);
        }
    }
        break;

    case MAIN_MSG_SERVER_RETURN: {
        VisMessageBoxWithList* msgbox = new VisMessageBoxWithList(1, 100, 100, 540, 380, TxtFile::AllLines[181], nullptr, 1);
        this->ModalScreen(msgbox);

        if (msgbox->GetCloseCode() == VIS_MSG_HIDE_SCREEN) {
            PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
        } else {
            PostMessage(WM_CLOSE, 0, 0);
        }
    }
        break;

    case MAIN_MSG_TOGGLE_QUEST_STATUS: {
        CVisualObject* obj = this->vis_map_context->FindChild(MAP_CHILD_QUEST_STATUS);
        if (obj == nullptr) {
#ifdef A2CLIENT
            if (this->net_session.internet_game == 0 || this->hat_settings.ishat == 0 || this->hat_settings.deathmatch == 0) {
                this->vis_map_context->AddChild(new VisQuestStatus(MAP_CHILD_QUEST_STATUS, 10, 20, 370, 188));
            } else {
                this->vis_map_context->AddChild(new VisHatSession(MAP_CHILD_HAT_SESSION, 10, 20, 274, 188));
            }
#else
            this->vis_map_context->AddChild(new VisQuestStatus(MAP_CHILD_QUEST_STATUS, 10, 20, 370, 188));
#endif
            this->vis_map_context->full_redraw_requested = 1;
        } else if (wParam == 0) {
            this->vis_map_context->RemoveChild(obj);
            delete obj;
            this->vis_map_context->full_redraw_requested = 1;
        }
    }
        break;

    case MAIN_MSG_ENTER_SCENARIO_LOCATION:
        if (ScenarioGetCurrentLocation()->GetKind() == 1) {
            CDWordArray local_95c;
            for (int i = 0; i < 20; i++) {
                if (ScenarioGetVar(0x200 + i) != 0 && ScenarioGetVar(0x214 + i) != 0) {
                    local_95c.Add(i + 1);
                }
            }
            if (local_95c.GetSize() != 0) {
                this->SpawnScenarioMissionUnits(ScenarioGetVar(0x300), local_95c);
                this->vis_map_context->ProcessPackets(0);
            }

            this->RunSessionBootstrap(0);
        } else {
            this->vis_map_context->SendCheatShop(0, 0);
            this->ShowCurrentTownDialog();
        }
        break;

    case MAIN_MSG_LOG_MESSAGE:
        if (g_IsServer == 0) {
            if (this->sessionMode == SESSION_SERVER) {
                this->vis_map_context->msglog.Add((const char*)wParam, clrsh_ShockingBlack, 30000);
                free((void*)wParam);
            }
        } else {
            char buf[2048];
            atoi((const char*)wParam); // dead call in the original binary, result unused
            OemToCharA((const char*)wParam, buf);
            this->log_list_box.SetCurSel(this->log_list_box.AddString(buf));
        }
        break;

    case MAIN_MSG_ENTER_CLIENT_MODE:
        this->EnterClientMode();
        break;

    case MAIN_MSG_ENTER_CLIENT_MODE2:
        this->EnterClientMode();
        break;

    case MAIN_MSG_QUIT:
        PostMessage(WM_CLOSE, 0, 0);
        break;

    case MAIN_MSG_SHOW_HAT_SERVER_LIST:
        this->PopUpScreen(new VisHatServerListDlg(1, 40, 100, 600, 480, &this->hat_settings));
        break;

    case MAIN_MSG_CONNECT_DONE:
#if A2CLIENT
        if (this->RunModalLoopClient() == 0)
            PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
        else if (net_session.connect_address.IsEmpty()) {
            if (ClientRefreshUpdateCharacters() == 0)
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            else
                PostMessage(MAIN_MSG_SHOW_CHAR_LOADER, 0, 0);
        }
        else {
            VisScreen* scr = new VisMessageBoxWithList(1, 64, 100, 428, 594, txt_main.GetLine(210), nullptr, 4);
            ModalScreen(scr);
            if (scr->GetCloseCode() == VIS_MSG_BOX_OK) {
                m_GameSession.RefreshCharacterRosterFiles(0);
                for (int i = 0; i < m_GameSession.characterRosterHatId.GetSize(); i++) {
                    const HatCharId& hid = m_GameSession.characterRosterHatId[i];
                    if (hid.id1 == m_GameSession.sessionKeyPart1 && hid.id2 == m_GameSession.sessionKeyPart2) {
                        m_GameSession.LoadCharacterRosterEntry(i);
                        break;
                    }
                }
                PostMessage(MAIN_MSG_CONNECT_ADDRESS, 0, 0);
            }
            else {
                g_CLlDriver.Close();
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
            }
        }
#else
        if (this->RunModalLoopServer() == 0) {
            PostMessage(MAIN_MSG_SHOW_SOUND_PREFS, 0, 0);
        }
        else {
            PostMessage(MAIN_MSG_SHOW_CHAR_LOADER, 0, 0);
        }
#endif        
        break;

    case MAIN_MSG_SHOW_HAT_BROWSER: {
#ifdef A2CLIENT_PATCH
        // extend_servers.txt (48deb2) + long_servers.txt (48dead): 704x544 server browser dialog
        this->vis_hatbrowser = new VisHatBrowserDlg(1, 0, -64, 704, 544);
#else
        this->vis_hatbrowser = new VisHatBrowserDlg(1, 0, -64, 640, 480);
#endif
        this->PopUpScreen(this->vis_hatbrowser);

        int32_t res;
        if (this->hat_settings.ishat == 0) {
            res = this->CheckWebVersion(this->hat_settings.hatip);
        } else {
            res = this->LeaveServerMode();
            if (res == 0) {
                g_CLlDriver.Close();
#ifdef A2CLIENT
                if (this->vis_hatbrowser)
                    this->vis_hatbrowser->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
#else
                PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
#endif
                break;
            }
        }
        PostMessage(MAIN_MSG_HAT_BROWSER_RESULT, res, 0);
    }
        break;

#ifdef A2CLIENT
    case MAIN_MSG_CONNECT_ADDRESS:
        if (ConnectToServerAddress() == 0)
            PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
        else if (WaitConnectionCharacterJoin() == 0)
            PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
        else
            PostMessage(MAIN_MSG_START_MISSION, 0, 0);
        break;

    case MAIN_MSG_SHOW_MISSION_END:
        vis_map_context->ResetWorldState(0);
        if ((this->dialogsMask & DIALOG_MASK_INGAME) != 0)
            UnloadMapAssets();

        if (this->net_session.internet_game == 0 || this->hat_settings.ishat == 0 || this->hat_settings.deathmatch == 0) {
            ModalScreen(new VisMessageBoxWithList(1, 64, 100, 428, 594, txt_patch.GetLine(189), nullptr, 0));
        }
        else {
            ModalScreen(new VisMessageBoxWithList(1, 64, 100, 428, 594, txt_patch.GetLine(187 + wParam), nullptr, 0x1000));
        }
        PostMessage(MAIN_MSG_SHOW_HAT_SERVER_LIST, 0, 0);
        vis_map_context->ResetWorldState(1);
        break;
#endif
    }

    LRESULT result = CWnd::WindowProc(message, wParam, lParam);
#ifdef A2CLIENT_PATCH
    if (IsWindowedClientMode()) {
        if ((message == WM_ACTIVATE && (LOWORD(wParam) == WA_INACTIVE || HIWORD(wParam) != 0)) ||
            (message == WM_ACTIVATEAPP && wParam == FALSE)) {
            s_nonclient_activate = false;
            s_in_size_move = false;
            ClipCursor(nullptr);
        } else if (message == WM_ACTIVATE || message == WM_ACTIVATEAPP ||
                   message == WM_MOVE || message == WM_DISPLAYCHANGE) {
            if (ShouldClipCursorToClient(this)) {
                if (g_mousept.GetSelectState() != 0 && this->vis_map_context != nullptr) {
                    this->UpdateMapRect();
                } else {
                    this->ApplyCursorClip();
                }
            }
        }
    }
#endif
    return result;
}


// 48d26a (client: 4913eb) - popup screen
void MainWindow::PopUpScreen(VisScreen* screen) {
    if (screen == this->vis_msgbox_list) {
        this->dialogsMask |= DIALOG_MASK_MSGBOX_LIST;
    } else {
        this->dialogsMask |= DIALOG_MASK_POPUP;
    }

    this->vis_root->AddChild(screen);

    screen->OnCreate();
    screen->DoOpen();

    LockBackSurface();

    ShadowRect(g_ScreenSize, shadow_level::disabled);

    UnlockBackSurface();

    FlushScreen();

    screen->Redraw();

    this->app_initialized = 0;

    g_Cursors[CURSOR_DEFAULT]->Use();

    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();

        this->ApplyCursorClip();
    }
}

// server: none (client: 41be72)
void MainWindow::SendHatJoinName(CString name) {
    PacketJoin* pkt = &PacketJoin::Inst;
    pkt->from_player_id = 0;
    pkt->to_player_id = 0;
    pkt->id = HAT_JOIN_NAME;
    strcpy(pkt->name, name);
    g_NetStru1_local.QueuePacketSend(pkt);
}

// 48d34b (client: 4914c9) - g_Cursors[CURSOR_WAIT]->Use()
void MainWindow::ShowGlobalMapDialog() {

    this->vis_root->AddChild(this->vis_globalmap);
    this->vis_globalmap->DoOpen();
    this->vis_root->Redraw();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_GLOBAL_MAP;

    if (g_SoundSettings.music_allowed != 0) {
        CStringArray playlist;
        playlist.Add("music\\map.wav");

        this->music_player->SetPlayList(playlist);
        this->music_player->Play();
    }

    g_Cursors[CURSOR_DEFAULT]->Use();
}

// 48f79d (client: 493bf5)
void MainWindow::BeginLocalCharacterSetup() {
    g_mousept.DisableHint();

    strcpy(this->m_GameSession.character_name, "Self");
    this->local_game = 1;
    this->sessionMode = SESSION_LOCAL_BATTLE;

    this->StartServerSession(this->sessionMode);

    g_Server->LoadSavedGame(this->last_save_info.filename);

    if (!this->vis_map_context->ConnectAndJoinSession()) {
        PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
    } else if (this->GetSaveFileInBattle()) {
        this->RunSessionBootstrap(1);
    } else {
        this->vis_map_context->SendRequestUnitsResend();
        g_Server->PumpNetwork();

        while (g_NetStru1_local.GetClientsPktNum()) {
            this->vis_map_context->ProcessPackets(SERVER_TICK);
        }

        this->LoadSavegame();
        this->vis_map_context->SendCheatShop(0, 0);
        PostMessage(MAIN_MSG_SHOW_CURRENT_TOWN, 0, 0);
    }
    g_mousept.EnableHint();
    this->vis_globalmap->RebuildScenarioLocations();
}

// 48de6f (client: 4922d2)
int MainWindow::GetSaveFileInBattle() {
    ResArchiveFile f;
    f.Open(this->last_save_info.filename, CFile::modeRead);
    f.Seek(4, 0);

    int32_t offset;
    f.Read(&offset, 4);
    f.Seek(offset + 0x100, 0);

    RegFile reg;
    reg.ReadFromFile(&f);
    f.Close();

    return reg.GetInt("CurrentState", "InBattle", 1);
}

// 48e502 (client: 492961)
int MainWindow::RunSessionBootstrap(int mode) {

    this->vis_map_context->scenario = nullptr;
    g_Cursors[CURSOR_WAIT]->Use();

    if (g_SoundSettings.music_allowed != 0) {
        this->music_player->OnEndTrack();
    }

    if (this->sessionMode == SESSION_SERVER) {
        CRect r = g_ScreenSize;
        r.bottom -= 72;

        this->vis_map_context->msglog.SetRect(r);

        LockBackSurface();
        FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
        UnlockBackSurface();

        g_Server->server_screen_shown = 1;

        this->vis_serverscreen = new VisServerScreen(1, 0, 0, g_ScreenSize.right, g_ScreenSize.bottom, &this->vis_map_context->msglog);
        this->PopUpScreen(this->vis_serverscreen);
    }

    char buf[128];
    if (this->sessionMode == SESSION_LOCAL_BATTLE && mode == 0) {
        sprintf(buf, "%d.alm", ScenarioGetCurrentLocation()->GetId());
    } else {
        strcpy(buf, this->current_map_name);
    }

    if (mode == 0 && this->serverBootstrapEnabled != 0) {
        g_Server->map_loaded = 0;
        g_Server->LoadGame(buf);
    }

    if (this->sessionMode != SESSION_SERVER) {
        this->ShowMainRightPanel();
        this->LoadObjectGfx();
        this->LoadStructureGfx();
        this->LoadProjectileGfx();

        this->pending_game_mode = mode;

        this->vis_map_context->SendGameMode(mode);
        this->vis_map_context->SendWimpyMode(this->vis_map_context->wimpy);
        this->vis_map_context->SendFormationMode(this->vis_map_context->formation);
        this->vis_map_context->SendAutoCastSetting();

        if (this->serverBootstrapEnabled != 0) {
            g_Server->ServerTic();
        }

        uint32_t tm = timeGetTime();
        while (true) {
            if (this->vis_map_context->scenario) {
                this->pending_game_mode = 0;
                break;
            }

            MSG msg;
            if (PeekMessageA(&msg, nullptr, 0, 0, 1)) {
                if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                    PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                    return 0;
                }

                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }

            while (g_NetStru1_local.GetClientsPktNum() == 0) {
                if (timeGetTime() - tm > g_CmdTimeout) {
                    g_GameStatusCode = SESSION_ERROR_SWITCHMAP_TIMEOUT;
                    return 0;
                }
                g_NetStru1_local.ProcessConnections();
                g_mousept.Update();
            }

            if (this->vis_map_context->ProcessPackets(SERVER_TICK) == 0) {
                return 0;
            }
        }
    }

    if (this->sessionMode == SESSION_LOCAL_BATTLE && mode != 0) {
        ResArchiveFile fil;
        fil.Open(this->last_save_info.filename, CFile::modeRead);
        fil.Seek(4, 0);
        int32_t offset;
        fil.Read(&offset, 4);
        fil.Seek(offset + 0x100, 0);

        RegFile reg;

        reg.ReadFromFile(&fil);
        this->m_FameHall.LoadDocuments(&fil);
        ScenarioLoad(&fil);

        for (int i = 0; i < 9; i++) {
            this->m_GameSession.shortcuts[i].ReadFromFile(&fil);
        }

        fil.Close();

        int inbattle = reg.GetInt("CurrentState", "InBattle", 1);

        reg.GetSizedString("Character", "Name", "No name", this->m_GameSession.character_name, sizeof(this->m_GameSession.character_name));
        this->m_GameSession.character_name[31] = 0;

        this->vis_map_context->wimpy = reg.GetInt("GameOptions", "Wimpy", this->vis_map_context->wimpy);
        this->vis_map_context->show_hp = reg.GetInt("GameOptions", "ShowHP", this->vis_map_context->show_hp);
        this->vis_map_context->flying_hp = reg.GetInt("GameOptions", "FlyingHP", this->vis_map_context->flying_hp);
        this->vis_map_context->formation = reg.GetInt("GameOptions", "Formation", this->vis_map_context->formation);
        this->game_speed = reg.GetInt("GameOptions", "Speed", this->game_speed);
        g_settings.ShowTimeFlow = reg.GetInt("GameOptions", "ShowTimeFlow", g_settings.ShowTimeFlow);
        this->vis_map_context->view_x = reg.GetInt("View", "X", this->vis_map_context->view_x);
        this->vis_map_context->view_y = reg.GetInt("View", "Y", this->vis_map_context->view_y);

        if (reg.GetInt("SpellBook", "IsOpen", 0) == 0) {
            if (this->vis_map_context->IsBookOpen() != 0) {
                this->vis_map_context->CloseSpellBook();
            }
        } else {
            if (this->vis_map_context->IsBookOpen() == 0) {
                this->vis_map_context->OpenSpellBook();
            }
        }

        this->vis_spellbook->pressed = reg.GetInt("SpellBook", "Pressed", this->vis_spellbook->pressed);

        CArray<uint16_t> sel_ids;
        CArray<uint16_t> grp_ids;

        reg.GetInt16Array("Objects", "Selection", &sel_ids);

        for (int i = 0; i < sel_ids.GetSize(); i++) {
            CGameObject* obj;
            if (this->vis_map_context->objects.Lookup(sel_ids[i], obj)) {
                obj->SetSelected(1);
            }
        }

        for (int i = 0; i < 10; i++) {
            sprintf(buf, "Group%d", i);

            grp_ids.RemoveAll();
            reg.GetInt16Array("Objects", buf, &grp_ids);

            for (int j = 0; j < grp_ids.GetSize(); j++) {
                CGameObject* obj;
                if (this->vis_map_context->objects.Lookup(grp_ids[j], obj) != 0) {
                    obj->AddControlGroup(i);
                }
            }
        }

        if (reg.GetInt("Inventory", "IsOpen", 0) == 0) {
            if (this->vis_map_context->IsBagOpen() != 0) {
                this->vis_map_context->CloseBag();
            }
        } else {
            if (this->vis_map_context->IsBagOpen() == 0) {
                this->vis_map_context->OpenBag();
            }
        }

        CArray<uint16_t> proj_ids;

        this->vis_map_context->next_projectile_id = (uint16_t)reg.GetInt("Projectiles", "FreeIndex", 0);
        reg.GetInt16Array("Projectiles", "IDs", &proj_ids);

        for (int i = 0; i < proj_ids.GetSize(); i++) {
            CProjectile* proj = new CProjectile();

            sprintf(buf, "Prj%d", proj_ids[i]);
            proj->x_pos = reg.GetInt(buf, "x", proj->x_pos);
            proj->y_pos = reg.GetInt(buf, "y", proj->y_pos);
            proj->z_pos = reg.GetInt(buf, "z", proj->z_pos);
            proj->typeId = reg.GetInt(buf, "picture", proj->typeId);
            proj->dir = reg.GetInt(buf, "dir", proj->dir);
            proj->phase = reg.GetInt(buf, "phase", proj->phase);
            proj->last_action = reg.GetInt(buf, "lastaction", proj->last_action);
            proj->action = (UnitAction)reg.GetInt(buf, "action", proj->action);
            proj->action_dir = reg.GetInt(buf, "actiondir", proj->action_dir);
            proj->action_target = reg.GetInt(buf, "actiontarget", proj->action_target);
            proj->action_x = reg.GetInt(buf, "actionx", proj->action_x);
            proj->action_y = reg.GetInt(buf, "actiony", proj->action_y);
            proj->action_z = reg.GetInt(buf, "actionz", proj->action_z);
            proj->action_phase = reg.GetInt(buf, "actionphase", proj->action_phase);
            proj->action_segments = reg.GetInt(buf, "actionsegments", proj->action_segments);
            proj->action_spell = reg.GetInt(buf, "actionspell", proj->action_spell);
            proj->pMapObject = this->vis_map_context;
            proj->map_player = this->vis_map_context->my_main_unit;

            proj->unit_id = proj_ids[i];
            this->vis_map_context->projectiles[proj->unit_id] = proj;
            proj->UpdateMapPosition();
        }

        CArray<uint32_t> fog_data;
        if (inbattle != 0) {
            uint16_t* land = this->vis_map_context->scenario->GetLandscape();
            uint32_t st = reg.GetInt("Fog", "FirstState", 0);
            reg.GetInt32Array("Fog", "Data", &fog_data);

            for (int i = 0; i < fog_data.GetSize(); i++) {
                for(int j = 0; j < fog_data[i]; j++) {
                    *land |= st;
                    land++;
                }
                st ^= 0x8000;
            }
        }
        this->vis_map_context->UpdateSelectionState(); // 48f406: last statement of the block
    }

    this->vis_right_panel->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
    this->vis_root->Redraw();

    if (this->sessionMode != SESSION_SERVER) {
        this->PlayDefaultMusic();
        this->last_event_id = -1;
        this->in_famehall_mission = 0;
        this->mission_failed_reported = 0;
    }

    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
        this->SetSpeed(this->game_speed);
    } else {
        this->SetSpeed(g_ServerConfig.game_speed);
    }

    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
#ifdef A2CLIENT_PATCH
        sprintf(buf, tangar_locale::mission_fmt, ScenarioGetCurrentLocation()->GetId());
#else
        sprintf(buf, "main\\text\\mission%d.txt", ScenarioGetCurrentLocation()->GetId());
#endif
        ReadFileToString(buf, &g_MissionText);
        MissionGetBriefing(&g_MissionBriefing);

        g_MissionFailures.RemoveAll();

        CString tmp;
        for (int i = 2; ; i++) {
            MissionGetFailure(i, &tmp);
            if (tmp.IsEmpty()) {
                if (i > 4) {
                    break;
                }

                tmp = TxtFile::AllLines[0x118 + i];
            }
            g_MissionFailures.Add(tmp);
        }

        g_MissionSubjs.RemoveAll();
        for (int i = 0; ; i++) {
            MissionGetSubj(i, &tmp);
            if (tmp.IsEmpty()) {
                break;
            }
            g_MissionSubjs.Add(tmp);
        }

        if (mode == 0) {
            PostMessage(MAIN_MSG_AUTOSAVE, 0, 0);
        }
    } else {
#ifdef A2CLIENT_PATCH
        ReadFileToString(tangar_locale::quest, &g_MissionText);
#else
        ReadFileToString("main\\text\\quest.txt", &g_MissionText);
#endif
    }

    g_Cursors[CURSOR_DEFAULT]->Use();
    return 1;
}

// 485969 (client: 489603)
void MainWindow::ShowMainRightPanel() {
    this->vis_right_panel->RemoveAllChilds();
    this->vis_right_panel->AddChild(this->vis_minimap);
    this->vis_right_panel->AddChild(this->vis_ordertoolbar);
    this->vis_right_panel->AddChild(this->vis_charinfo);
    this->vis_right_panel->AddChild(this->vis_sidestatus);

    this->vis_root->RemoveAllChilds();
    this->vis_map_context->msglog.Clear();
    this->vis_root->AddChild(this->vis_map_context);
    this->vis_root->AddChild(this->vis_right_panel);

    this->dialogsMask = DIALOG_MASK_INGAME;
}

// 47a5e6 (client: 47e4a0)
void MainWindow::LoadObjectGfx() {
    RegFile reg("graphics\\objects\\objects.reg");
    int count = reg.GetInt("Global", "FileCount", 0);
    int obj_count = reg.GetInt("Global", "ObjectCount", 0);

    for (int i = 0; i < count; i++) {
        char buf[32];
        sprintf(buf, "File%d", i);

        char flname[256];
        reg.GetSizedString("Files", buf, "", flname, sizeof(flname));

        g_GfxFiles.Add(new GfxFile(flname));
    }
    
    char buf[64];
    char parnt[64];
    for (int i = 0; i < obj_count; i++) {
        g_mousept.Update();
        
        sprintf(buf, "Object%d", i);

        GfxObject* obj = new GfxObject();

        obj->id = reg.GetInt(buf, "ID", -1);
        obj->sn = i;

        int parentID = reg.GetInt(buf, "Parent", -1);
        if (parentID != -1) {
            sprintf(parnt, "Object%d", g_GfxObjects[parentID]->sn);
        }

        obj->file = reg.GetInt(buf, "File", -1);

        if (parentID == -1) {
            obj->index = reg.GetInt(buf, "Index", -1);
        } else {
            obj->index = reg.GetInt(buf, "Index", g_GfxObjects[parentID]->index);
        }

        if (parentID == -1) {
            obj->phases = reg.GetInt(buf, "Phases", -1);
        } else {
            obj->phases = reg.GetInt(buf, "Phases", g_GfxObjects[parentID]->phases);
        }

        if (parentID == -1) {
            obj->width = reg.GetInt(buf, "Width", -1);
        } else {
            obj->width = reg.GetInt(buf, "Width", g_GfxObjects[parentID]->width);
        }

        if (parentID == -1) {
            obj->height = reg.GetInt(buf, "Height", -1);
        } else {
            obj->height = reg.GetInt(buf, "Height", g_GfxObjects[parentID]->height);
        }

        if (parentID == -1) {
            obj->center_x = reg.GetInt(buf, "CenterX", -1);
        } else {
            obj->center_x = reg.GetInt(buf, "CenterX", g_GfxObjects[parentID]->center_x);
        }

        if (parentID == -1) {
            obj->center_y = reg.GetInt(buf, "CenterY", -1);
        } else {
            obj->center_y = reg.GetInt(buf, "CenterY", g_GfxObjects[parentID]->center_y);
        }

        if (parentID == -1) {
            obj->fire_object = reg.GetInt(buf, "FireObject", -1);
        } else {
            obj->fire_object = reg.GetInt(buf, "FireObject", g_GfxObjects[parentID]->fire_object);
        }

        if (parentID == -1) {
            obj->dead_object = reg.GetInt(buf, "DeadObject", -1);
        } else {
            obj->dead_object = reg.GetInt(buf, "DeadObject", g_GfxObjects[parentID]->dead_object);
        }

        obj->in_map_editor = reg.GetInt(buf, "InMapEditor", 0);

        memset(obj->desc_text, 0, 32);

        reg.GetSizedString(buf, "DescText", " ", obj->desc_text, 31);

        CArray<uint32_t> animationTime;
        CArray<uint32_t> animationFrame;

        reg.GetInt32Array(buf, "AnimationTime", &animationTime);
        if (parentID != -1) {
            if (animationTime.GetSize() == 0) {
                reg.GetInt32Array(parnt, "AnimationTime", &animationTime);
            }
        }

        reg.GetInt32Array(buf, "AnimationFrame", &animationFrame);
        if (parentID != -1) {
            if (animationFrame.GetSize() == 0) {
                reg.GetInt32Array(parnt, "AnimationFrame", &animationFrame);
            }
        }

        for (int j = 0; j < animationTime.GetSize() && j < animationFrame.GetSize(); j++) {
            for (int frm = 0; frm < animationTime[j]; frm++) {
                obj->frames.Add(animationFrame[j]);
            }
        }

        obj->frame_count = obj->frames.GetSize();
        
        g_GfxObjects.Add(obj);
    }
}

// 47efdf (client: 482e99)
void MainWindow::LoadStructureGfx() {
    RegFile reg("graphics\\structures\\structures.reg");

    char buf[64];
    char fil[256];

    int count = reg.GetInt("Global", "Count", 0);
    for (int i = 0; i < count; i++) {
        g_mousept.Update();

        sprintf(buf, "Structure%d", i);

        reg.GetSizedString(buf, "File", "", fil, sizeof(fil));

        StructureInfo* bld = new StructureInfo(fil);

        bld->id = reg.GetInt(buf, "ID", -1);
        bld->tile_width = reg.GetInt(buf, "TileWidth", -1);
        bld->tile_height = reg.GetInt(buf, "TileHeight", -1);
        bld->full_height = reg.GetInt(buf, "FullHeight", -1);
        bld->phases = reg.GetInt(buf, "Phases", -1);
        bld->selection.left = reg.GetInt(buf, "SelectionX1", -1);
        bld->selection.top = reg.GetInt(buf, "SelectionY1", -1);
        bld->selection.right = reg.GetInt(buf, "SelectionX2", -1);
        bld->selection.bottom = reg.GetInt(buf, "SelectionY2", -1);
        bld->shadow_y = reg.GetInt(buf, "ShadowY", 0);
        bld->anim_mask = nullptr;
        bld->frame_count = 0;
        bld->anim_frame_stride = 0;

        reg.GetSizedString(buf, "Picture", "", bld->picture, sizeof(bld->picture));

        bld->indestructible = reg.GetInt(buf, "Indestructible", 0);

        reg.GetSizedString(buf, "DescText", "", bld->desc_text, sizeof(bld->desc_text));

        bld->variable_size = reg.GetInt(buf, "VariableSize", 0);
        bld->usable = reg.GetInt(buf, "Usable", 0);
        bld->light_radius = reg.GetInt(buf, "LightRadius", 0);
        bld->light_pulse = reg.GetInt(buf, "LightPulse", 0);
        bld->flat = reg.GetInt(buf, "Flat", 0);

        if (bld->phases > 1) {
            CArray<uint32_t> anim_time;
            CArray<uint32_t> anim_frame;
            reg.GetInt32Array(buf, "AnimTime", &anim_time);
            reg.GetInt32Array(buf, "AnimFrame", &anim_frame);

            for(int j = 0; j < anim_time.GetSize() && j < anim_frame.GetSize(); j++) {
                for (int frm = 0; frm < anim_time[j]; frm++) {
                    bld->frames.Add(anim_frame[j]);
                }
            }

            bld->frame_count = bld->frames.GetSize();

            bld->anim_mask = new char[1 + bld->tile_width * bld->full_height];
            reg.GetSizedString(buf, "AnimMask", "", bld->anim_mask, bld->tile_width * bld->full_height + 1);

            int sz = strlen(bld->anim_mask);
            for (int j = 0; j < sz; j++) {
                if (bld->anim_mask[j] != '-') {
                    bld->anim_frame_stride++;
                }
            }
        }
        g_StructuresInfo.SetAtGrow(bld->id, bld);
    }
}

// 47e612 (client: 4824cc)
void MainWindow::LoadProjectileGfx() {

    RegFile reg("graphics\\projectiles\\projectiles.reg");
    int count = reg.GetInt("Global", "Count", 0);

    for (int i = 0; i < count; i++) {
        g_mousept.Update();

        char buf[256];
        sprintf(buf, "Projectile%d", i);

        char fil[256];
        reg.GetSizedString(buf, "File", "", fil, sizeof(fil));

        ProjectileInfo* proj = new ProjectileInfo(fil, reg.GetInt(buf, "A16", 0));

        proj->id = reg.GetInt(buf, "ID", -1);
        proj->phases = reg.GetInt(buf, "Phases", -1);
        proj->rotation_phases = reg.GetInt(buf, "RotationPhases", 0x10);
        proj->width = reg.GetInt(buf, "Width", 0x40);
        proj->height = reg.GetInt(buf, "Height", 0x40);
        proj->palette = reg.GetInt(buf, "Palette", 0);
        proj->homing = reg.GetInt(buf, "Homing", 0);
        proj->flip = reg.GetInt(buf, "Flip", 0);
        proj->sfx = reg.GetInt(buf, "SFX", 0);

        g_ProjectileInfos.SetAtGrow(proj->id, proj);
    }

    ResArchiveFile fl;
    
    fl.Open("graphics\\projectiles\\projectiles.pal", CFile::modeRead);
    fl.Seek(0x36, 0);

    RGBQUAD colors[256];
    fl.Read(colors, sizeof(colors));

    g_pal_projectiles = new CGamePalette();
    g_pal_projectiles->SetPalette(colors, 16, 2, 0);
    fl.Close();

    fl.Open("graphics\\projectiles\\projectile_.pal", CFile::modeRead);
    fl.Seek(0x36, 0);
    fl.Read(colors, sizeof(colors));

    g_pal_projectile_ = new CGamePalette();
    g_pal_projectile_->SetPalette(colors, 16, 2, 0);
    fl.Close();

    for (int i = 0; i < 2; i++) {
        char sbuf[128];
        sprintf(sbuf, "graphics\\projectiles\\smoke%d\\sprites.16a", i);

        g_spr_smoke[i] = new CA16(sbuf);
        g_spr_smoke[i]->ResetPalette(16, 4, 0);
    }
}


// 48df44 (client: 4923a7)
void MainWindow::LoadSavegame() {
    ResArchiveFile fil;

    fil.Open(this->last_save_info.filename, CFile::modeRead);
    fil.Seek(4, 0);

    int32_t offset;
    fil.Read(&offset, 4);
    fil.Seek(offset + 0x100, 0);

    RegFile reg;

    reg.ReadFromFile(&fil);

    this->m_FameHall.LoadDocuments(&fil);

    ScenarioLoad(&fil);

    for (int i = 0; i < 9; i++) {
        this->m_GameSession.shortcuts[i].ReadFromFile(&fil);
    }

    fil.Close();

    int local_128 = reg.GetInt("CurrentState", "InBattle", 1);

    reg.GetSizedString("Character", "Name", "No name", this->m_GameSession.character_name, sizeof(this->m_GameSession.character_name));
    this->m_GameSession.character_name[31] = 0;

    this->vis_map_context->wimpy = reg.GetInt("GameOptions", "Wimpy", this->vis_map_context->wimpy);
    this->vis_map_context->show_hp = reg.GetInt("GameOptions", "ShowHP", this->vis_map_context->show_hp);
    this->vis_map_context->flying_hp = reg.GetInt("GameOptions", "FlyingHP", this->vis_map_context->flying_hp);
    this->vis_map_context->formation = reg.GetInt("GameOptions", "Formation", this->vis_map_context->formation);

    this->game_speed = reg.GetInt("GameOptions", "Speed", this->game_speed);
    g_settings.ShowTimeFlow = reg.GetInt("GameOptions", "ShowTimeFlow", g_settings.ShowTimeFlow);

    this->vis_map_context->view_x = reg.GetInt("View", "X", this->vis_map_context->view_x);
    this->vis_map_context->view_y = reg.GetInt("View", "Y", this->vis_map_context->view_y);

    reg.GetInt("SpellBook", "IsOpen", 0);

    this->vis_spellbook->pressed = reg.GetInt("SpellBook", "Pressed", this->vis_spellbook->pressed);

    CArray<uint16_t> sel_objs;
    CArray<uint16_t> grp_objs;

    reg.GetInt16Array("Objects", "Selection", &sel_objs);

    for (int i = 0; i < sel_objs.GetSize(); i++) {
        CGameObject* obj = nullptr;
        if (this->vis_map_context->objects.Lookup(sel_objs[i], obj) && obj) {
            obj->SetSelected(1);
        }
    }

    for (int i = 0; i < 10; i++) {
        char buf[256];
        sprintf(buf, "Group%d", i);
        
        grp_objs.RemoveAll();
        reg.GetInt16Array("Objects", buf, &grp_objs);

        for(int j = 0; j < grp_objs.GetSize(); j++) {
            CGameObject* obj = nullptr;
            if (this->vis_map_context->objects.Lookup(grp_objs[j], obj)) {
                obj->AddControlGroup(i);
            }
        }
    }

    this->vis_map_context->UpdateSelectionState();

    this->last_event_id = -1;
    this->in_famehall_mission = 0;
    this->mission_failed_reported = 0;

    this->SetSpeed(this->game_speed);
}



// 48f6f7 (client: 493b50)
void MainWindow::UnloadMapAssets() {

    this->vis_map_context->StopAmbientSounds();
    if (g_SoundSettings.music_allowed != 0) {
        this->music_player->OnEndTrack();
    }

    this->UnloadObjectGfx();

    for (int i = 0; i < g_UnitGfxFiles.GetSize(); i++) {
        if (g_UnitGfxFiles[i]) {
            g_UnitGfxFiles[i]->Deinit();
        }
    }
    
    this->UnloadTerrainTiles();
    this->UnloadProjectileInfos();
    this->UnloadStructureInfos();

    this->dialogsMask &= ~DIALOG_MASK_INGAME;
}

// 47eab6 (client: 482970)
void MainWindow::UnloadProjectileInfos() {
    for (int i = 0; i < g_ProjectileInfos.GetSize(); i++) {
        ProjectileInfo* inf = g_ProjectileInfos[i];
        if (inf) {
            delete inf;
        }
    }
    g_ProjectileInfos.RemoveAll();

    if (g_pal_projectiles) {
        delete g_pal_projectiles;
        g_pal_projectiles = nullptr;
    }

    if (g_pal_projectile_) {
        delete g_pal_projectile_;
        g_pal_projectile_ = nullptr;
    }

    for (int i = 0; i < 2; i += 1) {
        if (g_spr_smoke[i]) {
            delete g_spr_smoke[i];
            g_spr_smoke[i] = nullptr;
        }
    }
}

// 47f5e4 (client: 48349e)
void MainWindow::UnloadStructureInfos() {
    for (int i = 0; i < g_StructuresInfo.GetSize(); i++) {
        StructureInfo* inf = g_StructuresInfo[i];
        if (inf) {
            delete inf;
        }
    }
    g_StructuresInfo.RemoveAll();
}


// 47ad28 (client: 47ebe2)
void MainWindow::UnloadObjectGfx() {
    for (int i = 0; i < g_GfxFiles.GetSize(); i++) {
        delete g_GfxFiles[i];
    }
    for (int i = 0; i < g_GfxObjects.GetSize(); i++) {
        delete g_GfxObjects[i];
    }
    g_GfxFiles.RemoveAll();
    g_GfxObjects.RemoveAll();
}


// 48dd3a (client: 4921a0)
void MainWindow::InitNewCampaignSession() {
    this->local_game = 1;
    this->sessionMode = SESSION_LOCAL_BATTLE;

    if (this->StartServerSession(this->sessionMode) == 0) {
        CharacterClassCode cls;
        if (strstr(afxCurrentWinApp->m_lpCmdLine, "-female") != nullptr) {
            cls.is_female = 1;
        }
        if (strstr(afxCurrentWinApp->m_lpCmdLine, "-mage") != nullptr) {
            cls.is_mage = 1;
        }
        this->m_GameSession.type = cls.raw;
        const char* nm = strstr(afxCurrentWinApp->m_lpCmdLine, "-name");

        if (!nm) {
            strcpy(this->m_GameSession.character_name, "Unnamed");
        } else {
            strncpy(this->m_GameSession.character_name, nm + 5, 32 - 1);
            char* nm_sp = strstr(this->m_GameSession.character_name, " ");
            if (nm_sp) {
                *nm_sp = 0;
            }
        }
    } else {
        AfxMessageBox("Suxx");
        abort();
    }
}


// 491b3e (client: 49639b)
void MainWindow::ShowStartGameSetupForNewSession() {
    g_Cursors[CURSOR_WAIT]->Use();

    this->vis_right_panel->MsgProc(VIS_MSG_SET_MAP_CONTEXT, (uint32_t)this->vis_map_context, 0); //FIXME

    this->vis_root->AddChild(this->vis_startgame);

    if (this->sessionMode != SESSION_LOCAL_BATTLE) {
        this->m_GameSession.character_name[0] = '\0';
    }

    this->vis_startgame->SetCharName(this->m_GameSession.character_name);

    this->vis_startgame->SetSelectedDifficulty(this->m_FameHall.GetDifficulty());
    this->vis_startgame->SetSelectedPortraitPlayerType(CharacterClassCode(static_cast<uint8_t>(this->m_GameSession.type)).class_index);
    this->vis_startgame->DoOpen();
    this->vis_root->Redraw();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_START_GAME;

    g_Cursors[CURSOR_DEFAULT]->Use();

    if (g_SoundSettings.music_allowed) {
        CStringArray lst;
        lst.Add("music\\chrgen.wav");

        CStringArray& playing = this->music_player->GetPlaylist();
        if (this->music_player->GetPlaylistSize() == 0 || this->music_player->GetPlaylist()[0] != lst[0]) {
            this->music_player->SetPlayList(lst);
        }

        this->music_player->Play();
    }
}


// 48dba0 (client: 492009)
void MainWindow::ShowStartupLogoDialog() {
    this->vis_root->AddChild(this->vis_logownd);
    this->vis_logownd->DoOpen();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_LOGO;
}


// 48da66 (client: 491ecf)
void MainWindow::ShowCreditsDialog() {
    this->vis_root->AddChild(this->vis_credits);
    this->vis_credits->DoOpen();
    this->vis_root->Redraw();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_CREDITS;

    if (g_SoundSettings.music_allowed != 0) {
        CStringArray playlist;
        playlist.Add("music\\credit.wav");

        this->music_player->SetPlayList(playlist);
        this->music_player->Play();
    }
}

// 48d096 (client: 49121d)
void MainWindow::ShowFameHallDialog() {
    g_Cursors[CURSOR_WAIT]->Use();

    this->vis_root->AddChild(this->vis_famehall);

    this->vis_famehall->DoOpen();

    this->vis_root->Redraw();

    this->app_initialized = 0;
    this->dialogsMask |= DIALOG_MASK_FAME_HALL;

    g_Cursors[CURSOR_DEFAULT]->Use();
}


// 48cdce (client: 490f58)
void MainWindow::ShowShopDialog(uint32_t id) {
    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
        this->ApplyCursorClip();
    }

    if (this->vis_map_context->IsBookOpen() != 0) {
        this->vis_map_context->CloseSpellBook();
    }

    g_Cursors[CURSOR_WAIT]->Use();

    int locid = 1;
    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
        locid = ScenarioGetCurrentLocation()->GetId();
    } else {
        switch (id) {
        case Building::TYPE_SHOP_PLAGAT_1:
        case Building::TYPE_SHOP_PLAGAT_2:
            locid = 1;
            break;

        case Building::TYPE_SHOP_KAARG_1:
        case Building::TYPE_SHOP_KAARG_2:
        case Building::TYPE_SHOP_KAARG_3:
            locid = 2;
            break;

        case Building::TYPE_SHOP_DRUID_1:
        case Building::TYPE_SHOP_DRUID_2:
        case Building::TYPE_SHOP_DRUID_3:
            locid = 3;
            break;
        }
    }

    if (locid == 1) {
        this->vis_root->AddChild(this->vis_shop);
        this->vis_shop->DoOpen();
    } else if (locid == 2) {
        this->vis_root->AddChild(this->vis_shopkaarg);
        this->vis_shopkaarg->DoOpen();
    } else if (locid == 3) {
        this->vis_root->AddChild(this->vis_shopdruid);
        this->vis_shopdruid->DoOpen();
    }

    this->dialogsMask |= DIALOG_MASK_SHOP;
    this->vis_map_context->UpdateSelectionState();
    this->vis_map_context->OnOpenShopDialog();
    this->vis_root->Redraw();
    this->app_initialized = 0;

    g_Cursors[CURSOR_DEFAULT]->Use();
}



// 48d4da (client: 491943)
void MainWindow::ShowInnDialog(uint32_t id, int32_t interact_target) {
    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
        this->ApplyCursorClip();
    }

    if (this->vis_map_context->IsBookOpen() != 0) {
        this->vis_map_context->CloseSpellBook();
    }

    g_Cursors[CURSOR_WAIT]->Use();

    int locid = 1;
    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
        locid = ScenarioGetCurrentLocation()->GetId();
    } else {
        switch (id) {
        case Building::TYPE_INN_PLAGAT_1:
        case Building::TYPE_INN_PLAGAT_2:
        case Building::TYPE_INN_PLAGAT_3:
            locid = 1;
            break;

        case Building::TYPE_INN_KAARG_1:
        case Building::TYPE_INN_KAARG_2:
        case Building::TYPE_INN_KAARG_3:
            locid = 2;
            break;

        case Building::TYPE_INN_DRUID_1:
        case Building::TYPE_INN_DRUID_2:
        case Building::TYPE_INN_DRUID_3:
            locid = 3;
            break;
        }
    }

    VisTav* inn = nullptr;
    if (locid == 1) {
        inn = this->vis_tav;
    } else if (locid == 2) {
        inn = this->vis_tavkaarg;
    } else if (locid == 3) {
        inn = this->vis_tavdruid;
    }

    this->vis_root->AddChild(inn);

    if (this->sessionMode == SESSION_LOCAL_BATTLE) {
        int32_t ids[32];
        int32_t num = 0;
        ScenarioEnterInn(ids, &num);

        CDWordArray arr;
        arr.SetSize(num);

        for (int i = 0; i < num; i++) {
            arr[i] = ids[i];
        }

        g_Server->DespawnScenarioUnits(ScenarioGetVar(0x300), arr);

        this->vis_map_context->ProcessPackets(0);
    } else {
        this->vis_map_context->NetOnOpenInnDialog();
    }

    inn->inn_id = interact_target;
    inn->DoOpen();

    this->dialogsMask |= DIALOG_MASK_TAVERN;

    this->vis_map_context->UpdateSelectionState();

    this->vis_root->Redraw();

    this->app_initialized = 0;

    g_Cursors[CURSOR_DEFAULT]->Use();
}


// 48acac (client: 48eb54)
void MainWindow::RemoteGameIdle() {
    if (g_NetStru1_local.IsActive() == 0 && this->shutdown_pending == 0) {
        this->vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);

        if (g_EnableTrace != 0) {
            CStdioFile f;
            f.Open("error.log", CFile::modeWrite | CFile::modeNoTruncate | CFile::modeCreate);
            f.SeekToEnd();

            CTime tm = CTime::GetCurrentTime();
            f.WriteString(tm.Format("%d.%m.%y %H:%M:%S ") + "Connection lost\n");
            
            f.Close();

            this->vis_map_context->msglog.Add("Connection lost", clrsh_TechBlack, 30000);
        }
    } else {
        g_mousept.Update();

        if (g_NetStru1_local.GetClientsPktNum() == 0) {
            uint32_t tick = GetTickCount();
            if (std::abs((int)(tick - g_RemoteTimestamp)) > 1000) {
                g_NetStru1_local.SendServerTickFlush(1, 0);
                g_RemoteTimestamp = tick;
            }
        } else {
            if (g_CLlDriver.GetProvider() == PROVIDER_HAT_TCP) {
                // client 48eb54: on TCP, first fast-forward any backlog of more
                // than 3 sealed buffers (resetting the tick schedule each step),
                // then tick paced by last_tic_time + game_tic_time * (counter+1).
                if (g_NetStru1_local.GetClientsPktNum() > 3) {
                    while (g_NetStru1_local.GetClientsPktNum() > 3) {
                        this->game_tic_counter = 0;
                        this->last_tic_time = GetTickCount();

                        this->vis_map_context->ProcessPackets(100);
                        this->vis_root->MsgProc(VIS_MSG_WORLD_TICK, 0, 0);

                        g_mousept.Update();
                    }
                }

                while (this->last_tic_time + this->game_tic_time * (this->game_tic_counter + 1) <= GetTickCount()
                    && g_NetStru1_local.GetClientsPktNum() != 0) {
                    this->game_tic_counter++;

                    this->vis_map_context->ProcessPackets(100);
                    this->vis_root->MsgProc(VIS_MSG_WORLD_TICK, 0, 0);

                    g_mousept.Update();
                }
            } else {
                while(true) {
                    this->game_tic_counter++;
                    this->game_tic_counter &= 0xf;

                    if (this->game_tic_counter == 0) {
                        g_NetStru1_local.UpdateConnStats();
                    }

                    this->vis_map_context->ProcessPackets(100);
                    this->vis_root->MsgProc(VIS_MSG_WORLD_TICK, 0, 0);

                    g_mousept.Update();

                    if (g_NetStru1_local.GetClientsPktNum() == 0) {
                        break;
                    }
                }
            }
            g_RemoteTimestamp = GetTickCount();
        }

        if (g_mousept.GetSelectState() == 0 && this->dialogsMask == DIALOG_MASK_INGAME) {
            if (g_mousept.GetX() == 0) {
                this->vis_map_context->ScrollMapX(-1);
            }

            if (g_mousept.GetY() == 0) {
                this->vis_map_context->ScrollMapY(-1);
            }

            if (g_mousept.GetX() >= g_ScreenSize.right - 2) {
                this->vis_map_context->ScrollMapX(1);
            }

            if (g_mousept.GetY() >= g_ScreenSize.bottom - 2) {
                this->vis_map_context->ScrollMapY(1);
            }
        }

        if (this->has_focus != 0) {
            if (ShouldRenderFrame()) {
                this->vis_root->MsgProc(VIS_MSG_FRAME_TICK, 0, 0);
            } else {
                Sleep(1);
            }
        }

        g_mousept.Update();
    }
}

// 48a543 (client: 48e7d0)
void MainWindow::SingleGameTimedIdle() {
    g_mousept.Update();

    //uint32_t ticks = timeGetTime();
    while (timeGetTime() >= this->last_tic_time + this->game_tic_time * (this->game_tic_counter + 1)) {
        if (this->game_tic_counter == 0) {
            this->last_tic_time = timeGetTime();
        }

        this->game_tic_counter++;
        this->game_tic_counter &= 0xf;

        g_Server->ServerTic();

        this->vis_map_context->ProcessPackets(SERVER_TICK);
        this->vis_root->MsgProc(VIS_MSG_WORLD_TICK, 0, 0);

        g_mousept.Update();

        //ticks = timeGetTime();
    }


    if (g_mousept.GetSelectState() == 0 && this->dialogsMask == DIALOG_MASK_INGAME) {
        bool scroll = false;

        if (g_mousept.GetX() == 0) {
            this->vis_map_context->ScrollMapX(-1);
            scroll = true;
        }


        if (g_mousept.GetY() == 0) {
            this->vis_map_context->ScrollMapY(-1);
            scroll = true;
        }

        if (g_mousept.GetX() >= g_ScreenSize.right - 2) {
            this->vis_map_context->ScrollMapX(1);
            scroll = true;
        }

        if (g_mousept.GetY() >= g_ScreenSize.bottom - 2) {
            this->vis_map_context->ScrollMapY(1);
            scroll = true;
        }

        if (scroll) {
            this->vis_minimap->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        }
    }

    if (this->has_focus != 0) {
        if (ShouldRenderFrame()) {
            this->vis_root->MsgProc(VIS_MSG_FRAME_TICK, 0, 0);
        } else {
            Sleep(1);
        }
    }

    g_mousept.Update();
}

// 48a3a2 (client: 48e62f)
void MainWindow::SingleGameIdle() {
    g_mousept.Update();

    g_Server->ServerTic();

    this->vis_map_context->ProcessPackets(SERVER_TICK);

    this->vis_root->MsgProc(VIS_MSG_WORLD_TICK, 0, 0);

    this->game_tic_counter++;
    g_mousept.Update();


    if (g_mousept.GetSelectState() == 0 && this->dialogsMask == DIALOG_MASK_INGAME) {
        bool scroll = false;

        if (g_mousept.GetX() == 0) {
            this->vis_map_context->ScrollMapX(-1);
            scroll = true;
        }

        if (g_mousept.GetY() == 0) {
            this->vis_map_context->ScrollMapY(-1);
            scroll = true;
        }

        if (g_mousept.GetX() >= g_ScreenSize.right - 2) {
            this->vis_map_context->ScrollMapX(1);
            scroll = true;
        }

        if (g_mousept.GetY() >= g_ScreenSize.bottom - 2) {
            this->vis_map_context->ScrollMapY(1);
            scroll = true;
        }

        if (scroll) {
            this->vis_minimap->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        }
    }

    if (this->has_focus != 0 && ShouldRenderFrame()) {
        this->vis_root->MsgProc(VIS_MSG_FRAME_TICK, 0, 0);
        #ifndef A2CLIENT_PATCH
        SaveScreenshot();
        #endif
    }

    g_mousept.Update();
}

// 49172d (client: 495dd8)
void MainWindow::StartHatDedicatedServer() {
    //CHECK IN Allods2.exe
    this->sessionMode = SESSION_SERVER;
    g_NetStru1_main.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_main);
#ifdef A2SERVER_PATCH
    Printf("[tcp] StartHatDedicatedServer (pid=%lu, server_id=%u): initializing TCP/IP (ip_address=\"%s\", max_players=%u, name=\"%s\")",
           GetCurrentProcessId(),
           g_ServerConfig.server_id,
           (const char*)g_ServerConfig.ip_address,
           g_ServerConfig.max_players,
           (const char*)this->m_GameSession.character_name);
    int32_t reset_ok = g_CLlDriver.ResetProvider(PROVIDER_HAT_TCP);
    if (reset_ok == 0) {
        Printf("[tcp] StartHatDedicatedServer: ResetProvider(PROVIDER_HAT_TCP) failed");
    }
#else
    g_CLlDriver.ResetProvider(PROVIDER_HAT_TCP);
#endif

    CLlAddress addr;
#ifdef A2CLIENT
    strcpy(addr.address, "0.0.0.0");
    char* ip_arg = strstr(AfxGetApp()->m_lpCmdLine, "-ip\"");
    if (ip_arg != nullptr) {
        char* ip_end = strstr(ip_arg + 4, "\"");
        if (ip_end != nullptr) {
            memset(addr.address, 0, sizeof(addr.address));
            int32_t len = (int32_t)(ip_end - (ip_arg + 4));
            if (len >= 0xff) {
                len = 0xff;
            }
            strncpy(addr.address, ip_arg + 4, len);
        }
    }
#else
    strcpy(addr.address, g_ServerConfig.ip_address);
#endif

    if (g_CLlDriver.StartServer(g_ServerConfig.max_players, this->m_GameSession.character_name, &addr) == 0) {
#ifdef A2CLIENT
        VisMessageBoxWithList* mbox = new VisMessageBoxWithList(1, 0x40, 100, 0x17c, 0x252, txt_patch.GetLine(2), nullptr, 0);
        this->ModalScreen(mbox);
        this->PostMessage(WM_CLOSE, 0, 0);
        return;
#else
#ifdef A2SERVER_PATCH
        Printf("Error: Error initializing TCP/IP connection (pid=%lu, server_id=%u, ip_address=\"%s\", max_players=%u, reset_provider=%d)",
               GetCurrentProcessId(),
               g_ServerConfig.server_id,
               (const char*)g_ServerConfig.ip_address,
               g_ServerConfig.max_players,
               reset_ok);
        Config::ExitingCleanly = true;
#else
        AfxMessageBox("Error initializing TCP/IP connection", 0, 0);
#endif
        exit(1);
#endif
    }

#ifdef A2CLIENT
    this->StartServerSession(0);
#else
    if (this->StartServerSession(0) != 0) {
        AfxMessageBox("Missing or invalid world.res", 0, 0);
#ifdef A2SERVER_PATCH
        Config::ExitingCleanly = true;
#endif
        exit(1);
    }
#endif

    PostMessage(MAIN_MSG_SELECT_MAP, 0, 0);
    PasswordManager::manager.OpenFile("passbase.txt");
}

// 50260a (client: 4fc408)
void MainWindow::SpawnScenarioMissionUnits(int32_t id, const CDWordArray& array) {
    for (int i = 0; i < array.GetSize(); i++) {
        uint16_t uid = array[i];

        int32_t unit_info_id = g_GameDataRes.FindHumanByServerId(uid * 10 + 10000);
        bool not_human = unit_info_id == 0;
        if (not_human) {
            unit_info_id = g_GameDataRes.FindMonsterByServerId(uid * 10 + 10000);
        }

        for (int j = 1; j < 10; j += 1) {
            int32_t id_variant;
            if (not_human) {
                id_variant = g_GameDataRes.FindMonsterByServerId(uid * 10 + 10000 + j);
            } else {
                id_variant = g_GameDataRes.FindHumanByServerId(uid * 10 + 10000 + j);
            }

            if (id_variant > 0) {
                int32_t tmp_id;
                if (not_human) {
                    tmp_id = g_GameDataRes.FindMonsterByServerId(uid * 10 + 9998 + id / 10);
                } else {
                    tmp_id = g_GameDataRes.FindHumanByServerId(uid * 10 + 9998 + id / 10);
                }

                if (tmp_id != 0) {
                    unit_info_id = tmp_id;
                }

break;
            }
        }

        Unit* unit;
        if (not_human) {
            unit = new Unit(g_GameDataRes.monsters[unit_info_id].name);
        } else {
            unit = new Human(g_GameDataRes.humans[unit_info_id].name, 0, nullptr);
        }

        unit->server_id = array[i];
        unit->building_id = g_buildingIdSet.AllocBit() & 0xffff;

        Player* pl = g_PlayersList->GetHead();
        unit->pOwner = pl;

        pl->unit_list->AddTail(unit);

        Group* grp = new Group();

        pl->group_list->groups.AddTail(grp);

        grp->AddUnit(unit);
        g_World->ResetUnitToHold(unit);
        g_World->ProcessAnimateDeadGroup(grp);
        g_NetStru1_main.SendUnitUpdate(unit, unit->pOwner, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    }

    g_NetStru1_main.SendTickPacket(nullptr);
    g_NetStru1_main.SendAllData();
}


// 49057b (client: none)
int32_t MainWindow::RunModalLoopServer() {
    MSG msg;

    LockBackSurface();
    FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    //Connection to hat in process...
    g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, txt_patch.GetLine(124), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
    UnlockBackSurface();
    FlushScreen();

    this->sessionMode = SESSION_SINGLEPLAYER;

    g_NetStru1_local.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_local);
    g_CLlDriver.ResetProvider(PROVIDER_HAT_TCP);

    if (strstr(afxCurrentWinApp->m_lpCmdLine, "-timeout")) {
        g_CLlDriver.SetTimeout(g_CmdTimeout);
    }

    CLlAddress local_224;
    strcpy(local_224.address, "0.0.0.0");

    int local_230 = g_CLlDriver.PrepareForConnect(this->hat_settings.hatprogip, &local_224);
    if (local_230) {
        local_230 = g_CLlDriver.Connect(this->m_GameSession.character_name, nullptr);
    }

    if (local_230 == 0) {
        g_CLlDriver.Close();

        this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(19), nullptr, 0));
        PostMessage(WM_CLOSE, 0, 0);

        return 0;
    }

    g_NetStru1_local.ProcessConnections();

    g_NetStru1_local.SendHatCredentials(this->hat_settings.login, this->hat_settings.password, this->hat_settings.deathmatch);
    this->net_session.hat_id = 0;

    uint32_t start_time = timeGetTime();
    g_GameStatusCode = SESSION_ERROR_NONE;
    while(this->net_session.hat_id == 0) {
        if (PeekMessageA(&msg, nullptr, 0, 0, 1) != 0) {
            if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                return 0;
            }

            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_NetStru1_local.GetClientsPktNum() == 0) {
            if (g_CmdTimeout < timeGetTime() - start_time) {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0));
                PostMessage(WM_CLOSE, 0, 0);
                return 0;
            }

            g_mousept.Update();
        } else if (this->vis_map_context->ProcessPackets(100) == 0) {
            this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
            PostMessage(WM_CLOSE, 0, 0);
            return 0;
        }
    }

    LockBackSurface();
    FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, txt_patch.GetLine(125), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
    UnlockBackSurface();
    FlushScreen();

    this->m_GameSession.RefreshCharacterRosterFiles(0);

    for (int j = 0; j < this->m_GameSession.hat_char_ids.GetSize(); j++) {
        HatCharId& curid = this->m_GameSession.hat_char_ids[j];

        bool has_file = false;

        for (int k = 0; k < this->m_GameSession.characterRosterHatId.GetSize(); k++) {
            if (curid.id == this->m_GameSession.characterRosterHatId[k].id) {
                has_file = true;
                break;
            }
        }

        if (!has_file) {
            g_NetStru1_local.SendHatCharId(this->m_GameSession.hat_char_ids[j]);
            g_GameStatusCode = SESSION_ERROR_NONE;

            while (true) {
                if (PeekMessageA(&msg, nullptr, 0, 0, 1) != 0) {
                    if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                        PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                        return 0;
                    }

                    TranslateMessage(&msg);
                    DispatchMessageA(&msg);
                }

                if (g_NetStru1_local.GetClientsPktNum() != 0) {
                    if (this->vis_map_context->ProcessPackets(100) == 0) {
                        this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(17), nullptr, 0));
                        PostMessage(WM_CLOSE, 0, 0);
                        return 0;
                    }
                    break;
                }

                if (g_CmdTimeout < timeGetTime() - start_time) {
                    this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0));
                    PostMessage(WM_CLOSE, 0, 0);
                    return 0;
                }
                g_mousept.Update();
            }
        }

        LockBackSurface();
        FillRectColorSimple(0, g_ScreenSize.bottom / 2 + 20, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 40, 0);

        CString local_260;
        local_260.Format("%d / %d", j, this->m_GameSession.hat_char_ids.GetSize());
        g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2 + 20, local_260, CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
        UnlockBackSurface();
        FlushScreen();
    }
    return 1;
}


// server: none (client: 4949cd)
int32_t MainWindow::RunModalLoopClient() {
    MSG msg;

#if defined(A2CLIENT_PATCH) && defined(A2TANGAR_HAT)
    if (tangar_cfg::autoupdate) {
        if (!tangar_client::RunAutoUpdater(this)) {
            return 0;
        }
    } else {
        log_format("[autoupdate] Skipped on HAT connect (autoupdate = false in config)\n");
    }
#endif
#ifdef A2CLIENT_PATCH
    tangar_client::EnsureFileHashes();
#endif

    LockBackSurface();
    FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    //Connection to hat in process...
    g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, txt_patch.GetLine(124), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
    UnlockBackSurface();
    FlushScreen();

    this->sessionMode = SESSION_SINGLEPLAYER;

    g_NetStru1_local.SetLLDriver(&g_CLlDriver);
    g_CLlDriver.SetHlDriver(&g_NetStru1_local);
    g_CLlDriver.ResetProvider(PROVIDER_HAT_TCP);

    if (strstr(afxCurrentWinApp->m_lpCmdLine, "-timeout")) {
        g_CLlDriver.SetTimeout(g_CmdTimeout);
    }

    CLlAddress local_224;
    strcpy(local_224.address, "0.0.0.0");

#ifdef A2CLIENT_PATCH
    // Tangar HATENT_url_connect (494AE4): connect to the -hat address
    // instead of the dialog setting.
    netlog::logf("EVT", "connecting to hat addr='%s'", (const char*)tangar_cfg::HatAddress());
    int local_230 = g_CLlDriver.PrepareForConnect((char*)tangar_cfg::HatAddress(), &local_224);
#else
    int local_230 = g_CLlDriver.PrepareForConnect(this->hat_settings.hatprogip, &local_224);
#endif
    if (local_230) {
        local_230 = g_CLlDriver.Connect(this->m_GameSession.character_name, nullptr);
    }
    netlog::logf("EVT", "hat connect result=%d", local_230);

    if (local_230 == 0) {
        g_CLlDriver.Close();

        this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(19), nullptr, 0));
        return 0;
    }

    g_NetStru1_local.ProcessConnections();

    g_NetStru1_local.SendHatCredentials(this->hat_settings.login, this->hat_settings.password, this->hat_settings.deathmatch);

    this->net_session.hat_id = 0;
    this->net_session.connect_address.Empty();

    uint32_t start_time = timeGetTime();
    g_GameStatusCode = SESSION_ERROR_NONE;

    while (this->net_session.hat_id == 0) {
        if (PeekMessageA(&msg, nullptr, 0, 0, 1) != 0) {
            if (msg.message == WM_QUIT) {
#ifdef A2CLIENT_PATCH
                PostQuitMessage(msg.wParam);
#endif
                return 0;
            }

            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_NetStru1_local.GetClientsPktNum() == 0) {
            if (g_CmdTimeout < timeGetTime() - start_time) {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0));
                return 0;
            }

            g_mousept.Update();
        } else if (this->vis_map_context->ProcessPackets(100) == 0) {
            this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
            return 0;
        }

        if (this->net_session.hat_id == -1) {
            VisScreen* scr = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(16), nullptr, 4);
            this->ModalScreen(scr);
            if (scr->GetCloseCode() == VIS_MSG_BOX_OK) {
                g_NetStru1_local.SendHatSessionConfirm();
                this->net_session.hat_id = 0;
                this->net_session.connect_address.Empty();
                start_time = timeGetTime();
                g_GameStatusCode = SESSION_ERROR_NONE;
            } else {
                return 0;
            }
        }
    }

    return 1;
}

#ifdef A2CLIENT
// server: none (client: 494f53)
int32_t MainWindow::ClientRefreshUpdateCharacters() {
    MSG msg;

    LockBackSurface();
    FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    //Update chars in process...
    g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, txt_patch.GetLine(125), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
    UnlockBackSurface();
    FlushScreen();

#ifdef A2CLIENT_PATCH
    // Keep up to 24 character requests (24 * 22 = 528 bytes, < 1 TCP MSS) in flight
    // concurrently so network RTT is paid once instead of per character.
    constexpr int32_t kMaxInFlight = 24;

    this->m_GameSession.pending_hat_downloads.RemoveAll();

    int32_t total = this->m_GameSession.hat_char_ids.GetSize();
    int32_t sent = 0;
    int32_t received = 0;

    while (sent < total && sent < kMaxInFlight) {
        g_NetStru1_local.SendHatCharId(this->m_GameSession.hat_char_ids[sent]);
        sent++;
    }

    uint32_t start_time = timeGetTime();
    uint32_t last_draw_time = 0;
    CRect progress_rect(0, g_ScreenSize.bottom / 2 + 16, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 48);

    while (received < total) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage(msg.wParam);
                return 0;
            }

            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        bool made_progress = false;
        while (received < total && g_NetStru1_local.GetClientsPktNum() != 0) {
            g_GameStatusCode = SESSION_ERROR_NONE;
            if (this->vis_map_context->ProcessPackets(SERVER_TICK) == 0 || g_GameStatusCode != SESSION_ERROR_NONE) {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(17), nullptr, 0));
                this->PostMessage(WM_CLOSE, 0, 0);
                return 0;
            }

            received++;
            made_progress = true;
            start_time = timeGetTime();

            if (sent < total) {
                g_NetStru1_local.SendHatCharId(this->m_GameSession.hat_char_ids[sent]);
                sent++;
            }
        }

        if (made_progress) {
            if (received == total || start_time - last_draw_time >= 33) {
                last_draw_time = start_time;

                LockBackSurface();
                FillRectColorSimple(0, g_ScreenSize.bottom / 2 + 16, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 48, 0);

                CString str;
                str.Format("%d / %d", received, total);

                g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2 + 20, str, CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
                UnlockBackSurface();
                gfxFlushRect(progress_rect);
            }
            continue;
        }

        if (g_CmdTimeout < timeGetTime() - start_time) {
            this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0));
            this->PostMessage(WM_CLOSE, 0, 0);
            return 0;
        }
        g_mousept.Update();
    }

    for (int32_t i = 0; i < this->m_GameSession.pending_hat_downloads.GetSize(); i++) {
        g_NetStru1_local.SendHatCharRequest(this->m_GameSession.pending_hat_downloads[i]);
    }
    this->m_GameSession.pending_hat_downloads.RemoveAll();
    return 1;
#else
    m_GameSession.RefreshCharacterRosterFiles(0);
    m_GameSession.pending_hat_downloads.RemoveAll();

    for (int i = 0; i < m_GameSession.hat_char_ids.GetSize(); i++) {
        HatCharId hid = m_GameSession.hat_char_ids[i];
        g_NetStru1_local.SendHatCharId(hid);
        g_GameStatusCode = SESSION_ERROR_NONE;

        uint32_t start_time = timeGetTime();
        while (true) {
            if (PeekMessageA(&msg, nullptr, 0, 0, 1) != 0) {
                if (msg.message == WM_QUIT) {
                    return 0;
                }

                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }

            if (g_NetStru1_local.GetClientsPktNum() != 0) {
                if (this->vis_map_context->ProcessPackets(100) == 0) {
                    this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(17), nullptr, 0));
                    return 0;
                }
                break;
            }

            if (g_CmdTimeout < timeGetTime() - start_time) {
                this->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(18), nullptr, 0));
                return 0;
            }
            g_mousept.Update();
        }

        LockBackSurface();
        FillRectColorSimple(0, g_ScreenSize.bottom / 2 + 20, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 40, 0);
        
        CString str;
        str.Format("%d / %d", i, m_GameSession.hat_char_ids.GetSize());

        g_font1->DrawTextWithShadow(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2 + 20, str, CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
        UnlockBackSurface();
        FlushScreen();
    }

    for (int i = 0; i < m_GameSession.pending_hat_downloads.GetSize(); i++) {
        g_NetStru1_local.SendHatCharRequest(m_GameSession.pending_hat_downloads[i]);
    }
    m_GameSession.pending_hat_downloads.RemoveAll();
    return 1;
#endif
}
#endif

// 4e5466 (client: 4ea996)
int32_t MainWindow::CheckWebVersion(const CString& addr) {
    HINTERNET agent = InternetOpenA("RageOfMages2", 0, 0, 0, 0);
    if (!agent) {
        return 0;
    }

    CString tmp;
    for (int i = 0; i < addr.GetLength(); i++) {
        char chr = addr[i];
        if (chr == ' ') {
            tmp += '+';
        } else {
            tmp += chr;
        }
    }

    CString proto = tmp.Left(7);
    proto.MakeLower();

    if (proto != "http://") {
        tmp = "http://" + tmp;
    }

    HINTERNET url = InternetOpenUrlA(agent, tmp, nullptr, 0, INTERNET_FLAG_DONT_CACHE | INTERNET_FLAG_RELOAD, 0);
    if (!url) {
        InternetCloseHandle(agent);
        return 0;
    }

    static char buf[0x40000];
    DWORD readed = 0;

    // FIX (deliberate deviation from vanilla): the retail binary accumulates chunks
    // into the fixed 0x40000 buffer with no bounds check (see 4e5657-4e565d,
    // buf_pos += readed), writing past the buffer on responses larger than 256KB.
    // Cap each read at the remaining space and stop when the buffer is full — the
    // server-list parse below only needs a fraction of that.
    char* buf_pos = buf;
    while (true) {
        size_t remaining = sizeof(buf) - (buf_pos - buf);
        if (remaining == 0) {
            break;
        }

        if (!InternetReadFile(url, buf_pos, (DWORD)remaining, &readed)) {
            InternetCloseHandle(agent);
            return 0;
        }

        if (!readed) {
            break;
        }

        buf_pos += readed;
    }

    InternetCloseHandle(agent);

    g_WwwServerList.RemoveAll();
    if (!strstr(buf, "CURRENTCOUNT")) {
        return 0;
    }

    char *cursor = strchr(buf, '|');
    if (!cursor) {
        return 0;
    }

    cursor++;

    int nnum = atoi(cursor);

    cursor = strchr(buf, '\n');
    cursor++;
    cursor = strchr(cursor, '\n');
    cursor++;
    cursor = strchr(cursor, '\n');

    for (int i = 0; i < nnum; i++) {
        while (isprint(*cursor) == 0) {
            cursor++;
        }

        CString srv = '|';
        while(*cursor >= ' ') {
            srv += *cursor;
            cursor++;
        }

        g_WwwServerList.Add(srv);
    }

    return 1;
}

// 490eb3 (client: 4952fb)
int32_t MainWindow::LeaveServerMode() {

#ifdef A2CLIENT
    g_NetStru1_local.SendHatLogout();
#else
    g_NetStru1_main.SendHatLogout();
#endif
    g_GameStatusCode = SESSION_ERROR_NONE;

    uint32_t start_time = timeGetTime();
    while (true) {
        if (false) {
            return 1;
        }

        MSG msg;
        if (PeekMessageA(&msg, nullptr, 0, 0, 1) != 0) {
            if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                return 0;
            }

            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (g_NetStru1_local.GetClientsPktNum() != 0) {
            break;
        }

        if (timeGetTime() - start_time > g_CmdTimeout) {
            return 0;
        }

        g_mousept.Update();
    }

    int32_t res = this->vis_map_context->ProcessPackets(100);

    if (res != 0) {
        return res;
    }

    return 0;
}



// 491d8a (client: 4965e4)
void MainWindow::ShowNoCDIntro() {

    dialogsMask |= DIALOG_MASK_VIDEO;

    g_mousept.HideMouse();

#ifdef A2CLIENT_PATCH
    CBmp64* logo = new CBmp64(tangar_locale::gfx_logo_allods);
#else
    CBmp64* logo = new CBmp64("main\\graphics\\logo\\allods.bmp");
#endif

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);

    logo->Draw(vis_scr_rect.left, vis_scr_rect.top, 0, 0, 0);

    UnlockBackSurface();
    FlushScreen();

    delete logo;

    uint32_t start_time = timeGetTime();
    while(true) {
        MSG msg;
        if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (msg.message == WM_QUIT) {
                PostQuitMessage(static_cast<int>(msg.wParam));
                break;
            }
#endif
            if (msg.message == WM_QUIT || msg.message == WM_CLOSE || msg.message == WM_LBUTTONDOWN ||
                msg.message == WM_RBUTTONDOWN || msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (timeGetTime() - start_time > 5000)
            break;
    }

    dialogsMask &= ~DIALOG_MASK_VIDEO;

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    g_mousept.ShowMouse();
}


// 492193 (client: 4969e3)
int MainWindow::PlayIntroVideos() {
    music_player->OnEndTrack();

    if (!g_EnableVideo)
        return 0;

    dialogsMask |= DIALOG_MASK_VIDEO;

    g_mousept.Update();
    g_mousept.HideMouse();

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    int res = PlaySmackerVideo(m_hWnd, "video\\logos\\publisher.smk");
    if (res)
        res = PlaySmackerVideo(m_hWnd, "video\\logos\\nival.smk");

    dialogsMask &= ~DIALOG_MASK_VIDEO;

    g_mousept.ShowMouse();

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    return res;
}



// 49248a (client: 496cd5)
CGameSession::CGameSession() {
    //fields init in defination
    strcpy(this->character_name, "Self");
}

// 4960f0 (client: 49a430)
CGameSession::~CGameSession() {
}

// 493ffe (client: 498ac8)
int CGameSession::SubmitCharacterSetupAndWaitForSelectedUnit() {
    g_GameStatusCode = SESSION_ERROR_NONE;

    MainWindow* wnd = (MainWindow*)AfxGetMainWnd();
#ifndef A2CLIENT
    if ((this->flags & 1) == 0 && wnd->sessionMode != SESSION_LOCAL_BATTLE) {
#else
    if ((this->flags & 1) == 0 && wnd->sessionMode != SESSION_LOCAL_BATTLE && (wnd->net_session.internet_game == 0 || wnd->hat_settings.ishat == 0)) {
#endif
        wnd->vis_map_context->SendRequestUnitUpdateFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex]);
    } else {
        wnd->vis_map_context->SendJoinMap();
    }

    if (wnd->sessionMode == SESSION_CLIENT || wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        g_Server->PumpNetwork();
    }

    uint32_t stime = timeGetTime();
    while (wnd->vis_map_context->my_unit == nullptr) {
        while (g_NetStru1_local.GetClientsPktNum() == 0) {
            MSG msg;

            if (PeekMessageA(&msg, NULL, 0, 0, 1) != 0) {
                if (msg.message == WM_QUIT) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                    PostQuitMessage(static_cast<int>(msg.wParam));
#endif
                    return 0;
                }
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }

            if (g_CmdTimeout < timeGetTime() - stime) {
                g_GameStatusCode = SESSION_ERROR_NO_LOGIN_CONFIRM;
                return 0;
            }

            g_mousept.Update();
            g_NetStru1_local.ProcessConnections();
        }

        if (wnd->vis_map_context->ProcessPackets(SERVER_TICK) == 0) {
            return 0;
        }

    }

    return 1;
}


// 493d8d (client: 498857)
void CGameSession::ResetCharacter() {
    MainWindow* wnd = (MainWindow*)AfxGetMainWnd();

    if (wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }

    CUnit* cu = wnd->vis_map_context->GetMyUnit();
    this->money = 1000;
    this->monster_killed = 0;
    this->player_killed = 0;
    this->death_count = 0;
    this->fragCount = 0;

    FileSectionBasicInfo local_40;
    local_40.id1 = this->sessionKeyPart1;
    local_40.id2 = this->sessionKeyPart2;
    local_40.hat_id = this->hat_id;

    strcpy(local_40.nick, this->character_name);

    local_40.character_class = this->type;

    this->face = cu->face;

    local_40.picture = this->face;
    local_40.main_sphere = this->main_sphere;
    local_40.flags = this->flags;
    local_40.color = this->color;

    FileSectionStats local_74;
    local_74.body = cu->stat_body;
    local_74.reaction = cu->stat_reaction;
    local_74.mind = cu->stat_mind;
    local_74.spirit = cu->stat_spirit;
    local_74.money = 1000;
    local_74.monster_kills = 0;
    local_74.player_kills = 0;
    local_74.frags = 0;
    local_74.deaths = 0;
    local_74.spells = cu->spells;
    local_74.active_spell = cu->active_spell;
    local_74.experience[0] = cu->experience_per_sphere[0];
    local_74.experience[1] = cu->experience_per_sphere[1];
    local_74.experience[2] = cu->experience_per_sphere[2];
    local_74.experience[3] = cu->experience_per_sphere[3];
    local_74.experience[4] = cu->experience_per_sphere[4];

    uint8_t buffer[2560];
    uint8_t* bufpos = buffer;

    for (int i = 0; i < 9; i++) {
        this->shortcuts[i].ToBuffer(&bufpos);
    }
    
    WritePlayerFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], &local_40, &local_74, wnd->vis_map_context->kill_stats.data(), &PacketUnitStateVec::Inst, nullptr, buffer, bufpos - buffer);
}


// 494687 (client: 499165)
void CGameSession::ResetUnitClass() {
    this->body = 0;
    this->main_sphere = 0;
    this->RecreateCUnit();
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
    // Display the actual starting stats that hat's CL_EnterServer will create:
    // Regular heroes start with 10/1/1/1, females with 7/1/1/1/,
    // solo/pure/legend (_,!,@) start with 1/1/1/1).
    const CharacterClassCode cls(static_cast<uint8_t>(this->type));
    const char kind = *this->character_name;
    const bool is_regular = kind != '_' && kind != '!' && kind != '@';
    const int32_t start_body = is_regular ? (cls.is_female ? 7 : 10) : 1;
    this->SetCharacterStats(start_body, 1, 1, 1, 0);
#endif
}


// 4941c0 (client: 498ca1)
void CGameSession::RecreateCUnit() {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    CUnit* cu = mwnd->vis_map_context->GetMyUnit();
    if (cu) {
        Human* hm = nullptr;
        switch (CharacterClassCode(static_cast<uint8_t>(this->type)).class_index) {
        default:
        case CharacterClassCode::CLASS_WARRIOR_MALE:
            hm = new Human("Start_MF", 1, nullptr);
            break;

        case CharacterClassCode::CLASS_MAGE_MALE:
            hm = new Human("Start_MM", 1, nullptr);
            break;
            
        case CharacterClassCode::CLASS_WARRIOR_FEMALE:
            hm = new Human("Start_FF", 1, nullptr);
            break;
            
        case CharacterClassCode::CLASS_MAGE_FEMALE:
            hm = new Human("Start_FM", 1, nullptr);
            break;
        }

        if (this->body != 0) {
            hm->body = this->body;
            hm->reaction = this->reaction;
            hm->mind = this->mind;
            hm->spirit = this->spirit;
            hm->RecalcStats();
            hm->face = (byte)this->face;
        }

        if (this->main_sphere == 0) {
            this->main_sphere = hm->main_sphere;
        }

#ifdef A2TANGAR_HAT
        hm->InitCreationSkills(this->main_sphere, 1);
#else
        hm->InitCreationSkills(this->main_sphere, 20);
#endif
        cu->CopyFromUnit(*hm);

        this->body = cu->stat_body = cu->body;
        this->reaction = cu->stat_reaction = cu->reaction;
        this->mind = cu->stat_mind = cu->mind;
        this->spirit = cu->stat_spirit = cu->spirit;

        this->face = cu->face;

        delete hm;
    }
}


// 492c66 (client: 497585)
void CGameSession::LoadCharacterRosterEntry(int32_t idx) {
    this->selectedCharacterRosterFileIndex = idx;

    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    CUnit* unit = mwnd->vis_map_context->GetMyUnit();

    if (unit == nullptr) {
        unit = new CUnit();
        unit->InitState(1, 1, 0, 0, 0, mwnd->vis_map_context->map_players[0], 0, 0, 0, 1);
        mwnd->vis_map_context->objects[1] = unit;
        mwnd->vis_map_context->my_unit = unit;
        mwnd->vis_map_context->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    }

    if (idx >= 0 && idx < this->characterRosterFilePaths.GetSize()) {
        CFile f(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], CFile::modeRead);

        FileSectionStats* stats = nullptr;
        FileSectionBasicInfo* basic = nullptr;
        uint8_t* kills = nullptr;
        PacketUnitStateVec* equip = nullptr;
        PacketUnitStateVec* inv = nullptr;
        uint8_t* sec40a = nullptr;
        uint32_t size_40a = 0;
        if (ParsePlayerFile(&f, &basic, &stats, &kills, &equip, &inv, &sec40a, &size_40a) != 0 && basic != nullptr && stats != nullptr) {
            strcpy(this->character_name, basic->nick);

            memset(unit->unit_name, 0, 12);

            char* delim = strchr(this->character_name, '|');
            if (delim == NULL) {
                memcpy(unit->unit_name, this->character_name, 11);
                unit->clan_name[0] = 0;
            } else {
                memcpy(unit->unit_name, this->character_name, delim - this->character_name);
                memcpy(unit->clan_name, delim + 1, 12);
            }

            this->type = basic->character_class;
            this->main_sphere = basic->main_sphere;
            this->flags = basic->flags;
            this->color = basic->color;
            this->hat_id = basic->hat_id;

            this->sessionKeyPart1 = basic->id1;
            this->sessionKeyPart2 = basic->id2;

            this->money = stats->money;
            this->monster_killed = stats->monster_kills;
            this->player_killed = stats->player_kills;
            this->death_count = stats->deaths;
            this->fragCount = stats->frags;

            Human* hum;
            switch (CharacterClassCode(static_cast<uint8_t>(this->type)).class_index) {
            default:
            case CharacterClassCode::CLASS_WARRIOR_MALE:
                hum = new Human("Start_MF", 1, nullptr);
                break;
            case CharacterClassCode::CLASS_MAGE_MALE:
                hum = new Human("Start_MM", 1, nullptr);
                break;
            case CharacterClassCode::CLASS_WARRIOR_FEMALE:
                hum = new Human("Start_FF", 1, nullptr);
                break;
            case CharacterClassCode::CLASS_MAGE_FEMALE:
                hum = new Human("Start_FM", 1, nullptr);
                break;
            }

            this->body = stats->body;
            hum->body = this->body;

            this->reaction = stats->reaction;
            hum->reaction = this->reaction;

            this->mind = stats->mind;
            hum->mind = this->mind;

            this->spirit = stats->spirit;
            hum->spirit = this->spirit;

            this->face = basic->picture;
            hum->face = this->face;

            hum->experience_per_sphere[0] = stats->experience[0];
            hum->experience_per_sphere[1] = stats->experience[1];
            hum->experience_per_sphere[2] = stats->experience[2];
            hum->experience_per_sphere[3] = stats->experience[3];
            hum->experience_per_sphere[4] = stats->experience[4];

            int32_t maxlvl = 0;

            for (int i = 1; i < 6; i++) {
                hum->hit_values.skill_levels[i] = ExperienceTable::GetLevel(hum->experience_per_sphere[i - 1]);

                if (hum->hit_values.skill_levels[i] > maxlvl) {
                    maxlvl = hum->hit_values.skill_levels[i];
                }
            }

            for (int i = 1; i < 6; i++) {
                hum->base_hit_values.skill_levels[i] = hum->hit_values.skill_levels[i];
            }

            if (maxlvl >= 96) {
                this->skill_tier1 = 4;
            } else if (maxlvl >= 76) {
                this->skill_tier1 = 3;
            } else if (maxlvl >= 51) {
                this->skill_tier1 = 2;
            } else {
                this->skill_tier1 = 1;
            }

            if (maxlvl >= 90) {
                this->skill_tier2 = 4;
            } else if (maxlvl >= 51) {
                this->skill_tier2 = 3;
            } else if (maxlvl >= 26) {
                this->skill_tier2 = 2;
            } else {
                this->skill_tier2 = 1;
            }

#ifdef A2CLIENT
            if (static_cast<uint32_t>(this->hat_id) == 0xbabad0d0u) {
                this->skill_tier1 = 1;
                this->skill_tier2 = 4;
            }
#endif

            hum->experience = 0;

            for (int i = 1; i < 6; i++) {
                hum->experience += hum->experience_per_sphere[i - 1];
            }

            hum->RecalcStats();

#ifdef A2CLIENT_PATCH
            if (equip != nullptr && (equip->mode & 0x7f) != ITEM_LIST_INVENTORY) {
#else
            if (equip != nullptr) {
#endif
                uint8_t* eq_data = equip->data;
#ifdef A2CLIENT_PATCH
                const uint8_t* eq_end = eq_data + equip->data_size;
#endif

                hum->UnequipAll();

                if (hum->weapon) {
                    hum->inventory->PutItemIntoBagAtDefault(hum->Unequip(hum->weapon));
                }

                if (hum->shield) {
                    hum->inventory->PutItemIntoBagAtDefault(hum->Unequip(hum->shield));
                }

                if (hum->inventory) {
                    delete hum->inventory;
                }

                hum->inventory = new Inventory();
#ifdef A2CLIENT_PATCH
                for (int i = 1; i < 13 && eq_data + 3 <= eq_end; i++) {
                    ItemId peek_id = *reinterpret_cast<const uint16_t*>(eq_data);
                    if (peek_id != ItemId::NONE) {
                        void* known = nullptr;
                        if (peek_id >= ItemId::GOLD_PSEUDO_MIN || g_ItemNamePktMap.Lookup(peek_id, known) == 0) {
                            break;
                        }
                        ItemWireFlags peek_flags = eq_data[2];
                        size_t need = 3;
                        if (!peek_flags.is_compact_count) {
                            need += peek_flags.has_magic_effects ? (4 + 2 * static_cast<size_t>(peek_flags.effect_pair_count)) : 2;
                        }
                        if (static_cast<size_t>(eq_end - eq_data) < need) {
                            break;
                        }
                    }
#else
                for (int i = 1; i < 13; i++) {
#endif
                    Item* itm = ReadItem(&eq_data);

                    if (itm->item_id != 0) {
                        hum->UseItemOrStash(itm);
                    }
                }
            }

            unit->CopyFromUnit(*hum);

            unit->stat_body = stats->body;
            unit->stat_reaction = stats->reaction;
            unit->stat_mind = stats->mind;
            unit->stat_spirit = stats->spirit;

            unit->map_player = mwnd->vis_map_context->map_players[0];

            if (sec40a != nullptr) {
                for (int i = 0; i < 9; i++) {
                    this->shortcuts[i].LoadFromBuffer(&sec40a);
                }
            }
        }
    }
}

// 493ab6 (client: 498483)
void CGameSession::InitializeNewCharacterSession(int tp, const char* name) {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();

    this->hat_id = mwnd->net_session.hat_id;

    if (name) {
        strcpy(this->character_name, name);
        this->type = tp;
    }

    LARGE_INTEGER k;
    if (QueryPerformanceCounter(&k) == 0) {
        this->sessionKeyPart2 = k.HighPart;
        this->sessionKeyPart1 = timeGetTime();
    }
    else {
        this->sessionKeyPart2 = k.HighPart;
        this->sessionKeyPart1 = k.LowPart;
    }

    this->characterRosterNames.InsertAt(this->characterRosterNames.GetSize() - 1, this->character_name);

    CString fname;
    fname.Format("%u%u.a2c", this->sessionKeyPart1, this->sessionKeyPart2);
    this->characterRosterFilePaths.Add(fname);

    this->selectedCharacterRosterFileIndex = this->characterRosterFilePaths.GetSize() - 1;

    this->flags = 1;

    mwnd->vis_map_context->kill_stats.fill(0);

    if (mwnd->vis_map_context->GetMyUnit() == nullptr) {
        CUnit* cunit = new CUnit();
        cunit->InitState(1, 1, 0, 0, 0, mwnd->vis_map_context->map_players[0], 0, 0, 0, 1);

        mwnd->vis_map_context->objects[1] = cunit;
        mwnd->vis_map_context->my_unit = cunit;
    }

    this->skill_tier2 = 1;
    this->skill_tier1 = 1;
    this->main_sphere = 0;

    this->RecreateCUnit();
}

// 49381c (client: 498167)
// Server version is bugged, we take the client version.
void CGameSession::SetNameAndColor(char* name) {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    CUnit* unit = mwnd->vis_map_context->GetMyUnit();

    CString str(name);
    CString clan(name);
    int32_t colon = str.Find(':');
    if (colon != -1) {
        str = str.Mid(colon + 1);
        clan = clan.Left(colon);
        this->color = atoi(str);
        if (this->color < 1 || this->color > 0x10) {
            this->color = 0;
        }
    }

    clan = clan.Left(11);
    strcpy(unit->clan_name, clan);

    this->characterRosterNames[this->selectedCharacterRosterFileIndex] = unit->unit_name;
    if (unit->clan_name[0] != '\0') {
        this->characterRosterNames[this->selectedCharacterRosterFileIndex] += '|';
        this->characterRosterNames[this->selectedCharacterRosterFileIndex] += unit->clan_name;
    }

    strcpy(this->character_name, this->characterRosterNames[this->selectedCharacterRosterFileIndex]);

    FileSectionBasicInfo info;
    memcpy(&info, &this->sessionKeyPart1, 8);
    info.hat_id = this->hat_id;
    strcpy(info.nick, this->characterRosterNames[this->selectedCharacterRosterFileIndex]);
    info.character_class = (uint8_t)this->type;
    this->face = unit->face;
    info.picture = (uint8_t)this->face;
    info.main_sphere = (uint8_t)this->main_sphere;
    info.flags = (uint8_t)this->flags;
    info.color = (uint8_t)this->color;

    WritePlayerFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], &info, nullptr, nullptr, nullptr, nullptr, nullptr, 0);
}

// 4946e0 (client: 4991ec)
void CGameSession::AutosaveCharacter() {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }

    if (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 && mwnd->hat_settings.deathmatch != 0)
        return;

    VisPlayingArea* map = mwnd->vis_map_context;
    CUnit* unit = map->GetMyUnit();

    if (this->flags & 1) {
        this->flags &= ~1;
    }

    FileSectionBasicInfo info;
    memcpy(&info, &this->sessionKeyPart1, 8);
    info.hat_id = this->hat_id;
    strcpy(info.nick, this->character_name);
    info.character_class = (uint8_t)this->type;
    this->face = unit->face;
    info.picture = (uint8_t)this->face;
    info.main_sphere = (uint8_t)this->main_sphere;
    info.flags = (uint8_t)this->flags;
    info.color = (uint8_t)this->color;

    FileSectionStats stats;
    stats.body = unit->stat_body;
    stats.reaction = unit->stat_reaction;
    stats.mind = unit->stat_mind;
    stats.spirit = unit->stat_spirit;
    stats.money = map->my_main_unit->gold;
    stats.monster_kills = this->monster_killed;
    stats.player_kills = this->player_killed;
    stats.frags = this->fragCount;
    stats.deaths = this->death_count;
    stats.spells = unit->spells;
    stats.active_spell = unit->active_spell;
    stats.experience[0] = unit->experience_per_sphere[0];
    stats.experience[1] = unit->experience_per_sphere[1];
    stats.experience[2] = unit->experience_per_sphere[2];
    stats.experience[3] = unit->experience_per_sphere[3];
    stats.experience[4] = unit->experience_per_sphere[4];

    WritePlayerFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], &info, &stats, nullptr, nullptr, nullptr, nullptr, 0);

    this->last_autosave_tick = GetTickCount();
}

// 4948b2 (client: 4993e7)
void CGameSession::SaveShortcuts() {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }

    VisPlayingArea* map = mwnd->vis_map_context;
    map->GetMyUnit();

    uint8_t buffer[2560];
    uint8_t* buf = buffer;
    for (int32_t i = 0; i < 9; i++) {
        this->shortcuts[i].ToBuffer(&buf);
    }

    WritePlayerFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], nullptr, nullptr, nullptr, nullptr, nullptr, buffer, buf - buffer);
}

// 493cd8 (client: 4986a3)
void CGameSession::DeleteSelectedCharacter() {
#ifdef A2CLIENT
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    if (mwnd->hat_settings.ishat && mwnd->net_session.internet_game) {
        HatCharId hid = characterRosterHatId[selectedCharacterRosterFileIndex];
        g_NetStru1_local.SendHatCharRequest(hid);

        for (int i = 0; i < hat_char_ids.GetSize(); i++) {
            if (hid.id == hat_char_ids[i].id) {
                hat_char_ids.RemoveAt(i);
                break;
            }
        }
    }
#endif

    DeleteFileA(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex]);
    this->characterRosterFilePaths.RemoveAt(this->selectedCharacterRosterFileIndex, 1);
    this->characterRosterNames.RemoveAt(this->selectedCharacterRosterFileIndex, 1);
    this->characterRosterHatId.RemoveAt(this->selectedCharacterRosterFileIndex, 1);
    if (this->selectedCharacterRosterFileIndex == 0) {
        this->selectedCharacterRosterFileIndex++;
    }
    this->LoadCharacterRosterEntry(this->selectedCharacterRosterFileIndex - 1);
}

// 494982 (client: 4994b7)
void CGameSession::SaveKillStats() {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }

    if (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 && mwnd->hat_settings.deathmatch != 0)
        return;

    VisPlayingArea* map = mwnd->vis_map_context;
    map->GetMyUnit();

    WritePlayerFile(this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex], nullptr, nullptr, map->kill_stats.data(), nullptr, nullptr, nullptr, 0);
}

// 494148 (client: 498c2a)
void CGameSession::SetCharacterStats(int32_t body, int32_t reaction, int32_t mind, int32_t spirit, int32_t main_sphere) {
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    CUnit* unit = mwnd->vis_map_context->GetMyUnit();

    this->body = body;
    this->reaction = reaction;
    this->mind = mind;
    this->spirit = spirit;
    if (main_sphere != 0) {
        this->main_sphere = main_sphere;
        unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    }
    this->RecreateCUnit();
}

// 420070 (client: 420ca0)
CString CGameSession::GetSelectedRosterPath() {
    if (this->selectedCharacterRosterFileIndex < this->characterRosterFilePaths.GetSize()) {
        return this->characterRosterFilePaths[this->selectedCharacterRosterFileIndex];
    }
    return CString();
}

// 4946ae (client: 49918c)
void CGameSession::AutosaveTick() {
    DWORD tick = GetTickCount();
#ifdef A2CLIENT
    MainWindow* mwnd = (MainWindow*)AfxGetMainWnd();
    if (mwnd->net_session.internet_game == 0 || mwnd->hat_settings.ishat == 0 || mwnd->hat_settings.deathmatch == 0)
#endif
    {
        if (15000 < tick - this->last_autosave_tick) {
            this->AutosaveCharacter();
        }
    }
}

// 4971a0 (client: 49ac10)
UserShortcut::UserShortcut() {
    this->SetNull();
}

// 41e493 (client: 41fd13)
UserShortcut::~UserShortcut() {
    if (this->mods_size) {
        if (this->mods) {
            free(this->mods);
        }

        this->mods_size = 0;
        this->mods = nullptr;
    }
}

// 4971c0 (client: 49ac30)
void UserShortcut::SetNull() {
    this->mods_size = 0;
    this->item_id = 0;
    this->kind = 0;
    this->mods = nullptr;
}

// 41e5ed (client: 41fe6d)
int UserShortcut::ToBuffer(uint8_t** buf) {
    uint8_t* data = *buf;
    *(uint16_t*)data = this->kind;
    data += 2;
    *(uint16_t*)data = this->item_id;
    data += 2;
    *(uint32_t*)data = this->mods_size;
    data += 4;
    if (this->mods_size) {
        memcpy(data, this->mods, this->mods_size);
        data += this->mods_size;
    }
    *buf = data;
    return 8 + this->mods_size;
}


// 41e3af (client: 41fc31)
int32_t UserShortcut::MatchesItem(TokenEntry* entry) {
    if (entry == nullptr) {
        return 0;
    }

    if (this->kind != 2 || this->item_id != entry->item_id) {
        return 0;
    }

    if (this->mods_size != entry->mods_size) {
        return 0;
    }

    const uint8_t* entry_mods = (const uint8_t*)entry->mods;
    for (uint32_t i = 0; i < this->mods_size; i++) {
        if (this->mods[i] != entry_mods[i]) {
            return 0;
        }
    }

    return 1;
}

// 41e343 (client: 41fbc5)
void UserShortcut::SetItem(TokenEntry* entry) {
    this->kind = 2;
    this->item_id = entry->item_id;
    this->mods_size = entry->mods_size;

    if (this->mods_size != 0) {
        this->mods = (uint8_t*)malloc(this->mods_size);
        memcpy(this->mods, entry->mods, this->mods_size);
    }
}

// 41e456 (client: 41fcd6)
int32_t UserShortcut::IsSpellShortcut(short spell_id) {
    if (this->kind == 1 && this->item_id == (uint16_t)spell_id) {
        return 1;
    }
    return 0;
}

// 41e323 (client: 41fba5)
void UserShortcut::SetSpell(short spell_id) {
    this->kind = 1;
    this->item_id = spell_id;
}

// 41e4d3 (client: 41fd53)
void UserShortcut::WriteToFile(CFile* f) {
    f->Write(&this->kind, 2);
    f->Write(&this->item_id, 2);
    f->Write(&this->mods_size, 4);
    if (this->mods_size != 0) {
        f->Write(this->mods, this->mods_size);
    }
}

// 41e53b (client: 41fdbb)
void UserShortcut::ReadFromFile(CFile* f) {
    if (this->mods_size != 0) {
        if (this->mods) {
            free(this->mods);
        }

        this->mods = nullptr;
        this->mods_size = 0;
    }

    f->Read(&this->kind, 2);
    f->Read(&this->item_id, 2);
    f->Read(&this->mods_size, 4);

    if (this->mods_size != 0) {
        this->mods = (uint8_t *)malloc(this->mods_size);
        f->Read(this->mods, this->mods_size);
    }
}


// 41e689 (client: 41ff09)
void UserShortcut::LoadFromBuffer(uint8_t** buf) {
    uint8_t* data = *buf;

    if (this->mods_size != 0) {
        if (this->mods != nullptr) {
            free(this->mods);
        }

        this->mods = nullptr;
        this->mods_size = 0;
    }

    this->kind = *(uint16_t*)data;
    data += 2;
    this->item_id = *(uint16_t*)data;
    data += 2;
    this->mods_size = *(uint32_t*)data;
    data += 4;

    if (this->mods_size != 0) {
        this->mods = (uint8_t*)malloc(this->mods_size);
        memcpy(this->mods, data, this->mods_size);
        data += this->mods_size;
    }

    *buf = data;
}
