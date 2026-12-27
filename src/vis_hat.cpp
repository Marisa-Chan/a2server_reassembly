#include <winsock2.h>
#include "director.h"
#include <ws2tcpip.h>
#include "core/time_util.h"

#include "server.h"
#include "main_window.h"
#include "gfx.h"
#include "mouse.h"
#include "file.h"
#include "game_app.h"
#include "quest_map.h"
#include "quest.h"
#include "ingame.h"
#include "util.h"
#include "resource.h"
#include "spell.h"
#include "players_list.h"
#include "player.h"
#include "unit.h"
#include "unit_list.h"
#include "buildings_list.h"
#include "packet.h"
#include "vis_hat.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "gfx_sprite_gl3.h"
#include "gfx_terrain_gl3.h"
#include "gfx_render_pipeline.h"
#include "patch/flags.h"

#if defined(A2CLIENT) || defined(A2TANGAR_HAT)
#include "patch/stats_level.h"
#include "patch/client_config.h"
#endif

// HatBrowserProgress implementation (struct declared in net.h)

// server: none (client: 4b18c0)
HatBrowserProgress::HatBrowserProgress() {
    recv_addr_len = sizeof(send_addr);
    timeout = 1000;
    addr.S_un.S_addr = 0;
    send_serial = 0;
    sock = INVALID_SOCKET;
    wsa_started = 0;
    timestamp = 0;
    min_rtt = 10000;
    last_rtt = 0;
    max_rtt = 0;
    last_rtt = 0;
    total_rtt = 0;
    recv_serial = 0;
    this->timeouts = 0;
    this->error = 0;

    if (WSAStartup(0x101, &wsa) == 0) {
        send_buf.resize(0x400);
        recv_buf.resize(0x400);
        if (send_buf.empty() || recv_buf.empty()) {
            error = -5;
        }
        else {
            wsa_started = 1;
        }
    }
    else {
        error = -1;
    }
}

// server: none (client: 4b1a22)
HatBrowserProgress::~HatBrowserProgress() {
    if (this->wsa_started != 0) {
        if (this->sock != INVALID_SOCKET) {
            closesocket(this->sock);
        }
        WSACleanup();
    }
}


// server: none (client: 4b1a9b) - resolve host, open the ICMP socket, arm the session
void HatBrowserProgress::Init(const char* hst) {
    if (wsa_started == 0)
        return;

    active = 0;

    this->cs.lock();

    this->min_rtt = 1000;
    this->last_rtt = 0;
    this->max_rtt = 0;
    this->total_rtt = 0;
    this->recv_serial = 0;
    this->timeouts = 0;
    this->error = 0;

    this->cs.unlock();

    if (sock != INVALID_SOCKET)
        closesocket(sock);
    
    sock = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sock == INVALID_SOCKET) {
        error = -2;
        return;
    }

    err = setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, 4);
    if (err == -1) {
        error = -3;
        return;
    }

    timeout = 1000;
    err = setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, 4);
    if (err == -1) {
        error = -3;
        return;
    }

    memset(&this->send_addr, 0, sizeof(this->send_addr));

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    this->host_ent = nullptr;
    if (GetAddrInfo(hst, nullptr, &hints, &this->host_ent) == 0 && this->host_ent != nullptr) {
        this->send_addr.sin_addr = ((sockaddr_in*)this->host_ent->ai_addr)->sin_addr;
        this->send_addr.sin_family = this->host_ent->ai_family;
        FreeAddrInfo(this->host_ent);
        this->host_ent = nullptr;
    } else {
        if (this->host_ent != nullptr) {
            FreeAddrInfo(this->host_ent);
            this->host_ent = nullptr;
        }
        if (inet_pton(AF_INET, hst, &this->addr.S_un) != 1) {
            this->addr.S_un.S_addr = INADDR_NONE;
            this->error = -4;
            return;
        }
        this->send_addr.sin_addr.S_un = this->addr.S_un;
        this->send_addr.sin_family = AF_INET;
    }

    static char addrbuf[INET_ADDRSTRLEN+1];
    inet_ntop(AF_INET, &(send_addr.sin_addr), addrbuf, INET_ADDRSTRLEN); // inet_ntoa(send_addr.sin_addr);
    addr_str = addrbuf;
    send_len = 0x20;
    send_len += 0xc;

    memset(send_buf.data(), 0, send_buf.size());
    InitBuf(send_buf.data(), send_len);

    active = 1;
    timestamp = GetTicksMs();
}


// server: none (client: 4b1dbb) - send one ICMP echo and read the reply
void HatBrowserProgress::PingServer() {
    if (active == 0)
        return;

    error = 0;

    send_len = 0x20;
    send_len += 0xc;

    send_buf[2] = 0;
    send_buf[3] = 0;

    *(uint32_t *)(send_buf.data() + 8) = GetTicksMs();
    *(uint16_t*)(send_buf.data() + 6) = send_serial;

    send_serial++;

    *(uint16_t*)(send_buf.data() + 2) = CalcCrc(send_buf.data(), send_len);

    int32_t res = sendto(sock, (char*)send_buf.data(), send_len, 0, (sockaddr*)&send_addr, 0x10);
    timestamp = GetTicksMs();

    if (res == -1) {
        if (WSAGetLastError() == WSAETIMEDOUT)
            error = -6;
        else
            error = -7;
        return;
    }

    err = recvfrom(sock, (char*)recv_buf.data(), recv_buf.size(), 0, (sockaddr*)&recv_addr, &recv_addr_len);
    timestamp = GetTicksMs();

    if (err == -1) {
        if (WSAGetLastError() == WSAETIMEDOUT) {
            this->cs.lock();
            this->timeouts++;
            this->error = -8;
            this->cs.unlock();
        }
        else
            error = -9;
        return;
    }
        
    uint32_t* rdat = (uint32_t*)(recv_buf.data() + (recv_buf[0] & 0xf) * 4);
    if (*(uint8_t*)rdat != 0) {
        error = -10;
        return;
    }

    if ((rdat[1] & 0xffff) != (GetCurrentProcessId() & 0xffff)) {
        error = -10;
        return;
    }

    this->cs.lock();
    this->last_rtt = this->timestamp - rdat[2];
    this->recv_serial++;
    this->total_rtt += this->last_rtt;

    if (this->min_rtt >= this->last_rtt) {
        this->min_rtt = this->last_rtt;
    }

    if (this->last_rtt >= this->max_rtt) {
        this->max_rtt = this->last_rtt;
    }
    this->cs.unlock();
}

