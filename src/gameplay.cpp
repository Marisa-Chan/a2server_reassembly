#include <winsock2.h>
#include <cmath>
#include <ws2tcpip.h>
#include "core/time_util.h"

#include "server.h"
#include "main_window.h"
#include "gfx.h"
#include "gfx_sprite_gl3.h"
#include "gfx_terrain_gl3.h"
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
#include "item.h"
#include "player_file.h"
#include "world.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "take_damage.h"
#include "vis_inventory.h"
#include "vis_shop.h"
#include "vis_tavern.h"
#include "vis_hat.h"
#include "ingame.h"
#include "vis_char.h"
#include "gfx_render_pipeline.h"

uint16_t* clr_log_sblack = clrsh_ShockingBlack; //62f88c
uint16_t* clr_log_tblack = clrsh_TechBlack; //62f890
uint16_t* clr_log_tok0 = clrsh_ShockingBlack; //62f894
uint16_t* clr_log_tok2 = clrsh_ShockingBlack; //62f898
uint16_t* clr_log_tok1 = clrsh_ShockingBlack; //62f89c
uint16_t* clr_log_tok3 = clrsh_ShockingBlack; //62f8a0

// 476de7 (client: 47ab33)
void __cdecl SetMessageColors(uint32_t flag) {
    g_MessageColors = flag;
    if (flag == 0) {
        clr_log_sblack = clrsh_ShockingBlack;
        clr_log_tblack = clrsh_TechBlack;
    } else {
        clr_log_sblack = g_colors_human_pals[2];
        clr_log_tblack = g_colors_human_pals[7];
        clr_log_tok0 = clrsh_GoldenFizz;
        clr_log_tok1 = g_colors_human_pals[1];
        clr_log_tok2 = g_colors_human_pals[4];
        clr_log_tok3 = g_colors_human_pals[0];
    }
}


// 4020ad (client: 4020ad)
HudMessageLog::~HudMessageLog() = default;

// 401f50 (client: 401f50)
HudMessageLog::HudMessageLog() {
    this->elapsed_time = 0;
    this->dirty = 1;
}

#ifdef A2CLIENT
// conv_double_tilde from a2mgr chat.cpp: double '~' so the game renderer
// shows a literal tilde instead of treating it as a color-code escape
static std::string TangarDoubleTilde(const char* str)
{
    char tilda_buf[4000];
    char* t = tilda_buf;
    while (*str && t < (tilda_buf + sizeof(tilda_buf) - 3)) {
        *t++ = *str;
        if (*str == '~') {
            *t++ = *str;
        }
        str++;
    }
    *t = 0;
    return std::string(tilda_buf);
}
#endif

// 4021fe (client: 4021fe)
void HudMessageLog::Add(const char* msg, uint16_t* clr, uint32_t t) {
    this->dirty = 1;

    MainWindow* wnd = GetMainWindow();
    
    CGameFont* fnt = g_font1;
    if (wnd->sessionMode == SESSION_SERVER) {
        fnt = g_font2;
    }

    bool restart = this->text.empty();

#ifdef A2CLIENT
    // CHAT_logStrings hook (4021FE): every added chat line is echoed
    // to the client log
    LogMessage(std::string(msg));
#endif
    std::vector<std::string>& lines = fnt->StringArrayForRect(this->out_area, msg);
    for (std::string& s : lines) {
        for (int j = 0; j < IntSize(s); j++) {
            if (s[j] == '\r') {
                s[j] = ' ';
            }
        }

        this->text.push_back(s);
        this->color.push_back(clr);
        this->times.push_back(t);
    }

    if (restart) {
        this->timestamp = GetTicksMs();
        this->elapsed_time = 0;
    }

    while (IntSize(this->text) > this->max_size) {
        VecRemoveAt(this->text, 0);
        VecRemoveAt(this->color, 0);
        VecRemoveAt(this->times, 0);
    }
}

// 4023aa (client: 4023aa)
void HudMessageLog::AddWithCheck(const char* msg, uint16_t* clr, uint32_t t) {
    this->dirty = 1;

    std::vector<std::string>& lines = g_font1->StringArrayForRect(this->out_area, msg);
    for (std::string& s : lines) {
        for (int j = 0; j < IntSize(s); j++) {
            if (s[j] == '\r') {
                s[j] = ' ';
            }
        }

        if (IntSize(lines) == 1 && !this->text.empty()) {
            if (this->text.back() == s) {
                return;
            }
        }

        this->text.push_back(s);
        this->color.push_back(clr);
        this->times.push_back(t);
    }

    if (IntSize(this->text) == 1) {
        this->timestamp = GetTicksMs();
        this->elapsed_time = 0;
    }

    while (IntSize(this->text) > this->max_size) {
        VecRemoveAt(this->text, 0);
        VecRemoveAt(this->color, 0);
        VecRemoveAt(this->times, 0);
    }
}

// 4021d2 (client: 4021d2)
void HudMessageLog::Clear() {
    this->text.clear();
    this->color.clear();
    this->times.clear();
}

// 40261a (client: 40261a)
void HudMessageLog::Draw() {

    MainWindow* wnd = GetMainWindow();

    int32_t out_x = 8;
    int32_t out_y = 8;
    CGameFont* fnt = g_font1;

    if (wnd->sessionMode == SESSION_SERVER) {
        out_x = 0;
        out_y = 220;
        fnt = g_font2;
    }

    for (int i = 0; i < IntSize(this->text); i++) {
        std::string s = this->text[i];
#ifdef A2CLIENT
        // CHAT_tilde1/2 hooks (40270A/40275E): double tildes so the font
        // renderer shows a literal tilde instead of a color-code escape
        s = TangarDoubleTilde(s.c_str());
#endif

        while (true) {
            int rpos = StrFind(s, '\r');

            if (rpos < 0) {
                fnt->DrawTextWithShadow(out_x, out_y, s.c_str(), CGameFont::ALIGN_LEFT_TOP, (uint16_t*)this->color[i], 1);
                out_y += 2 + fnt->GetHeight();
                break;
            }
            
            fnt->DrawTextWithShadow(out_x, out_y, StrLeft(s, rpos).c_str(), CGameFont::ALIGN_LEFT_TOP, (uint16_t*)this->color[i], 1);
            out_y += 2 + fnt->GetHeight();
            s = StrMid(s, rpos + 1);
        }
    }
}

// 40212b (client: 40212b)
void HudMessageLog::SetRect(const Rect& r) {
    this->out_area = r;

    MainWindow* wnd = GetMainWindow();

    if (wnd->sessionMode == SESSION_SERVER) {
        this->max_size = (g_ScreenSize.bottom - 480) / (g_font2->GetHeight() + 2) + 14;
    } else {
        this->max_size = (this->out_area.Height() / (g_font1->GetHeight() + 2)) / 2;
    }
}

// 402585 (client: 402585)
void HudMessageLog::Update() {
    if (this->text.empty()) {
        return;
    }

    uint32_t ts = GetTicksMs();

    this->elapsed_time += (ts - this->timestamp);
    this->timestamp = ts;

    if (this->times[0] < this->elapsed_time) {
        this->elapsed_time = 0;

        VecRemoveAt(this->text, 0);
        VecRemoveAt(this->color, 0);
        VecRemoveAt(this->times, 0);
    }
}





// 4aee31 (client: 4b3771)
void VisRightPanel::Draw() {
    CVisualObject::Draw();
}

// 4aedcf (client: 4b370f)
VisRightPanel::VisRightPanel(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : CVisualObject(_id, l, t, r, b, nullptr) {
}

// 4b4710 (client: 4b90e0)
VisRightPanel::~VisRightPanel() {
}

// 4aee44 (client: 4b3784)
int32_t VisRightPanel::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    if (msg == WM_MOUSEMOVE && g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
    }
    return CVisualObject::MsgProc(msg, wparam, lparam);
}

// 4b4019 (client: 4b89ea)
void VisSideStatus::UpdateCursor() {
    MainWindow* main_wnd = GetMainWindow();
    CSprite256* cur_sprite = g_mousept.GetCursorSprite();

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    CCursor* new_cursor = nullptr;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    if (screen_rect.PtInRect(mouse_pt)) {
        if (g_mousept.GetX() >= g_ScreenSize.right - 2 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
            if (g_mousept.GetY() == 0) {
                new_cursor = g_Cursors[CURSOR_ARROW1];
            } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
                new_cursor = g_Cursors[CURSOR_ARROW2];
            } else {
                new_cursor = g_Cursors[CURSOR_ARROW3];
            }
        } else if (g_mousept.GetY() >= g_ScreenSize.bottom - 2 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
            new_cursor = g_Cursors[CURSOR_ARROW4];
        } else {
            if (screen_rect.PtInRect(mouse_pt)) {
                new_cursor = g_Cursors[CURSOR_DEFAULT];
            }
        }
        if (main_wnd->drag_entry != nullptr) {
            new_cursor = main_wnd->item_cursor;
        }
    }

    if (new_cursor == nullptr) {
        return;
    }
    if (new_cursor->GetSprite() == cur_sprite) {
        return;
    }
    new_cursor->Use();
}

