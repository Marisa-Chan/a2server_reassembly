#include "core/win_ui_compat.h"
#include "patch/client_config.h"
#include "patch/locale.h"
#include "patch/stats_level.h"
#include "core/fs_util.h"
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
#include "vis_char.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_menu.h"
#include "vis_shop.h"
#include "vis_inventory.h"
#include "gfx_render_pipeline.h"

// Blink-cycle state (binary: 659530, 659518, 62CCF4, 62CCF8, 659550, 65953C)
static uint32_t blink_hover_time = 0;
static uint32_t blink_cycle_time = 0;
static int32_t blink_hover_slot = -1;
static int32_t blink_cycle_len = 4;
static int32_t blink_slot = 0;
static uint8_t blink_inited = 0;

// 4303c8 (client: 4322bb)
int32_t VisCharSelectButtons::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* mainwnd = GetMainWindow();

    if (this->mouse_down_box > -1 && this->mouse_down_box < 4 &&
        this->GetMouseOnBox(pos) == this->mouse_down_box) {
        int32_t box = this->mouse_down_box;
        this->mouse_down_box = -1;
        this->UpdateMouseOverBox(wparam, pos);

        MainWindow* mwnd = GetMainWindow();

        switch (box) {
        case 0:
            if (this->parent_screen->roster_list->renaming == 0)
            {
                int32_t idx = this->parent_screen->roster_list->selected_row;
                if (idx == this->parent_screen->session->GetCharacterRosterCount() - 1 &&
                    mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
                    IntSize(this->parent_screen->session->hat_char_ids) > 15) {
                    VisScreen* mbox = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(141), nullptr, 0x2000);
                    mwnd->vis_msgbox_list = mbox;
                    mwnd->ModalScreen(mbox);
                } else if (idx == this->parent_screen->session->GetCharacterRosterCount() - 1 &&
                    mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
                    mwnd->hat_settings.deathmatch != 0 && mwnd->hat_settings.deathmatch != GAME_TYPE_CAMPAIGN) {
                    VisScreen* mbox = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(142), nullptr, 0x2000);
                    mwnd->vis_msgbox_list = mbox;
                    mwnd->ModalScreen(mbox);
                } else {
                    this->parent_screen->CloseOk();
                }
            }
            break;

        case 1:
            if (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
                mwnd->hat_settings.deathmatch != 0 && mwnd->hat_settings.deathmatch != GAME_TYPE_CAMPAIGN) {
                break;
            }
            if (this->parent_screen->roster_list->renaming == 0) {
                int32_t idx = this->parent_screen->roster_list->selected_row;
                if (idx != this->parent_screen->session->GetCharacterRosterCount() - 1) {
                    std::string str = std::string(txt_patch.GetLine(93)) + std::string(this->parent_screen->session->character_name) + std::string(txt_patch.GetLine(94));
                    VisScreen* box = new VisMessageBoxWithList(1, 64, 100, 380, 594, str.c_str(), nullptr, 4);
                    mwnd->vis_msgbox_list = box;
                    mwnd->ModalScreen(box);

                    if (box->GetCloseCode() == VIS_MSG_BOX_OK) {
                        this->parent_screen->session->DeleteSelectedCharacter();

                        if (idx < this->parent_screen->session->GetCharacterRosterCount() - 1) {
                            this->parent_screen->session->LoadCharacterRosterEntry(idx);
                            this->parent_screen->vis_stats->ReadUnitStats();
                            this->parent_screen->SelectCharacter(this->parent_screen->selected_unit);
                        } else {
                            this->parent_screen->roster_list->selected_row = this->parent_screen->session->GetCharacterRosterCount() - 1;
                            if (this->parent_screen->selected_unit != nullptr) {
                                this->parent_screen->selected_unit->SetSelected(0);
                            }
                            this->parent_screen->map_context->UpdateSelectionState();
                        }
                    }
                }
            }
            break;

        case 2:
            if (this->parent_screen->roster_list->renaming == 0) {
                this->parent_screen->OpenRenameWindow();
                if (this->parent_screen->snd_rename) {
                    this->parent_screen->snd_rename->Play();
                }
            }
            break;

        case 3:
            if (this->parent_screen->roster_list->renaming == 0) {
                this->parent_screen->CloseCancel();
            }
            break;
            
        default:
            break;
        }
    }
    return 1;
}

// 430750 (client: 43281c)
int VisCharSelectButtons::GetMouseOnBox(Point pos) {
    pos -= this->parent_screen->rect.TopLeft();

    for (int i = 0; i < 4; i++) {
        if (this->areas[i].PtInRect(pos)) {
            return i;
        }
    }
    return -1;
}

// 4307d7 (client: 4328a3)
void VisCharSelectButtons::UpdateMouseOverBox(uint32_t wparam, Point pos) {
    int over = this->GetMouseOnBox(pos);
    if (over >= 0 && (wparam & 1) == 0) {
        this->mouse_over_box = over;
    } else if (over >= 0 && this->mouse_down_box == over && (wparam & 1) != 0) {
        this->mouse_over_box = over;
    } else {
        this->mouse_over_box = -1;
    }
}

// 43005f (client: 431f52)
void VisCharSelectButtons::Draw() {
    Point top_left = this->parent_screen->rect.TopLeft();
    if (this->parent_screen->active_flag != 0) {
        RenderScope scope(RenderLayer::Gui);
        this->bmp_area->Draw(top_left.x + this->rect.left, top_left.y + this->rect.top, 0, 0, 0);
        for (int32_t i = 0; i < 4; i++) {
            uint16_t* pal;
            if (this->mouse_over_box == i) {
                pal = palette_paris_daisy->GetPalette(0);
            } else {
                pal = palette_husk->GetPalette(0);
            }
            if (this->mouse_over_box < 0 || this->mouse_down_box != this->mouse_over_box || this->mouse_over_box != i) {
                g_font4->DrawTxt(top_left.x + this->areas[i].left + this->areas[i].Width() / 2,
                                 top_left.y + this->areas[i].top + this->areas[i].Height() / 2,
                                 this->captions[i].c_str(), CGameFont::ALIGN_CENTER, pal);
            } else {
                this->buttons_bmp[i]->DrawSubRectMasked(top_left.x + this->areas[i].left, top_left.y + this->areas[i].top,
                                                0, 0, this->areas[i].Width(), this->areas[i].Height());
                g_font4->DrawTxt(top_left.x + this->areas[i].left + this->areas[i].Width() / 2,
                                 top_left.y + this->areas[i].top + 1 + this->areas[i].Height() / 2,
                                 this->captions[i].c_str(), CGameFont::ALIGN_CENTER, pal);
            }
        }
    }
}

// 430a1a (client: 432ae6)
void VisCharSelectButtons::FreeBitmaps() {
    for (int32_t i = 0; i < 4; i++) {
        if (this->buttons_bmp[i] != nullptr) {
            delete this->buttons_bmp[i];
        }
        this->buttons_bmp[i] = nullptr;
        // Never assigned anywhere; kept faithful — dispatch is virtual so the
        // static type only satisfies the compiler.
        if (this->gap_0x84[i] != nullptr) {
            delete static_cast<CBmp64*>(this->gap_0x84[i]);
        }
        this->gap_0x84[i] = nullptr;
    }
    if (this->bmp_area != nullptr) {
        delete this->bmp_area;
    }
    this->bmp_area = nullptr;
}

// 430850 (client: 43291c)
void VisCharSelectButtons::LoadBitmaps() {
    this->FreeBitmaps();
    const char* btn_dir = "graphics\\interface\\shop_druid\\";
    if (tangar_cfg::IsA1Interface()) {
        btn_dir = "graphics\\interface\\";
    }
    this->buttons_bmp[0] = new CBmp64((std::string(btn_dir) + "ShopButton1.bmp").c_str());
    g_mousept.Update();
    this->buttons_bmp[1] = new CBmp64((std::string(btn_dir) + "ShopButton2.bmp").c_str());
    g_mousept.Update();
    this->buttons_bmp[2] = new CBmp64((std::string(btn_dir) + "ShopButton3.bmp").c_str());
    g_mousept.Update();
    this->buttons_bmp[3] = new CBmp64((std::string(btn_dir) + "ShopButton4.bmp").c_str());
    g_mousept.Update();
    this->bmp_area = new CBmp64("graphics\\interface\\chrgen\\ButtonsArea.bmp");
    g_mousept.Update();
}

// 430318 (client: 43220b)
int32_t VisCharSelectButtons::OnLButtonDown(uint32_t wparam, Point pos) {
    (void)wparam;
    this->mouse_down_box = this->GetMouseOnBox(pos);
    int32_t box = this->mouse_down_box;
    if (box == 0) {
        CSound::Play((CSound&)this->parent_screen->snd_ok);
    } else if (box == 1) {
        CSound::Play((CSound&)this->parent_screen->snd_delete);
    } else if (box == 3) {
        CSound::Play((CSound&)this->parent_screen->snd_cancel);
    }
    if (this->mouse_down_box == 0) {
        CSound::Play((CSound&)this->parent_screen->snd_ok);
    }
    return 1;
}

// 4302f5 (client: 4321e8)
int32_t VisCharSelectButtons::OnMouseMove(uint32_t wparam, Point pos) {
    this->UpdateMouseOverBox(wparam, pos);
    return 0;
}

// 43072b (client: 4327f7)
void VisCharSelectButtons::ResetMouseBoxes() {
    this->mouse_down_box = -1;
    this->mouse_over_box = -1;
}

// 42fe62 (client: 431d56)
void VisCharSelectButtons::Init() {
    this->mouse_down_box = -1;
    this->mouse_over_box = -1;
    this->areas[0] = Rect(0x1EE, 0xF, 0x266, 0x43);
    this->areas[1] = Rect(0x1E3, 0x43, 0x26F, 0x71);
    this->areas[2] = Rect(0x1E3, 0x72, 0x26F, 0xA0);
    this->areas[3] = Rect(0x1EE, 0xA0, 0x266, 0xD4);
    for (int32_t i = 0; i < 4; i++) {
        this->buttons_bmp[i] = nullptr;
        this->gap_0x84[i] = nullptr;
    }
    this->bmp_area = nullptr;
    this->captions.resize(4);
    this->captions[0] = TxtFile::AllLines[0xEE];
    this->captions[1] = TxtFile::AllLines[0xF0];
    this->captions[2] = TxtFile::AllLines[0xF1];
    this->captions[3] = TxtFile::AllLines[0x4E];
    this->flags |= FLAG_CAN_FOCUS;
}

// 42fd5c (client: 431c50)
VisCharSelectButtons::VisCharSelectButtons(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharSelect* parent_screen)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent_screen;
    this->Init();
}

// 42fdf8 (client: 431cec) - (scalar deleting dtor ??_G at 4385B0)
VisCharSelectButtons::~VisCharSelectButtons() {
    this->FreeBitmaps();
    this->parent_screen = nullptr;
}

// 430fec (client: 433143)
void VisCharSelectList::Draw() {
    if (this->parent_screen->active_flag != 0) {
        Point top_left = this->parent_screen->rect.TopLeft();
        int32_t visible_end = this->top_row + this->list_area.Height() / this->row_rect.Height();
        if (visible_end > this->parent_screen->session->GetCharacterRosterCount()) {
            visible_end = this->parent_screen->session->GetCharacterRosterCount();
        }
        {
        RenderScope scope(RenderLayer::Gui);
        this->bmp_center_area->Draw(top_left.x + this->rect.left, top_left.y + this->rect.top, 0, 0, 0);
        if (this->bmp_arrow_up != nullptr) {
            this->bmp_arrow_up->Draw(top_left.x + 0x78 + this->rect.left, top_left.y + this->rect.top, 0, 0, 0);
        }
        if (this->bmp_arrow_down != nullptr) {
            this->bmp_arrow_down->Draw(top_left.x + 0x78 + this->rect.left, top_left.y + 0x188 + this->rect.top, 0, 0, 0);
        }
        for (int32_t i = this->top_row; i < visible_end; i++) {
            uint16_t* pal;
            if (i == this->hovered_row) {
                pal = palette_paris_daisy->GetPalette(0);
            } else {
                pal = palette_husk->GetPalette(0);
            }
            if (i == this->selected_row) {
                Rect rc(top_left.x + this->list_area.left,
                         top_left.y + this->list_area.top + this->row_rect.Height() * ((i - this->top_row) + 1) - 4,
                         top_left.x + this->list_area.right,
                         top_left.y + this->list_area.top + this->row_rect.Height() * ((i - this->top_row) + 2));
                ShadowRect(rc, shadow_level::char_selected);
            }
            if (this->selected_row != i || this->renaming == 0) {
                g_font4->DrawTextWithShadow(top_left.x + this->list_area.left + this->list_area.Width() / 2,
                                            top_left.y + this->list_area.top + this->row_rect.Height() * ((i - this->top_row) + 1),
                                            this->parent_screen->session->characterRosterNames[i].c_str(), CGameFont::ALIGN_HCENTER, pal, 1);
            }
        }
        }
        this->CVisualObject::Draw();
    }
}

// 43148a (client: 4335e1)
void VisCharSelectList::FreeBitmaps() {
    if (this->bmp_center_area != nullptr) {
        delete this->bmp_center_area;
    }
    this->bmp_center_area = nullptr;
    if (this->bmp_up_shine != nullptr) {
        delete this->bmp_up_shine;
    }
    this->bmp_up_shine = nullptr;
    if (this->bmp_up_shine_on != nullptr) {
        delete this->bmp_up_shine_on;
    }
    this->bmp_up_shine_on = nullptr;
    if (this->bmp_down_shine != nullptr) {
        delete this->bmp_down_shine;
    }
    this->bmp_down_shine = nullptr;
    if (this->bmp_down_shine_on != nullptr) {
        delete this->bmp_down_shine_on;
    }
    this->bmp_down_shine_on = nullptr;
    this->bmp_arrow_up = nullptr;
    this->bmp_arrow_down = nullptr;
}

// 4312b7 (client: 43340e)
void VisCharSelectList::LoadBitmaps() {
    this->FreeBitmaps();
    this->bmp_center_area = new CBmp64("graphics\\interface\\chrgen\\loader\\CenterArea.bmp");
    g_mousept.Update();
    this->bmp_up_shine = new CBmp64("graphics\\interface\\chrgen\\loader\\up\\shine.bmp");
    g_mousept.Update();
    this->bmp_up_shine_on = new CBmp64("graphics\\interface\\chrgen\\loader\\up\\shine_on.bmp");
    g_mousept.Update();
    this->bmp_down_shine = new CBmp64("graphics\\interface\\chrgen\\loader\\down\\shine.bmp");
    g_mousept.Update();
    this->bmp_down_shine_on = new CBmp64("graphics\\interface\\chrgen\\loader\\down\\shine_on.bmp");
    g_mousept.Update();
}

// 4316c4 (client: 43381b)
void VisCharSelectList::SelectRow(int32_t row) {
    if (row != -1) {
        if (row == this->parent_screen->session->GetCharacterRosterCount() - 1) {
            if (this->parent_screen->selected_unit != nullptr) {
                this->parent_screen->selected_unit->SetSelected(0);
            }
            this->parent_screen->map_context->UpdateSelectionState();
        } else {
            this->parent_screen->session->LoadCharacterRosterEntry(row);
            this->parent_screen->vis_stats->ReadUnitStats();
            this->parent_screen->SelectCharacter(this->parent_screen->selected_unit);
        }
        this->selected_row = row;
    }
}