// server: none (client: 453df0) - returns error
int32_t HatBrowserProgress::GetPingError() {
    return error;
}

// 44b460 (client: 44db8d)
int32_t VisHatBrowserList::IsItemEnabled(int32_t idx) {
    if (this->state == 0) {
        return 0;
    }

    if (!this->IsValidIndex(idx)) {
        return 0;
    }

    std::string& item = this->entries[idx];

    int32_t pos = GetFieldPos(item, 5);
    if (pos == -1) {
        return 0;
    }

    int32_t level = item[pos] - '1';
    if (level < 0) {
        level = 0;
    }
    if (level > 3) {
        level = 3;
    }

    pos = GetFieldPos(item, 6);
    if (pos == -1) {
        return 0;
    }

    int32_t players = atoi(StrMid(item, pos, 2).c_str());

    MainWindow* main_wnd = GetMainWindow();
#ifdef A2CLIENT
    // GUI_gmEnter hook (44DB8D): a full GM (session key part 2 carries the
    // GMF flags) may enter any server
    if ((main_wnd->m_GameSession.sessionKeyPart2 & GMF_ANY) == GMF_ANY) {
        return 1;
    }
#endif
    if (main_wnd->net_session.internet_game == 0 || main_wnd->hat_settings.ishat == 0 || main_wnd->hat_settings.deathmatch == 0) {
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
        // Tangar GUI_softcoreEnter (44DD0F): stats-based server-level selection
        // replaces the retail skill-tier brackets (and the players == 16 check).
        return tangar_stats::StatsBasedLevelSelection(item.c_str()) ? 1 : 0;
#else
        if (main_wnd->m_GameSession.GetSkillTier1() > level + 1
            || main_wnd->m_GameSession.GetSkillTier2() < level + 1
            || players == 16) {
            return 0;
        }
        return 1;
#endif
    }

    return players != 16 ? 1 : 0;
}

// 44ff20 (client: 453f60)
VisHatBrowserList::VisHatBrowserList(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _scrollid, const char* hint)
: VisListBox(_id, l, t, r, b, _font, _clr1, _clr2, _scrollid, hint) {
    this->state = -1;
}

// 44ffb0 (client: 453ff0)
VisHatBrowserList::~VisHatBrowserList() {
}