// 4b4190 (client: 4b8b61)
void VisSideStatus::Draw() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return;
    }

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    VisPlayingArea* map = main_wnd->vis_map_context;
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
    } else {
        // CPU: рисунки идут в back surface (g_surf2_buf) — нужен явный лок
        // (паритет с исходным VisSideStatus::Draw до GPU-миграции).
        LockBackSurface();
    }
    auto draw_bmp = [&](CBmp64* bmp, int32_t x, int32_t y) {
        if (gpu) {
            GetSpriteGL3().DrawBmpSubRect(bmp, x, y, 0, 0, bmp->GetWidth(0), bmp->GetHeight(0));
        } else {
            bmp->Draw(x, y, 0, 0, 0);
        }
    };
    auto fill_black = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
        // В GUI-слое чёрная заливка соответствовала бы непрозрачному чёрному,
        // а в CPU-пути key-color чёрный прозрачен при композитинге — пропускаем.
        if (!gpu) {
            FillRectColorSimple(l, t, r, b, 0);
        }
    };
    if (screen_rect.Height() >= main_wnd->vis_charinfo->GetRect().Height()) {
        screen_rect.OffsetRect(0, screen_rect.Height() - main_wnd->vis_charinfo->GetRect().Height());
        draw_bmp(g_bmp_textbackr, screen_rect.left, screen_rect.top);

        CStructure* structure = nullptr;
        CUnit* unit = nullptr;
        uint16_t selected_id = (uint16_t)map->hovered_unit_id;
        CGameObject* found_obj = nullptr;
        int32_t found = 0;
        if (selected_id != 0 && main_wnd->drag_entry == nullptr) {
            found = MapLookup(map->objects, selected_id, found_obj);
        }
        if (selected_id != 0 && found != 0) {
            if (dynamic_cast<const CStructure*>(found_obj) != nullptr) {
                structure = (CStructure*)found_obj;
            } else {
                unit = (CUnit*)found_obj;
            }
        } else if (map->selected_object_count == 1) {
            if (dynamic_cast<const CStructure*>(map->primary_selected_object) != nullptr) {
                structure = (CStructure*)map->primary_selected_object;
            } else {
                unit = (CUnit*)map->primary_selected_object;
            }
        }

        if (structure != nullptr) {
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x1C, txt_building.GetLine(structure->typeId - 1), CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x2C, TxtFile::AllLines[0x13], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            char hp_text[0x10];
            sprintf(hp_text, "%d/%d", structure->hp, structure->hp_max);
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x36, hp_text, CGameFont::ALIGN_HCENTER, clrsh_Oxley, 1);
        } else if (unit != nullptr) {
            unit->DrawStatsPanel(&screen_rect);
        }

        screen_rect.OffsetRect(0, main_wnd->vis_charinfo->GetRect().Height() - screen_rect.Height());
    }

#ifdef A2CLIENT
    int32_t charinfo_h = main_wnd->vis_charinfo->GetRect().Height();
    bool has_info_panel = screen_rect.Height() >= charinfo_h;
    int32_t gap_end = has_info_panel ? (screen_rect.bottom - charinfo_h) : screen_rect.bottom;
    int32_t gap = gap_end - screen_rect.top;
    if (gap > 0) {
        fill_black(screen_rect.left, screen_rect.top, screen_rect.right, gap_end);
    }
    int32_t top_used = 0;
    if (g_bmp_extra800r != nullptr && gap >= g_bmp_extra800r->GetHeight(0)) {
        draw_bmp(g_bmp_extra800r, screen_rect.left, screen_rect.top);
        top_used = g_bmp_extra800r->GetHeight(0);
    } else if (g_bmp_extra1024r != nullptr && gap >= g_bmp_extra1024r->GetHeight(0)) {
        draw_bmp(g_bmp_extra1024r, screen_rect.left, screen_rect.top);
        top_used = g_bmp_extra1024r->GetHeight(0);
    }
    if (has_info_panel) {
        int32_t rem = gap - top_used;
        if (g_bmp_extra800r != nullptr && rem >= g_bmp_extra800r->GetHeight(0)) {
            draw_bmp(g_bmp_extra800r, screen_rect.left, gap_end - g_bmp_extra800r->GetHeight(0));
        } else if (g_bmp_extra1024r != nullptr && rem >= g_bmp_extra1024r->GetHeight(0)) {
            draw_bmp(g_bmp_extra1024r, screen_rect.left, gap_end - g_bmp_extra1024r->GetHeight(0));
        }
    }
#else
    if (g_ScreenSize.bottom > 600) {
        draw_bmp(g_bmp_extra1024r, screen_rect.left, screen_rect.top);
    } else if (g_ScreenSize.bottom > 480) {
        draw_bmp(g_bmp_extra800r, screen_rect.left, screen_rect.top);
    }
#endif
    if (gpu) {
        GetSpriteGL3().EndFrame();
        GetSpriteGL3().SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        SetClipRect(saved_clip);
    } else {
        UnlockBackSurface();
    }
    this->dirty = 0;
}

// 4b4490 (client: 4b8e5f)
int32_t VisSideStatus::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    int32_t result = CVisualObject::MsgProc(msg, wparam, lparam);

    MainWindow* main_wnd = GetMainWindow();
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    int32_t moved_up = (screen_rect.Height() >= main_wnd->vis_charinfo->GetRect().Height()) ? 1 : 0;

    if (result == 0) {
        switch (msg) {
        case VIS_MSG_FRAME_TICK:
            // GPU-слой (gui_fbo) очищается каждый кадр в BeginGuiFrame, поэтому
            // панель перерисовывается каждый кадр (на CPU back surface сохранялся
            // между кадрами и панель рисовалась только по dirty).
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME &&
                (GetTerrainGL3().initialized() || (moved_up != 0 && this->dirty != 0))) {
                this->Redraw();
            }
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
                this->UpdateCursor();
            }
            break;
        case VIS_MSG_SET_MAP_CONTEXT:
        case VIS_MSG_DATA_REFRESH:
        case VIS_MSG_STATUS_REFRESH:
            this->dirty = 1;
            break;
        }
    }
    return result;
}

// 4b45bb (client: 4b8f8a)
const char* VisSideStatus::GetHint() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        return nullptr;
    }
#ifdef A2CLIENT
    if (main_wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return nullptr;
    }
#endif

    VisPlayingArea* map = main_wnd->vis_map_context;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    CUnit* unit = nullptr;
    int32_t moved_up = (screen_rect.Height() >= main_wnd->vis_charinfo->GetRect().Height()) ? 1 : 0;
    if (map->selected_object_count == 1) {
#ifdef A2CLIENT
        if (map->primary_selected_object != nullptr && dynamic_cast<const CUnit*>(map->primary_selected_object) != nullptr) {
            unit = (CUnit*)map->primary_selected_object;
        }
#else
        unit = (CUnit*)map->primary_selected_object;
#endif
    }
    if (unit == nullptr || moved_up == 0) {
        return nullptr;
    }

    int32_t hint_y = mouse_pt.y - screen_rect.TopLeft().y - 2 - (this->rect.Height() - main_wnd->vis_charinfo->GetRect().Height());
    int32_t hint_x = mouse_pt.x - screen_rect.TopLeft().x;
    return unit->GetStatsHint(hint_x, hint_y);
}

// 4b3fa3 (client: 4b8974)
VisSideStatus::VisSideStatus(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    this->dirty = 0;
}

// 4b4810 (client: 4b91e0)
VisSideStatus::~VisSideStatus() {
}

// 4b0c84 (client: 4b55b6)
int32_t VisMiniMap::OnLButtonUp(uint32_t wparam, Point pos) {
    (void)wparam;
    (void)pos;
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        g_Cursors[0]->Use();
        main_wnd->ResetItemCursor();
    }
    return 1;
}


// 4b0c2f (client: 4b5561)
int32_t VisMiniMap::OnMouseMove(uint32_t wparam, Point pos) {
    if ((wparam & 1) != 0) {
        return this->OnLButtonDown(wparam, pos);
    }
    if ((wparam & 2) != 0) {
        return this->OnRButtonDown(wparam, pos);
    }
    return 0;
}


// 4b042e (client: 4b4d64)
void VisMiniMap::UpdateCursor() {
    MainWindow* main_wnd = GetMainWindow();
    CSprite256* cur_sprite = g_mousept.GetCursorSprite();
    Rect rc;
    this->ClientRectToScreen(&rc, this->rect);
    CCursor* new_cursor = nullptr;
    Point mpt(g_mousept.GetX(), g_mousept.GetY());
    if (rc.PtInRect(mpt)) {
        if (g_mousept.GetX() < g_ScreenSize.right - 2 || main_wnd->dialogsMask != DIALOG_MASK_INGAME) {
            if (g_mousept.GetY() == 0 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
                new_cursor = g_Cursors[9];
            } else {
                VisPlayingArea* mc = this->map_context;
#ifdef A2CLIENT
                if (mc == nullptr || mc->scenario == nullptr) {
                    return;
                }
#endif
                Scenario* scen = mc->scenario;
                Rect rc2;
                this->ClientRectToScreen(&rc2, this->rect);
                int32_t z = this->zoom;
                int32_t mode = 1;
                if (z < 0) {
                    z = 0;
                    mode = 2;
                }
                int32_t step = 1 << z;
                int32_t ox, oy;
                if (mode == 1) {
                    ox = (scen->GetWidth() - 0x10 << z) >> 1;
                    oy = (scen->GetHeight() - 0x10 << z) >> 1;
                } else {
                    ox = scen->GetWidth() - 0x10 >> 2;
                    oy = scen->GetHeight() - 0x10 >> 2;
                }
                oy = 0x52 - oy;
                ox = 0x48 - ox;
                Point pt2(g_mousept.GetX(), g_mousept.GetY());
                if (pt2.x - ox < 0 || pt2.y - oy < 0
                    || mc->map_width - 0x10 < (pt2.x - ox) >> z
                    || mc->map_height - 0x10 < (pt2.y - oy) >> z) {
                    new_cursor = g_Cursors[0x11];
                } else if (mc->selected_object_count == 0) {
                    new_cursor = g_Cursors[0x11];
                } else {
                    new_cursor = g_Cursors[0x12];
                    switch (mc->order_mode) {
                    case VisPlayingArea::ORDER_MODE_ATTACK:
                    case VisPlayingArea::ORDER_MODE_SWARM:
                        new_cursor = g_Cursors[0x13];
                        break;
                    case VisPlayingArea::ORDER_MODE_MOVE:
                        break;
                    case VisPlayingArea::ORDER_MODE_DEFEND:
                        new_cursor = g_Cursors[0x14];
                        break;
                    case VisPlayingArea::ORDER_MODE_CAST:
                        new_cursor = g_Cursors[0x16];
                        break;
                    case VisPlayingArea::ORDER_MODE_RETREAT:
                        new_cursor = g_Cursors[0x15];
                        break;
                    }
                    if ((mc->selection_flags & VisPlayingArea::SEL_NON_CONTROLLABLE) != 0) {
                        new_cursor = g_Cursors[0x11];
                    }
                }
            }
        } else {
            if (g_mousept.GetY() == 0) {
                new_cursor = g_Cursors[0xF];
            } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
                new_cursor = g_Cursors[0xC];
            } else {
                new_cursor = g_Cursors[0x10];
            }
        }
        if (main_wnd->drag_entry != nullptr) {
            new_cursor = main_wnd->item_cursor;
        }
        if (new_cursor != nullptr && cur_sprite != new_cursor->GetSprite()) {
            new_cursor->Use();
        }
    }
}