// 431872 (client: 4339c9)
int32_t VisCharSelectList::HitTest(Point pos) {
    int32_t visible_end = this->top_row + this->list_area.Height() / this->row_rect.Height();
    Point top_left = this->parent_screen->rect.TopLeft();
    if (visible_end > this->parent_screen->session->GetCharacterRosterCount()) {
        visible_end = this->parent_screen->session->GetCharacterRosterCount();
    }
    for (int32_t i = this->top_row; i < visible_end; i++) {
        Point origin(top_left.x + this->list_area.left,
                      top_left.y + this->list_area.top + this->row_rect.Height() * (i - this->top_row + 1));
        Rect row_rect(origin, this->row_rect.GetSize());
        if (row_rect.PtInRect(pos)) {
            return i;
        }
    }
    return -1;
}

// 431a05 (client: 433b5c)
int32_t VisCharSelectList::SelectPrevRow() {
    if (this->selected_row - 1 < 0) {
        return 0;
    }
    if (this->selected_row - 1 < this->top_row) {
        this->top_row = this->top_row - 1;
        this->selected_row = this->selected_row - 1;
    } else {
        this->selected_row = this->selected_row - 1;
    }
    this->SelectRow(this->selected_row);
    return 1;
}

// 431a93 (client: 433bea)
int32_t VisCharSelectList::SelectNextRow() {
    int32_t visible_end = this->top_row + this->list_area.Height() / this->row_rect.Height();
    if (visible_end > this->parent_screen->session->GetCharacterRosterCount()) {
        visible_end = this->parent_screen->session->GetCharacterRosterCount();
    }
    if (this->selected_row + 1 >= this->parent_screen->session->GetCharacterRosterCount()) {
        return 0;
    }
    if (this->selected_row + 1 > visible_end - 1) {
        this->top_row = this->top_row + 1;
        this->selected_row = this->selected_row + 1;
    } else {
        this->selected_row = this->selected_row + 1;
    }
    this->SelectRow(this->selected_row);
    return 1;
}

// 431c97 (client: 433dee)
void VisCharSelectList::UpdateArrows(Point pos, bool is_down) {
    if (is_down) {
        if (this->selected_row - 1 < 0 || !this->up_arrow_rect.PtInRect(pos)) {
            this->bmp_arrow_up = nullptr;
        } else {
            this->bmp_arrow_up = this->bmp_up_shine_on;
        }
        if (this->selected_row + 1 < this->parent_screen->session->GetCharacterRosterCount()
            && this->down_arrow_rect.PtInRect(pos)) {
            this->bmp_arrow_down = this->bmp_down_shine_on;
        } else {
            this->bmp_arrow_down = nullptr;
        }
    } else {
        if (this->selected_row - 1 < 0 || !this->up_arrow_rect.PtInRect(pos)) {
            this->bmp_arrow_up = nullptr;
        } else {
            this->bmp_arrow_up = this->bmp_up_shine;
        }
        if (this->selected_row + 1 < this->parent_screen->session->GetCharacterRosterCount()
            && this->down_arrow_rect.PtInRect(pos)) {
            this->bmp_arrow_down = this->bmp_down_shine;
        } else {
            this->bmp_arrow_down = nullptr;
        }
    }
}

// 431609 (client: 433760)
int32_t VisCharSelectList::OnMouseMove(uint32_t wparam, Point pos) {
    if (this->renaming != 0) {
        return this->CVisualObject::OnMouseMove(wparam, pos);
    }
    this->hovered_row = this->HitTest(pos);
    if (this->hovered_row == -1) {
        g_Cursors[0]->Use();
    } else {
        g_Cursors[5]->Use();
    }
    this->UpdateArrows(pos, (wparam & 1) != 0);
    return this->CVisualObject::OnMouseMove(wparam, pos);
}

// 431764 (client: 4338bb)
int32_t VisCharSelectList::OnLButtonDown(uint32_t wparam, Point pos) {
    if (this->renaming != 0) {
        return this->CVisualObject::OnLButtonDown(wparam, pos);
    }
    int32_t row = this->HitTest(pos);
    this->SelectRow(row);
    if (this->down_arrow_rect.PtInRect(pos)) {
        this->SelectNextRow();
    } else if (this->up_arrow_rect.PtInRect(pos)) {
        this->SelectPrevRow();
    }
    this->UpdateArrows(pos, true);
    return 1;
}

// 43182c (client: 433983)
int32_t VisCharSelectList::OnLButtonUp(uint32_t wparam, Point pos) {
    if (this->renaming != 0) {
        return this->CVisualObject::OnLButtonUp(wparam, pos);
    }
    this->UpdateArrows(pos, false);
    return 1;
}

// 4316a0 (client: 4337f7)
int32_t VisCharSelectList::OnLButtonDblClk(uint32_t wparam, Point pos) {
    return this->OnLButtonDown(wparam, pos);
}

// 431b95 (client: 433cec)
int32_t VisCharSelectList::OnKeyDown(uint32_t wparam) {
    switch (wparam) {
    case VK_UP:
        this->SelectPrevRow();
        return 1;
    case VK_DOWN:
        this->SelectNextRow();
        return 1;
    case VK_RETURN:
        if (this->renaming != 0) {
            char buf[100];
            this->parent_screen->rename_txt->WriteData(buf);
            this->parent_screen->session->SetNameAndColor(buf);
            this->parent_screen->CloseRenameWindow();
        } else {
            this->parent_screen->CloseOk();
        }
        return 1;
    case VK_ESCAPE:
        if (this->renaming != 0) {
            this->parent_screen->CloseRenameWindow();
        }
        return 0;
    default:
        return 0;
    }
}

// 430fad (client: 433104)
void VisCharSelectList::ResetListState() {
    this->top_row = 0;
    this->selected_row = 0;
    this->hovered_row = -1;
    this->renaming = 0;
    this->bmp_arrow_up = nullptr;
    this->bmp_arrow_down = nullptr;
}

// 430cb3 (client: 432d7f)
void VisCharSelectList::Init() {
    this->row_rect = Rect(Point(0x38, 0x38), Size(0xCE, g_font4->GetHeight()));
    this->list_area = Rect(Point(this->rect.left + 0x38, this->rect.top + 0x38), Size(0xCE, 0xEC));
    this->bmp_center_area = nullptr;
    this->bmp_up_shine = nullptr;
    this->bmp_up_shine_on = nullptr;
    this->bmp_down_shine = nullptr;
    this->bmp_down_shine_on = nullptr;
    this->bmp_arrow_down = nullptr;
    this->bmp_arrow_up = nullptr;
    Point top_left = this->rect.TopLeft();
    Point vp = vis_scr_rect.TopLeft();
    this->up_arrow_rect = Rect(Point(0x78, 0), Size(0x50, 0x3C)) + top_left + vp;
    this->down_arrow_rect = Rect(Point(0x78, 0x188), Size(0x50, 0x34)) + top_left + vp;
    this->ResetListState();
}

// 430bbb (client: 432c87)
VisCharSelectList::VisCharSelectList(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharSelect* parent_screen)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent_screen;
    this->Init();
}

// 430c62 (client: 432d2e) - (scalar deleting dtor ??_G at 4385E0)
VisCharSelectList::~VisCharSelectList() {
    this->FreeBitmaps();
}

// 42f61a (client: 431516)
void VisCharSelectStats::FreeBitmaps() {
    if (this->bmp_full_stats != nullptr) {
        delete this->bmp_full_stats;
    }
    this->bmp_full_stats = nullptr;
    if (this->bmp_left_up != nullptr) {
        delete this->bmp_left_up;
    }
    this->bmp_left_up = nullptr;
    if (this->cube_sprites != nullptr) {
        delete this->cube_sprites;
    }
    this->cube_sprites = nullptr;
}

// 42f4df (client: 4313db)
void VisCharSelectStats::LoadBitmaps() {
    this->FreeBitmaps();
    this->bmp_full_stats = new CBmp64("graphics\\Interface\\chrgen\\FullStatsL.bmp");
    g_mousept.Update();
    this->bmp_left_up = new CBmp64("graphics\\interface\\chrgen\\loader\\LeftUp.bmp");
    g_mousept.Update();
    this->cube_sprites = new CA16("graphics\\interface\\chrgen\\cube\\sprites.16a");
    this->cube_sprites->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
}

// 42f6f3 (client: 4315ef)
void VisCharSelectStats::ReadUnitStats() {
    if (this->parent_screen->selected_unit == nullptr) {
        this->shadow_body = 0;
        this->shadow_reaction = 0;
        this->shadow_mind = 0;
        this->shadow_spirit = 0;
    } else {
        this->shadow_body = this->parent_screen->selected_unit->body;
        this->shadow_reaction = this->parent_screen->selected_unit->reaction;
        this->shadow_mind = this->parent_screen->selected_unit->mind;
        this->shadow_spirit = this->parent_screen->selected_unit->spirit;
    }
}

// 42f7b9 (client: 4316ad)
void VisCharSelectStats::Draw() {
    Point top_left = this->parent_screen->rect.TopLeft();
    if (this->parent_screen->active_flag != 0) {
        RenderScope scope(RenderLayer::Gui);
        this->bmp_left_up->Draw(top_left.x, top_left.y, 0, 0, 0);
        this->bmp_full_stats->Draw(top_left.x, top_left.y + 0xEE, 0, 0, 0);
        if (this->parent_screen->roster_list->selected_row == this->parent_screen->session->GetCharacterRosterCount() - 1) {
            return;
        }
        std::string str;
        uint16_t* pal = palette_husk->GetPalette(0);
        int32_t center_x = top_left.x + (this->rect.Width() + 0xC) / 2;

        str = StrFormat("%d", this->parent_screen->session->money);
        g_font4->DrawTxt(center_x, top_left.y + 0x35 + g_font2->GetHeight() + g_font4->GetHeight() / 2,
                         str.c_str(), CGameFont::ALIGN_CENTER, pal);
        g_font2->DrawTextWithShadow(center_x, top_left.y + 0x35, TxtFile::AllLines[0x59], CGameFont::ALIGN_CENTER, clrsh_DullGold, 1);

        str = StrFormat("%d", this->parent_screen->session->monster_killed);
        g_font4->DrawTxt(center_x, top_left.y + 0x57 + g_font2->GetHeight() + g_font4->GetHeight() / 2,
                         str.c_str(), CGameFont::ALIGN_CENTER, pal);
        g_font2->DrawTextWithShadow(center_x, top_left.y + 0x57, TxtFile::AllLines[0xF4], CGameFont::ALIGN_CENTER, clrsh_DullGold, 1);

        str = StrFormat("%d", this->parent_screen->session->player_killed);
        g_font4->DrawTxt(center_x, top_left.y + 0x79 + g_font2->GetHeight() + g_font4->GetHeight() / 2,
                         str.c_str(), CGameFont::ALIGN_CENTER, pal);
        g_font2->DrawTextWithShadow(center_x, top_left.y + 0x79, TxtFile::AllLines[0xF5], CGameFont::ALIGN_CENTER, clrsh_DullGold, 1);

        str = StrFormat("%d", this->parent_screen->session->death_count);
        g_font4->DrawTxt(center_x, top_left.y + 0x9B + g_font2->GetHeight() + g_font4->GetHeight() / 2,
                         str.c_str(), CGameFont::ALIGN_CENTER, pal);
        g_font2->DrawTextWithShadow(center_x, top_left.y + 0x9B, TxtFile::AllLines[0xF6], CGameFont::ALIGN_CENTER, clrsh_DullGold, 1);

        Rect rc = this->rect + top_left;
        rc.OffsetRect(0xC, 0);
        rc.top = top_left.y + 0xEE;
        rc.bottom = top_left.y + 0x1E0;
        this->parent_screen->selected_unit->DrawStatsPanel(&rc);
    }
}

// 42fc61 (client: 431b55)
const char* VisCharSelectStats::GetHint() {
    if (this->parent_screen->active_flag == 0) {
        return nullptr;
    }
    if (this->parent_screen->selected_unit == nullptr ||
        this->parent_screen->roster_list->selected_row == this->parent_screen->session->GetCharacterRosterCount() - 1) {
        return nullptr;
    }
    Rect rc = this->ClientRectToScreen(this->rect);
    Point pos(g_mousept.GetX() - rc.left - 0xC, g_mousept.GetY() - rc.top - 0xEE);
    return this->parent_screen->selected_unit->GetStatsHint(pos.x, pos.y);
}

// 42f1e8 (client: 4310e4)
void VisCharSelectStats::Init() {
    this->bmp_full_stats = nullptr;
    this->bmp_left_up = nullptr;
    this->cube_sprites = nullptr;
    this->stat_labels.resize(4);
    this->stat_labels[0] = TxtFile::AllLines[0xF];
    this->stat_labels[1] = TxtFile::AllLines[0x10];
    this->stat_labels[2] = TxtFile::AllLines[0x11];
    this->stat_labels[3] = TxtFile::AllLines[0x12];
    this->stat_icon_rects[0] = Rect(Point(0x70, 0x31), Size(0x20, 0x20));
    this->stat_icon_rects[1] = Rect(Point(0x70, 0x52), Size(0x20, 0x20));
    this->stat_icon_rects[2] = Rect(Point(0x70, 0x73), Size(0x20, 0x20));
    this->stat_icon_rects[3] = Rect(Point(0x70, 0x94), Size(0x20, 0x20));
    this->shadow_body = 0x1E;
    this->shadow_reaction = 0x1F;
    this->shadow_mind = 0x20;
    this->shadow_spirit = 0x21;
}

// 42f0ec (client: 430fe8)
VisCharSelectStats::VisCharSelectStats(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharSelect* parent_screen)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent_screen;
    this->Init();
}

// 42f188 (client: 431084) - (scalar deleting dtor ??_G at 438580)
VisCharSelectStats::~VisCharSelectStats() {
    this->FreeBitmaps();
}

// 431fdf (client: 43410d)
void VisCharSelect::OnCreate() {
    this->info_panel = nullptr;
    this->map_context = nullptr;
    this->snd_ok = nullptr;
    this->snd_rename = nullptr;
    this->snd_delete = nullptr;
    this->snd_cancel = nullptr;
    this->vis_stats = new VisCharSelectStats(0x462, 0, 0, 0xA0, 0x1E0, this);
    this->buttons = new VisCharSelectButtons(0x461, 0x1E0, 0, 0x280, 0xEE, this);
    this->roster_list = new VisCharSelectList(0x463, 0xA0, 0, 0x1E0, 0x1E0, this);

    Point top_left = this->roster_list->GetRect().TopLeft();
    Rect rc = this->roster_list->row_rect;
    rc.OffsetRect(top_left.x, top_left.y);
    rc.left -= top_left.x;
    rc.right -= top_left.x;

    this->rename_txt = new VisTextBox(0x464, rc, g_font4, palette_husk->GetPalette(0), nullptr);
    this->AddChild(this->vis_stats);
    this->AddChild(this->buttons);
    this->AddChild(this->roster_list);
    this->selected_unit = nullptr;
    this->active_flag = 0;
}

// 438d30 (client: 43ac30)
CUnit* VisCharSelect::GetSelectedMapUnit() {
    return this->map_context->GetMyUnit();
}

// 432280 (client: 4343b1)
void VisCharSelect::LoadSfx() {
    this->FreeSfx();
    ReloadSfx(&this->snd_ok, "SFX\\Click_Ok.wav");
    ReloadSfx(&this->snd_rename, "SFX\\Rename.wav");
    ReloadSfx(&this->snd_delete, "SFX\\Delete.wav");
    ReloadSfx(&this->snd_cancel, "SFX\\Undo.wav");
}

// 4322ed (client: 43441e)
void VisCharSelect::FreeSfx() {
    FreeSfxSample(&this->snd_ok);
    FreeSfxSample(&this->snd_rename);
    FreeSfxSample(&this->snd_delete);
    FreeSfxSample(&this->snd_cancel);
}

// 432933 (client: 434a64)
void VisCharSelect::CloseRenameWindow() {
    if (this->roster_list->renaming != 0) {
        this->roster_list->renaming = 0;
        this->roster_list->RemoveChild(this->rename_txt);
        this->roster_list->focus_obj = nullptr;
        this->roster_list->cursor_over_obj = nullptr;
    }
}