// 44b60c (client: 44dd68)
void VisHatBrowserList::DrawItem(int32_t idx, Point pos, uint16_t* clr) {
    if (this->state == 0 && idx == 0) {
        this->font->DrawTextWithShadow(pos.x + 5, pos.y, txt_patch.GetLine(0x71), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
        return;
    }

    if (this->state == -1 && idx == 0) {
        this->font->DrawTextWithShadow(pos.x + 5, pos.y, txt_patch.GetLine(0x72), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
        return;
    }

    if (this->state == 0 || !this->IsValidIndex(idx)) {
        return;
    }

    if (!this->IsItemEnabled(idx)) {
        clr = g_colors_human_pals[15];
    }

    std::string& item = this->entries[idx];

    Rect saved_clip;
    GetClipRect(&saved_clip);

    pos.x += 5;

    Rect clip(saved_clip);
    clip.right = vis_scr_rect.left + 0xD9;
    SetClipRect(clip);

    std::string text = StrMid(item, GetFieldPos(item, 1));
    text = StrLeft(text, StrFind(text, '|'));
    this->font->DrawTextWithShadow(pos.x, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

    text = StrMid(item, GetFieldPos(item, 3));
    text = StrLeft(text, StrFind(text, '|'));
    clip.right = vis_scr_rect.left + 0x160;
    pos.x = vis_scr_rect.left + 0xDC;
    SetClipRect(clip);
    this->font->DrawTextWithShadow(pos.x, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

    text = StrMid(item, GetFieldPos(item, 4));
    text = StrLeft(text, StrFind(text, '|'));
    SetClipRect(saved_clip);
    pos.x = vis_scr_rect.left + 0x163;
    this->font->DrawTextWithShadow(pos.x, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

    int32_t level = item[GetFieldPos(item, 5)] - '1';
    if (level < 0) {
        level = 0;
    }
    if (level > 3) {
        level = 3;
    }
    text = txt_patch.GetLine(level + 0x62);
    pos.x = vis_scr_rect.left + 0x1AE;
    this->font->DrawTextWithShadow(pos.x, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

    text = StrMid(item, GetFieldPos(item, 6));
    text = StrLeft(text, StrFind(text, '|'));
    pos.x = vis_scr_rect.left + 0x203;
    this->font->DrawTextWithShadow(pos.x, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);
}


// 44bc6c (client: 44e774)
void VisHatBrowserDlg::OnCreate() {
    MainWindow* main_wnd = GetMainWindow();

#ifdef A2CLIENT
    // long_servers.txt (44e7e7, 44e87f): shift header labels up (0x16 -> 0x10, 0x2c -> 0x20)
    int32_t title_top = 0x10;
    int32_t ip_top = 0x20;
#else
    int32_t title_top = 0x16;
    int32_t ip_top = 0x2c;
#endif

    VisLabel* title_label = new VisLabel(0x19, 0x28, title_top, this->rect.Width() - 0x28, 0x38, txt_patch.GetLine(0x6a), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddChild(title_label);

    const char* ip_text = main_wnd->hat_settings.hatip.c_str();
#ifdef A2CLIENT
    if (main_wnd->hat_settings.ishat != 0) {
        ip_text = main_wnd->hat_settings.hatprogip.c_str();
    }
#endif
    VisLabel* ip_label = new VisLabel(0x7e, 0x28, ip_top, this->rect.Width() - 0x28, 0x44, ip_text, g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddChild(ip_label);

#ifdef A2CLIENT
    int32_t cap_top = 0x30;
    int32_t cap_bottom = 0x44;
#else
    int32_t cap_top = 0x44;
    int32_t cap_bottom = 0x5c;
#endif

    VisLabel* caption_label = new VisLabel(0x1a, 0x28, cap_top, this->rect.Width() - 0x28, cap_bottom, txt_patch.GetLine(0x6b), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);
    this->AddChild(caption_label);

    VisHatBrowserList* list = nullptr;
    if (main_wnd->hat_settings.ishat != 0) {
#ifdef A2CLIENT
        // Tangar GUI_setServColumnSize (44E9D5 + 44EBB0): the HAT server list
        // starts higher (top 0x5c -> 0x44) and the non-deathmatch list grows
        // taller (bottom Height-0x80 -> Height-0x60).
        int32_t list_top = 0x44;
        int32_t list_bottom = this->rect.Height() - 0x60;
#else
        // server retail: single list ctor (1, 0x28, 0x5c, Width-0x40, Height-0x60)
        int32_t list_top = 0x5c;
        int32_t list_bottom = this->rect.Height() - 0x60;
#endif
        if (main_wnd->hat_settings.deathmatch == 2) {
            list_bottom = this->rect.Height() - 0xc0;
        }
        list = new VisHatBrowserList(1, 0x28, list_top, this->rect.Width() - 0x40, list_bottom, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0xa, nullptr);
    } else {
#ifdef A2CLIENT
        int32_t list_bottom = this->rect.Height() - 0x50;
#else
        int32_t list_bottom = this->rect.Height() - 0x60;
#endif
        list = new VisHatBrowserList(1, 0x28, 0x5c, this->rect.Width() - 0x40, list_bottom, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0xa, nullptr);
    }

#ifdef A2CLIENT
    if (main_wnd->hat_settings.ishat != 0) {
        if (main_wnd->hat_settings.deathmatch == 2) {
            VisRadioGroup* team_radio = new VisRadioGroup(0x31, 0x28, this->rect.Height() - 0xb6, this->rect.Width() - 0x40, this->rect.Height() - 0x80, g_font1, p_clrsh_Black, nullptr);
            team_radio->AddEntry(txt_patch.GetLine(0x8b));
            team_radio->AddEntry(txt_patch.GetLine(0x8c));
            this->AddChild(team_radio);
            team_radio->ReadData(&main_wnd->hat_settings.team);
        }
    
        VisLabel* status1 = new VisLabel(0x2d, 0x28, this->rect.Height() - 0x64, this->rect.Width() - 0x28, this->rect.Height() - 0x50, " ", g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
        this->AddChild(status1);
        VisLabel* status2 = new VisLabel(0x2e, 0x28, this->rect.Height() - 0x54, this->rect.Width() - 0x28, this->rect.Height() - 0x40, " ", g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
        this->AddChild(status2);
    }
#endif

    this->AddChild(list);

    list->SetCaptionLabel((VisLabel*)this->FindChild(0x1a));

    Rect list_rect = list->GetRect();
    VisScrollBar* scrollbar = new VisScrollBar(0xa, list_rect.right, list_rect.top, list_rect.right + 0x18, list_rect.bottom, nullptr);
    this->AddChild(scrollbar);

    Point btn_center(0xc0, this->rect.Height() - 0x30);
    Rect btn_rect(btn_center.x - 0x30, btn_center.y - 0xc, btn_center.x + 0x30, btn_center.y + 0xc);
#ifdef A2CLIENT
    // extend_servers.txt (44ef07): shift button row right (+4 instead of -0x48) for 704px width
    btn_rect.OffsetRect(4, 0);
#else
    btn_rect.OffsetRect(-0x48, 0);
#endif

    VisButton* ok_btn = new VisButton(0x14, btn_rect, txt_dialogs.GetLine(0), g_font1, nullptr, 0x445, 0, "");
    this->AddChild(ok_btn);
    ok_btn->ChangeFlags(FLAG_ENABLED, false);

    btn_rect.OffsetRect(0x90, 0);
    VisButton* cancel_btn = new VisButton(0x15, btn_rect, txt_dialogs.GetLine(1), g_font1, nullptr, 0x446, 0, "");
    this->AddChild(cancel_btn);
    cancel_btn->SetLeftObj(this->FindChild(0x14));

    btn_rect.OffsetRect(0x90, 0);
    VisButton* refresh_btn = new VisButton(0x16, btn_rect, txt_patch.GetLine(0x6c), g_font1, nullptr, 0x48b, 0, "");
    this->AddChild(refresh_btn);
    refresh_btn->SetLeftObj(this->FindChild(0x15));
    refresh_btn->ChangeFlags(FLAG_ENABLED, false);
}

// 44c1a9 (client: 44f11d)
int32_t VisHatBrowserDlg::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd == nullptr || main_wnd->IsDestroyed()) {
        return 0;
    }

    switch (msg) {
    case VIS_MSG_LIST_ACTIVATE:
        if (wparam != 1) {
            return VisScreen::MsgProc(msg, wparam, lparam);
        }
        // fallthrough
    case VIS_MSG_HIDE_SCREEN: {
        if (this->FindChild(0x14)->TestFlags(FLAG_ENABLED) != 0) {
            VisHatBrowserList* list = (VisHatBrowserList*)this->FindChild(1);
            int32_t sel_idx = list->GetSelectedIndex();
            if (!list->IsValidIndex(sel_idx)) {
                return 1;
            }
            std::string item = list->GetItem(sel_idx);
            int32_t field_pos = GetFieldPos(item, 7);
            main_wnd->net_session.connect_address = StrMid(item, field_pos).c_str();
            main_wnd->net_session.connect_address = StrLeft(main_wnd->net_session.connect_address, StrFind(main_wnd->net_session.connect_address, '|'));
#ifdef A2CLIENT
            if (main_wnd->hat_settings.deathmatch == 2) {
                ((VisRadioGroup*)this->FindChild(0x31))->WriteData(&main_wnd->hat_settings.team);
                main_wnd->m_GameSession.color = (main_wnd->hat_settings.team != 0) ? 1 : 3;
            }
#endif
            VisScreen::MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
#ifdef A2CLIENT
            if (this->browser != nullptr) {
                this->exit_event.Set();
            }
#endif
        }
        return 1;
    }
    case VIS_MSG_CLOSE_SCREEN:
        VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
#ifdef A2CLIENT
        if (this->browser != nullptr) {
            this->exit_event.Set();
        }
#endif
        return 1;
    case VIS_MSG_SET_OPTION:
    case VIS_MSG_LIST_SELECT:
        if (wparam == 1) {
            if ((int32_t)lparam >= 0) {
                VisHatBrowserList* list = (VisHatBrowserList*)this->FindChild(1);
                list->Redraw();
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
                // Allow entering greyed-out servers (server/HAT enforces brackets; lets desynced local chars join).
                this->FindChild(0x14)->ChangeFlags(FLAG_ENABLED, list->state > 0 && list->IsValidIndex(list->GetSelectedIndex()));
#else
                this->FindChild(0x14)->ChangeFlags(FLAG_ENABLED, list->IsItemEnabled(list->GetSelectedIndex()));
#endif
                this->FindChild(0x14)->Redraw();
#ifdef A2CLIENT
                if (this->browser) {
                    int32_t sel_idx = list->GetSelectedIndex();
                    this->connect_cs.lock();
                    if (list->IsValidIndex(sel_idx)) {
                        std::string item = list->GetItem(sel_idx);
                        int32_t field_pos = GetFieldPos(item, 7);
                        this->connect_addr = StrMid(item, field_pos);
                        this->connect_addr = StrLeft(this->connect_addr, StrFind(this->connect_addr, '|'));
                    } else {
                        this->connect_addr.clear();
                    }
                    this->connect_cs.unlock();
                }
#endif
            } else {
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
                this->FindChild(0x14)->ChangeFlags(FLAG_ENABLED, false);
                this->FindChild(0x14)->Redraw();
#endif
            }
            return 1;
        }
        return 0;
    case VIS_MSG_HATBROWSER_REFRESH: {
        VisHatBrowserList* list = (VisHatBrowserList*)this->FindChild(1);
        int32_t sel_index = list->GetSelectedIndex();
        int32_t vis_start = list->vis_start_index;
        list->entries.clear();
        list->selected_index = -1;
        list->state = wparam;
        if (list->state == 0) {
            list->vis_start_index = 0;
            list->SetSelectedIndex(0);
        } else {
            for (int32_t i = 0; i < IntSize(g_WwwServerList); i++) {
                list->AddItem(g_WwwServerList[i].c_str());
            }
            if (IntSize(g_WwwServerList) <= sel_index) {
                sel_index = IntSize(g_WwwServerList) - 1;
            }
#ifdef A2CLIENT
            if (!g_WwwServerList.empty() && sel_index < 0) {
                sel_index = 0;
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
                for (int32_t i = 0; i < IntSize(list->entries); i++) {
                    if (list->IsItemEnabled(i) != 0) {
                        sel_index = i;
                        break;
                    }
                }
#endif
            }
#endif
            if (IntSize(g_WwwServerList) <= vis_start) {
                vis_start = IntSize(g_WwwServerList) - 1;
            }
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
            if (vis_start < 0) {
                vis_start = 0;
            }
            if (sel_index >= 0 && list->num_vis_entry > 0) {
                if (sel_index < vis_start) {
                    vis_start = sel_index;
                } else if (sel_index >= vis_start + list->num_vis_entry) {
                    vis_start = sel_index - list->num_vis_entry + 1;
                }
            }
#endif
            list->vis_start_index = vis_start;
            list->SetSelectedIndex(sel_index);
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
            VisScrollBar* scrollbar = (VisScrollBar*)this->FindChild(list->scrollbox_id);
            if (scrollbar != nullptr) {
                scrollbar->SetPos(list->GetSelectedIndex(), IntSize(list->entries));
            }
#endif
        }
        this->MsgProc(VIS_MSG_SET_OPTION, 1, list->GetSelectedIndex());
        CVisualObject* refresh_btn = this->FindChild(0x16);
        if (refresh_btn != nullptr) {
            refresh_btn->ChangeFlags(FLAG_ENABLED, true);
            refresh_btn->Redraw();
        }
        list->Redraw();
        return 1;
    }
    case VIS_MSG_HATBROWSER_ABORT: {
        if (main_wnd->leaving_server_mode) {
            return 1;
        }
        VisHatBrowserList* list = (VisHatBrowserList*)this->FindChild(1);
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
        int32_t prev_sel = list->GetSelectedIndex();
        int32_t prev_vis_start = list->vis_start_index;
#endif
        list->state = -1;
        list->entries.clear();
        list->selected_index = -1;
        list->vis_start_index = 0;
        list->SetSelectedIndex(0);
        list->Redraw();
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
        this->FindChild(0x14)->ChangeFlags(FLAG_ENABLED, false);
        this->FindChild(0x14)->Redraw();
#endif
        CVisualObject* refresh_btn = this->FindChild(0x16);
        if (refresh_btn != nullptr) {
            refresh_btn->ChangeFlags(FLAG_ENABLED, false);
            refresh_btn->Redraw();
        }

        int32_t res = 1; // 44c55e: left uninitialized when hat_settings.ishat == 0
#ifdef A2CLIENT
        if (main_wnd->hat_settings.ishat == 0) {
            res = main_wnd->CheckWebVersion(main_wnd->hat_settings.hatip);
        } else {
            int32_t leave_res = main_wnd->LeaveServerMode();
            if (main_wnd->IsDestroyed() || main_wnd->vis_hatbrowser != this) {
                return 1;
            }
            if (leave_res == 0) {
                g_Director->ll_driver.Close();
                main_wnd->PostMessage(0x446, 0, 0);
                return VisScreen::MsgProc(msg, wparam, lparam);
            }
        }
#else
        if (main_wnd->hat_settings.ishat != 0) {
            int32_t leave_res = main_wnd->LeaveServerMode();
            if (main_wnd->IsDestroyed() || main_wnd->vis_hatbrowser != this) {
                return 1;
            }
            if (leave_res == 0) {
                g_Director->ll_driver.Close();
                main_wnd->PostMessage(0x446, 0, 0);
                return VisScreen::MsgProc(msg, wparam, lparam);
            }
            res = main_wnd->CheckWebVersion(main_wnd->hat_settings.hatip);
        }
#endif
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
        list->selected_index = prev_sel;
        list->vis_start_index = prev_vis_start;
#endif
        this->MsgProc(VIS_MSG_HATBROWSER_REFRESH, res, 0);
        return VisScreen::MsgProc(msg, wparam, lparam);
    }

#ifdef A2CLIENT
    case VIS_MSG_HATBROWSER_PROGRESS: {
        // client-only: progress/status pump posted by the worker thread. Requires the
        // a2mgr-installed browser object; without it the retail client passthroughs too.
        if (main_wnd->hat_settings.ishat && this->browser) {
            HatBrowserProgress* prog = (HatBrowserProgress*)this->browser;
            VisLabel* lbl1 = (VisLabel*)this->FindChild(0x2d);
            VisLabel* lbl2 = (VisLabel*)this->FindChild(0x2e);
            std::string s1;
            std::string s2;
            prog->cs.lock();
            int32_t step = (int32_t)wparam;
            if (prog->recv_serial + prog->timeouts != 0) {
                int32_t total = prog->recv_serial + prog->timeouts;
                s1 = StrFormat(txt_patch.GetLine(0x7f), prog->min_rtt, (prog->recv_serial != 0) ? prog->total_rtt / prog->recv_serial : 0, prog->max_rtt, (total != 0) ? prog->timeouts * 100 / total : 0);
                if (step == 0) {
                    s2 = StrFormat(txt_patch.GetLine(0x80), prog->last_rtt, total);
                }
                else {
                    s2 = txt_patch.GetLine(0x80 - step);
                }
            }
            else {
                if (step != 0) {
                    s1 = " ";
                    s2 = txt_patch.GetLine(0x80 - step);
                }
                else {
                    s1 = " ";
                    s2 = " ";
                }
            }
            prog->cs.unlock();
            lbl1->text = s1;
            lbl1->Redraw();
            lbl2->text = s2;
            lbl2->Redraw();
        }
        return VisScreen::MsgProc(msg, wparam, lparam);
    }
#endif
    
    default:
        return VisScreen::MsgProc(msg, wparam, lparam);
    }
}

// 44bc35 (client: 44e568)
VisHatBrowserDlg::VisHatBrowserDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : VisWindow(_id, l, t, r, b, nullptr) {

    MainWindow* mwnd = GetMainWindow();
    if (mwnd->hat_settings.ishat) {
        this->browser = new HatBrowserProgress();
        this->exit_event.Reset();
        this->ack_event.Set();
        Director* owner = g_Director;
        this->worker_thread = std::thread([this, owner]() {
            ScopedDirector director_guard(owner);
            ThreadProc(this);
        });
    } else {
        this->browser = nullptr;
    }
}

#ifdef A2CLIENT
// server: none (client: 4527dd)
HatPlayerListWindow::HatPlayerListWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const void* _payload, int32_t _mode)
    : VisMessageBox(_id, l, t, r, b, _payload, nullptr, 0, txt_patch.GetLine(_mode + 0xd1)) {
    this->mode = _mode;
}

// server: none (client: 452837) - (deleting dtor 454940)
HatPlayerListWindow::~HatPlayerListWindow() {
    // retail writes MainWindow+0x634 - the client layout's shutdown_pending
    // slot, repurposed as the hat player-list visibility flag
    GetMainWindow()->shutdown_pending = 0;
}

// server: none (client: 452a02)
int32_t HatPlayerListWindow::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    if (msg == VIS_MSG_HIDE_SCREEN && this->mode != 0) {
        MainWindow* wnd = GetMainWindow();
        wnd->vis_map_context->msglog.AddWithCheck(txt_patch.GetLine(0x45), clr_log_sblack, 10000);
    }
    return VisMessageBox::MsgProc(msg, wparam, lparam);
}

// server: none (client: 452897)
CVisualObject* HatPlayerListWindow::CreateContent(const void* payload, const RECT& r) {
    MainWindow* wnd = GetMainWindow();
    // hat player-list visibility flag (client MainWindow+0x634, see dtor above)
    wnd->shutdown_pending = 1;

    RECT list_r = r;
    list_r.right -= 0x18;

    HatPlayerScoreList* list = new HatPlayerScoreList(2, list_r, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0x29b, nullptr);
    list->ReadData(&payload);
    list->SetSelectedIndex(g_hat_selected_index);
    list->scores.resize(IntSize(wnd->vis_map_context->hat_score_list));
    for (int32_t i = 0; i < IntSize(list->scores); i++) {
        list->scores[i] = wnd->vis_map_context->hat_score_list[i];
    }
    this->AddChild(list);

    this->AddChild(new VisScrollBar(0x29b, list_r.right, list_r.top, list_r.right + 0x18, list_r.bottom, nullptr));
    return list;
}

// server: none (client: 454970)
HatPlayerScoreList::HatPlayerScoreList(int32_t _id, const RECT& r, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _scrollid, const char* hint)
    : VisListBox(_id, r, _font, _clr1, _clr2, _scrollid, hint) {
}

// server: none (client: 454a20) - (deleting dtor 4549f0)
HatPlayerScoreList::~HatPlayerScoreList() {
}

// server: none (client: 45265b)
void HatPlayerScoreList::DrawItem(int32_t idx, Point pos, uint16_t* clr) {
    (void)clr;
    if (!this->IsValidIndex(idx)) {
        return;
    }

    MainWindow* wnd = GetMainWindow();
    bool is_me = (this->entries[idx] == wnd->vis_map_context->my_main_unit->name);
    uint16_t* color = is_me ? (uint16_t*)clrsh_ShockingBlack : g_colors_human_pals[15];

    std::string str;
    str = StrFormat("%d. %s", idx + 1, this->entries[idx].c_str());
    this->font->DrawTextWithShadow(pos.x + 5, pos.y, str.c_str(), CGameFont::ALIGN_LEFT_TOP, color, 1);

    str = StrFormat("%d", this->scores[idx]);
    this->font->DrawTextWithShadow(pos.x + this->rect.Width() - 10, pos.y, str.c_str(), CGameFont::ALIGN_RIGHT, color, 1);
}
#endif

// 44ff00 (client: 44e6a3)
VisHatBrowserDlg::~VisHatBrowserDlg() {
    if (this->browser != nullptr) {
        this->exit_event.Set();
        if (this->worker_thread.joinable()) {
            this->worker_thread.join();
        }
        delete this->browser;
        this->browser = nullptr;
    }
}

// server: none (client: 44e391)
uint32_t VisHatBrowserDlg::ThreadProc(void* pv) {
    VisHatBrowserDlg* dlg = (VisHatBrowserDlg*)pv;

    while (!dlg->exit_event.WaitFor(0)) {
        dlg->ack_event.Reset();
        dlg->connect_cs.lock();

        std::string addr = dlg->connect_addr;

        if (!addr.empty()) {
            dlg->connect_addr.clear();
            dlg->connect_cs.unlock();

            int padr = StrReverseFind(addr, ':');
            if (padr != -1) {
                addr = StrLeft(addr, padr);
            }

            dlg->browser->Init(addr.c_str());

            if (dlg->exit_event.WaitFor(0)) {
                dlg->ack_event.Set();
                break;
            }

            PostMainWindowMessage(0x48c, dlg->browser->GetPingError(), 0);
        } else {
            dlg->connect_cs.unlock();
        }

        dlg->browser->PingServer();
        PostMainWindowMessage(0x48c, dlg->browser->GetPingError(), 0);
        dlg->ack_event.Set();

        if (dlg->exit_event.WaitFor(500)) {
            break;
        }
    }
    return 0;
}



// 44a140 (client: 44c815)
void VisHatServerListDlg::OnResult(int32_t code) {
    MainWindow* main_wnd = GetMainWindow();
    if (code == VIS_MSG_HIDE_SCREEN) {
        this->FindChild(4)->WriteData(&this->hat_settings->ishat);
        char buffer[256];
        this->FindChild(2)->WriteData(buffer);
        if (this->hat_settings->ishat == 0) {
            this->hat_settings->hatip = buffer;
        } else {
            this->hat_settings->hatprogip = buffer;
        }
        this->FindChild(6)->WriteData(buffer);
        this->hat_settings->login = buffer;
        this->FindChild(8)->WriteData(buffer);
        this->hat_settings->password = buffer;
        this->FindChild(3)->WriteData(&this->hat_settings->deathmatch);
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
        // Tangar GUI_softcoreSwitch (44C966): dropdown value -> registry mode
        // remap (0=PvP, 1=PvE->2, 2=Sandbox->4, 3=Arena->3).
        if (this->hat_settings->deathmatch == 2) {
            this->hat_settings->deathmatch = 4;
        } else if (this->hat_settings->deathmatch == 1) {
            this->hat_settings->deathmatch = 2;
        } else if (this->hat_settings->deathmatch != 3) {
            this->hat_settings->deathmatch = 0;
        }
#elif defined(A2CLIENT)
        if (this->hat_settings->deathmatch == 1) {
            this->hat_settings->deathmatch = 3;
        }
#endif
        this->FindChild(9)->WriteData(&this->hat_settings->store);
#ifndef A2CLIENT
            main_wnd->net_session.internet_game = (this->hat_settings->ishat == 0) ? 1 : 0;
#else
            main_wnd->net_session.internet_game = 1;
#endif
        if (this->hat_settings->ishat == 0) {
            main_wnd->PostMessage(MAIN_MSG_SHOW_CHAR_LOADER, 0, 0);
        } else {
            main_wnd->PostMessage(MAIN_MSG_CONNECT_DONE, 0, 0);
        }
    } else {
        main_wnd->PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
    }
}

// 44a8a8 (client: 44cfd5)
int32_t VisHatServerListDlg::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    if (msg != VIS_MSG_SET_OPTION) {
        return VisMessageBox::MsgProc(msg, wparam, lparam);
    }
    if (wparam != 4) {
        return 0;
    }

    CVisualObject* store_child = this->FindChild(9);
    if (store_child->TestFlags(FLAG_ENABLED) == lparam || (int32_t)lparam > 1 || (int32_t)lparam < 0) {
        return 1;
    }

    store_child->ChangeFlags(FLAG_ENABLED, lparam != 0);
    this->FindChild(3)->ChangeFlags(FLAG_ENABLED, lparam != 0);
    this->FindChild(6)->ChangeFlags(FLAG_ENABLED, lparam != 0);
    this->FindChild(8)->ChangeFlags(FLAG_ENABLED, lparam != 0);

    char buffer[256];
    this->FindChild(2)->WriteData(buffer);
    if (lparam == 1) {
        this->FindChild(2)->ReadData(this->hat_settings->hatprogip.c_str());
        this->hat_settings->hatip = buffer;
    } else {
        this->FindChild(2)->ReadData(this->hat_settings->hatip.c_str());
        this->hat_settings->hatprogip = buffer;
    }
    this->Redraw();
    return 1;
}

// 44a34d (client: 44ca33)
CVisualObject* VisHatServerListDlg::CreateContent(const void* data, const RECT& r) {
    HatSettings* hat = (HatSettings*)data;
    // the client lays out everything below the ip box 0x18 lower
#ifdef A2CLIENT
    const int32_t dy = 0x18;
#else
    const int32_t dy = 0;
#endif

    VisTextBox* ip_box = new VisTextBox(2, r.left, r.top, r.right, r.top + 0x18, g_font1, clrsh_TechBlack, txt_patch.GetLine(0x70));
#ifdef A2CLIENT
    // p10lck.xck (44caad -> 6e215b): disable/unfocus the HAT IP text box (flags = 2)
    ip_box->flags = CVisualObject::FLAG_CAN_FOCUS;
#endif
    this->AddChild(ip_box);
    if (hat->ishat == 0) {
        ip_box->ReadData(hat->hatip.c_str());
    } else {
        ip_box->ReadData(hat->hatprogip.c_str());
    }

#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
    // Tangar GUI_sandboxSwitch (44CB2D) + GUI_softcoreResetSwitch (44CBC7): the
    // game-mode radio collapses to a single "hardcore" entry in a taller box; the
    // shown index comes from the z_softcore override (1->2, 2->4) or the stored
    // deathmatch value, remapped for display (2->1, 4->2).
    VisRadioGroup* deathmatch_radio = new VisRadioGroup(3, r.left, 0x7C, r.right, 0xDC, g_font1, p_clrsh_Black, nullptr);
    deathmatch_radio->AddEntry(txt_patch.GetLine(0x68));
    this->AddChild(deathmatch_radio);
    int32_t dm_value;
    if (tangar_cfg::z_softcore == 1) {
        dm_value = 2;
    } else if (tangar_cfg::z_softcore == 2) {
        dm_value = 4;
    } else {
        dm_value = hat->deathmatch;
    }
    int32_t dm_display;
    if (dm_value == 2) {
        dm_display = 1;
    } else if (dm_value == 4) {
        dm_display = 2;
    } else if (dm_value == 3 || dm_value == 0) {
        dm_display = dm_value;
    } else {
        dm_display = 0;
    }
    deathmatch_radio->ReadData(&dm_display);
    if (hat->ishat == 0) {
        deathmatch_radio->ChangeFlags(FLAG_ENABLED, false);
    }
#else
    VisRadioGroup* deathmatch_radio = new VisRadioGroup(3, r.left, 0x6c, r.right, 0x9c + dy, g_font1, p_clrsh_Black, nullptr);
    deathmatch_radio->AddEntry(txt_patch.GetLine(0x68));
#ifdef A2CLIENT
    deathmatch_radio->AddEntry(txt_patch.GetLine(0xd5));
    deathmatch_radio->AddEntry(txt_patch.GetLine(0x6d));
#else
    deathmatch_radio->AddEntry(txt_patch.GetLine(0x69));
#endif

    this->AddChild(deathmatch_radio);
    int32_t dm_display = hat->deathmatch;
#ifdef A2CLIENT
    if (dm_display == 3) {
        dm_display = 1;
    }
#endif

    deathmatch_radio->ReadData(&dm_display);
    if (hat->ishat == 0) {
        deathmatch_radio->ChangeFlags(FLAG_ENABLED, false);
    }
#endif

#ifdef A2CLIENT
    // Tangar GUI_removeServerList (44CC1E): the ishat selector is removed -
    // an off-screen disabled radio keeps the id-4 child (entries and ReadData
    // still run so the stored value survives OnResult writeback).
    VisRadioGroup* ishat_radio = new VisRadioGroup(4, r.left, (int32_t)0x80FFFFF0, r.right, (int32_t)0x80FFFFC0, g_font1, p_clrsh_Black, nullptr);
#else
    VisRadioGroup* ishat_radio = new VisRadioGroup(4, r.left, 0xa8 + dy, r.right, 0xd8 + dy, g_font1, p_clrsh_Black, nullptr);
#endif
    ishat_radio->AddEntry(txt_patch.GetLine(0x78));
    ishat_radio->AddEntry(txt_patch.GetLine(0x79));
    this->AddChild(ishat_radio);
    ishat_radio->ReadData(&hat->ishat);
#ifdef A2CLIENT
    ishat_radio->flags = 0;
#endif

    this->AddChild(new VisLabel(5, r.left, 0xe4 + dy, r.right, 0xfc + dy, txt_patch.GetLine(0x6e), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    VisTextBox* login_box = new VisTextBox(6, r.left, 0xfc + dy, r.right, 0x114 + dy, g_font1, p_clrsh_Black, nullptr);
    this->AddChild(login_box);
    login_box->ReadData(hat->login.c_str());
    if (hat->ishat == 0) {
        login_box->ChangeFlags(FLAG_ENABLED, false);
    }

    this->AddChild(new VisLabel(7, r.left, 0x12c + dy, r.right, 0x144 + dy, txt_patch.GetLine(0x6f), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    VisTextBox* password_box = new VisTextBox(8, r.left, 0x144 + dy, r.right, 0x15c + dy, g_font1, p_clrsh_Black, nullptr);
    this->AddChild(password_box);
    password_box->ReadData(hat->password.c_str());
#ifdef A2CLIENT
    password_box->is_password = 1;
#endif
    if (hat->ishat == 0) {
        password_box->ChangeFlags(FLAG_ENABLED, false);
    }

    VisCheckBoxGroup* store_radio = new VisCheckBoxGroup(9, r.left, 0x168 + dy, r.right, 0x180 + dy, g_font1, p_clrsh_Black, txt_patch.GetLine(0x7b));
    store_radio->AddEntry(txt_patch.GetLine(0x7a));
    this->AddChild(store_radio);
    store_radio->ReadData(&hat->store);
    if (hat->ishat == 0) {
        store_radio->ChangeFlags(FLAG_ENABLED, false);
    }

    return password_box;
}

// 44a0e2 (client: 44c7b7)
VisHatServerListDlg::VisHatServerListDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, HatSettings* hat)
    : VisMessageBox(_id, l, t, r, b, hat, txt_patch.GetLine(0x67), 1, txt_patch.GetLine(0x66)) {
    this->hat_settings = hat;
}

// 44fd90 (client: 453c90)
VisHatServerListDlg::~VisHatServerListDlg() {
}

#ifdef A2CLIENT
// server: none (client: 4e850e)
VisHatSession::VisHatSession(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {}

// server: none (client: 4e8545)
void VisHatSession::Draw() {
    std::vector<uint32_t> scores;
    std::vector<uint32_t> colors;
    std::vector<std::string> names;
    int num = 0;

    MainWindow* mwnd = GetMainWindow();
    if (mwnd->hat_settings.deathmatch == 3) {
        std::string st = mwnd->vis_map_context->my_main_unit->name;
        for (int i = 0; i < IntSize(mwnd->vis_map_context->hat_name_list); i++) {
            if (st == mwnd->vis_map_context->hat_name_list[i]) {
                scores.push_back(mwnd->vis_map_context->hat_score_list[i]);
                colors.push_back(mwnd->vis_map_context->my_main_unit->color);
                st = StrFormat("%d/%d %s", i + 1, IntSize(mwnd->vis_map_context->hat_name_list), mwnd->vis_map_context->my_main_unit->name);
                names.push_back(st);
                num = 1;
                break;
            }
        }
    }
    else {
        for (int i = 0; i < 16; i++) {
            if (mwnd->vis_map_context->hat_cursor_slots[i] != 0xf0000003 && i + 16 < IntSize(mwnd->vis_map_context->map_players)) {
                MapPlayerData* pl = mwnd->vis_map_context->map_players[i + 16];
                if (pl) {
                    num++;

                    int j = 0;
                    while (j < IntSize(scores) && mwnd->vis_map_context->hat_cursor_slots[i] < scores[j])
                        j++;

                    VecInsertAt(scores, j, mwnd->vis_map_context->hat_cursor_slots[i]);
                    VecInsertAt(names, j, pl->name);
                    VecInsertAt(colors, j, pl->color);
                }
            }
        }
    }

    int32_t idoff = 0;
    if (mwnd->hat_settings.deathmatch == 2 && mwnd->vis_map_context->hat_item_slot12 != 0)
        idoff = 2;

    int32_t hsz = idoff + 2 + num;

    rect.bottom = rect.top + 72 + ((hsz + 2) / 3) * 32;
    Rect local_20 = ClientRectToScreen(rect);

    local_20.bottom -= 8;
    local_20.right -= 8;

    // GPU/CPU-паритет: панель рисуется через render-пайплайн. На GPU — в GUI-FBO
    // (back buffer не композитится на GPU), на CPU — в back surface. Паритет с
    // VisSideStatus::Draw (внутриигровые HUD-дети рисуются без внешнего scope).
    const bool gpu = GetTerrainGL3().initialized();
    RenderGpuScope gpu_pipe(gpu);
    Rect saved_clip;
    if (gpu) {
        GetClipRect(&saved_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        SpriteGL3& spr = GetSpriteGL3();
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
    }

    gfx_interface_lm->DrawBrightened(local_20.right - 24, local_20.top + 8,     12, 6, 0);
    gfx_interface_lm->DrawBrightened(local_20.left  + 8,  local_20.bottom - 24, 15, 6, 0);
    gfx_interface_lm->DrawBrightened(local_20.right - 24, local_20.bottom - 24, 17, 6, 0);
    
    for (int i = 0; i < (local_20.Width() - 64) / 48; i++)
        gfx_interface_lm->DrawBrightened(local_20.left + 40 + i * 48, local_20.bottom - 24, 16, 6, 0);

    for (int i = 0; i < (local_20.Height() - 64) / 32; i++)
        gfx_interface_lm->DrawBrightened(local_20.right - 24, local_20.top + 40 + i * 32, 14, 6, 0);

    gfx_interface_lm->Draw(local_20.left, local_20.top, 10, 0, 0);
    gfx_interface_lm->Draw(local_20.right - 32, local_20.top, 12, 0, 0);
    gfx_interface_lm->Draw(local_20.left, local_20.bottom - 32, 15, 0, 0);
    gfx_interface_lm->Draw(local_20.right - 32, local_20.bottom - 32, 17, 0, 0);

    for (int i = 0; i < (local_20.Width() - 64) / 48; i++) {
        gfx_interface_lm->Draw(local_20.left + 32 + i * 48, local_20.top, 11, 0, 0);
        gfx_interface_lm->Draw(local_20.left + 32 + i * 48, local_20.bottom - 32, 16, 0, 0);
    }

    for (int i = 0; i < (local_20.Height() - 64) / 32; i++) {
        gfx_interface_lm->Draw(local_20.left, local_20.top + 32 + i * 32, 13, 0, 0);
        gfx_interface_lm->Draw(local_20.right - 32, local_20.top + 32 + i * 32, 14, 0, 0);
    }

    for (int i = 0; i < (local_20.Width() - 64) / 48; i++) {
        for (int j = 0; j < (local_20.Height() - 64) / 32; j++) {
            gfx_interface_lm->Draw(local_20.left + 32 + i * 48, local_20.top + 32 + j * 32, 9, 0, 0);
        }
    }

    int32_t xoff = rect.left + 32;
    int32_t yoff = rect.top + 32;
    if (!gpu) {
        LockBackSurface();
    }
    if (mwnd->vis_map_context->hat_item_slot12 == 0) {
        g_font2->DrawTextWithShadow(rect.left + rect.Width() / 2, yoff, txt_patch.GetLine(181), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 1);
    }
    else if (mwnd->vis_map_context->hat_player_count < 0x7fffffff) {
        std::string local_88;
        local_88 = StrFormat(txt_patch.GetLine(186), mwnd->vis_map_context->hat_player_count);
        g_font2->DrawTextWithShadow(rect.left + rect.Width() / 2, yoff, local_88.c_str(), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 1);
    }
    else {
        g_font2->DrawTextWithShadow(rect.left + rect.Width() / 2, yoff, txt_patch.GetLine(180), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 1);
    }

    yoff += 20;
    if (mwnd->hat_settings.deathmatch == 2 && mwnd->vis_map_context->hat_item_slot12 != 0) {
        std::string local_8c;
        std::string local_90;
        local_8c = StrFormat("%d", mwnd->vis_map_context->hat_item_slot13);
        local_90 = StrFormat("%d", mwnd->vis_map_context->hat_item_slot14);

        int32_t vy1;
        int32_t vy2;

        if (mwnd->vis_map_context->hat_item_slot13 < mwnd->vis_map_context->hat_item_slot14) {
            vy2 = yoff;
            vy1 = yoff + 11;
        }
        else {
            vy1 = yoff;
            vy2 = yoff + 11;
        }

        g_font2->DrawTextWithShadow(xoff, vy1, txt_patch.GetLine(184), CGameFont::ALIGN_LEFT_TOP, g_colors_human_pals[2], 1);
        g_font2->DrawTextWithShadow(xoff, vy2, txt_patch.GetLine(185), CGameFont::ALIGN_LEFT_TOP, g_colors_human_pals[0], 1);
        g_font2->DrawTextWithShadow(rect.right - 32, vy1, local_8c.c_str(), CGameFont::ALIGN_RIGHT, g_colors_human_pals[2], 1);
        g_font2->DrawTextWithShadow(rect.right - 32, vy2, local_90.c_str(), CGameFont::ALIGN_RIGHT, g_colors_human_pals[0], 1);
        yoff += 32;
    }

    for (int i = 0; i < num; i++) {
        g_font2->DrawTextWithShadow(xoff, yoff, names[i].c_str(), CGameFont::ALIGN_LEFT_TOP, g_colors_human_pals[colors[i]], 1);
        std::string st;
        if (mwnd->vis_map_context->hat_item_slot12 == 0) {
            st = txt_patch.GetLine(183 - scores[i]);
        }
        else {
            st = StrFormat("%d", scores[i]);
        }
        g_font2->DrawTextWithShadow(rect.right - 32, yoff, st.c_str(), CGameFont::ALIGN_RIGHT, g_colors_human_pals[colors[i]], 1);

        yoff += 11;
    }
    if (gpu) {
        GetSpriteGL3().EndFrame();
        GetSpriteGL3().SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        SetClipRect(saved_clip);
    } else {
        UnlockBackSurface();
    }
}
#endif