// 4af006 (client: 4b3946)
int32_t VisMiniMap::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    int32_t res = this->CVisualObject::MsgProc(msg, wparam, lparam);
    MainWindow* main_wnd = GetMainWindow();
    Rect rc;
    this->ClientRectToScreen(&rc, this->rect);
    if (res == 0) {
        switch (msg) {
        case VIS_MSG_FRAME_TICK:
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
                this->Redraw();
                this->UpdateCursor();
            }
            break;
        case VIS_MSG_SET_MAP_CONTEXT:
            this->map_context = (VisPlayingArea*)wparam;
            break;
        case VIS_MSG_MINIMAP_REBUILD:
            this->RebuildMap();
            res = 1;
            break;
        case VIS_MSG_DATA_REFRESH:
            this->viewer = -100;
            break;
        }
    }
    return res;
}


// 4b0aad (client: 4b53df)
int32_t VisMiniMap::OnRButtonDown(uint32_t wparam, Point pos) {
    VisPlayingArea* mc = this->map_context;
#ifdef A2CLIENT
    if (mc == nullptr || mc->scenario == nullptr) {
        return 0;
    }
#endif
    (void)GetMainWindow();
    Rect rc;
    this->ClientRectToScreen(&rc, this->rect);
    int32_t z = this->zoom;
    int32_t mode = 1;
    if (z < 0) {
        z = 0;
        mode = 2;
    }
    Scenario* scen = mc->scenario;
    int32_t x, y;
    if (mode == 1) {
        int32_t ox = 0x48 - ((scen->GetWidth() - 0x10 << z) >> 1);
        int32_t oy = 0x52 - ((scen->GetHeight() - 0x10 << z) >> 1);
        x = ((pos.x - ox) - rc.left >> z) - mc->view_tiles_x / 2;
        y = ((pos.y - oy) - rc.top >> z) - mc->view_tiles_y / 2;
    } else {
        int32_t ox = 0x48 - (scen->GetWidth() - 0x10 >> 2);
        int32_t oy = 0x52 - (scen->GetHeight() - 0x10 >> 2);
        x = ((pos.x - ox) - rc.left) * 2 - mc->view_tiles_x / 2;
        y = ((pos.y - oy) - rc.top) * 2 - mc->view_tiles_y / 2;
    }
    x = x + 8;
    y = y + 8;
    mc->MsgProc(VIS_MSG_SCROLL_VIEW, x, y);
    return 0;
}


// 4b0788 (client: 4b50be)
int32_t VisMiniMap::OnLButtonDown(uint32_t wparam, Point pos) {
    VisPlayingArea* mc = this->map_context;
#ifdef A2CLIENT
    if (mc == nullptr || mc->scenario == nullptr) {
        return 0;
    }
#endif
    MainWindow* main_wnd = GetMainWindow();
    Rect rc;
    this->ClientRectToScreen(&rc, this->rect);
    int32_t z = this->zoom;
    int32_t mode = 1;
    if (z < 0) {
        z = 0;
        mode = 2;
    }
    Scenario* scen = mc->scenario;
    int32_t ox, oy, x, y;
    if (mode == 1) {
        ox = 0x48 - ((scen->GetWidth() - 0x10 << z) >> 1);
        oy = 0x52 - ((scen->GetHeight() - 0x10 << z) >> 1);
        x = ((pos.x - ox) - rc.left >> z) - mc->view_tiles_x / 2;
        y = ((pos.y - oy) - rc.top >> z) - mc->view_tiles_y / 2;
    } else {
        ox = 0x48 - (scen->GetWidth() - 0x10 >> 2);
        oy = 0x52 - (scen->GetHeight() - 0x10 >> 2);
        x = ((pos.x - ox) - rc.left) * 2 - mc->view_tiles_x / 2;
        y = ((pos.y - oy) - rc.top) * 2 - mc->view_tiles_y / 2;
    }
    x = x + 8;
    y = y + 8;
    CSprite256* cur_sprite = g_mousept.GetCursorSprite();
    if (cur_sprite == g_Cursors[0x11]->GetSprite()) {
        mc->MsgProc(VIS_MSG_SCROLL_VIEW, x, y);
        return 0; // 4b0920: the scroll branch returns before the order mode is cleared
    } else {
        if (mode == 1) {
            x = ((pos.x - ox) - rc.left) >> z;
            y = ((pos.y - oy) - rc.top) >> z;
        } else {
            x = ((pos.x - ox) - rc.left) * 2;
            y = ((pos.y - oy) - rc.top) * 2;
        }
        x = x + 8;
        y = y + 8;
        if (cur_sprite == g_Cursors[0x12]->GetSprite()) {
            mc->SendGroupMove((uint16_t)x, (uint16_t)y);
        } else if (cur_sprite == g_Cursors[0x13]->GetSprite()) {
            uint32_t id = mc->FindObjectAtTile(x, y);
            if ((id & 0xffff) == 0) {
                mc->SendGroupAttackMove((uint16_t)x, (uint16_t)y);
            } else {
                mc->SendGroupAttack((uint16_t)id);
            }
        } else if (cur_sprite == g_Cursors[0x14]->GetSprite()) {
            uint32_t id = mc->FindObjectAtTile(x, y);
            if ((id & 0xffff) != 0) {
                mc->SendGroupAttackTarget((uint16_t)id);
            }
        } else if (cur_sprite == g_Cursors[0x16]->GetSprite()) {
            mc->FindObjectAtTile(x, y);
        } else if (cur_sprite == g_Cursors[0x15]->GetSprite()) {
            mc->SendGroupPatrol((uint16_t)x, (uint16_t)y);
        }
    }
    mc->order_mode = VisPlayingArea::ORDER_MODE_NONE;
    main_wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
    return 0;
}