// 43233e (client: 43446f)
void VisCharSelect::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();
    this->session = &main_wnd->m_GameSession;
    g_mousept.DisableHint();
    this->session->RefreshCharacterRosterFiles(1);
    this->info_panel = main_wnd->vis_charinfo;
    this->map_context = main_wnd->vis_map_context;
    this->map_context->quest_some_id_2 = 0;
    this->map_context->quest_landmark_some_id = 0;
    this->map_context->quest_building_some_id = 0;
    this->map_context->quest_some_id = 0;
    this->selected_unit = this->GetSelectedMapUnit();
    this->vis_stats->ReadUnitStats();
    if (this->session->GetCharacterRosterCount() > 1) {
        this->SelectCharacter(this->selected_unit);
    } else {
        if (this->selected_unit != nullptr) {
            this->selected_unit->SetSelected(0);
        }
        this->map_context->UpdateSelectionState();
    }
    main_wnd->vis_right_panel->RemoveChild(this->info_panel);
    Rect& rc = this->info_panel->GetRect();
    rc.OffsetRect(0x280 - rc.Width(), 0);
    this->info_panel->SetRect(&rc);
    this->AddChild(this->info_panel);
    this->LoadSfx();
    this->vis_stats->LoadBitmaps();
    this->buttons->LoadBitmaps();
    this->roster_list->LoadBitmaps();
    this->roster_list->ResetListState();
    // Очистка экрана через render-пайплайн: на GPU чёрный фон ложится в GUI-FBO
    // (иначе stale-контент предыдущего экрана проступал бы через прозрачные
    // зоны), на CPU — в back surface. Клип = весь экран.
    {
        Rect saved_clip;
        GetClipRect(&saved_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        {
            RenderScope scope(RenderLayer::Gui);
            FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
        }
        SetClipRect(saved_clip);
    }
    FlushScreen();
    this->VisScreen::DoOpen();
    g_Cursors[0]->Use();
    this->active_flag = 1;
    g_mousept.EnableHint();
}

// 43251c (client: 43464d)
void VisCharSelect::DoClose(uint32_t code) {
    MainWindow* main_wnd = GetMainWindow();
    this->Redraw();
    if (this->roster_list->selected_row == this->session->GetCharacterRosterCount() - 1 && code == VIS_MSG_HIDE_SCREEN) {
        this->session->InitializeNewCharacterSession(0, nullptr);
    }
    this->active_flag = 0;
    Rect& rc = this->info_panel->GetRect();
    rc.OffsetRect(rc.Width() - 0x280, 0);
    this->info_panel->SetRect(&rc);
    this->RemoveChild(this->info_panel);
    main_wnd->vis_right_panel->AddChild(this->info_panel);
    this->info_panel = nullptr;
    this->map_context = nullptr;
    this->selected_unit = nullptr;
    this->FreeSfx();
    this->vis_stats->FreeBitmaps();
    this->buttons->FreeBitmaps();
    this->roster_list->FreeBitmaps();
    this->CloseRenameWindow();
    this->VisScreen::DoClose(code);
}

// 4327f3 (client: 434924)
void VisCharSelect::OpenRenameWindow() {
    if ((IntSize(this->session->characterRosterNames) - 1) == this->roster_list->selected_row) {
        return;
    }
    int32_t row_height = this->roster_list->row_rect.Height();
    int32_t sel = this->roster_list->selected_row;
    int32_t first_row = this->roster_list->top_row;
    int32_t list_top = this->roster_list->list_area.top;
    Rect& rc = this->rename_txt->GetRect();
    rc.top = list_top + row_height * (sel + 1 - first_row) - 4;
    rc.bottom = list_top + row_height * (sel + 2 - first_row);
    MainWindow* main_wnd = GetMainWindow();
    this->rename_txt->ReadData(main_wnd->vis_map_context->my_unit->clan_name);
    this->roster_list->AddChild(this->rename_txt);
    this->FocusTo(this->rename_txt, 1);
    this->roster_list->renaming = 1;
}

// 4326ea (client: 43481b)
int32_t VisCharSelect::OnMouseMove(uint32_t wparam, Point pos) {
    Point top_left = this->rect.TopLeft();
    Rect btn_area = this->buttons->GetRect() + top_left;
    if (!btn_area.PtInRect(pos)) {
        this->buttons->ResetMouseBoxes();
    }
    Rect list_area = this->roster_list->GetRect() + top_left;
    if (!list_area.PtInRect(pos)) {
        this->roster_list->bmp_arrow_up = nullptr;
        this->roster_list->bmp_arrow_down = nullptr;
        this->roster_list->hovered_row = -1;
    }
    Rect stats_area = this->vis_stats->GetRect() + top_left;
    if (stats_area.PtInRect(pos)) {
        g_Cursors[0]->Use();
    }
    return this->CVisualObject::OnMouseMove(wparam, pos);
}

// 4326a4 (client: 4347d5)
int32_t VisCharSelect::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == VIS_MSG_FRAME_TICK) {
        this->Redraw();
        return 1;
    }
    return this->VisScreen::MsgProc(msg, wparam, lparam);
}

// 432655 (client: 434786)
void VisCharSelect::SelectCharacter(CUnit* unit) {
    if (unit != nullptr) {
        unit->SetSelected(1);
        unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    }
    this->map_context->primary_selected_object = unit;
    this->map_context->UpdateSelectionState();
}

// 438d50 (client: 43abf0)
void VisCharSelect::DrawBackground(Rect* rect) {
    (void)rect;
}

// GPU/CPU-паритет: всё поддерево экрана рисуется через render-пайплайн.
// На GPU (RenderScope(Gui)) элементы дочерних окон попадают в GUI-FBO,
// который презентер композитит поверх terrain; на CPU — в back surface.
// Раньше дочерние окна (VisCharSelectStats/Buttons/List) рисовали напрямую
// в CPU back surface (LockBackSurface без RenderScope) — на GPU невидимо.
// Клип = весь экран, чтобы инстансы не отбрасывались g_clipRect.
void VisCharSelect::Draw() {
    Rect old_clip;
    GetClipRect(&old_clip);
    Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
    SetClipRect(full_clip);
    {
        RenderScope scope(RenderLayer::Gui);
        VisScreen::Draw();
    }
    SetClipRect(old_clip);
}

// 431eac (client: 433fda)
VisCharSelect::VisCharSelect(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}

// 431f18 (client: 434046)
VisCharSelect::~VisCharSelect() {
    if (this->info_panel != nullptr) {
        this->RemoveChild(this->info_panel);
        this->info_panel = nullptr;
    }
    if (this->rename_txt != nullptr) {
        this->CloseRenameWindow();
        if (this->rename_txt != nullptr) {
            delete this->rename_txt;
        }
        this->rename_txt = nullptr;
    }
    this->FreeSfx();
}

// 42f021 (client: 430f1d)
void VisCharGen::FreeSamples() {
    FreeSfxSample(&this->snd_stat);
    FreeSfxSample(&this->snd_ok);
    FreeSfxSample(&this->snd_reset);
    FreeSfxSample(&this->snd_back);
}

// 42efb4 (client: 430eb0)
void VisCharGen::LoadSamples() {
    this->FreeSamples();
    ReloadSfx(&this->snd_stat, "SFX\\ChrGen\\+_-.wav");
    ReloadSfx(&this->snd_ok, "SFX\\Click_Ok.wav");
    ReloadSfx(&this->snd_reset, "SFX\\Sbros.wav");
    ReloadSfx(&this->snd_back, "SFX\\Back.wav");
}

// 42ebab (client: 430aa9)
void VisCharGen::OnClickBack() {
    this->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
}

// 42eb8c (client: 430a8a)
void VisCharGen::OnClickFwd() {
    this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
}

// 42ea87 (client: 430985)
void VisCharGen::ShowTipHint() {
    if (g_settings.TipsMode != 0 && this->tips_step == 0 && this->tips != nullptr) {
        std::string str;
        MissionGetTips(7, &str);
        this->tips->SetText(str.c_str());
        this->tips_step = this->tips_step + 1;
    }
}

// 42e92a (client: 43083e)
void VisCharGen::RollStats() {
    MainWindow* main_wnd = GetMainWindow();
    this->stats_panel->stat_points = 0;
    main_wnd->m_GameSession.ResetUnitClass();
    this->stats_panel->ReadUnitStats();
    this->stats_panel->HandleClick(0, Point(0, 0));
    for (int32_t i = 0; i < 5; i++) {
        this->skills_panel->slot_states[i] = 0;
    }
    this->skills_panel->selected_slot = main_wnd->m_GameSession.main_sphere - 1;
    if (this->skills_panel->selected_slot >= 0 && this->skills_panel->selected_slot < 5) {
        this->skills_panel->slot_states[this->skills_panel->selected_slot] = 1;
    }
}

// 42ebe0 (client: 430ade)
void VisCharGen::OnNextFace() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }
    if (this->mage_flag == 0) {
        if (this->female_face == 0) {
            this->selected_face_set = (this->selected_face_set + 1) % IntSize(this->face_sets[1]);
            this->selected_face = this->face_sets[1][this->selected_face_set];
        } else {
            this->selected_face_set = (this->selected_face_set + 1) % IntSize(this->face_sets[3]);
            this->selected_face = this->face_sets[3][this->selected_face_set];
        }
    } else {
        if (this->female_face == 0) {
            this->selected_face_set = (this->selected_face_set + 1) % IntSize(this->face_sets[0]);
            this->selected_face = this->face_sets[0][this->selected_face_set];
        } else {
            this->selected_face_set = (this->selected_face_set + 1) % IntSize(this->face_sets[2]);
            this->selected_face = this->face_sets[2][this->selected_face_set];
        }
    }
    this->current_char->face = this->selected_face;
    this->current_char->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    main_wnd->m_GameSession.face = this->current_char->face;
}

// 42edc2 (client: 430cbf)
void VisCharGen::OnPrevFace() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return;
    }
    if (this->mage_flag == 0) {
        if (this->female_face == 0) {
            this->selected_face_set = (IntSize(this->face_sets[1]) + this->selected_face_set - 1) % IntSize(this->face_sets[1]);
            this->selected_face = this->face_sets[1][this->selected_face_set];
        } else {
            this->selected_face_set = (IntSize(this->face_sets[3]) + this->selected_face_set - 1) % IntSize(this->face_sets[3]);
            this->selected_face = this->face_sets[3][this->selected_face_set];
        }
    } else {
        if (this->female_face == 0) {
            this->selected_face_set = (IntSize(this->face_sets[0]) + this->selected_face_set - 1) % IntSize(this->face_sets[0]);
            this->selected_face = this->face_sets[0][this->selected_face_set];
        } else {
            this->selected_face_set = (IntSize(this->face_sets[2]) + this->selected_face_set - 1) % IntSize(this->face_sets[2]);
            this->selected_face = this->face_sets[2][this->selected_face_set];
        }
    }
    this->current_char->face = this->selected_face;
    this->current_char->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    main_wnd->m_GameSession.face = this->current_char->face;
}

// 42dcd9 (client: 42fbed)
VisCharGen::VisCharGen(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}

// 42dd66 (client: 42fc7a)
VisCharGen::~VisCharGen() {
    this->RemoveChild(this->info_panel);
    this->info_panel = nullptr;
    this->FreeSamples();
}

// 42ddec (client: 42fd00)
void VisCharGen::OnCreate() {
    this->snd_stat = nullptr;
    this->snd_ok = nullptr;
    this->snd_reset = nullptr;
    this->snd_back = nullptr;
    this->tips = nullptr;
    this->stats_panel = new VisCharGenStats(0x457, 0, 0, 0xA0, 0xEE, this);
    this->fullstats_panel = new VisCharGenFullStats(0x458, 0, 0xEE, 0xA0, 0xF2, this);
    this->action_panel = new VisCharGenAction(0x459, 0x1E0, 0, 0x280, 0xEE, this);
    this->skills_panel = new VisCharGenSkills(0x45A, 0xA0, 0, 0x1E0, 0x1E0, this);
    this->AddChild(this->stats_panel);
    this->AddChild(this->fullstats_panel);
    this->AddChild(this->action_panel);
    this->AddChild(this->skills_panel);
    this->fwd_btn = 0;
    this->gap_0x9c = -1;
    this->mage_flag = 0;
    this->female_face = 0;
    this->selected_face = 0;
    this->active_flag = 0;
}

// 42eb29 (client: 430a27)
void VisCharGen::Draw() {
    CSprite256* cursor_sprite = g_mousept.GetCursorSprite();
    CSprite256* default_sprite = g_Cursors[CURSOR_DEFAULT]->GetSprite();
    if (cursor_sprite != default_sprite) {
        cursor_sprite = g_mousept.GetCursorSprite();
        default_sprite = g_Cursors[CURSOR_DICE]->GetSprite();
        if (cursor_sprite != default_sprite) {
            g_Cursors[CURSOR_DEFAULT]->Use();
        }
    }
    // GPU/CPU-паритет: поддерево char-gen рисуется через render-пайплайн
    // (RenderScope(Gui)) — на GPU элементы панелей попадают в GUI-FBO,
    // на CPU — в back surface. Иначе дочерние панели (Stats/FullStats/Action/
    // Skills), рисующие через LockBackSurface, на GPU невидимы.
    {
        Rect old_clip;
        GetClipRect(&old_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        {
            RenderScope scope(RenderLayer::Gui);
            this->VisScreen::Draw();
        }
        SetClipRect(old_clip);
    }
}

// 42eb7f (client: 430a7d)
void VisCharGen::DrawBackground(Rect* rect) {
    (void)rect;
}

// 42ea01 (client: 4308ff)
int32_t VisCharGen::OnLButtonUp(uint32_t wparam, Point pos) {
    if (this->fwd_btn == 0) {
        return this->CVisualObject::OnLButtonUp(wparam, pos);
    }
    this->stats_panel->OnLButtonUp(wparam, pos);
    return 0;
}

// 42ea4f (client: 43094d)
int32_t VisCharGen::OnKeyDown(uint32_t wparam) {
    if (wparam == VK_RETURN) {
        this->OnClickFwd();
        return 1;
    }
    return this->VisScreen::OnKeyDown(wparam);
}

// 42e196 (client: 4300aa)
int32_t VisCharGen::OnMouseMove(uint32_t wparam, Point pos) {
    Rect area = this->action_panel->GetRect() + this->rect.TopLeft();
    if (!area.PtInRect(pos)) {
        this->action_panel->ResetMouseBoxes();
    }
    return this->CVisualObject::OnMouseMove(wparam, pos);
}

// 42e058 (client: 42ff6c)
int32_t VisCharGen::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    switch (msg) {
    case VIS_MSG_FRAME_TICK:
        this->Redraw();
        break;
    case VIS_MSG_SELECT_PREV:
        this->OnPrevFace();
        break;
    case VIS_MSG_SELECT_NEXT:
        this->OnNextFace();
        break;
    case VIS_MSG_CLOSE_TIPS:
        if (this->tips != nullptr) {
            this->skills_panel->RemoveChild(this->tips);
            delete this->tips;
            this->tips = nullptr;
        }
        break;
    }
    return this->VisScreen::MsgProc(msg, wparam, lparam);
}

// 42e7bc (client: 4306d0)
void VisCharGen::DoClose(uint32_t code) {
    MainWindow* main_wnd = GetMainWindow();
    this->Redraw();
    this->active_flag = 0;
    Rect& rc = this->info_panel->GetRect();
    rc.OffsetRect(rc.Width() - 0x280, 0);
    this->info_panel->SetRect(&rc);
    this->RemoveChild(this->info_panel);
    main_wnd->vis_right_panel->AddChild(this->info_panel);
    this->info_panel = nullptr;
    this->map_visual = nullptr;
    if (this->tips != nullptr) {
        this->skills_panel->RemoveChild(this->tips);
        delete this->tips;
        this->tips = nullptr;
    }
    this->stats_panel->FreeBitmaps();
    this->fullstats_panel->FreeBitmaps();
    this->action_panel->FreeBitmaps();
    this->skills_panel->FreeBitmaps();
    this->skills_panel->FreeSamples();
    this->FreeSamples();
    this->current_char = nullptr;
    this->VisScreen::DoClose(code);
}

// 42e218 (client: 43012c)
void VisCharGen::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();
    g_mousept.DisableHint();
    this->info_panel = main_wnd->vis_charinfo;
    this->map_visual = main_wnd->vis_map_context;
    this->current_char = this->map_visual->GetMyUnit();
    this->stats_panel->ReadUnitStats();
    this->selected_face = this->current_char->face - 1;
    this->mage_flag = (this->current_char->unitFlags & UNIT_FLAG_MAGE) << 5;
    this->female_face = (this->current_char->unitFlags & UNIT_FLAG_FEMALE) << 6;
    main_wnd->vis_right_panel->RemoveChild(this->info_panel);
    Rect& rc = this->info_panel->GetRect();
    rc.OffsetRect(0x280 - rc.Width(), 0);
    this->info_panel->SetRect(&rc);
    this->AddChild(this->info_panel);
    if (main_wnd->sessionMode == SESSION_SINGLEPLAYER) {
        RegFile reg("scenario\\npc.reg");
        this->face_sets[0].clear();
        this->face_sets[1].clear();
        this->face_sets[2].clear();
        this->face_sets[3].clear();
        reg.GetInt16Array("Multiplayer", "FacesMM", &this->face_sets[0]);
        reg.GetInt16Array("Multiplayer", "FacesMF", &this->face_sets[1]);
        reg.GetInt16Array("Multiplayer", "FacesFM", &this->face_sets[2]);
        reg.GetInt16Array("Multiplayer", "FacesFF", &this->face_sets[3]);
    }
    if (g_settings.TipsMode != 0) {
        std::string str;
        if (this->current_char->unitFlags & UNIT_FLAG_MAGE) {
            MissionGetTips(6, &str);
        } else {
            MissionGetTips(5, &str);
        }
        this->tips = new VisTipsDialog(0x467, 0, 0x118, 0x138, 0x1E0, str.c_str());
        this->skills_panel->AddChild(this->tips);
    } else {
        if (this->tips != nullptr) {
            this->skills_panel->RemoveChild(this->tips);
            delete this->tips;
            this->tips = nullptr;
        } else {
            this->tips = nullptr;
        }
    }
    this->tips_step = 0;
    this->fwd_btn = 0;
    this->gap_0x9c = -1;
    this->stats_panel->LoadBitmaps();
    this->fullstats_panel->LoadBitmaps();
    this->action_panel->LoadBitmaps();
    this->skills_panel->LoadBitmaps(this->current_char->unitFlags & UNIT_FLAG_MAGE);
    this->skills_panel->LoadSamples(this->current_char->unitFlags & UNIT_FLAG_MAGE);
    this->LoadSamples();
    this->stats_panel->stat_points = 0;
    this->stats_panel->HandleClick(0, Point(0, 0));
    for (int32_t i = 0; i < 5; i++) {
        this->skills_panel->slot_states[i] = 0;
    }
    this->skills_panel->selected_slot = main_wnd->m_GameSession.main_sphere - 1;
    if (this->skills_panel->selected_slot >= 0 && this->skills_panel->selected_slot < 5) {
        this->skills_panel->slot_states[this->skills_panel->selected_slot] = 1;
    }
    this->selected_face_set = 0;
    this->active_flag = 1;
    // Очистка экрана через render-пайплайн: на GPU чёрный фон ложится в GUI-FBO,
    // на CPU — в back surface. Клип = весь экран.
    {
        Rect saved_clip;
        GetClipRect(&saved_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        {
            RenderScope scope(RenderLayer::Gui);
            FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
        }
        SetClipRect(saved_clip);
    }
    FlushScreen();
    this->VisScreen::DoOpen();
    g_Cursors[CURSOR_DEFAULT]->Use();
    g_mousept.EnableHint();
}

static bool IsCampaignCharGenScreen() {
    MainWindow* mwnd = GetMainWindow();
    return mwnd != nullptr &&
           (mwnd->sessionMode == SESSION_LOCAL_BATTLE ||
            (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
             mwnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN));
}

// 429475 (client: 42b395)
void VisCharGenStats::LoadBitmaps() {
#ifdef A2TANGAR_HAT
    // Tangar: the char-gen stats panel is up, so a new character is being
    // created (it does not re-read the a2c file) - gui_bugfix.cpp
    // new_character_screen hook, 42B599.
    tangar_stats::creating_new_character = true;
#endif
    this->FreeBitmaps();
    this->bmp = new CBmp64(tangar_locale::gfx_chrgen_leftup);
    g_mousept.Update();
    this->stat_button_bmps[0] = new CBmp64("graphics\\interface\\chrgen\\buttons\\plon.bmp");
    g_mousept.Update();
    this->stat_button_bmps[1] = new CBmp64("graphics\\interface\\chrgen\\buttons\\ploff.bmp");
    g_mousept.Update();
    this->stat_button_bmps[2] = new CBmp64("graphics\\interface\\chrgen\\buttons\\pnlon.bmp");
    g_mousept.Update();
    this->stat_button_bmps[3] = new CBmp64("graphics\\interface\\chrgen\\buttons\\pnloff.bmp");
    g_mousept.Update();
    this->stat_button_bmps[4] = new CBmp64("graphics\\interface\\chrgen\\buttons\\pdisable.bmp");
    g_mousept.Update();
    this->stat_button_bmps[5] = new CBmp64("graphics\\interface\\chrgen\\buttons\\mlon.bmp");
    g_mousept.Update();
    this->stat_button_bmps[6] = new CBmp64("graphics\\interface\\chrgen\\buttons\\mloff.bmp");
    g_mousept.Update();
    this->stat_button_bmps[7] = new CBmp64("graphics\\interface\\chrgen\\buttons\\mnlon.bmp");
    g_mousept.Update();
    this->stat_button_bmps[8] = new CBmp64("graphics\\interface\\chrgen\\buttons\\mnloff.bmp");
    g_mousept.Update();
    this->stat_button_bmps[9] = new CBmp64("graphics\\interface\\chrgen\\buttons\\mdisable.bmp");
    g_mousept.Update();
    for (int32_t i = 0; i < 4; i++) {
        this->stat_btn_pairs[i][0] = this->stat_button_bmps[4];
#ifdef A2TANGAR_HAT
        this->stat_btn_pairs[i][1] = this->stat_button_bmps[IsCampaignCharGenScreen() ? 8 : 9];
#else
        this->stat_btn_pairs[i][1] = this->stat_button_bmps[8];
#endif
    }
}

// 4298b6 (client: 42b7d6)
void VisCharGenStats::FreeBitmaps() {
    if (this->bmp != nullptr) {
        delete this->bmp;
    }
    this->bmp = nullptr;
    for (int32_t i = 0; i < 10; i++) {
        if (this->stat_button_bmps[i] != nullptr) {
            delete this->stat_button_bmps[i];
        }
        this->stat_button_bmps[i] = nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        this->stat_btn_pairs[i][0] = nullptr;
        this->stat_btn_pairs[i][1] = nullptr;
    }
}

// 42a96d (client: 42c883)
int32_t VisCharGenStats::StatUpCost(int32_t stat) {
    return StatLevelPoints(stat + 1) - StatLevelPoints(stat);
}

// 42a99d (client: 42c8b3)
int32_t VisCharGenStats::StatDownRefund(int32_t stat) {
    return StatLevelPoints(stat) - StatLevelPoints(stat - 1);
}

// 42a43b (client: 42c351)
const char* VisCharGenStats::GetHint() {
    if (this->parent_screen->active_flag == 0) {
        return nullptr;
    }
    static std::string str;
    Point pt(g_mousept.GetX(), g_mousept.GetY());
    Point topleft;
    this->ClientPtToScreen(&topleft, this->rect.TopLeft());
    for (int32_t i = 0; i < 4; i++) {
        if ((this->label_rects[i] + topleft).PtInRect(pt)) {
            return TxtFile::AllLines[i + 0x9B];
        }
        if ((this->points_rect + topleft).PtInRect(pt)) {
            return TxtFile::AllLines[0x111];
        }
        if ((this->areas[i][0] + topleft).PtInRect(pt)) {
            str = StrFormat("%s = %d", this->texts[i].c_str(), (&this->stat_body)[i]);
            return str.c_str();
        }
#ifdef A2TANGAR_HAT
        if (IsCampaignCharGenScreen()) {
#endif
        if ((this->areas[i][1] + topleft).PtInRect(pt)) {
            str = StrFormat("%+d", -this->StatUpCost((&this->stat_body)[i]));
            InsertThousandsSeparators(&str);
            return str.c_str();
        }
        if ((this->areas[i][2] + topleft).PtInRect(pt)) {
            str = StrFormat("%+d", this->StatDownRefund((&this->stat_body)[i]));
            InsertThousandsSeparators(&str);
            return str.c_str();
        }
#ifdef A2TANGAR_HAT
        }
#endif
    }
    return nullptr;
}

// 429d03 (client: 42bc1b)
void VisCharGenStats::Draw() {
    static std::string str;
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    if (this->parent_screen->active_flag == 0) {
        return;
    }
    RenderScope scope(RenderLayer::Gui);
    this->bmp->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
    for (int32_t i = 0; i < 4; i++) {
        str = StrFormat("%d", (&this->stat_body)[i]);
        uint16_t* pal = palette_husk->GetPalette(0);
        g_font4->DrawTextWithShadow(screen_rect.left + this->areas[i][0].left + 2,
                                    screen_rect.top + this->areas[i][0].top + 4,
                                    str.c_str(), CGameFont::ALIGN_LEFT_TOP, pal, 1);
        CBmp64* plus_bmp = this->stat_btn_pairs[i][0];
        plus_bmp->DrawSubRectMasked(screen_rect.left + this->areas[i][1].left,
                            screen_rect.top + this->areas[i][1].top,
                            0, 0, plus_bmp->GetWidth(0), plus_bmp->GetHeight(0));
        CBmp64* minus_bmp = this->stat_btn_pairs[i][1];
        minus_bmp->DrawSubRectMasked(screen_rect.left + this->areas[i][2].left,
                             screen_rect.top + this->areas[i][2].top,
                             0, 0, minus_bmp->GetWidth(0), minus_bmp->GetHeight(0));
        str = StrFormat("%d", this->stat_points);
        InsertThousandsSeparators(&str);
        pal = palette_husk->GetPalette(0);
        g_font4->DrawTextWithShadow(
            screen_rect.left + this->points_rect.left + this->points_rect.Width() / 2,
            screen_rect.top + this->points_rect.top + this->points_rect.Height() / 2 + 2,
            str.c_str(), CGameFont::ALIGN_CENTER, pal, 1);
    }
}

// 42a02a (client: 42bf42)
int32_t VisCharGenStats::HitTest(Point pt) {
    Point topleft;
    this->ClientPtToScreen(&topleft, this->rect.TopLeft());
    for (int32_t i = 0; i < 4; i++) {
        if ((this->areas[i][0] + topleft).PtInRect(pt)) {
            return i << 8;
        }
        if ((this->areas[i][1] + topleft).PtInRect(pt)) {
            return (i << 8) | 1;
        }
        if ((this->areas[i][2] + topleft).PtInRect(pt)) {
            return (i << 8) | 2;
        }
    }
    return -1;
}

// 42a161 (client: 42c077)
uint32_t VisCharGenStats::HandleClick(int32_t mode, Point pt) {
#ifdef A2TANGAR_HAT
    if (!IsCampaignCharGenScreen()) {
        (void)mode;
        (void)pt;
        for (int32_t i = 0; i < 4; i++) {
            this->stat_btn_pairs[i][0] = this->stat_button_bmps[4];
            this->stat_btn_pairs[i][1] = this->stat_button_bmps[9];
        }
        return static_cast<uint32_t>(-1);
    }
#endif
    int32_t hit = this->HitTest(pt);
    int32_t button;
    int32_t idx;
    if (hit == -1) {
        button = -1;
        idx = -1;
    } else {
        button = hit & 0xFF;
        idx = hit >> 8;
    }
    for (int32_t i = 0; i < 4; i++) {
        int32_t up_cost = this->StatUpCost((&this->stat_body)[i]);
        this->stat_btn_pairs[i][0] = this->stat_button_bmps[3];
        if (this->stat_points >= up_cost && (&this->stat_body)[i] < 0x2D) {
            if (i == idx && button == 1) {
                if (mode & 1) {
                    this->stat_btn_pairs[i][0] = this->stat_button_bmps[0];
                } else {
                    this->stat_btn_pairs[i][0] = this->stat_button_bmps[1];
                }
            }
        } else {
            this->stat_btn_pairs[i][0] = this->stat_button_bmps[4];
        }
        this->StatDownRefund((&this->stat_body)[i]);
        this->stat_btn_pairs[i][1] = this->stat_button_bmps[8];
        if ((&this->stat_body)[i] > 0xF) {
            if (i == idx && button == 2) {
                if (mode & 1) {
                    this->stat_btn_pairs[i][1] = this->stat_button_bmps[5];
                } else {
                    this->stat_btn_pairs[i][1] = this->stat_button_bmps[6];
                }
            }
        } else {
            this->stat_btn_pairs[i][1] = this->stat_button_bmps[9];
        }
    }
    return hit;
}

// 42a778 (client: 42c68e)
int32_t VisCharGenStats::OnStatUp(int32_t idx) {
    int32_t cost = this->StatUpCost((&this->stat_body)[idx]);
    if (this->stat_points < cost) {
        return 0;
    }
    if ((&this->stat_body)[idx] >= 0x2D) {
        return 0;
    }
    (&this->stat_body)[idx] += 1;
    this->stat_points -= cost;
    MainWindow* main_wnd = GetMainWindow();
    main_wnd->m_GameSession.SetCharacterStats(this->stat_body, this->stat_reaction, this->stat_mind, this->stat_spirit,
                                              this->parent_screen->skills_panel->selected_slot + 1);
    StopSfx(&this->parent_screen->snd_stat);
    CSound::Play((CSound&)this->parent_screen->snd_stat);
    return 1;
}

// 42a87b (client: 42c791)
int32_t VisCharGenStats::OnStatDown(int32_t idx) {
    int32_t refund = this->StatDownRefund((&this->stat_body)[idx]);
    if ((&this->stat_body)[idx] <= 0xF) {
        return 0;
    }
    (&this->stat_body)[idx] -= 1;
    this->stat_points += refund;
    MainWindow* main_wnd = GetMainWindow();
    main_wnd->m_GameSession.SetCharacterStats(this->stat_body, this->stat_reaction, this->stat_mind, this->stat_spirit,
                                              this->parent_screen->skills_panel->selected_slot + 1);
    StopSfx(&this->parent_screen->snd_stat);
    CSound::Play((CSound&)this->parent_screen->snd_stat);
    return 1;
}

// 42a335 (client: 42c24b)
int32_t VisCharGenStats::OnLButtonDown(uint32_t wparam, Point pos) {
#ifdef A2TANGAR_HAT
    if (!IsCampaignCharGenScreen()) {
        (void)wparam;
        (void)pos;
        return 1;
    }
#endif
    int32_t hit = this->HandleClick(wparam, pos);
    if (hit != -1) {
        int32_t button = hit & 0xFF;
        int32_t idx = hit >> 8;
        if (button == 1) {
            this->OnStatUp(idx);
        } else if (button == 2) {
            this->OnStatDown(idx);
        }
    }
    return 1;
}