// 4af0dc (client: 4b3a1c)
void VisMiniMap::RebuildMap() {
#ifdef A2CLIENT
    if (this->map_context == nullptr || this->map_context->scenario == nullptr) {
        return;
    }
#endif
    Scenario* scen = this->map_context->scenario;
    uint16_t mask = (uint16_t)(((0x3F >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
        | ((0x3F >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
        | ((0x3F >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F)));
    if (this->bitmap1 != nullptr) {
        GetSpriteGL3().InvalidateBmp(this->bitmap1);
        delete this->bitmap1;
    }
    if (this->bitmap2 != nullptr) {
        GetSpriteGL3().InvalidateBmp(this->bitmap2);
        delete this->bitmap2;
    }
    this->minimap_full_refresh = true;
    CBmp64* full = new CBmp64(scen->GetWidth() - 0x10, scen->GetHeight() - 0x10);
    uint16_t* full_data = (uint16_t*)full->GetData();
    uint16_t* landscape = scen->GetLandscape();
    uint16_t* minimap_data = (uint16_t*)g_bmp_minimapdata->GetData();
    for (int32_t y = 8; y < scen->GetHeight() - 8; y++) {
        for (int32_t x = 8; x < scen->GetWidth() - 8; x++) {
            LandscapeTile v(landscape[x + y * scen->GetWidth()]);
            int32_t mm_w = g_bmp_minimapdata->GetWidth(0);
            int32_t mm_h = g_bmp_minimapdata->GetHeight(0);
            int32_t full_w = full->GetWidth(0);
            full_data[(x - 8) + (y - 8) * full_w] =
                minimap_data[(v.client_tile_id >> 4) + mm_w * ((mm_h - 1) - v.sub_tile)];
        }
    }
    if (scen->GetHeight() < scen->GetWidth()) {
        if (scen->GetWidth() < 0x91) {
            if (scen->GetWidth() < 0x51) {
                if (scen->GetWidth() < 0x31) {
                    this->zoom = 2;
                } else {
                    this->zoom = 1;
                }
            } else {
                this->zoom = 0;
            }
        } else {
            this->zoom = -1;
        }
    } else {
        if (scen->GetHeight() < 0x91) {
            if (scen->GetHeight() < 0x51) {
                if (scen->GetHeight() < 0x31) {
                    this->zoom = 2;
                } else {
                    this->zoom = 1;
                }
            } else {
                this->zoom = 0;
            }
        } else {
            this->zoom = -1;
        }
    }
    int32_t w, h;
    if (this->zoom < 0) {
        w = (scen->GetWidth() - 0x10) >> 1;
        h = (scen->GetHeight() - 0x10) >> 1;
    } else {
        w = (scen->GetWidth() - 0x10) << this->zoom;
        h = (scen->GetHeight() - 0x10) << this->zoom;
    }
    this->bitmap1 = new CBmp64(w, h);
    this->bitmap2 = new CBmp64(w, h);
    GetSpriteGL3().InvalidateBmp(this->bitmap1);
    GetSpriteGL3().InvalidateBmp(this->bitmap2);
    uint16_t* b1data = (uint16_t*)this->bitmap1->GetData();
    if (this->zoom < 0) {
        for (int32_t y = 0; y < h; y++) {
            const uint16_t* prow = &full_data[(2 * (h - 1 - y)) * (2 * w)];
            for (int32_t x = 0; x < w; x++) {
                b1data[x + y * w] = (uint16_t)(((prow[2 * x] >> 2) & mask)
                    + ((prow[2 * x + 1] >> 2) & mask)
                    + ((prow[2 * w + 2 * x] >> 2) & mask)
                    + ((prow[2 * w + 2 * x + 1] >> 2) & mask));
            }
        }
    } else {
        for (int32_t y = 0; y < h; y++) {
            for (int32_t x = 0; x < w; x++) {
                b1data[x + y * w] = full_data[(x >> this->zoom)
                    + ((full->GetHeight(0) - 1) - (y >> this->zoom)) * full->GetWidth(0)];
            }
        }
    }
    int32_t z = this->zoom;
    int32_t step_dir = 1;
    if (z < 0) {
        z = 0;
        step_dir = 2;
    }
    int32_t step = 1 << z;
    uint8_t* heights = scen->GetOverlayMap();
    int32_t dst_off = 0;
    for (int32_t x = 8; x < scen->GetWidth() - 8; x += step_dir) {
        int32_t dst_y = 0;
        for (int32_t y = 8; y < scen->GetHeight() - 8; y += step_dir) {
            int32_t land_idx = x + y * scen->GetWidth();
            int32_t b1h = this->bitmap1->GetHeight(0);
            int32_t b1w = this->bitmap1->GetWidth(0);
            int32_t b1_idx = dst_off + ((b1h - 1) - dst_y) * b1w;
            uint8_t h00 = heights[land_idx];
            uint8_t h01 = heights[land_idx + 1];
            uint8_t h10 = heights[land_idx + scen->GetWidth()];
            uint8_t h11 = heights[land_idx + scen->GetWidth() + 1];
            uint16_t shade = 0x60 - (uint16_t)(((uint32_t)h00 + h01 + h10 + h11) >> 2);
            uint16_t px = b1data[b1_idx];
            uint32_t r = (((uint32_t)(uint16_t)((px >> (g_RBitShift & 0x1F)) & ((1 << g_RBits) - 1)) * shade) >> 5) << (8 - g_RBits & 0x1F);
            uint32_t rc = r & 0xFFFF;
            if (rc > 0xFF) {
                rc = 0xFF;
            }
            uint32_t g = (((uint32_t)(uint16_t)((px >> (g_GBitShift & 0x1F)) & ((1 << g_GBits) - 1)) * shade) >> 5) << (8 - g_GBits & 0x1F);
            uint32_t gc = g & 0xFFFF;
            if (gc > 0xFF) {
                gc = 0xFF;
            }
            uint32_t b = (((uint32_t)(uint16_t)((px >> (g_BBitShift & 0x1F)) & ((1 << g_BBits) - 1)) * shade) >> 5) << (8 - g_BBits & 0x1F);
            uint32_t bc = b & 0xFFFF;
            if (bc > 0xFF) {
                bc = 0xFF;
            }
            for (int32_t j = 0; j < step; j++) {
                for (int32_t i = 0; i < step; i++) {
                    b1data[b1_idx + i - j * this->bitmap1->GetWidth(0)] =
                        (uint16_t)(((rc >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
                            | ((gc >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
                            | ((bc >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F)));
                }
            }
            dst_y += step;
        }
        dst_off += step;
    }
    delete full;
}


// RGB565 -> RGBA8 (0xAABBGGRR), в точности как 565->8-бит в шейдере
// SpriteGL3 (r5*8+r5/4 и т.д.), чтобы GPU-миникарта совпадала с прежним
// атласным путём пиксель-в-пиксель.
static inline uint32_t MinimapRgb565ToRgba(uint16_t px) {
    uint32_t r5 = (px >> 11) & 0x1Fu;
    uint32_t g6 = (px >> 5) & 0x3Fu;
    uint32_t b5 = px & 0x1Fu;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g6 << 2) | (g6 >> 4);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);
    return 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
}

// 4afb8e (client: 4b44c4)
void VisMiniMap::Draw() {
    VisPlayingArea* mc = this->map_context;
    if (mc == nullptr) {
        return;
    }
    MainWindow* main_wnd = GetMainWindow();
    if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) != 0 || (main_wnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
        return;
    }
    // GPU-слой (gui_fbo) очищается каждый кадр, поэтому миникарта в GPU-режиме
    // должна перерисовываться каждый кадр, а не только при смене anim_tick.
    if (!GetTerrainGL3().initialized() && abs((int)(this->viewer - mc->anim_tick)) <= 10) {
        return;
    }
    this->viewer = mc->anim_tick;
    Rect rc;
    this->ClientRectToScreen(&rc, this->rect);
    Scenario* scen = mc->scenario;
    if (scen == nullptr) {
        return;
    }
    if (GetTerrainGL3().initialized()) {
        // GPU-путь: кристалл и скомпонованная bitmap2 кэшируются в отдельной
        // стриминговой RGBA-текстуре (160x158), которая перезаливается только
        // при minimap_dirty. Каждый кадр в GUI-FBO рисуется один квад текстуры
        // + маркеры объектов + рамка вьюпорта (GUI-FBO чистится каждый кадр).
        RenderScope scope(RenderLayer::Gui);
        Rect saved_clip;
        GetClipRect(&saved_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        int32_t z = this->zoom;
        int32_t mode = 1;
        if (z < 0) {
            z = 0;
            mode = 2;
        }
        int32_t step = 1 << z;
        uint16_t half_mask = (uint16_t)(((0x7F >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
            | ((0x7F >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
            | ((0x7F >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F)));
        int32_t ox, oy;
        if (mode == 1) {
            ox = ((scen->GetWidth() - 0x10) << z) >> 1;
            oy = ((scen->GetHeight() - 0x10) << z) >> 1;
        } else {
            ox = (scen->GetWidth() - 0x10) >> 2;
            oy = (scen->GetHeight() - 0x10) >> 2;
        }
        oy = 0x52 - oy;
        ox = 0x48 - ox;
        const bool updated = (mc->minimap_dirty != 0);
        const int32_t mm_w = rc.Width();
        const int32_t mm_h = rc.Height();
        if (mm_w > 0 && mm_h > 0) {
            const bool size_changed = (this->minimap_rgba_w != mm_w || this->minimap_rgba_h != mm_h)
                || (int32_t)this->minimap_rgba.size() != mm_w * mm_h;
            if (size_changed) {
                this->minimap_rgba.assign((size_t)mm_w * (size_t)mm_h, 0xFF000000u);
                this->minimap_rgba_w = mm_w;
                this->minimap_rgba_h = mm_h;
                this->minimap_full_refresh = true;
            }
            if (updated && this->bitmap2 != nullptr) {
                // CPU-обновление кэша bitmap2 (без записи в back surface):
                // база — bitmap1, поверх — кристалл/FOW по тем же правилам, что
                // и прямой CPU-цикл в back surface + копирование в bitmap2.
                const int32_t W = scen->GetWidth();
                const int32_t H = scen->GetHeight();
                CBmp64* mm = this->bitmap2;
                const int32_t bw = mm->GetWidth(0);
                const int32_t bh = mm->GetHeight(0);
                uint16_t* mm_data = (uint16_t*)mm->GetData();
                const int32_t b1w = this->bitmap1->GetWidth(0);
                const int32_t b1h = this->bitmap1->GetHeight(0);
                if (b1w == bw && b1h == bh) {
                    memcpy(mm_data, this->bitmap1->GetData(), (size_t)bw * (size_t)bh * 2u);
                }
                uint16_t* landscape = scen->GetLandscape();
                const uint16_t* cryst = (const uint16_t*)g_bmp_crystalr->GetData();
                const int32_t cw = g_bmp_crystalr->GetWidth(0);
                const int32_t ch = g_bmp_crystalr->GetHeight(0);
                int32_t i_sy = 0;
                for (int32_t sy = 8; sy < H - 8; sy += mode, i_sy++) {
                    int32_t y_local = i_sy * step;
                    int32_t i_sx = 0;
                    for (int32_t sx = 8; sx < W - 8; sx += mode, i_sx++) {
                        int32_t x_local = i_sx * step;
                        int32_t lidx = sx + sy * W;
                        uint16_t flags = (landscape[lidx] & LandscapeTile::FOW_MASK)
                            | (landscape[lidx + 1] & LandscapeTile::FOW_MASK)
                            | (landscape[lidx + W] & LandscapeTile::FOW_MASK)
                            | (landscape[lidx + W + 1] & LandscapeTile::FOW_MASK);
                        if (flags != 0 && flags != LandscapeTile::FOW_EXPLORED) {
                            continue;
                        }
                        for (int32_t j = 0; j < step; j++) {
                            int32_t yy = y_local + j;
                            int32_t cry = ch - 1 - (oy + yy);
                            int32_t drow = (bh - 1) - yy;
                            if (yy < 0 || yy >= bh || cry < 0 || cry >= ch) {
                                continue;
                            }
                            for (int32_t i = 0; i < step; i++) {
                                int32_t xx = x_local + i;
                                int32_t ccol = ox + xx;
                                if (xx < 0 || xx >= bw || ccol < 0 || ccol >= cw) {
                                    continue;
                                }
                                uint16_t s = cryst[cry * cw + ccol];
                                uint16_t* dst = &mm_data[drow * bw + xx];
                                if (flags == 0) {
                                    *dst = s;
                                } else {
                                    *dst = (uint16_t)(((s >> 1) & half_mask) + ((*dst >> 1) & half_mask));
                                }
                            }
                        }
                    }
                }
                mc->minimap_dirty = 0;
            }
            const bool refresh = this->minimap_full_refresh;
            if (refresh || updated) {
                if (refresh) {
                    // База виджета — кристалл (BMP bottom-up -> top-down RGBA).
                    const int32_t cw = g_bmp_crystalr ? g_bmp_crystalr->GetWidth(0) : 0;
                    const int32_t ch = g_bmp_crystalr ? g_bmp_crystalr->GetHeight(0) : 0;
                    const uint16_t* cryst = g_bmp_crystalr ? (const uint16_t*)g_bmp_crystalr->GetData() : nullptr;
                    uint32_t* wdst = this->minimap_rgba.data();
                    for (int32_t y = 0; y < mm_h; y++) {
                        uint32_t* row = wdst + (size_t)y * (size_t)mm_w;
                        for (int32_t x = 0; x < mm_w; x++) {
                            uint32_t px = 0xFF000000u;
                            if (cryst != nullptr && x < cw && y < ch) {
                                px = MinimapRgb565ToRgba(cryst[(ch - 1 - y) * cw + x]);
                            }
                            row[x] = px;
                        }
                    }
                }
                if (this->bitmap2 != nullptr) {
                    // Наложение bitmap2 поверх кристалла (top-down).
                    const int32_t bw = this->bitmap2->GetWidth(0);
                    const int32_t bh = this->bitmap2->GetHeight(0);
                    const uint16_t* bm = (const uint16_t*)this->bitmap2->GetData();
                    for (int32_t sy = 0; sy < bh; sy++) {
                        int32_t wy = oy + sy;
                        if (wy < 0 || wy >= mm_h) {
                            continue;
                        }
                        const uint16_t* srow = bm + (size_t)(bh - 1 - sy) * (size_t)bw;
                        uint32_t* drow = this->minimap_rgba.data() + (size_t)wy * (size_t)mm_w;
                        for (int32_t sx = 0; sx < bw; sx++) {
                            int32_t wx = ox + sx;
                            if (wx < 0 || wx >= mm_w) {
                                continue;
                            }
                            drow[wx] = MinimapRgb565ToRgba(srow[sx]);
                        }
                    }
                }
                this->minimap_full_refresh = false;
            }
            GetSpriteGL3().DrawStreamRgbaTexture(this, this->minimap_rgba.data(),
                mm_w, mm_h, rc.left, rc.top, updated || refresh);
        }
        auto pos = mc->objects.begin();
        while (pos != mc->objects.end()) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_pos = pos++; key = _cur_pos->first; obj = _cur_pos->second;
            obj->DrawMinimapRectGPU(rc.left + ox, rc.top + oy, this->zoom);
        }
        uint16_t frame_clr = (uint16_t)(((0xFF >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
            | ((0xFF >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
            | ((0xFF >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F)));
        int32_t fl, ft, fr, fb;
        if (mode == 1) {
            fl = (mc->view_x - 8) * step + rc.left + ox;
            ft = (mc->view_y - 8) * step + rc.top + oy;
            fr = fl - 1 + mc->view_tiles_x * step;
            fb = ft - 1 + mc->view_tiles_y * step;
        } else {
            fl = (mc->view_x - 8) / 2 + rc.left + ox;
            ft = (mc->view_y - 8) / 2 + rc.top + oy;
            fr = fl - 1 + mc->view_tiles_x / 2;
            fb = ft - 1 + mc->view_tiles_y / 2;
        }
        SpriteGL3& spr = GetSpriteGL3();
        spr.DrawRect(fl, ft, fr - fl + 1, 1, frame_clr);
        spr.DrawRect(fl, fb, fr - fl + 1, 1, frame_clr);
        spr.DrawRect(fr, ft, 1, fb - ft + 1, frame_clr);
        spr.DrawRect(fl, ft, 1, fb - ft + 1, frame_clr);
        SetClipRect(saved_clip);
        return;
    }
    {
    RenderScope scope(RenderLayer::Gui);
    int32_t z = this->zoom;
    int32_t mode = 1;
    if (z < 0) {
        z = 0;
        mode = 2;
    }
    int32_t step = 1 << z;
    uint16_t half_mask = (uint16_t)(((0x7F >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
        | ((0x7F >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
        | ((0x7F >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F)));
    int32_t ox, oy;
    if (mode == 1) {
        ox = ((scen->GetWidth() - 0x10) << z) >> 1;
        oy = ((scen->GetHeight() - 0x10) << z) >> 1;
    } else {
        ox = (scen->GetWidth() - 0x10) >> 2;
        oy = (scen->GetHeight() - 0x10) >> 2;
    }
    oy = 0x52 - oy;
    ox = 0x48 - ox;
    g_bmp_crystalr->Draw(rc.left, rc.top, 0, 0, 0);
    if (mc->minimap_dirty == 0) {
        this->bitmap2->Draw(rc.left + ox, rc.top + oy, 0, 0, 0);
    } else {
        this->bitmap1->Draw(rc.left + ox, rc.top + oy, 0, 0, 0);
    }
    if (mc->minimap_dirty != 0) {
        uint16_t* landscape = scen->GetLandscape();
        uint16_t* cryst_data = (uint16_t*)g_bmp_crystalr->GetData();
        int32_t cryst_w = g_bmp_crystalr->GetWidth(0);
        uint16_t* mm2_data = (uint16_t*)this->bitmap2->GetData();
        int32_t total;
        if (mode == 1) {
            total = ((scen->GetWidth() - 0x10) * (scen->GetHeight() - 0x10)) << ((this->zoom << 1) & 0x1F);
        } else {
            total = (scen->GetHeight() - 0x10) * (scen->GetWidth() - 0x10);
            total = (total + (total >> 31 & 3)) >> 2;
        }
        uint16_t* mm2_tail = mm2_data + total;
        int32_t dst_pix = rc.top * g_selDrawBitmap.dwWidth + rc.left;
        int32_t cryst_h = g_bmp_crystalr->GetHeight(0);
        int32_t src_row = ((cryst_h - 1) - oy) * cryst_w;
        int32_t dst_row = oy * g_selDrawBitmap.dwWidth;
        int32_t sy = 8;
        while (sy < scen->GetHeight() - 8) {
            int32_t cx = ox;
            int32_t sx = 8;
            while (sx < scen->GetWidth() - 8) {
                int32_t lidx = sx + sy * scen->GetWidth();
                uint16_t flags = (landscape[lidx] & LandscapeTile::FOW_MASK)
                    | (landscape[lidx + 1] & LandscapeTile::FOW_MASK)
                    | (landscape[lidx + scen->GetWidth()] & LandscapeTile::FOW_MASK)
                    | (landscape[lidx + scen->GetWidth() + 1] & LandscapeTile::FOW_MASK);
                uint16_t* src = &cryst_data[src_row + cx];
                uint16_t* dst = (uint16_t*)((uint16_t*)g_selDrawBitmap.lpSurface + dst_pix + dst_row + cx);
                if (flags == 0) {
                    for (int32_t j = step; j != 0; j--) {
                        for (int32_t i = step; i != 0; i--) {
                            *dst = *src;
                            src++;
                            dst++;
                        }
                        dst += g_selDrawBitmap.dwWidth - step;
                        src += -step - cryst_w;
                    }
                } else if (flags == LandscapeTile::FOW_EXPLORED) {
                    for (int32_t j = step; j != 0; j--) {
                        for (int32_t i = step; i != 0; i--) {
                            uint16_t s = *src++;
                            *dst = (uint16_t)(((s >> 1) & half_mask) + ((*dst >> 1) & half_mask));
                            dst++;
                        }
                        dst += g_selDrawBitmap.dwWidth - step;
                        src += -(cryst_w + step);
                    }
                }
                cx += step;
                sx += mode;
            }
            if (mode == 1) {
                for (int32_t i = 0; i < step; i++) {
                    mm2_tail -= (scen->GetWidth() - 0x10) << this->zoom;
                    memcpy(mm2_tail,
                        (uint16_t*)g_selDrawBitmap.lpSurface + g_selDrawBitmap.dwWidth * i
                            + dst_pix + dst_row + ox,
                        (scen->GetWidth() - 0x10) * (2 << this->zoom));
                }
            } else {
                mm2_tail -= (scen->GetWidth() - 0x10) >> 1;
                memcpy(mm2_tail,
                    (uint16_t*)g_selDrawBitmap.lpSurface + dst_pix + dst_row + ox,
                    scen->GetWidth() - 0x10);
            }
            src_row -= cryst_w * step;
            dst_row += g_selDrawBitmap.dwWidth * step;
            sy += mode;
        }
        mc->minimap_dirty = 0;
    }
    auto pos = mc->objects.begin();
    while (pos != mc->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_pos = pos++; key = _cur_pos->first; obj = _cur_pos->second;
        obj->DrawMinimapRect(rc.left + ox, rc.top + oy, this->zoom);
    }
    if (mode == 1) {
        DrawRectangleFrame((mc->view_x - 8) * step + rc.left + ox,
            (mc->view_y - 8) * step + rc.top + oy,
            (mc->view_x - 8) * step + rc.left + ox - 1 + mc->view_tiles_x * step,
            (mc->view_y - 8) * step + rc.top + oy - 1 + mc->view_tiles_y * step,
            (uint16_t)(((0xFF >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
                | ((0xFF >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
                | ((0xFF >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F))));
    } else {
        DrawRectangleFrame((mc->view_x - 8) / 2 + rc.left + ox,
            (mc->view_y - 8) / 2 + rc.top + oy,
            (mc->view_x - 8) / 2 + rc.left + ox - 1 + mc->view_tiles_x / 2,
            (mc->view_y - 8) / 2 + rc.top + oy - 1 + mc->view_tiles_y / 2,
            (uint16_t)(((0xFF >> (8 - g_RBits & 0x1F)) << (g_RBitShift & 0x1F))
                | ((0xFF >> (8 - g_GBits & 0x1F)) << (g_GBitShift & 0x1F))
                | ((0xFF >> (8 - g_BBits & 0x1F)) << (g_BBitShift & 0x1F))));
    }
    }
}


// 4aeec3 (client: 4b3803)
VisMiniMap::VisMiniMap(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: CVisualObject(_id, l, t, r, b, nullptr) {
#ifdef A2CLIENT
    this->map_context = nullptr;
#endif
    this->bitmap1 = nullptr;
    this->bitmap2 = nullptr;
    this->minimap_rgba_w = 0;
    this->minimap_rgba_h = 0;
    this->minimap_full_refresh = false;
}


// 4aef4d (client: 4b388d) - (scalar deleting dtor ??_G at 4B4730)
VisMiniMap::~VisMiniMap() {
    GetSpriteGL3().ReleaseStreamRgbaTexture(this);
    if (this->bitmap1 != nullptr) {
        GetSpriteGL3().InvalidateBmp(this->bitmap1);
        delete this->bitmap1;
    }
    if (this->bitmap2 != nullptr) {
        GetSpriteGL3().InvalidateBmp(this->bitmap2);
        delete this->bitmap2;
    }
}

// 43ab28 (client: 43cf38)
VisChatInputBox::VisChatInputBox(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameFont* _font, uint16_t* _clr, const char* hint)
    : CVisualObject(_id, l, t, r, b, hint) {
    this->font = _font;
    this->clr = _clr;
    this->cursor_visible = 1;
    this->match_player_index = -1;
    this->match_name_length = 0;
    this->flags |= 2;
}

// 43ac08 (client: 43d017) - (deleting dtor; the complete dtor 43AC08 only sets the vtable and calls the member dtors)
VisChatInputBox::~VisChatInputBox() = default;

// 43b32f (client: 43d73e)
void VisChatInputBox::Draw() {
    std::string line;
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    for (int32_t i = 0; i < IntSize(this->history); i++) {
        if (i == 0) {
            this->DrawInputLine(&this->history[0]);
        } else {
            this->font->DrawTxt(screen_rect.left, screen_rect.bottom - this->font->GetHeight() * (IntSize(this->history) - i + 1), this->history[i].c_str(), CGameFont::ALIGN_LEFT_TOP, this->clr);
        }
    }

    if (this->cursor_visible != 0) {
        line = this->input_line + '_';
    } else {
        line = this->input_line;
    }

    if (this->history.empty()) {
        this->DrawInputLine(&line);
    } else {
        this->font->DrawTxt(screen_rect.left, screen_rect.bottom - this->font->GetHeight(), line.c_str(), CGameFont::ALIGN_LEFT_TOP, this->clr);
    }
}

// 43b159 (client: 43d564)
int32_t VisChatInputBox::OnKeyDown(uint32_t wparam) {
    int32_t result = 0;
    switch (wparam) {
    case VK_BACK:
        if (g_kbControlState == 0) {
            this->BackspaceInputChar();
        } else {
            this->DeletePreviousWord();
        }
        result = 1;
        break;
    case VK_TAB:
        this->CompletePlayerName();
        result = 1;
        break;
    case VK_RETURN:
        if (!this->input_line.empty()) {
            this->history.push_back(this->input_line);
            this->input_line.clear();
        }
        // fall through
    case VK_ESCAPE:
        return CVisualObject::OnKeyDown(wparam);
    }
    return result;
}

// 43b283 (client: 43d692)
int32_t VisChatInputBox::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    if (msg == VIS_MSG_FRAME_TICK) {
        this->blink_now_tick = GetTicksMs();
        if (this->blink_now_tick - this->blink_last_tick > 500) {
            this->blink_last_tick = this->blink_now_tick;
            if (this->cursor_visible == 0) {
                this->cursor_visible = 1;
            } else {
                this->cursor_visible = 0;
            }
        }
        MainWindow* main_wnd = GetMainWindow();
        main_wnd->vis_map_context->full_redraw_requested = 1;
    }
    return CVisualObject::MsgProc(msg, wparam, lparam);
}

// 43b240 (client: 43d64b)
int32_t VisChatInputBox::OnChar(uint32_t wparam) {
    // CHAT_wmCharHandler (client 43D64B): allow '~' in patched client chat.
    if (wparam < ' ' || wparam == 0x7F) {
        return CVisualObject::OnChar(wparam);
    }
    this->AppendInputChar(EncodeChar((uint8_t)wparam));
    return 1;
}

// 43ad35 (client: 43d144)
void VisChatInputBox::WriteData(void* buf) {
    std::string* out = (std::string*)buf;
    for (int32_t i = 0; i < IntSize(this->history); i++) {
        *out += this->history[i];
    }
}

// 43acca (client: 43d0d9)
void VisChatInputBox::ReadData(const void* buf) {
    this->input_line = StrFromCStr((const char*)buf);
}

// 43c020 (client: 43e3b0)
uint32_t VisChatInputBox::DataSize() {
    return 4;
}

// 497330 (client: 49a9b0)
int32_t VisChatInputBox::GetMatchNameLength() {
    return this->match_name_length;
}

// 4972f0 (client: 49a970)
int32_t VisChatInputBox::GetMatchPlayerIndex() {
    return this->match_player_index;
}

// 43ad86 (client: 43d195) - commit current line to history
void VisChatInputBox::SaveHistoryBackup() {
    this->history_backup = this->history;
}

// 43ac8c (client: 43d09b) - reset input/history state
void VisChatInputBox::ResetInputState() {
    this->match_player_index = -1;
    this->match_name_length = 0;
    this->history.clear();
    this->input_line.clear();
}

// 43ada3 (client: 43d1b2) - recall previous line from history
void VisChatInputBox::RecallHistoryPrev() {
    this->history = this->history_backup;
    this->input_line.clear();
    if (!this->history.empty()) {
        this->input_line = this->history.back();
        this->history.pop_back();
    }
}

// 43ae1c (client: 43d22b)
void VisChatInputBox::AppendInputChar(uint8_t ch) {
    if (this->font->GetStrWidth(this->input_line.c_str()) + this->font->GetStrWidth("_") < this->rect.Width()) {
        this->input_line += (char)ch;
        MainWindow* main_wnd = GetMainWindow();
        main_wnd->vis_map_context->full_redraw_requested = 1;
    } else if (IntSize(this->history) < 2) {
        int32_t pos = StrReverseFind(this->input_line, ' ');
        if (pos < 10) {
            this->history.push_back(this->input_line);
            this->input_line.clear();
        } else {
            std::string left = StrLeft(this->input_line, pos + 1);
            this->history.push_back(left);
            this->input_line = StrRight(this->input_line, IntSize(this->input_line) - pos - 1);
        }
        StrTrimLeft(this->input_line);
        this->AppendInputChar(ch);
    }
}

// 43b03a (client: 43d445)
void VisChatInputBox::BackspaceInputChar() {
    this->input_line = StrLeft(this->input_line, IntSize(this->input_line) - 1);
    StrTrimLeft(this->input_line);
    if (this->input_line.empty() && !this->history.empty()) {
        this->input_line = this->history.back();
        this->history.pop_back();
        StrTrimLeft(this->input_line);
    }
}

// 43aae0 (client: 43cef0) - chat separator test (' ', ',', '.', ':', ';')
int32_t IsWordSeparator(char ch) {
    if (ch == ' ' || ch == ',' || ch == '.' || ch == ':' || ch == ';') {
        return 1;
    }
    return 0;
}

// 476236 (client: 479f82) - lowercase respecting DOS CP
void MakeLowerDosCp(std::string* str) {
    std::string lowered(*str);
    StrMakeLower(lowered);

    if (g_isDosCP == 1) {
        for (int32_t i = 0; i < IntSize(*str); i++) {
            uint8_t c = (*str)[i];
            if (c >= 0x80 && c < 0x90) {
                (*str)[i] = c + 0x20;
            } else if (c >= 0x90 && c < 0xA0) {
                (*str)[i] = c + 0x50;
            } else if (c < 0x80) {
                (*str)[i] = lowered[i];
            }
        }
    } else {
        *str = lowered;
    }
}

// 476987 (client: 47a6d3) - insert thousands separators
void InsertThousandsSeparators(std::string* str) {
    std::string work(*str);
    int32_t len = IntSize(work);
    str->clear();

    while (len > 3) {
        if (len == 4) {
            char first = work[0];
            if (first == '-' || first == '+') {
                break;
            }
        }
        *str = ',' + StrRight(work, 3) + *str;
        work = StrLeft(work, len - 3);
        len = IntSize(work);
    }

    *str = work + *str;
}

// 43b724 (client: 43db33)
void VisChatInputBox::CompletePlayerName() {
    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = main_wnd->vis_map_context;
    int32_t pos = IntSize(this->input_line) - 1;
    if (pos == -1) {
        return;
    }
    int32_t start = 0;
    if (this->input_line[0] == '=' || this->input_line[0] == '-') {
        start = 1;
    }
    if (IsWordSeparator(this->input_line[pos]) != 0) {
        return;
    }
    while (pos >= start && IsWordSeparator(this->input_line[pos]) == 0) {
        pos--;
    }
    std::string word = StrMid(this->input_line, pos + 1);
    if (word.empty()) {
        return;
    }
    int32_t word_end = pos;
    MakeLowerDosCp(&word);
    std::vector<std::string> candidates;
    for (MapPlayerData* player : map->map_players) {
        if (player != 0 && (player->flags & 1) == 0) {
            candidates.push_back(player->name);
        }
    }
    for (int32_t i = 0; i < IntSize(word); i++) {
        int32_t j = 0;
        while (j < IntSize(candidates)) {
            std::string cand = candidates[j];
            MakeLowerDosCp(&cand);
            if (i >= IntSize(cand) || word[i] != cand[i]) {
                VecRemoveAt(candidates, j);
            } else {
                j++;
            }
        }
        if (candidates.empty()) {
            return;
        }
    }
    this->input_line = StrLeft(this->input_line, word_end + 1) + candidates[0];
    map->full_redraw_requested = 1;
}

// 43ba75 (client: 43de84)
void VisChatInputBox::DeletePreviousWord() {
    int32_t pos = IntSize(this->input_line) - 1;
    if (pos == -1) {
        return;
    }
    while (pos > 0 && IsWordSeparator(this->input_line[pos]) == 0) {
        this->BackspaceInputChar();
        pos = IntSize(this->input_line) - 1;
    }
    this->BackspaceInputChar();
}

// 43b504 (client: 43d913)
void VisChatInputBox::DrawInputLine(std::string* str) {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    this->match_player_index = -1;
    this->match_name_length = 0;
#ifdef A2CLIENT
    // CHAT_tilde0 hook (43D976): double tildes in the chat input line so
    // the font renderer shows a literal tilde instead of a color-code escape
    this->font->DrawTxt(screen_rect.left, screen_rect.bottom - this->font->GetHeight() * (IntSize(this->history) + 1),
                          TangarDoubleTilde((*str).c_str()).c_str(), CGameFont::ALIGN_LEFT_TOP, this->clr);
#else
    this->font->DrawTxt(screen_rect.left, screen_rect.bottom - this->font->GetHeight() * (IntSize(this->history) + 1), (*str).c_str(), CGameFont::ALIGN_LEFT_TOP, this->clr);
#endif
    if (!str->empty() && (*str)[0] == '-') {
        std::string name_part = StrMid(*str, 1);
        MainWindow* main_wnd = GetMainWindow();
        VisPlayingArea* map = main_wnd->vis_map_context;
        for (int32_t i = 0; i < IntSize(map->map_players); i++) {
            MapPlayerData* player = map->map_players[i];
            if (player != 0) {
                std::string pname = player->name;
                if (pname == StrLeft(name_part, IntSize(pname))) {
                    this->match_player_index = i;
                    this->match_name_length = IntSize(pname) + 1;
                    break;
                }
            }
        }
    }
}

// 43be9f (client: 43e2ae)
void VisChatBar::RepositionAboveDialogs() {
    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = (VisPlayingArea*)this->parent;
    Size size = this->rect.GetSize();
    int32_t total_height = this->rect.Height();
    if (map->IsBookOpen() != 0) {
        total_height += main_wnd->vis_spellbook->GetRect().Height();
    }
    if (map->IsBagOpen() != 0) {
        total_height += main_wnd->vis_invtype1->GetRect().Height();
    }
    Point top_left(0, map->GetRect().BottomRight().y - total_height);
    this->rect = Rect(top_left, size);
}

// 43bc3c (client: 43e04b)
void VisChatBar::OnCreate() {
    this->text_block = new VisChatInputBox(4, 0, 0, this->rect.Width(), g_font1->GetHeight() * 3, g_font1, clrsh_ShockingBlack, nullptr);
    this->rect.bottom = this->rect.top + g_font1->GetHeight() * 3 + 4;
    this->AddChild(this->text_block);
    this->active = 0;
}

#ifdef A2CLIENT
// Chat history subsystem (a2mgr chat_history.cpp): a stack of
// previously sent messages navigable with Up/Down in the chat console.
// Each entry is the list of wrapped lines; restoring writes all but the
// last line back into the wrap array and the last line into input_line.
static std::list<std::vector<std::string>*> s_sent_history;
static int32_t s_history_index = 0;
#endif

// 43bdec (client: 43e1fb)
int32_t VisChatBar::OnKeyDown(uint32_t wparam) {
#ifdef A2CLIENT
    // CHAT_keyDown hook (43E1FB): Up/Down navigate the sent-message
    // history; Enter commits the current message into it
    if (wparam == VK_UP) {
        if (s_history_index > 0 && this->text_block != nullptr) {
            s_history_index--;
            std::vector<std::string>* entry = *ListNth(s_sent_history, s_history_index);
            this->text_block->history.clear();
            for (int32_t i = 0; i < IntSize(*entry) - 1; i++) {
                this->text_block->history.push_back((*entry)[i]);
            }
            this->text_block->input_line = (*entry)[(IntSize(*entry) - 1)];
        }
        return 1;
    }
    if (wparam == VK_DOWN) {
        if (s_history_index + 1 < IntSize(s_sent_history) && this->text_block != nullptr) {
            s_history_index++;
            std::vector<std::string>* entry = *ListNth(s_sent_history, s_history_index);
            this->text_block->history.clear();
            for (int32_t i = 0; i < IntSize(*entry) - 1; i++) {
                this->text_block->history.push_back((*entry)[i]);
            }
            this->text_block->input_line = (*entry)[(IntSize(*entry) - 1)];
        }
        return 1;
    }
    if (wparam == VK_RETURN) {
        // consoleEnter + addString: VisChatInputBox::OnKeyDown already moved any
        // non-empty input_line into history; empty Enter closes without sending.
        if (this->text_block != nullptr && !this->text_block->history.empty()) {
            std::vector<std::string>* entry = new std::vector<std::string>();
            *entry = this->text_block->history;
            s_sent_history.push_back(entry);
            s_history_index = IntSize(s_sent_history);
            this->text_block->SaveHistoryBackup();
            this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        } else {
            this->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        }
        return 1;
    }
    if (wparam == VK_ESCAPE) {
        this->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        return 1;
    }
    return VisScreen::OnKeyDown(wparam);
#else
    if (wparam == VK_RETURN) {
        this->text_block->SaveHistoryBackup();
        this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        return 1;
    }
    if (wparam == VK_ESCAPE) {
        this->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        return 1;
    }
    if (wparam == VK_UP) {
        this->text_block->RecallHistoryPrev();
    }
    return VisScreen::OnKeyDown(wparam);
#endif
}

// 43bd2e (client: 43e13d)
void VisChatBar::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();
    main_wnd->console_active = 1;
    memset(this->buffer, 0, 0x100);
    this->text_block->ResetInputState();
    VisScreen::DoOpen();
    this->active = 1;
    this->text_block->blink_last_tick = GetTicksMs();
}

// 43bdcb (client: 43e1da)
int32_t VisChatBar::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    return VisScreen::MsgProc(msg, wparam, lparam);
}

// 43bd96 (client: 43e1a5)
void VisChatBar::DoClose(uint32_t code) {
    MainWindow* main_wnd = GetMainWindow();
    main_wnd->console_active = 0;
    this->active = 0;
    VisScreen::DoClose(code);
}

// 43be80 (client: 43e28f)
void VisChatBar::Draw() {
    if (this->active != 0) {
        // VisScreen::DrawBackground сам открывает вложенный RenderScope, а
        // дочерние элементы рисуются уже после него — внешний RenderScope
        // держит GUI-слой и GPU-пайплайн активными на всё поддерево.
        RenderScope scope(RenderLayer::Gui);
        VisScreen::Draw();
    }
}

// 4972d0 (client: 49a950)
int32_t VisChatBar::GetMatchPlayerIndex() {
    return this->text_block->GetMatchPlayerIndex();
}

// 497310 (client: 49a990)
int32_t VisChatBar::GetMatchNameLength() {
    return this->text_block->GetMatchNameLength();
}

// 43be73 (client: 43e282)
void VisChatBar::DrawBackground(Rect* rect) {
}

// 43bb70 (client: 43df7f)
VisChatBar::VisChatBar(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}

// 43c000 (client: 43e420)
VisChatBar::~VisChatBar() {
}

// 4b12e3 (client: 4b5c15)
void VisOrderToolbar::Draw() {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    MainWindow* main_wnd = GetMainWindow();

    if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        if (GetTerrainGL3().initialized()) {
            RenderGpuScope gpu_pipe(true);
            Rect saved_clip;
            GetClipRect(&saved_clip);
            Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
            SetClipRect(full_clip);
            SpriteGL3& spr = GetSpriteGL3();
            spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
            spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
            if (this->enabled == 0) {
                spr.DrawBmpSubRect(g_bmp_headsr, screen_rect.left, screen_rect.top,
                    0, 0, g_bmp_headsr->GetWidth(0), g_bmp_headsr->GetHeight(0));
            } else {
                spr.DrawBmpSubRect(g_bmp_cmdbarr, screen_rect.left, screen_rect.top,
                    0, 0, g_bmp_cmdbarr->GetWidth(0), g_bmp_cmdbarr->GetHeight(0));
                for (int32_t i = 0; i < 8; i++) {
                    if ((this->avail_orders_mask & (1 << i)) == 0) {
                        int32_t x = (i & 3) * 0x22 + 8;
                        int32_t y = (i >> 2) * 0x22 + 7;
                        spr.DrawBmpSubRect(g_bmp_cmdempr, screen_rect.left + x, screen_rect.top + y,
                            x, y, x + 0x22, y + 0x22);
                    }
                }
                int32_t sel = (int32_t)this->selected_order;
                if (sel >= 0) {
                    int32_t x = (sel & 3) * 0x22 + 8;
                    int32_t y = (sel >> 2) * 0x22 + 7;
                    spr.DrawBmpSubRect(g_bmp_cmddnr, screen_rect.left + x, screen_rect.top + y,
                        x, y, x + 0x22, y + 0x22);
                }
            }
            spr.EndFrame();
            spr.SetRenderTarget(0);
            GetTerrainGL3().EndGuiFrame();
            SetClipRect(saved_clip);
        } else {
            {
            RenderScope scope(RenderLayer::Gui);
            if (this->enabled == 0) {
                g_bmp_headsr->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
            } else {
                g_bmp_cmdbarr->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
                for (int32_t i = 0; i < 8; i++) {
                    if ((this->avail_orders_mask & (1 << i)) == 0) {
                        int32_t x = (i & 3) * 0x22 + 8;
                        int32_t y = (i >> 2) * 0x22 + 7;
                        g_bmp_cmdempr->DrawSubRect(screen_rect.left + x, screen_rect.top + y, x, y, x + 0x22, y + 0x22);
                    }
                }
                int32_t sel = (int32_t)this->selected_order;
                if (sel >= 0) {
                    int32_t x = (sel & 3) * 0x22 + 8;
                    int32_t y = (sel >> 2) * 0x22 + 7;
                    g_bmp_cmddnr->DrawSubRect(screen_rect.left + x, screen_rect.top + y, x, y, x + 0x22, y + 0x22);
                }
            }
            }
        }
        this->dirty = 0;
    }
}

// 4b107b (client: 4b59ad)
int32_t VisOrderToolbar::OnLButtonDown(uint32_t wparam, Point pos) {
    Rect screen_rect;
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        return 1;
    }
    this->ClientRectToScreen(&screen_rect, this->rect);
    VisPlayingArea* map = this->map_context;
    if (this->enabled != 0) {
        for (int32_t i = 0; i < 8; i++) {
            if ((this->avail_orders_mask & (1 << i)) != 0) {
                int32_t x = screen_rect.left + 8 + (i & 3) * 0x22;
                int32_t y = screen_rect.top + 7 + (i >> 2) * 0x22;
                Rect rc(x, y, x + 0x22, y + 0x22);
                if (rc.PtInRect(pos) != 0) {
                    if (this->selected_order == (uint32_t)i) {
                        return 1;
                    }
                    if (i == 4 && map->IsBookOpen() != 0) {
                        return 1;
                    }
                    this->selected_order = i;
                    this->Redraw();
                    map->MsgProc(VIS_MSG_ORDER_MODE_CHANGED, i, 0);
                    return 1;
                }
            }
        }
        this->selected_order = 0xffffffff;
        this->Redraw();
        map->MsgProc(VIS_MSG_ORDER_MODE_CHANGED, 0xffffffff, 0);
    }
    return 1;
}

// 4b0ed1 (client: 4b5803)
int32_t VisOrderToolbar::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    int32_t result = CVisualObject::MsgProc(msg, wparam, lparam);
    MainWindow* main_wnd = GetMainWindow();
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    if (result == 0) {
        switch (msg) {
        case VIS_MSG_FRAME_TICK:
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
                if (this->dirty != 0 || GetTerrainGL3().initialized()) {
                    this->Redraw();
                }
                this->UpdateCursor();
            }
            break;
        case VIS_MSG_SET_MAP_CONTEXT:
            this->map_context = (VisPlayingArea*)wparam;
            break;
        case VIS_MSG_ORDERS_ENABLE:
            if (this->enabled == 0 || this->avail_orders_mask != wparam) {
                this->enabled = 1;
                this->dirty = 1;
                this->avail_orders_mask = wparam;
            }
            result = 1;
            break;
        case VIS_MSG_ORDERS_DISABLE:
            if (this->enabled != 0) {
                this->enabled = 0;
                this->dirty = 1;
            }
            result = 1;
            break;
        case VIS_MSG_ORDERS_CLEAR:
            if (this->enabled != 0) {
                this->selected_order = 0xffffffff;
                this->dirty = 1;
            }
            break;
        case VIS_MSG_TOOLBAR_ORDER_SELECT:
            if (this->enabled != 0 && this->selected_order != wparam && ((1 << wparam) & this->avail_orders_mask) != 0) {
                this->selected_order = wparam;
                this->dirty = 1;
            }
            result = 1;
            break;
        }
    }
    return result;
}

// 4b0d9a (client: 4b56cc)
const char* VisOrderToolbar::GetHint() {
    if (this->enabled != 0) {
        MainWindow* main_wnd = GetMainWindow();
        if ((main_wnd->dialogsMask & (DIALOG_MASK_POPUP | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP)) == 0 && main_wnd->drag_entry == nullptr) {
            Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
            Rect screen_rect;
            this->ClientRectToScreen(&screen_rect, this->rect);
            for (int32_t i = 0; i < 8; i++) {
                if ((this->avail_orders_mask & (1 << i)) != 0) {
                    int32_t x = screen_rect.left + 8 + (i & 3) * 0x22;
                    int32_t y = screen_rect.top + 7 + (i >> 2) * 0x22;
                    Rect rc(x, y, x + 0x22, y + 0x22);
                    if (rc.PtInRect(mouse_pt) != 0) {
                        return TxtFile::AllLines[i];
                    }
                }
            }
        }
    }
    return nullptr;
}

// 4b0cfc (client: 4b562e)
VisOrderToolbar::VisOrderToolbar(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    this->selected_order = 0xffffffff;
    this->enabled = 0;
    this->dirty = 0;
}

// 4b4790 (client: 4b9160)
VisOrderToolbar::~VisOrderToolbar() {
}

// 4b12b3 (client: 4b5be5)
int32_t VisOrderToolbar::OnMouseMove(uint32_t wparam, Point pos) {
    if ((wparam & 1) != 0) {
        this->OnLButtonDown(wparam, pos);
    }
    return 0;
}

// 4b1213 (client: 4b5b45)
int32_t VisOrderToolbar::OnLButtonDblClk(uint32_t wparam, Point pos) {
    return this->OnLButtonDown(wparam | 1, pos);
}

// 4b124c (client: 4b5b7e)
int32_t VisOrderToolbar::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        g_Cursors[0]->Use();
        main_wnd->ResetItemCursor();
    }
    return 1;
}

// 4b1287 (client: 4b5bb9)
int32_t VisOrderToolbar::OnRButtonUp(uint32_t wparam, Point pos) {
    return this->map_context->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
}

// 4b1201 (client: 4b5b33)
int32_t VisOrderToolbar::OnRButtonDown(uint32_t wparam, Point pos) {
    return 1;
}

// 4b123a (client: 4b5b6c)
int32_t VisOrderToolbar::OnRButtonDblClk(uint32_t wparam, Point pos) {
    return 1;
}

// 4b1468 (client: 4b5d9a)
void VisOrderToolbar::UpdateCursor() {
    MainWindow* main_wnd = GetMainWindow();
    CSprite256* cur_sprite = g_mousept.GetCursorSprite();

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    CCursor* new_cursor = nullptr;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    if (screen_rect.PtInRect(mouse_pt)) {
        if (g_mousept.GetX() >= g_ScreenSize.right - 2 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
            if (g_mousept.GetY() == 0) {
                new_cursor = g_Cursors[CURSOR_ARROW1];
            } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
                new_cursor = g_Cursors[CURSOR_ARROW2];
            } else {
                new_cursor = g_Cursors[CURSOR_ARROW3];
            }
        } else {
            if (screen_rect.PtInRect(mouse_pt)) {
                new_cursor = g_Cursors[CURSOR_DEFAULT];
            }
        }
        if (main_wnd->drag_entry != nullptr) {
            new_cursor = main_wnd->item_cursor;
        }
    }

    if (new_cursor == nullptr) {
        return;
    }
    if (new_cursor->GetSprite() == cur_sprite) {
        return;
    }
    new_cursor->Use();
}