// 429c39 (client: 42bb59)
void VisCharGenStats::ReadUnitStats() {
    this->stat_body = this->parent_screen->current_char->body;
    this->stat_reaction = this->parent_screen->current_char->reaction;
    this->stat_mind = this->parent_screen->current_char->mind;
    this->stat_spirit = this->parent_screen->current_char->spirit;
}

// 42a312 (client: 42c228)
int32_t VisCharGenStats::OnMouseMove(uint32_t wparam, Point pos) {
    this->HandleClick(wparam, pos);
    return 0;
}

// 42a3a8 (client: 42c2be)
int32_t VisCharGenStats::OnLButtonUp(uint32_t wparam, Point pos) {
    this->HandleClick(wparam, pos);
    return 1;
}

// 42a3ce (client: 42c2e4)
int32_t VisCharGenStats::OnLButtonDblClk(uint32_t wparam, Point pos) {
    return this->OnLButtonDown(wparam, pos);
}

// 42a3f2 (client: 42c308)
int32_t VisCharGenStats::OnWmUser(uint32_t wparam, Point pos) {
    if (wparam & 1) {
        this->OnLButtonDown(wparam, pos);
        return 1;
    }
    return CVisualObject::OnWmUser(wparam, pos);
}

// 428f7f (client: 42ae9f)
void VisCharGenStats::Init() {
    this->parent_screen = nullptr;
    this->bmp = nullptr;
    for (int32_t i = 0; i < 10; i++) {
        this->stat_button_bmps[i] = nullptr;
    }
    this->stat_body = 0x1F;
    this->stat_reaction = 0x20;
    this->stat_mind = 0x21;
    this->stat_spirit = 0x22;
    this->texts.resize(4);
    for (int32_t i = 0; i < 4; i++) {
        this->texts[i] = TxtFile::AllLines[0xF + i];
    }
    for (int32_t i = 0; i < 4; i++) {
        this->areas[i][0] = Rect(Point(0x52, (i << 5) + 0x36), Size(0x14, 0x14));
        this->areas[i][1] = Rect(Point(0x6B, (i << 5) + 0x36), Size(0x14, 0x14));
        this->areas[i][2] = Rect(Point(0x84, (i << 5) + 0x36), Size(0x14, 0x14));
    }
    for (int32_t i = 0; i < 4; i++) {
        this->label_rects[i] = Rect(Point(0x10, i * 0x21 + 0x39),
                                    Size(g_font4->GetStrWidth(this->texts[i].c_str()), g_font4->GetHeight()));
    }
    this->points_rect = Rect(Point(0x2E, 0xB5), Size(0x4D, 0x16));
    this->stat_points = 0;
}

// 428f12 (client: 42ae32)
VisCharGenStats::~VisCharGenStats() {
    this->FreeBitmaps();
    this->parent_screen = nullptr;
}

// 428e51 (client: 42ad71)
VisCharGenStats::VisCharGenStats(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharGen* parent)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->Init();
    this->parent_screen = parent;
}

// 42abea (client: 42cb00)
void VisCharGenFullStats::Draw() {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    RenderScope scope(RenderLayer::Gui);
    this->bmp->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
    Rect unit_rect = screen_rect;
    unit_rect.left += 0xC;
    unit_rect.right += 0xC;
    this->parent_screen->current_char->DrawStatsPanel(&unit_rect);
}

// 42ab18 (client: 42ca2e)
void VisCharGenFullStats::LoadBitmaps() {
    this->FreeBitmaps();
    this->bmp = new CBmp64("graphics\\Interface\\chrgen\\FullStatsL.bmp");
    g_mousept.Update();
}

// 42ac85 (client: 42cb9b)
const char* VisCharGenFullStats::GetHint() {
    if (this->parent_screen->active_flag == 0) {
        return nullptr;
    }
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    Point pt(g_mousept.GetX() - screen_rect.left - 0xC, g_mousept.GetY() - screen_rect.top - 0xC);
    return this->parent_screen->current_char->GetStatsHint(pt.x, pt.y);
}

// 42ab9c (client: 42cab2)
void VisCharGenFullStats::FreeBitmaps() {
    if (this->bmp != nullptr) {
        delete this->bmp;
    }
    this->bmp = nullptr;
}

// 42aaa0 (client: 42c9b6)
VisCharGenFullStats::~VisCharGenFullStats() {
    this->FreeBitmaps();
    this->parent_screen = nullptr;
}

// 42aa2b (client: 42c941)
VisCharGenFullStats::VisCharGenFullStats(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharGen* parent)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent;
    this->bmp = nullptr;
}

// 42b028 (client: 42cf3e)
void VisCharGenAction::Draw() {
    Point topleft = this->parent_screen->rect.TopLeft();
    if (this->parent_screen->active_flag == 0) {
        return;
    }
    RenderScope scope(RenderLayer::Gui);
    this->area_bmp->Draw(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, 0);
    for (int32_t i = 0; i < 3; i++) {
        uint16_t* pal;
        if (this->mouse_over_box == i) {
            pal = palette_paris_daisy->GetPalette(0);
        } else {
            pal = palette_husk->GetPalette(0);
        }
        if (this->mouse_over_box < 0 || this->mouse_down_box != this->mouse_over_box || this->mouse_over_box != i) {
            this->btn_off[i]->Draw(topleft.x + this->areas[i].left, topleft.y + this->areas[i].top, 0, 0, 0);
            g_font4->DrawTxt(topleft.x + this->areas[i].left + this->areas[i].Width() / 2,
                             topleft.y + this->areas[i].top + this->areas[i].Height() / 2,
                             this->texts[i].c_str(), CGameFont::ALIGN_CENTER, pal);
        } else {
            this->btn_on[i]->Draw(topleft.x + this->areas[i].left, topleft.y + this->areas[i].top, 0, 0, 0);
            g_font4->DrawTxt(topleft.x + this->areas[i].left + this->areas[i].Width() / 2,
                             topleft.y + this->areas[i].top + 1 + this->areas[i].Height() / 2,
                             this->texts[i].c_str(), CGameFont::ALIGN_CENTER, pal);
        }
    }
}

// 42b57e (client: 42d494)
void VisCharGenAction::LoadBitmaps() {
    this->FreeBitmaps();
    this->btn_on[0] = new CBmp64("graphics\\interface\\Inn\\button1on.bmp");
    g_mousept.Update();
    this->btn_on[1] = new CBmp64("graphics\\interface\\Inn\\button2on.bmp");
    g_mousept.Update();
    this->btn_on[2] = new CBmp64("graphics\\interface\\Inn\\button3on.bmp");
    g_mousept.Update();
    this->btn_off[0] = new CBmp64("graphics\\interface\\Inn\\button1off.bmp");
    g_mousept.Update();
    this->btn_off[1] = new CBmp64("graphics\\interface\\Inn\\button2off.bmp");
    g_mousept.Update();
    this->btn_off[2] = new CBmp64("graphics\\interface\\Inn\\button3off.bmp");
    g_mousept.Update();
    this->area_bmp = new CBmp64("graphics\\interface\\Inn\\ButtonsArea.bmp");
    g_mousept.Update();
}

// 42b7ee (client: 42d704)
void VisCharGenAction::FreeBitmaps() {
    for (int32_t i = 0; i < 3; i++) {
        if (this->btn_on[i] != nullptr) {
            delete this->btn_on[i];
        }
        this->btn_on[i] = nullptr;
        if (this->btn_off[i] != nullptr) {
            delete this->btn_off[i];
        }
        this->btn_off[i] = nullptr;
    }
    if (this->area_bmp != nullptr) {
        delete this->area_bmp;
    }
    this->area_bmp = nullptr;
}

// 42b392 (client: 42d2a8)
int32_t VisCharGenAction::OnLButtonUp(uint32_t wparam, Point pos) {
    GetMainWindow();
    if (this->mouse_down_box >= 0 && this->mouse_down_box < 3) {
        if (this->HitTest(pos) == this->mouse_down_box) {
            int32_t box = this->mouse_down_box;
            this->mouse_down_box = -1;
            this->UpdateMouseOver(wparam, pos);
            if (box == 0) {
                this->parent_screen->OnClickFwd();
            } else if (box == 1) {
                this->parent_screen->RollStats();
            } else if (box == 2) {
                this->parent_screen->OnClickBack();
            }
        }
    }
    return 1;
}

// 42b303 (client: 42d219)
int32_t VisCharGenAction::OnLButtonDown(uint32_t wparam, Point pos) {
    this->mouse_down_box = this->HitTest(pos);
    if (this->mouse_down_box == 0) {
        CSound::Play((CSound&)this->parent_screen->snd_ok);
    } else if (this->mouse_down_box == 1) {
        CSound::Play((CSound&)this->parent_screen->snd_reset);
    } else if (this->mouse_down_box == 2) {
        CSound::Play((CSound&)this->parent_screen->snd_back);
    }
    return 1;
}

// 42b2e0 (client: 42d1f6)
int32_t VisCharGenAction::OnMouseMove(uint32_t wparam, Point pos) {
    this->UpdateMouseOver(wparam, pos);
    return 0;
}

// 42b455 (client: 42d36b)
void VisCharGenAction::ResetMouseBoxes() {
    this->mouse_down_box = -1;
    this->mouse_over_box = -1;
}

// 42b47a (client: 42d390)
int32_t VisCharGenAction::HitTest(Point pt) {
    Point topleft = this->parent_screen->rect.TopLeft();
    for (int32_t i = 0; i < 3; i++) {
        if ((this->areas[i] + topleft).PtInRect(pt)) {
            return i;
        }
    }
    return -1;
}

// 42b505 (client: 42d41b)
void VisCharGenAction::UpdateMouseOver(uint32_t wparam, Point pos) {
    int32_t hit = this->HitTest(pos);
    if (hit >= 0 && !(wparam & 1)) {
        this->mouse_over_box = hit;
    } else if (hit >= 0 && hit == this->mouse_down_box && (wparam & 1)) {
        this->mouse_over_box = hit;
    } else {
        this->mouse_over_box = -1;
    }
}

// 42ae83 (client: 42cd99)
void VisCharGenAction::Init() {
    this->mouse_down_box = -1;
    this->mouse_over_box = -1;
    this->areas[0] = Rect(0x1E4, 0x2C, 0x270, 0x5A);
    this->areas[1] = Rect(0x1E4, 0x5B, 0x270, 0x89);
    this->areas[2] = Rect(0x1E4, 0x8A, 0x270, 0xB8);
    for (int32_t i = 0; i < 3; i++) {
        this->btn_on[i] = nullptr;
        this->btn_off[i] = nullptr;
    }
    this->area_bmp = nullptr;
    this->texts.resize(3);
    this->texts[0] = TxtFile::AllLines[0xEE];
    this->texts[1] = TxtFile::AllLines[0xEF];
    this->texts[2] = TxtFile::AllLines[0x104];
    this->flags |= FLAG_CAN_FOCUS;
}

// 42ae19 (client: 42cd2f)
VisCharGenAction::~VisCharGenAction() {
    this->FreeBitmaps();
    this->parent_screen = nullptr;
}

// 42ad7d (client: 42cc93)
VisCharGenAction::VisCharGenAction(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharGen* parent)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent;
    this->Init();
}

// 42c1cc (client: 42e0e0)
void VisCharGenSkills::LoadBitmaps(uint32_t mage_flag) {
    Point topleft = this->parent_screen->rect.TopLeft();
    this->FreeBitmaps();
    this->bmp_roll_stats = new CBmp64("graphics\\interface\\chrgen\\RollStatsR.bmp");
    g_mousept.Update();
    this->bmp_full_stats = new CBmp64("graphics\\interface\\chrgen\\FullStatsR.bmp");
    g_mousept.Update();
    this->bmp_ru_over = new CBmp64("graphics\\interface\\inn\\RUOver.bmp");
    g_mousept.Update();
    this->bmp_human_back = g_bmp_humanbackl;
    if (mage_flag == 0) {
        this->bmp_mask = new CBmp256("graphics\\interface\\chrgen\\fighter\\mask.bmp");
        g_mousept.Update();
        const char* fighter_col = "graphics\\interface\\chrgen\\fighter\\column.bmp";
        if (tangar_cfg::IsA1Interface() && FsIsRegularFile("data\\a1\\graphics\\interface\\chrgen\\fighter\\column_mp.bmp")) {
            fighter_col = "graphics\\interface\\chrgen\\fighter\\column_mp.bmp";
        }
        this->bmp_column = new CBmp64(fighter_col);
        g_mousept.Update();
        this->bmp_on[0] = new CBmp64("graphics\\interface\\chrgen\\fighter\\sword\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[0] = new CBmp64("graphics\\interface\\chrgen\\fighter\\sword\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[0] = new CBmp64("graphics\\interface\\chrgen\\fighter\\sword\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[0] = Point(0xF8 + topleft.x, 0x5D + topleft.y);
        this->slot_sizes[0] = Point(0x8C, 0x2F);
        this->bmp_on[1] = new CBmp64("graphics\\interface\\chrgen\\fighter\\axe\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[1] = new CBmp64("graphics\\interface\\chrgen\\fighter\\axe\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[1] = new CBmp64("graphics\\interface\\chrgen\\fighter\\axe\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[1] = Point(0xFC + topleft.x, 0x7E + topleft.y);
        this->slot_sizes[1] = Point(0x84, 0x39);
        this->bmp_on[2] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Mace\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[2] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Mace\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[2] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Mace\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[2] = Point(0xF8 + topleft.x, 0xB6 + topleft.y);
        this->slot_sizes[2] = Point(0x8C, 0x2E);
        this->bmp_on[3] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Pike\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[3] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Pike\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[3] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Pike\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[3] = Point(0xF4 + topleft.x, 0xE1 + topleft.y);
        this->slot_sizes[3] = Point(0x94, 0x1C);
        this->bmp_on[4] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Bow\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[4] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Bow\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[4] = new CBmp64("graphics\\interface\\chrgen\\fighter\\Bow\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[4] = Point(0xF8 + topleft.x, 0xFA + topleft.y);
        this->slot_sizes[4] = Point(0x8C, 0x28);
        this->color_keys[0] = 0xFF;
        this->color_keys[1] = 0xBF;
        this->color_keys[2] = 0x98;
        this->color_keys[3] = 0x7F;
        this->color_keys[4] = 0x66;
    } else {
        this->bmp_mask = new CBmp256("graphics\\interface\\chrgen\\mag\\mask.bmp");
        g_mousept.Update();
        const char* mag_col = "graphics\\interface\\chrgen\\mag\\column.bmp";
        if (tangar_cfg::IsA1Interface() &&
            FsIsRegularFile("data\\a1\\graphics\\interface\\chrgen\\mag\\column_mp.bmp")) {
            mag_col = "graphics\\interface\\chrgen\\mag\\column_mp.bmp";
        }
        this->bmp_column = new CBmp64(mag_col);
        g_mousept.Update();
        this->bmp_on[0] = new CBmp64("graphics\\interface\\chrgen\\mag\\fire\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[0] = new CBmp64("graphics\\interface\\chrgen\\mag\\fire\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[0] = new CBmp64("graphics\\interface\\chrgen\\mag\\fire\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[0] = Point(0x168 + topleft.x, 0x96 + topleft.y);
        this->slot_sizes[0] = Point(0x2C, 0x34);
        this->bmp_on[1] = new CBmp64("graphics\\interface\\chrgen\\mag\\water\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[1] = new CBmp64("graphics\\interface\\chrgen\\mag\\water\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[1] = new CBmp64("graphics\\interface\\chrgen\\mag\\water\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[1] = Point(0xE8 + topleft.x, 0xA5 + topleft.y);
        this->slot_sizes[1] = Point(0x30, 0x24);
        this->bmp_on[2] = new CBmp64("graphics\\interface\\chrgen\\mag\\air\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[2] = new CBmp64("graphics\\interface\\chrgen\\mag\\air\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[2] = new CBmp64("graphics\\interface\\chrgen\\mag\\air\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[2] = Point(0x124 + topleft.x, 0x62 + topleft.y);
        this->slot_sizes[2] = Point(0x30, 0x26);
        this->bmp_on[3] = new CBmp64("graphics\\interface\\chrgen\\mag\\earth\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[3] = new CBmp64("graphics\\interface\\chrgen\\mag\\earth\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[3] = new CBmp64("graphics\\interface\\chrgen\\mag\\earth\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[3] = Point(0x12C + topleft.x, 0xE4 + topleft.y);
        this->slot_sizes[3] = Point(0x30, 0x26);
        this->bmp_on[4] = new CBmp64("graphics\\interface\\chrgen\\mag\\astral\\on.bmp");
        g_mousept.Update();
        this->bmp_shine_off[4] = new CBmp64("graphics\\interface\\chrgen\\mag\\astral\\shine_off.bmp");
        g_mousept.Update();
        this->bmp_shine_on[4] = new CBmp64("graphics\\interface\\chrgen\\mag\\astral\\shine_on.bmp");
        g_mousept.Update();
        this->slot_positions[4] = Point(0x128 + topleft.x, 0x9E + topleft.y);
        this->slot_sizes[4] = Point(0x30, 0x2D);
        this->color_keys[0] = 0x7F;
        this->color_keys[1] = 0x66;
        this->color_keys[2] = 0xFF;
        this->color_keys[3] = 0x98;
        this->color_keys[4] = 0xBF;
    }
}

// 42d6ed (client: 42f601)
void VisCharGenSkills::FreeBitmaps() {
    if (this->bmp_column != nullptr) {
        delete this->bmp_column;
    }
    this->bmp_column = nullptr;
    if (this->bmp_roll_stats != nullptr) {
        delete this->bmp_roll_stats;
    }
    this->bmp_roll_stats = nullptr;
    if (this->bmp_full_stats != nullptr) {
        delete this->bmp_full_stats;
    }
    this->bmp_full_stats = nullptr;
    if (this->bmp_ru_over != nullptr) {
        delete this->bmp_ru_over;
    }
    this->bmp_ru_over = nullptr;
    this->bmp_human_back = nullptr; // Don't free the memory here, as it's not owned.
    if (this->bmp_mask != nullptr) {
        delete this->bmp_mask;
    }
    this->bmp_mask = nullptr;
    for (int32_t i = 0; i < 5; i++) {
        if (this->bmp_on[i] != nullptr) {
            delete this->bmp_on[i];
        }
        this->bmp_on[i] = nullptr;
        if (this->bmp_shine_off[i] != nullptr) {
            delete this->bmp_shine_off[i];
        }
        this->bmp_shine_off[i] = nullptr;
        if (this->bmp_shine_on[i] != nullptr) {
            delete this->bmp_shine_on[i];
        }
        this->bmp_shine_on[i] = nullptr;
    }
}

// 42bb5a (client: 42da70)
void VisCharGenSkills::Draw() {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    this->slot_states[4] |= 1;
    if (this->parent_screen->active_flag != 0) {
        {
        RenderScope scope(RenderLayer::Gui);
        this->bmp_column->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
        if (tangar_cfg::IsA1Interface()) {
            if (this->bmp_roll_stats != nullptr) {
                this->bmp_roll_stats->DrawSubRectMasked(screen_rect.left, screen_rect.top, 0, 0, 16, 238);
            }
            if (this->bmp_full_stats != nullptr) {
                this->bmp_full_stats->DrawSubRectMasked(screen_rect.left, screen_rect.top + 238, 0, 0, 16, 242);
            }
            if (this->bmp_ru_over != nullptr) {
                this->bmp_ru_over->DrawSubRectMasked(screen_rect.left + 304, screen_rect.top, 0, 0, 16, 238);
            }
            if (this->bmp_human_back != nullptr) {
                this->bmp_human_back->DrawSubRectMasked(screen_rect.left + 304, screen_rect.top + 238, 0, 0, 16, 242);
            }
        }
        for (int32_t i = 0; i < 4; i++) {
            int32_t state = this->slot_states[i];
            if (state == 1) {
                this->bmp_on[i]->DrawSubRectMasked(this->slot_positions[i].x, this->slot_positions[i].y, 0, 0,
                                           this->slot_sizes[i].x, this->slot_sizes[i].y);
            } else if (state == 2) {
                this->bmp_shine_off[i]->DrawSubRectMasked(this->slot_positions[i].x, this->slot_positions[i].y, 0, 0,
                                                  this->slot_sizes[i].x, this->slot_sizes[i].y);
            } else if (state == 3) {
                this->bmp_shine_on[i]->DrawSubRectMasked(this->slot_positions[i].x, this->slot_positions[i].y, 0, 0,
                                                 this->slot_sizes[i].x, this->slot_sizes[i].y);
            }
        }
        this->DrawBlinkSlot();
        }
    }
    CVisualObject::Draw();
}

// 42c072 (client: 42df86)
int32_t VisCharGenSkills::OnLButtonDown(uint32_t wparam, Point pos) {
    int32_t hit = this->HitTest(pos);
    if (hit == -1 || hit >= 4) {
        return this->CVisualObject::OnLButtonDown(wparam, pos);
    }
    for (int32_t i = 0; i < 4; i++) {
        this->slot_states[i] &= ~1;
    }
    this->slot_states[hit] |= 1;
    this->selected_slot = hit;
    CSound::Play((CSound&)this->skill_sounds[hit]);
    MainWindow* main_wnd = GetMainWindow();
    main_wnd->m_GameSession.SetCharacterStats(this->parent_screen->stats_panel->stat_body,
                                              this->parent_screen->stats_panel->stat_reaction,
                                              this->parent_screen->stats_panel->stat_mind,
                                              this->parent_screen->stats_panel->stat_spirit,
                                              hit + 1);
    this->parent_screen->ShowTipHint();
    return this->CVisualObject::OnLButtonDown(wparam, pos);
}

// 42d963 (client: 42f877)
void VisCharGenSkills::LoadSamples(uint32_t mage_flag) {
    if (mage_flag == 0) {
        ReloadSfx(&this->skill_sounds[0], "SFX\\ChrGen\\Skill\\FSword.wav");
        ReloadSfx(&this->skill_sounds[1], "SFX\\ChrGen\\Skill\\FAxe.wav");
        ReloadSfx(&this->skill_sounds[2], "SFX\\ChrGen\\Skill\\FClub.wav");
        ReloadSfx(&this->skill_sounds[3], "SFX\\ChrGen\\Skill\\FPike.wav");
        ReloadSfx(&this->skill_sounds[4], "SFX\\ChrGen\\Skill\\FBow.wav");
    } else {
        ReloadSfx(&this->skill_sounds[0], "SFX\\ChrGen\\Skill\\MFire.wav");
        ReloadSfx(&this->skill_sounds[1], "SFX\\ChrGen\\Skill\\MWater.wav");
        ReloadSfx(&this->skill_sounds[2], "SFX\\ChrGen\\Skill\\MAir.wav");
        ReloadSfx(&this->skill_sounds[3], "SFX\\ChrGen\\Skill\\MEarth.wav");
        ReloadSfx(&this->skill_sounds[4], "SFX\\ChrGen\\Skill\\MAstral.wav");
    }
}

// 42bfcc (client: 42dee1)
int32_t VisCharGenSkills::OnMouseMove(uint32_t wparam, Point pos) {
    for (int32_t i = 0; i < 5; i++) {
        this->slot_states[i] &= ~2;
    }
    int32_t hit = this->HitTest(pos);
    if (hit == -1) {
        return this->CVisualObject::OnMouseMove(wparam, pos);
    }
    this->slot_states[hit] |= 2;
    return this->CVisualObject::OnMouseMove(wparam, pos);
}

// 42dbce (client: 42fae2)
const char* VisCharGenSkills::GetHint() {
    if (this->parent_screen->active_flag == 0) {
        return nullptr;
    }
    Point pt(g_mousept.GetX(), g_mousept.GetY());
    int32_t hit = this->HitTest(pt);
    if (hit == -1) {
        return nullptr;
    }
    if (this->parent_screen->mage_flag == 0) {
        return TxtFile::AllLines[hit + 0xAB];
    }
    return TxtFile::AllLines[hit + 0xB0];
}

// 42da5a (client: 42f96e)
void VisCharGenSkills::FreeSamples() {
    FreeSfxSample(&this->skill_sounds[0]);
    FreeSfxSample(&this->skill_sounds[1]);
    FreeSfxSample(&this->skill_sounds[2]);
    FreeSfxSample(&this->skill_sounds[3]);
    FreeSfxSample(&this->skill_sounds[4]);
}

// 42c1ab (client: 42e0bf) - (Ghidra-labeled accHitTest)
int32_t VisCharGenSkills::OnLButtonUp(uint32_t wparam, Point pos) {
    return this->CVisualObject::OnLButtonUp(wparam, pos);
}

// 42bd41 (client: 42dc56)
void VisCharGenSkills::DrawBlinkSlot() {
    Point pt(g_mousept.GetX(), g_mousept.GetY());
    this->parent_screen->GetRect().TopLeft();
    if ((blink_inited & 1) == 0) {
        blink_inited |= 1;
        blink_hover_time = GetTicksMs();
    }
    if ((blink_inited & 2) == 0) {
        blink_inited |= 2;
        blink_cycle_time = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    int32_t hover = this->HitTest(pt);
    if (this->parent_screen->tips_step != 0 || this->parent_screen->tips == nullptr) {
        return;
    }
    if (now - blink_hover_time < 0x1F4) {
        blink_cycle_time = now;
        return;
    }
    if (blink_hover_slot != -1) {
        blink_cycle_len = 4;
        blink_slot = (blink_hover_slot + 1) % 4;
    }
    if (hover != -1) {
        blink_hover_time = now;
        blink_cycle_time = now;
        blink_hover_slot = hover;
        return;
    }
    blink_cycle_len = 4;
    blink_slot = blink_slot % 4;
    if (this->slot_states[blink_slot] == 1) {
        this->bmp_shine_on[blink_slot]->DrawSubRectMasked(this->slot_positions[blink_slot].x, this->slot_positions[blink_slot].y, 0, 0,
                                                  this->slot_sizes[blink_slot].x, this->slot_sizes[blink_slot].y);
    } else {
        this->bmp_shine_off[blink_slot]->DrawSubRectMasked(this->slot_positions[blink_slot].x, this->slot_positions[blink_slot].y, 0, 0,
                                                   this->slot_sizes[blink_slot].x, this->slot_sizes[blink_slot].y);
    }
    blink_hover_slot = -1;
    if (now - blink_cycle_time <= 0x12C) {
        return;
    }
    if (blink_cycle_len == -1) {
        return;
    }
    blink_slot = (blink_slot + 1) % blink_cycle_len;
    blink_cycle_time = now;
}

// 42dadf (client: 42f9f3)
int32_t VisCharGenSkills::HitTest(Point pt) {
    if (this->parent_screen->active_flag == 0) {
        return -1;
    }
    if (!this->parent_screen->rect.PtInRect(pt)) {
        return -1;
    }
    Point topleft = this->parent_screen->rect.TopLeft();
    pt -= Size(topleft.x, topleft.y);
    uint8_t* data = (uint8_t*)this->bmp_mask->GetData();
    int32_t stride = this->bmp_mask->GetWidth(0);
    int32_t height = this->bmp_mask->GetHeight(0);
    int32_t mx = pt.x - 0xA0;
    int32_t my = pt.y;
    if (mx < 0 || mx >= stride || my < 0 || my >= height) {
        return -1;
    }
    int32_t offset = my * stride + mx;
    for (int32_t i = 0; i < 4; i++) {
        if (data[offset] == this->color_keys[i]) {
            return i;
        }
    }
    return -1;
}

// 42ba81 (client: 42d997)
void VisCharGenSkills::Init() {
    this->bmp_column = nullptr;
    this->bmp_mask = nullptr;
    this->bmp_roll_stats = nullptr;
    this->bmp_full_stats = nullptr;
    this->bmp_ru_over = nullptr;
    this->bmp_human_back = nullptr;
    for (int32_t i = 0; i < 5; i++) {
        this->bmp_on[i] = nullptr;
        this->bmp_shine_off[i] = nullptr;
        this->bmp_shine_on[i] = nullptr;
        this->slot_states[i] = 0;
        this->skill_sounds[i] = nullptr;
    }
    this->selected_slot = 0;
    this->slot_states[this->selected_slot] = 1;
}

// 42ba30 (client: 42d946)
VisCharGenSkills::~VisCharGenSkills() {
    this->FreeBitmaps();
    this->FreeSamples();
}

// 42b98c (client: 42d8a2)
VisCharGenSkills::VisCharGenSkills(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisCharGen* parent)
: CVisualObject(_id, l, t, r, b, nullptr) {
    this->parent_screen = parent;
    this->Init();
}

// 4b2b3d (client: 4b746f)
void VisCharInfo::Draw() {
    MainWindow* main_wnd = GetMainWindow();
    if ((main_wnd->dialogsMask & DIALOG_MASK_GLOBAL_MAP) != 0) {
        return;
    }
    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHAR_SELECT | DIALOG_MASK_CHARGEN | 0x20 | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP | DIALOG_MASK_INGAME)) == 0) {
        return;
    }

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    int32_t moved_up;
    if (g_ScreenSize.bottom - screen_rect.bottom > screen_rect.Height() && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        moved_up = 1;
    } else {
        moved_up = 0;
    }

    VisPlayingArea* map = this->map_context;
    // Рисуем через общий render-пайплайн в RenderScope(Gui): так VisCharInfo
    // можно вызывать как отдельно (in-game HUD), так и вложенным в RenderScope
    // экрана (VisCharGen/VisCharSelect/таверна/магазин) без ручного
    // BeginFrame/EndFrame, который стирал бы уже накопленные инстансы кадра.
    Rect saved_clip;
    GetClipRect(&saved_clip);
    struct CharInfoClipRestore {
        Rect r;
        ~CharInfoClipRestore() { SetClipRect(r); }
    } clip_restore{saved_clip};
    Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
    SetClipRect(full_clip);
    {
    RenderScope scope(RenderLayer::Gui);
    auto finish_draw = [&]() {
        this->dirty = 0;
    };
    auto draw_bmp_opaque = [&](CBmp64* bmp, int32_t x, int32_t y) {
        bmp->Draw(x, y, 0, 0, 0);
    };
    auto draw_bmp_masked = [&](CBmp64* bmp, int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
        bmp->DrawSubRectMasked(x, y, l, t, r, b);
    };
    if (moved_up != 0) {
        this->info_mode = 1;
    }

    if (this->info_mode != 0) {
        draw_bmp_opaque(g_bmp_humanbackr, screen_rect.left, screen_rect.top);
    } else {
        draw_bmp_opaque(g_bmp_textbackr, screen_rect.left, screen_rect.top);
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_INGAME | DIALOG_MASK_SHOP)) != 0 && (main_wnd->dialogsMask & DIALOG_MASK_TAVERN) == 0) {
        if (map->IsBookOpen()) {
            draw_bmp_masked(g_bmp_bookopened, screen_rect.left, screen_rect.top, 0, 0, 0x1C, 0x26);
        } else {
            draw_bmp_masked(g_bmp_bookclosed, screen_rect.left, screen_rect.top + 4, 0, 0, 0x1C, 0x25);
        }
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHARGEN | 0x20 | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP)) != 0) {
        if ((main_wnd->dialogsMask & DIALOG_MASK_CHARGEN) == 0 || main_wnd->sessionMode != SESSION_LOCAL_BATTLE) {
            draw_bmp_masked(g_bmp_ar1, screen_rect.left + 1, screen_rect.top + 0xCD, 0, 0, 0x20, 0x20);
            draw_bmp_masked(g_bmp_ar2, screen_rect.left + 0x77, screen_rect.top + 0xCD, 0, 0, 0x20, 0x20);
        }
    } else if ((main_wnd->dialogsMask & DIALOG_MASK_CHAR_SELECT) == 0) {
        if (map->IsBagOpen()) {
            draw_bmp_masked(g_bmp_backpackop, screen_rect.left, screen_rect.top + 0xD0, 0, 0, 0x20, 0x1F);
        } else {
            draw_bmp_masked(g_bmp_backpackcl, screen_rect.left + 1, screen_rect.top + 0xC9, 0, 0, 0x1C, 0x1E);
        }
        draw_bmp_masked(g_bmp_diskette, screen_rect.left + 0x7E, screen_rect.top + 0xCE, 0, 0, 0x20, 0x20);
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHAR_SELECT | DIALOG_MASK_CHARGEN)) == 0 && moved_up == 0) {
        if (this->info_mode != 0) {
            draw_bmp_masked(g_bmp_humanmode, screen_rect.left + 0x80, screen_rect.top + 4, 0, 0, 0x1C, 0x20);
        } else {
            draw_bmp_masked(g_bmp_textmode, screen_rect.left + 0x80, screen_rect.top + 4, 0, 0, 0x1C, 0x20);
        }
    }

    CStructure* structure = nullptr;
    CUnit* unit = nullptr;
    uint16_t selected_id = (uint16_t)map->hovered_unit_id;
    CGameObject* found_obj = nullptr;
    int32_t found = 0;
    if (selected_id != 0 && main_wnd->drag_entry == nullptr && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        found = MapLookup(map->objects, selected_id, found_obj);
    }
    if (selected_id != 0 && found != 0) {
        if (dynamic_cast<const CStructure*>(found_obj) != nullptr) {
            structure = (CStructure*)found_obj;
        } else {
            // Deviation guard: the retail else-branch casts any non-CStructure
            // CGameObject to CUnit*; hovering a short-vtable object (e.g. a
            // Pointer decoration) walks off the CUnit vtable when the portrait
            // path calls RenderHeroPortrait -> jump into .rdata -> AV.
            if (dynamic_cast<const CUnit*>(found_obj) != nullptr) {
                unit = (CUnit*)found_obj;
            }
        }
    } else if (map->selected_object_count == 1) {
        if (dynamic_cast<const CStructure*>(map->primary_selected_object) != nullptr) {
            structure = (CStructure*)map->primary_selected_object;
        } else {
            if (dynamic_cast<const CUnit*>(map->primary_selected_object) != nullptr) {
                unit = (CUnit*)map->primary_selected_object;
            }
        }
    }

    if (structure != nullptr) {
        if (this->info_mode == 0) {
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x1C, txt_building.GetLine(structure->typeId - 1), CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x2C, TxtFile::AllLines[0x13], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            char hp_text[0x10];
            sprintf(hp_text, "%d/%d", structure->hp, structure->hp_max);
            g_font2->DrawTextWithShadow(screen_rect.right - 0x58, screen_rect.top + 0x36, hp_text, CGameFont::ALIGN_HCENTER, clrsh_Oxley, 1);
        } else {
            if (structure->typeId < 0 || structure->typeId >= IntSize(g_StructuresInfo) || g_StructuresInfo[structure->typeId] == nullptr) {
                finish_draw();
                return;
            }
            if (strcmp(this->picturename, g_StructuresInfo[structure->typeId]->picture) != 0) {
                strcpy(this->picturename, g_StructuresInfo[structure->typeId]->picture);
                char path[0x100];
                sprintf(path, "graphics\\infowindow\\%s.bmp", this->picturename);
                this->bitmap->LoadFile(path, nullptr);
                GetSpriteGL3().InvalidateBmp(this->bitmap);
                memset(this->hitmap->GetData(), 0, this->hitmap->GetWidth() * this->hitmap->GetHeight());
            }
            draw_bmp_masked(this->bitmap, screen_rect.left, screen_rect.top + 2, 0, 0, 0xA0, 0xF0);
            int32_t text_y = 0x36;
            if (map->quest_landmark_some_id != 0) {
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + text_y, TxtFile::AllLines[0x15B], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + text_y + 0xC, TxtFile::AllLines[0x15C], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
                text_y += 0x20;
            }
            if (map->quest_building_some_id != 0) {
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + text_y, TxtFile::AllLines[0x15D], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + text_y + 0xC, TxtFile::AllLines[0x15E], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            }
        }
    } else if (unit != nullptr) {
        if (this->info_mode == 0) {
            unit->DrawStatsPanel(&screen_rect);
        } else {
            if ((unit->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) != 0) {
                char temp_path[0x100];
                char fname[0x100];
                char full_path[0x100];
                FsGetTempDir(temp_path, sizeof(temp_path));
                sprintf(fname, "allods-%u-%u.$$$", A2GetCurrentPid(), unit->unit_id);
                sprintf(full_path, "%s%s", temp_path, fname);
                if (strcmp(this->picturename, fname) != 0) {
                    strcpy(this->picturename, fname);
                    if ((unit->unitFlags & UNIT_FLAG_EQUIP_CHANGED) != 0) {
                        // Портрет рисуется CPU-примитивами в буфер этого
                        // bitmap (SelectBitmapForDraw), не в GUI FBO. Скоуп сам
                        // сохраняет/восстанавливает цель и активный пайплайн.
                        {
                            RenderCpuOffscreenScope cpu_offscreen;
                            unit->RenderHeroPortrait(full_path, this->bitmap, this->hitmap);
                        }
                    } else {
                        this->bitmap->LoadFile(fname, this->hitmap);
                    }
                    GetSpriteGL3().InvalidateBmp(this->bitmap);
                } else if ((unit->unitFlags & UNIT_FLAG_EQUIP_CHANGED) != 0) {
                    {
                        RenderCpuOffscreenScope cpu_offscreen;
                        unit->RenderHeroPortrait(full_path, this->bitmap, this->hitmap);
                    }
                    GetSpriteGL3().InvalidateBmp(this->bitmap);
                }
            } else {
                char picture[0x100];
                strcpy(picture, g_VFX_info[unit->typeId]->info_picture);
                char suffix[0x50];
                sprintf(suffix, "%d", unit->face);
                if (unit->face > 1) {
                    strcat(picture, suffix);
                }
                if (strcmp(this->picturename, picture) != 0) {
                    strcpy(this->picturename, picture);
                    char path[0x100];
                    sprintf(path, "graphics\\infowindow\\%s.bmp", this->picturename);
                    this->bitmap->LoadFile(path, nullptr);
                    GetSpriteGL3().InvalidateBmp(this->bitmap);
                    memset(this->hitmap->GetData(), 0, this->hitmap->GetWidth() * this->hitmap->GetHeight());
                }
            }
            draw_bmp_masked(this->bitmap, screen_rect.left, screen_rect.top + 2, 0, 0, 0xA0, 0xF0);
            if (map->quest_some_id_2 != 0 || map->quest_some_id != 0) {
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x36, TxtFile::AllLines[0x159], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
                g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x42, TxtFile::AllLines[0x15A], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            }
        }
    } else {
        if (map->selected_object_count > 1) {
            g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x36, TxtFile::AllLines[0x31], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x42, TxtFile::AllLines[0x32], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            char count_text[0x10];
            sprintf(count_text, "%d", map->selected_object_count);
            g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x4E, count_text, CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
        } else if (map->selected_object_count == 0) {
            g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x36, TxtFile::AllLines[0x2F], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
            g_font2->DrawTextWithShadow(screen_rect.left + 0x48, screen_rect.top + 0x42, TxtFile::AllLines[0x30], CGameFont::ALIGN_HCENTER, clrsh_DullGold, 1);
        }
    }

    finish_draw();
    }
}

// 4b19b0 (client: 4b62e2)
const char* VisCharInfo::GetHint() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        return nullptr;
    }
    if ((main_wnd->dialogsMask & (DIALOG_MASK_POPUP | DIALOG_MASK_GLOBAL_MAP)) != 0) {
        return nullptr;
    }
    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHAR_SELECT | DIALOG_MASK_CHARGEN | 0x20 | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP | DIALOG_MASK_INGAME)) == 0) {
        return nullptr;
    }

    VisPlayingArea* map = this->map_context;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    int32_t moved_up;
    if (g_ScreenSize.bottom - screen_rect.bottom > screen_rect.Height() && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        moved_up = 1;
    } else {
        moved_up = 0;
    }

    Rect book_rect(screen_rect.left, screen_rect.top, screen_rect.left + 0x1C, screen_rect.top + 0x24);
    Rect backpack_rect(screen_rect.left, screen_rect.bottom - 0x28, screen_rect.left + 0x1C, screen_rect.bottom);
    Rect mode_btn_rect(screen_rect.left + 0x80, screen_rect.top, screen_rect.right, screen_rect.top + 0x24);
    Rect ar1_rect(screen_rect.left + 1, screen_rect.top + 0xCD, screen_rect.left + 0x21, screen_rect.top + 0xED);
    Rect ar2_rect(screen_rect.left + 0x77, screen_rect.top + 0xCD, screen_rect.left + 0x97, screen_rect.top + 0xED);
    Rect diskette_rect(screen_rect.left + 0x7E, screen_rect.top + 0xCE, screen_rect.left + 0x9E, screen_rect.top + 0xEE);

    if ((main_wnd->dialogsMask & (DIALOG_MASK_INGAME | DIALOG_MASK_SHOP)) != 0 && (main_wnd->dialogsMask & DIALOG_MASK_TAVERN) == 0) {
        if (book_rect.PtInRect(mouse_pt)) {
            if (map->IsBookOpen()) {
                return TxtFile::AllLines[9];
            }
            return TxtFile::AllLines[8];
        }
    }

    if ((main_wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
        if (backpack_rect.PtInRect(mouse_pt)) {
            if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) == 0 && (main_wnd->dialogsMask & DIALOG_MASK_TAVERN) == 0) {
                if (map->IsBagOpen()) {
                    return TxtFile::AllLines[0xB];
                }
                return TxtFile::AllLines[0xA];
            }
        }
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHAR_SELECT | DIALOG_MASK_CHARGEN)) == 0) {
        if (mode_btn_rect.PtInRect(mouse_pt) && moved_up == 0) {
            if (this->info_mode != 0) {
                return TxtFile::AllLines[0xD];
            }
            return TxtFile::AllLines[0xC];
        }
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHARGEN | 0x20 | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP)) != 0) {
        if ((main_wnd->dialogsMask & DIALOG_MASK_CHARGEN) != 0 && main_wnd->sessionMode != SESSION_LOCAL_BATTLE) {
            if (ar1_rect.PtInRect(mouse_pt)) {
                return TxtFile::AllLines[0x79];
            }
            if (ar2_rect.PtInRect(mouse_pt)) {
                return TxtFile::AllLines[0x7A];
            }
        }
        if (ar1_rect.PtInRect(mouse_pt)) {
            return TxtFile::AllLines[0x34];
        }
        if (ar2_rect.PtInRect(mouse_pt)) {
            return TxtFile::AllLines[0x35];
        }
    } else if ((main_wnd->dialogsMask & DIALOG_MASK_CHAR_SELECT) == 0) {
        if (diskette_rect.PtInRect(mouse_pt)) {
            return TxtFile::AllLines[0xE];
        }
    }

    CGameObject* sel = nullptr;
    if (map->selected_object_count == 1) {
        sel = map->primary_selected_object;
    }
    if (sel == nullptr) {
        return nullptr;
    }
    if ((main_wnd->dialogsMask & (DIALOG_MASK_POPUP | DIALOG_MASK_GLOBAL_MAP)) != 0) {
        return nullptr;
    }

    if (dynamic_cast<const CUnit*>(sel) == nullptr) {
        return nullptr;
    }
    CUnit* unit = (CUnit*)sel;
    if (unit->map_player != nullptr && unit->map_player->index != 0) {
        if (map->my_main_unit == nullptr || map->my_main_unit->SharesVisionWithUs(unit->map_player->index) == 0) {
            if (this->info_mode != 0) {
                return nullptr;
            }
            return unit->GetStatsHint(mouse_pt.x - screen_rect.left, mouse_pt.y - screen_rect.top - 2);
        }
    }

    if (this->info_mode == 0) {
        return unit->GetStatsHint(mouse_pt.x - screen_rect.left, mouse_pt.y - screen_rect.top - 2);
    }

    int32_t hx = mouse_pt.x - screen_rect.left;
    int32_t hy = mouse_pt.y - screen_rect.top - 2;
    if (hx < 0 || hx >= 0xA0 || hy < 0 || hy >= 0xF0) {
        return nullptr;
    }
    uint8_t* data = (uint8_t*)this->hitmap->GetData();
    uint8_t color = data[hy * 0xA0 + hx];
    if (color == 0 || color > 12) {
        return nullptr;
    }
    TokenEntry* entry = unit->equipmentTokens[color - 1];
    if (entry == nullptr) {
        return nullptr;
    }
    return entry->GetHintText();
}

// 4b3a0d (client: 4b8374)
TokenEntry* VisCharInfo::EquipDraggedItem(int32_t a) {
    MainWindow* main_wnd = GetMainWindow();
    int32_t disallow = 0;
    if (main_wnd->drag_entry == nullptr) {
        disallow = 1;
    }

    VisPlayingArea* map = this->map_context;
    CUnit* unit = dynamic_cast<CUnit*>(map->primary_selected_object);
    if (map->selected_object_count != 1 || unit == nullptr) {
        return nullptr;
    }
    if (unit->map_player != map->my_main_unit) {
        return nullptr;
    }

    if (a < 2 && (unit->last_action == ACTION_ATTACK || unit->last_action == ACTION_SHOOT || unit->last_action == ACTION_CAST)) {
        disallow = 1;
    }

    TokenEntry* token = main_wnd->drag_entry;
    if ((token->flg & 6) == 0 && token->item_id == ItemId::FAME_HALL_SCROLL) {
        main_wnd->PostMessageA(MAIN_MSG_SHOW_FAME_HALL_DOC, 0, 0);
    }

    if (unit->IsItemRestricted(token) == 0) {
        disallow = 1;
    }
    if (token->IsQuestTreasure() != 0) {
        disallow = 1;
    }

    int32_t spell_id = token->GetAttribute(0x2A);
    if (spell_id != 0) {
        if ((unit->unitFlags & UNIT_FLAG_MAGE) != 0) {
            if (((1 << (spell_id & 0x1F)) & unit->spells) != 0) {
                disallow = 1;
            }
        } else {
            disallow = 1;
        }
    }
    if (main_wnd->net_session.internet_game != 0 && main_wnd->hat_settings.ishat != 0 &&
        (main_wnd->hat_settings.deathmatch == 1 || main_wnd->hat_settings.deathmatch == 2)) {
        disallow = (token->IsPotion() == 0 && token->IsScroll() == 0) ? 1 : 0;
    }

    if (disallow != 0) {
        main_wnd->vis_invtype1->PlaceDraggedItem(main_wnd->drag_src_slot);
        return nullptr;
    }

    if ((token->flg & 0x10) != 0 && (token->flg & 1) != 0) {
        int32_t removed = main_wnd->vis_invtype1->PlaceDraggedItem(main_wnd->drag_src_slot);
        main_wnd->vis_spellbook->SelectScrollEntry(removed);
        map->SetOrderMode(VisPlayingArea::ORDER_MODE_SCROLL_CAST);
        return nullptr;
    }

    if ((token->flg & 1) != 0) {
        TokenEntry* split = nullptr;
        if (token->count > 1) {
            split = new TokenEntry(token);
            split->count -= 1;
            token->count = 1;
        }

        int32_t amount = token->count;
        map->SendItemOperation(main_wnd->drag_src_tab, main_wnd->drag_src_slot, this->GetTransferTab(), a + 1, amount);

        if (split != nullptr) {
            delete split;
            main_wnd->vis_invtype1->PlaceDraggedItem(main_wnd->drag_src_slot);
            return nullptr;
        }
        if (main_wnd->drag_entry != nullptr) {
            delete main_wnd->drag_entry;
        }
        main_wnd->ResetItemCursor();
        return nullptr;
    }

    if (a < 0 || a >= 12) {
        return nullptr;
    }

    TokenEntry* old_token = unit->equipmentTokens[a];
    if (old_token != nullptr) {
        main_wnd->vis_invtype1->InsertItem(old_token, main_wnd->drag_src_slot);
        main_wnd->vis_invtype1->BindUnitInventory(unit);
    }

    if (a == 0) {
        if (token->IsTwoHandedWeapon() != 0 && unit->equipmentTokens[1] != nullptr) {
            main_wnd->vis_invtype1->InsertItem(unit->equipmentTokens[1], main_wnd->drag_src_slot);
            main_wnd->vis_invtype1->BindUnitInventory(unit);
            unit->equipmentTokens[1] = nullptr;
        }
    }

    if (a == 1) {
        if (unit->equipmentTokens[0] != nullptr && unit->equipmentTokens[0]->IsTwoHandedWeapon() != 0) {
            main_wnd->vis_invtype1->InsertItem(unit->equipmentTokens[0], main_wnd->drag_src_slot);
            main_wnd->vis_invtype1->BindUnitInventory(unit);
            unit->equipmentTokens[0] = nullptr;
        }
    }

    unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
    unit->equipmentTokens[a] = main_wnd->drag_entry;

    int32_t amount = main_wnd->drag_entry->count;
    map->SendItemOperation(main_wnd->drag_src_tab, main_wnd->drag_src_slot, this->GetTransferTab(), a + 1, amount);

    main_wnd->ResetItemCursor();
    unit->ReloadSprite();
    main_wnd->vis_root->MsgProc(VIS_MSG_SET_OPTION, this->id, 0);
    return old_token;
}

// 4b2346 (client: 4b6c78)
int32_t VisCharInfo::OnLButtonUp(uint32_t wparam, Point pos) {
    Rect screen_rect;
    MainWindow* main_wnd = GetMainWindow();
    if ((main_wnd->dialogsMask & DIALOG_MASK_GLOBAL_MAP) != 0) {
        return 0;
    }
    this->ClientRectToScreen(&screen_rect, this->rect);

    int32_t moved_up;
    if (g_ScreenSize.bottom - screen_rect.bottom > screen_rect.Height() && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        moved_up = 1;
    } else {
        moved_up = 0;
    }

    VisPlayingArea* map = this->map_context;

    Rect backpack_rect(screen_rect.left, screen_rect.bottom - 0x28, screen_rect.left + 0x1C, screen_rect.bottom);
    Rect ar1_rect(screen_rect.left + 1, screen_rect.top + 0xCD, screen_rect.left + 0x21, screen_rect.top + 0xED);
    Rect ar2_rect(screen_rect.left + 0x77, screen_rect.top + 0xCD, screen_rect.left + 0x97, screen_rect.top + 0xED);
    Rect diskette_rect(screen_rect.left + 0x7E, screen_rect.top + 0xCE, screen_rect.left + 0x9E, screen_rect.top + 0xEE);

    if (main_wnd->drag_entry != nullptr) {
        TokenEntry* token = main_wnd->drag_entry;
        if (token->slot_code == 2 || token->slot_code == 1) {
            g_Cursors[0]->Use();
            this->EquipDraggedItem(token->GetType() - 1);
            return 1;
        }
        if (token->slot_code >= 5 && token->slot_code <= 8) {
            VisShop* shop = (VisShop*)main_wnd->vis_root->FindChild(1000);
            if (shop != nullptr) {
                shop->CancelItemDrag();
            }
            return 1;
        }
    }

    if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        if (backpack_rect.PtInRect(pos)) {
            this->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
            map->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
        }
    }

    Rect book_rect(screen_rect.left, screen_rect.top, screen_rect.left + 0x1C, screen_rect.top + 0x24);
    if ((main_wnd->dialogsMask & (DIALOG_MASK_INGAME | DIALOG_MASK_SHOP)) != 0 && (main_wnd->dialogsMask & DIALOG_MASK_TAVERN) == 0) {
        if (book_rect.PtInRect(pos)) {
            this->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            map->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
                CVisualObject* shop = main_wnd->vis_root->FindChild(1000);
                if (shop != nullptr) {
                    shop->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
                }
            }
        }
    }

    Rect mode_btn_rect(screen_rect.left + 0x80, screen_rect.top, screen_rect.right, screen_rect.top + 0x24);
    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHAR_SELECT | DIALOG_MASK_CHARGEN)) == 0) {
        if (mode_btn_rect.PtInRect(pos) && moved_up == 0) {
            this->MsgProc(VIS_MSG_TOGGLE_INFO_MODE, 0, 0);
            map->full_redraw_requested = 1;
        }
    }

    if ((main_wnd->dialogsMask & (DIALOG_MASK_CHARGEN | 0x20 | DIALOG_MASK_TAVERN | DIALOG_MASK_SHOP)) != 0) {
        if (ar1_rect.PtInRect(pos)) {
            g_SfxArray[sfx_id::ui_small_click]->Play(g_SoundSettings.sfx_pos, 0, 0, 0xDC, 0);
            main_wnd->vis_root->MsgProc(VIS_MSG_SELECT_PREV, 0, 0);
        }
        if (ar2_rect.PtInRect(pos)) {
            g_SfxArray[sfx_id::ui_small_click]->Play(g_SoundSettings.sfx_pos, 0, 0, 0xDC, 0);
            main_wnd->vis_root->MsgProc(VIS_MSG_SELECT_NEXT, 0, 0);
        }
    }

    if ((main_wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
        if (diskette_rect.PtInRect(pos)) {
            g_SfxArray[sfx_id::ui_small_click]->Play(g_SoundSettings.sfx_pos, 0, 0, 0xDC, 0);
            main_wnd->PostMessageA(MAIN_MSG_SHOW_INGAME_MENU, 0, 0);
        }
    }
    return 1;
}

// 4b289e (client: 4b71d0)
int32_t VisCharInfo::OnMouseMove(uint32_t wparam, Point pos) {
    if ((wparam & 1) == 0) {
        return 0;
    }

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = this->map_context;

    if (main_wnd->drag_entry != nullptr) {
        return 0;
    }
    if (this->info_mode == 0) {
        return 0;
    }

    CUnit* unit = dynamic_cast<CUnit*>(map->primary_selected_object);
    if (map->selected_object_count != 1 || unit == nullptr) {
        return 0;
    }
    if ((unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0) {
        return 0;
    }

    int32_t hx = pos.x - screen_rect.left;
    int32_t hy = pos.y - screen_rect.top - 2;
    if (hx < 0 || hx >= 0xA0 || hy < 0 || hy >= 0xF0) {
        return 0;
    }
    uint8_t* data = (uint8_t*)this->hitmap->GetData();
    uint8_t color = data[hy * 0xA0 + hx];
    if (color == 0 || color > 12) {
        return 0;
    }

    if (this->TakeEquippedItem(color - 1) == nullptr) {
        return 0;
    }

    std::string name = main_wnd->drag_entry->GetSpriteName();
    std::string path = "graphics\\inventory\\" + name + ".16a";
    main_wnd->SetItemCursor(main_wnd->drag_entry, main_wnd->drag_src_slot, path.c_str(), main_wnd->drag_src_tab);

    unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
    this->parent->MsgProc(VIS_MSG_SET_OPTION, this->id, 0);
    unit->m_bSelectionDirty = 1;
    return 0;
}

// 4b38af (client: 4b81df)
TokenEntry* VisCharInfo::TakeEquippedItem(int32_t a) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        return nullptr;
    }
    if (main_wnd->net_session.internet_game != 0 && main_wnd->hat_settings.ishat != 0 &&
        (main_wnd->hat_settings.deathmatch == 1 || main_wnd->hat_settings.deathmatch == 2)) {
        return nullptr;
    }
    if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) == 0 && main_wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return nullptr;
    }

    VisPlayingArea* map = this->map_context;
    CUnit* unit = dynamic_cast<CUnit*>(map->primary_selected_object);
    if (map->selected_object_count != 1 || unit == nullptr) {
        return nullptr;
    }
    if (unit->map_player != map->my_main_unit) {
        return nullptr;
    }

    if (a < 2 && (unit->last_action == ACTION_ATTACK || unit->last_action == ACTION_SHOOT || unit->last_action == ACTION_CAST)) {
        return nullptr;
    }

    unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
    main_wnd->drag_entry = unit->equipmentTokens[a];
    unit->equipmentTokens[a] = nullptr;
    main_wnd->drag_src_slot = a;
    main_wnd->drag_src_tab = this->GetTransferTab();
    unit->ReloadSprite();
    main_wnd->vis_root->MsgProc(VIS_MSG_SET_OPTION, this->id, 0);
    return main_wnd->drag_entry;
}

// 4b2239 (client: 4b6b6b)
int32_t VisCharInfo::OnLButtonDblClk(uint32_t wparam, Point pos) {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    uint8_t* data = (uint8_t*)this->hitmap->GetData();
    VisPlayingArea* map = this->map_context;

    int32_t hx = pos.x - screen_rect.left;
    int32_t hy = pos.y - screen_rect.top - 2;
    if (hx < 0 || hx >= 0xA0 || hy < 0 || hy >= 0xF0) {
        return 1;
    }
    uint8_t color = data[hy * 0xA0 + hx];
    if (color == 0 || color > 12) {
        return 1;
    }

    CUnit* unit = dynamic_cast<CUnit*>(map->primary_selected_object);
    if (map->selected_object_count != 1 || unit == nullptr) {
        return 0;
    }
    if ((unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0) {
        return 0;
    }

    if (this->TakeEquippedItem(color - 1) != nullptr) {
        MainWindow* main_wnd = GetMainWindow();
        int32_t slot = main_wnd->vis_invtype1->GetVisibleStart();
        main_wnd->vis_invtype1->PlaceDraggedItem(slot);
    }
    return 1;
}

// 4b2ad5 (client: 4b7407)
int32_t VisCharInfo::OnKeyDown(uint32_t wparam) {
    MainWindow* main_wnd = GetMainWindow();
    if (wparam != VK_TAB) {
        return 0;
    }

    if ((main_wnd->dialogsMask & DIALOG_MASK_CHAR_SELECT) == 0 && (main_wnd->dialogsMask & DIALOG_MASK_CHARGEN) == 0) {
        this->MsgProc(VIS_MSG_TOGGLE_INFO_MODE, 0, 0);
    }
    return 1;
}

// 4b2857 (client: 4b7189)
int32_t VisCharInfo::OnRButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = this->map_context;
    if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        return map->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    }
    return 1;
}

// 4b2215 (client: 4b6b47)
int32_t VisCharInfo::OnLButtonDown(uint32_t wparam, Point pos) {
    return 1;
}

// 4b2227 (client: 4b6b59)
int32_t VisCharInfo::OnRButtonDown(uint32_t wparam, Point pos) {
    return 1;
}

// 4b2334 (client: 4b6c66)
int32_t VisCharInfo::OnRButtonDblClk(uint32_t wparam, Point pos) {
    return 1;
}

// 4b4830 (client: 4b9200)
int32_t VisCharInfo::GetTransferTab() {
    return TRANSFER_DST_EQUIP;
}

// 4b16c3 (client: 4b5ff5)
VisCharInfo::VisCharInfo(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    this->gap_64 = 0;
    this->dirty = 0;
    this->selection_panel_state = 0;
    this->spell_panel_state = 0;
    this->info_mode = 1;
    this->bitmap = new CBmp64(0xa0, 0xf0);
    this->picturename[0] = 0;
    this->hitmap = new CBmp256(0xa0, 0xf0);
}

// 4b1909 (client: 4b623b)
VisCharInfo::~VisCharInfo() {
    delete this->bitmap;
    delete this->hitmap;
}

// 4b201c (client: 4b694e)
int32_t VisCharInfo::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    int32_t result = CVisualObject::MsgProc(msg, wparam, lparam);

    MainWindow* main_wnd = GetMainWindow();
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    int32_t moved_up;
    if (g_ScreenSize.bottom - screen_rect.bottom > screen_rect.Height() && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
        moved_up = 1;
    } else {
        moved_up = 0;
    }

    if (result == 0) {
        switch (msg) {
        case VIS_MSG_SET_MAP_CONTEXT:
            this->map_context = (VisPlayingArea*)wparam;
            this->dirty = 1;
            break;
        case VIS_MSG_DATA_REFRESH:
            this->dirty = 1;
            break;
        case VIS_MSG_FRAME_TICK:
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME || main_wnd->dialogsMask == (DIALOG_MASK_INGAME | DIALOG_MASK_SHOP) || main_wnd->dialogsMask == (DIALOG_MASK_INGAME | DIALOG_MASK_TAVERN)) {
                if (this->dirty != 0 || GfxGpuRenderingEnabled()) {
                    this->Redraw();
                }
            }
            if ((main_wnd->dialogsMask & (DIALOG_MASK_INGAME | DIALOG_MASK_SHOP)) != 0) {
                this->UpdateCursor();
            }
            break;
        case VIS_MSG_TOGGLE_SELECT_PANEL:
            this->dirty = 1;
            this->selection_panel_state = (this->selection_panel_state == 0);
            break;
        case VIS_MSG_TOGGLE_SPELL_PANEL:
            this->dirty = 1;
            this->spell_panel_state = (this->spell_panel_state == 0);
            break;
        case VIS_MSG_STATUS_REFRESH:
            this->dirty = 1;
            break;
        case VIS_MSG_TOGGLE_INFO_MODE:
            if (moved_up == 0) {
                g_SfxArray[sfx_id::ui_small_click]->Play(g_SoundSettings.sfx_pos, 0, 0, 0xDC, 0);
                this->info_mode = (this->info_mode == 0);
                this->dirty = 1;
            }
            break;
        }
    }
    return result;
}

// 4b36b4 (client: 4b7fe4)
void VisCharInfo::UpdateCursor() {
    MainWindow* main_wnd = GetMainWindow();
    CSprite256* cur_sprite = g_mousept.GetCursorSprite();

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    CCursor* new_cursor = nullptr;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    if (!screen_rect.PtInRect(mouse_pt)) {
        return;
    }

    if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
        if (main_wnd->drag_entry != nullptr) {
            VisShop* shop = (VisShop*)main_wnd->vis_root->FindChild(0x3E8);
            TokenEntry* token = main_wnd->drag_entry;
            if ((shop != nullptr && shop->placement_lock != 0) || token->slot_code == 1 || token->slot_code == 2) {
                new_cursor = main_wnd->item_cursor;
            } else {
                new_cursor = g_Cursors[CURSOR_CANTPUT];
            }
        }
    } else {
        if (mouse_pt.x >= g_ScreenSize.right - 2 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
            if (mouse_pt.y == 0) {
                new_cursor = g_Cursors[CURSOR_ARROW1];
            } else if (mouse_pt.y >= g_ScreenSize.bottom - 2) {
                new_cursor = g_Cursors[CURSOR_ARROW3];
            } else {
                new_cursor = g_Cursors[CURSOR_ARROW2];
            }
        } else if (mouse_pt.y >= g_ScreenSize.bottom - 2 && main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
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
