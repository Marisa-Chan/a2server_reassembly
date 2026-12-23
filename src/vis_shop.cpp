#include <winsock2.h>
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
#include "vis_shop.h"
#include "vis_tavern.h"
#include "vis_menu.h"
#include "vis_char.h"
#include "vis_inventory.h"
#include "gameplay.h"
#include "vis_playing_area.h"

// 4b9f20 (client: 4be8f0)
static int32_t __cdecl CompareShopTokenEntries(const void* a, const void* b) {
    TokenEntry* entry_a = *(TokenEntry**)a;
    TokenEntry* entry_b = *(TokenEntry**)b;

    int32_t flag_a = (entry_a->flg & 2) != 0;
    int32_t flag_b = (entry_b->flg & 2) != 0;

    int32_t group_a = 1;
    if (entry_a->GetType() == 1) {
        if (entry_a->GetId() >= 1 && entry_a->GetId() <= 6) {
            group_a = 1;
        } else if (entry_a->GetId() >= 0x12 && entry_a->GetId() <= 0x13) {
            group_a = 2;
        } else if (entry_a->GetId() >= 0xF && entry_a->GetId() <= 0x11) {
            group_a = 3;
        } else if (entry_a->GetId() >= 7 && entry_a->GetId() <= 0xC) {
            group_a = 5;
        } else if (entry_a->GetId() >= 0x14 && entry_a->GetId() <= 0x16) {
            group_a = 6;
        } else {
            group_a = 7;
        }
    }

    int32_t group_b = 1;
    if (entry_b->GetType() == 1) {
        if (entry_b->GetId() >= 1 && entry_b->GetId() <= 6) {
            group_b = 1;
        } else if (entry_b->GetId() >= 0x12 && entry_b->GetId() <= 0x13) {
            group_b = 2;
        } else if (entry_b->GetId() >= 0xF && entry_b->GetId() <= 0x11) {
            group_b = 3;
        } else if (entry_b->GetId() >= 7 && entry_b->GetId() <= 0xC) {
            group_b = 5;
        } else if (entry_b->GetId() >= 0x14 && entry_b->GetId() <= 0x16) {
            group_b = 6;
        } else {
            group_b = 7;
        }
    }

    if (flag_a < flag_b) {
        return 1;
    }
    if (flag_a > flag_b) {
        return -1;
    }
    if (entry_a->GetType() > entry_b->GetType()) {
        return 1;
    }
    if (entry_a->GetType() < entry_b->GetType()) {
        return -1;
    }
    if (group_a > group_b) {
        return 1;
    }
    if (group_a < group_b) {
        return -1;
    }
    if (entry_a->GetAttribute(1) > entry_b->GetAttribute(1)) {
        return 1;
    }
    if (entry_a->GetAttribute(1) < entry_b->GetAttribute(1)) {
        return -1;
    }
    return 0;
}


// 4ba1cc (client: 4beb9c)
void __cdecl SortTokenEntries(std::vector<TokenEntry*>* arr) {
    qsort(arr->data(), IntSize(*arr), sizeof(TokenEntry*), CompareShopTokenEntries);
}

// 4ba5a0 (client: 4bef70)
VisShop::~VisShop() {
    this->FreeShopGfx();
    this->FreeShopSfx();
    if (this->assortiment != nullptr) {
        this->RemoveChild(this->assortiment);
        delete this->assortiment;
        this->assortiment = nullptr;
    }
    if (this->to_sell != nullptr) {
        this->RemoveChild(this->to_sell);
        delete this->to_sell;
        this->to_sell = nullptr;
    }
    if (this->to_buy != nullptr) {
        this->RemoveChild(this->to_buy);
        delete this->to_buy;
        this->to_buy = nullptr;
    }
    if (this->tips != nullptr) {
        this->shop_compass->RemoveChild(this->tips);
        delete this->tips;
        this->tips = nullptr;
    }
    if (this->shop_compass != nullptr) {
        this->RemoveChild(this->shop_compass);
        delete this->shop_compass;
        this->shop_compass = nullptr;
    }
    if (this->buttons != nullptr) {
        this->RemoveChild(this->buttons);
        delete this->buttons;
        this->buttons = nullptr;
    }
}


// 4bcd02 (client: 4c16d3)
void VisShop::CloseShopDialog() {
    if (this->spell_panel != nullptr) {
        this->ShowBuyPanel();
        this->gameplay->CloseSpellBook();
    }
    this->ReturnPendingBuyItems();
    this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
}


// 4ba832 (client: 4bf202)
int32_t VisShop::OnKeyDown(uint32_t wparam) {
    MainWindow* main_wnd = GetMainWindow();
    if (wparam == VK_RETURN) {
        return 1;
    }
    if (wparam == VK_ESCAPE) {
        this->CloseShopDialog();
        if (main_wnd->dialogsMask == DIALOG_MASK_SHOP) {
            main_wnd->PostMessage(MAIN_MSG_SHOW_CURRENT_TOWN, 0, 0);
        }
        return 1;
    }
    return 0;
}


// 4bb045 (client: 4bfa12)
int32_t VisShop::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr && this->spell_panel != nullptr) {
        if (this->spell_panel->GetRect().PtInRect(pos)) {
            this->CancelItemDrag();
            return 1;
        }
    }
    if (main_wnd->drag_entry != nullptr && !this->rect.PtInRect(pos)) {
        this->CancelItemDrag();
        return 1;
    }
    return CVisualObject::OnLButtonUp(wparam, pos);
}


// 4bb79a (client: 4c0167)
void VisShop::DrawBackground(Rect* rect) {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    if (this->dialog_active != 0) {
        // rawgl3: чёрная заливка фона — в CPU-пути key-color (прозрачна при
        // композитинге), в GUI-слое дала бы непрозрачный чёрный; GUI-FBO
        // очищается в BeginGuiFrame. Пропускаем (паритет с разделами 23/26).
        if (GetTerrainGL3().initialized()) {
            return;
        }
        LockBackSurface();
        FillRectColorSimple(screen_rect.left, screen_rect.top + 0x184, screen_rect.right + 0x1d0, screen_rect.bottom + 0x188, GetColorRGB(0, 0, 0));
        UnlockBackSurface();
    }
}


// 4ba342 (client: 4bed12)
VisShop::VisShop(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* btm)
    : VisScreen(_id, l, t, r, b, btm) {
#ifdef A2CLIENT
    this->dialog_active = 0;
#endif
    this->placement_lock = 1;
    this->select_index = 0;
    this->select_info_panel = nullptr;
    this->gameplay = nullptr;
    this->dirty = 0;
    this->hovered_region = -1;
    this->result_gold = 0;
    this->sell_gold = 0;
    this->buy_gold = 0;
    this->current_gold = 0;
    this->scenario_talk_target = 0;
}


// 4bd0fb (client: 4c1ac0)
void VisShop::LoadShopSfx() {
    this->FreeShopSfx();
    ReloadSfx(&this->snd_notif, "SFX\\Town\\Shop\\nofit.wav");
    ReloadSfx(&this->snd_step1, "SFX\\Town\\Shop\\step1.wav");
    ReloadSfx(&this->snd_step2, "SFX\\Town\\Shop\\step2.wav");
    ReloadSfx(&this->snd_breath, "SFX\\Town\\Shop\\breath.wav");
    ReloadSfx(&this->snd_depart, "SFX\\Town\\Shop\\depart.wav");
    ReloadSfx(&this->snd_buy, "SFX\\Town\\buy.wav");
    ReloadSfx(&this->snd_sell, "SFX\\Town\\sell.wav");
    ReloadSfx(&this->snd_enter, "SFX\\Town\\Shop\\enter.wav");
    ReloadSfx(&this->snd_start, "SFX\\Town\\Shop\\start.wav");
    ReloadSfx(&this->snd_pov1, "SFX\\Town\\Shop\\Povorot1.wav");
    ReloadSfx(&this->snd_pov2, "SFX\\Town\\Shop\\Povorot2.wav");
    ReloadSfx(&this->snd_inshop, "SFX\\Town\\Shop\\InShop.wav");
    ReloadSfx(&this->snd_out, "SFX\\Out.wav");
    ReloadSfx(&this->snd_undo, "SFX\\Undo.wav");
}


// 4bcf2f (client: 4c18f4)
void VisShop::UpdateShopSfx() {
    static uint8_t snd_timing_init = 0; // 665DA8
    static uint32_t last_snd_time; // 665DA0

    if ((snd_timing_init & 1) == 0) {
        snd_timing_init |= 1;
        last_snd_time = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    uint32_t delay = GetRandS16(30000) + 30000;
    uint32_t compass_flags = this->shop_compass->state;
    if ((compass_flags & 0x10) == 0 && (compass_flags & 0x20) == 0 && (compass_flags & 0x40) == 0) {
        if (now - last_snd_time > delay && !IsSfxPlaying(&this->to_buy->snd_speech)) {
            if (this->snd_start != nullptr && this->snd_start->FindPlayingChannel() == nullptr) {
                this->snd_start->Play(g_SoundSettings.speech_pos, 0, 0, 0x80, 0);
            }
            last_snd_time = now;
            delay = GetRandS16(10000) + 10000;
        }
    } else if ((compass_flags & 0x10) != 0) {
        int32_t compass_state = this->shop_compass->center_frm;
        if (compass_state == 1) {
            this->snd_pov1->Play();
        } else if (compass_state == 0xa || compass_state == 0xe || compass_state == 0x12 || compass_state == 0x16) {
            this->snd_step1->Play();
        } else if (compass_state == 0x18) {
            this->snd_pov2->Play();
        }
    }
}


// 4bc0e7 (client: 4c0ab4)
void VisShop::DoClose(uint32_t code) {
    MainWindow* main_wnd = GetMainWindow();

    this->Redraw();
    this->dialog_active = 0;
    this->FreeShopSfx();

    if (main_wnd->drag_entry != nullptr) {
        this->CancelItemDrag();
        ApplyCursor(g_Cursors[0]);
        main_wnd->ResetItemCursor();
        this->placement_lock = 0;
    }

    if (this->tips != nullptr) {
        this->shop_compass->RemoveChild(this->tips);
        delete this->tips;
        this->tips = nullptr;
    }

    this->shop_compass->state = 0;

    Rect& panel_rect = this->select_info_panel->GetRect();
    Point pt(panel_rect.Width() - 0x280, 0);
    panel_rect.OffsetRect(pt.x, pt.y);
    this->select_info_panel->SetRect(&panel_rect);
    this->RemoveChild(this->select_info_panel);
    main_wnd->vis_right_panel->AddChild(this->select_info_panel);
    this->select_info_panel = nullptr;
    this->gameplay = nullptr;

    if (this->spell_panel != nullptr) {
        this->RemoveChild(this->spell_panel);
    }
    this->spell_panel = nullptr;

    this->to_buy->FreeBitmaps();
    this->assortiment->FreeBitmaps();
    this->buttons->ReleaseBmp();
    this->shop_compass->FreeBaseGfx();
    this->shop_compass->FreeAllAnimFrames();
    this->FreeShopGfx();
    this->assortiment->ClearCategoryGrids();
    this->assortiment->FreeGridSfx();
    this->to_sell->FreeGridSfx();
    this->to_buy->FreeGridSfx();

    VisScreen::DoClose(code);

    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        ScenarioLeaveShop();
    }
}


// 4badcb (client: 4bf798)
int32_t VisShop::OnMouseMove(uint32_t wparam, Point pos) {
#ifdef A2CLIENT
    if (this->dialog_active == 0 || this->select_info_panel == nullptr) {
        return 0;
    }
#endif
    MainWindow* main_wnd = GetMainWindow();

    pos -= Point(this->rect.left, this->rect.top);

    if (main_wnd->drag_entry != nullptr) {
        TokenEntry* item = main_wnd->drag_entry;
        bool reset = false;

        if ((this->to_sell->GetRect().PtInRect(pos) || this->select_info_panel->GetRect().PtInRect(pos))
            && (int32_t)item->slot_code >= 5 && (int32_t)item->slot_code <= 8) {
            reset = true;
        }
        if (!reset && this->assortiment->GetRect().PtInRect(pos)
            && (item->slot_code == 2 || (int32_t)item->slot_code <= 1)) {
            reset = true;
        }
        if (!reset
            && !this->to_sell->GetRect().PtInRect(pos)
            && !this->to_buy->GetRect().PtInRect(pos)
            && !this->assortiment->GetRect().PtInRect(pos)
            && !this->select_info_panel->GetRect().PtInRect(pos)) {
            reset = true;
        }
        if (!reset && !this->to_sell->GetRect().PtInRect(pos) && item->GetAttribute(1) == 0) {
            reset = true;
        }

        if (reset) {
            this->placement_lock = 0;
            ApplyCursor(g_Cursors[0x17]);
        }
    }

    if (this->select_info_panel->GetRect().PtInRect(pos) && this->hovered_region != 0x66) {
        this->hovered_region = 0x66;
        this->ResetInfoPanelButtons();
    }

    return 0;
}


// 4bbd75 (client: 4c0742)
void VisShop::OnCreate() {
    this->tips = nullptr;
    this->to_buy = new VisShopBuyGrid(0x3EB, 0, 0x12F, 0x1E0, 0x186, this);
    this->to_sell = new VisShopBagGrid(0x3E9, 0, 0x186, 0x1E0, 0x1E0, this);
    this->assortiment = new VisShopShelfGrid(0x3EA, 0, 0, 0xA4, 0x12F, this);
    this->shop_compass = new VisShopCompass(0x3ED, 0xA4, 0, 0x1E0, 0x12F, this);
    this->buttons = new VisShopButtons(0x3EE, 0x1D0, 0, 0x280, 0xEE, this);

    this->AddChild(this->assortiment);
    this->AddChild(this->to_sell);
    this->AddChild(this->to_buy);
    this->AddChild(this->shop_compass);
    this->AddChild(this->buttons);

    this->gameplay = nullptr;
    this->select_info_panel = nullptr;
    this->spell_panel = nullptr;
    this->spr_myitem = nullptr;
    this->spr_shopitem = nullptr;
    this->bmp_backinvg = nullptr;
    this->bmp_backinvb = nullptr;
    this->bmp_backinvs = nullptr;
    this->snd_notif = nullptr;
    this->snd_step1 = nullptr;
    this->snd_step2 = nullptr;
    this->snd_breath = nullptr;
    this->snd_depart = nullptr;
    this->snd_buy = nullptr;
    this->snd_sell = nullptr;
    this->snd_enter = nullptr;
    this->snd_start = nullptr;
    this->snd_pov1 = nullptr;
    this->snd_pov2 = nullptr;
    this->snd_inshop = nullptr;
    this->snd_out = nullptr;
    this->snd_undo = nullptr;
}


// 4ba892 (client: 4bf262)
int32_t VisShop::MsgProc(uint32_t msg, uint32_t wparam, uint32_t lparam) {
    MainWindow* main_wnd = GetMainWindow();

    switch (msg) {
    case VIS_MSG_FRAME_TICK:
#ifdef A2CLIENT
        if (this->dialog_active == 0 || this->select_info_panel == nullptr || this->gameplay == nullptr) {
            break;
        }
#endif
        if ((main_wnd->dialogsMask & DIALOG_MASK_POPUP) == 0) {
            this->UpdateShopTips();
            this->shop_compass->Redraw();
            this->to_sell->Redraw();
            this->assortiment->Redraw();
            if (this->spell_panel != nullptr) {
                this->spell_panel->Redraw();
            } else {
                this->to_buy->Redraw();
            }
            this->select_info_panel->Redraw();
            this->RecalcShopGold();
            this->buttons->Redraw();
        }
        break;
    case VIS_MSG_TOGGLE_SPELL_PANEL:
#ifdef A2CLIENT
        if (this->dialog_active == 0) {
            break;
        }
#endif
        if (this->spell_panel != nullptr) {
            this->ShowBuyPanel();
        } else {
            this->ShowSpellPanel();
        }
        break;
    case VIS_MSG_REFRESH_ITEM_GRIDS:
#ifdef A2CLIENT
        if (this->dialog_active == 0 || this->gameplay == nullptr) {
            if (lparam != 0) {
                std::vector<TokenEntry*>* entries = (std::vector<TokenEntry*>*)lparam;
                for (auto* item : *entries) {
                    delete item;
                }
                entries->clear();
            }
            break;
        }
#endif
        if (lparam == 0) {
            this->to_sell->RefreshGrid();
            this->assortiment->RefreshGrid();
            this->to_buy->RefreshGrid();
#ifdef A2CLIENT
            if (this->gameplay->primary_selected_object != nullptr) {
                ((CUnit*)this->gameplay->primary_selected_object)->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
            }
#else
            ((CUnit*)this->gameplay->primary_selected_object)->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
#endif
            this->dirty |= 0x28;
        } else {
            switch (wparam) {
            case 1:
#ifdef A2CLIENT
                if (this->gameplay->primary_selected_object != nullptr) {
                    ((CUnit*)this->gameplay->primary_selected_object)->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
                }
#else
                ((CUnit*)this->gameplay->primary_selected_object)->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
#endif
                this->dirty |= 8;
                break;
            case 2:
                this->to_sell->ReplaceGridEntries((std::vector<TokenEntry*>*)lparam);
                this->to_sell->RefreshGrid();
                break;
            case 4:
                this->to_buy->ReplaceGridEntries((std::vector<TokenEntry*>*)lparam);
                this->to_buy->RefreshGrid();
                this->RecalcShopGold();
                this->dirty |= 0x20;
                break;
            case 5:
            case 6:
            case 7:
            case 8:
                this->SetAssortmentCategory(wparam - 5, (std::vector<TokenEntry*>*)lparam);
                this->assortiment->RefreshGrid();
                break;
            }
            ((std::vector<TokenEntry*>*)lparam)->clear();
        }
        break;
    case VIS_MSG_SELECT_PREV:
#ifdef A2CLIENT
        if (this->dialog_active == 0 || this->gameplay == nullptr) {
            break;
        }
#endif
        this->SelectPrevPartyUnit();
        this->dirty |= 1;
        break;
    case VIS_MSG_SELECT_NEXT:
#ifdef A2CLIENT
        if (this->dialog_active == 0 || this->gameplay == nullptr) {
            break;
        }
#endif
        this->SelectNextPartyUnit();
        this->dirty |= 1;
        break;
    case VIS_MSG_CLOSE_TIPS:
        if (this->tips != nullptr) {
            if (this->shop_compass != nullptr) {
                this->shop_compass->RemoveChild(this->tips);
            }
            delete this->tips;
            this->tips = nullptr;
        }
        break;
    case VIS_MSG_SET_OPTION:
#ifdef A2CLIENT
        if (this->dialog_active == 0 || this->gameplay == nullptr) {
            break;
        }
#endif
        if (wparam == 8) {
            this->to_sell->RefreshGrid();
            this->to_buy->RefreshGrid();
        } else {
            switch (wparam) {
            case 1:
            case 2:
                this->to_sell->RefreshGrid();
                break;
            case 4:
                this->to_buy->RefreshGrid();
                this->RecalcShopGold();
                break;
            case 5:
            case 6:
            case 7:
            case 8:
                this->assortiment->RefreshGrid();
                break;
            }
        }
        break;
    }

    return VisScreen::MsgProc(msg, wparam, lparam);
}


// 4bc32b (client: 4c0cf8)
void VisShop::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();

    g_mousept.DisableHint();
    this->buttons->ResetSelected();
    this->to_buy->LoadBitmaps();
    this->assortiment->LoadBitmaps();
    this->shop_compass->LoadBaseGfx();
    this->buttons->LoadBmp();
    this->LoadShopGfx();
    this->LoadShopSfx();

    this->gameplay = main_wnd->vis_map_context;
    this->select_info_panel = main_wnd->vis_charinfo;

    if (g_settings.TipsMode != 0 && main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        std::string tips_text;
        MissionGetTips(3, &tips_text);
        this->tips = new VisTipsDialog(0x3F3, 0, 0xA2, 0x138, 0x12A, tips_text.c_str());
        this->shop_compass->AddChild(this->tips);
    } else {
        if (this->tips != nullptr) {
            this->shop_compass->RemoveChild(this->tips);
            delete this->tips;
        }
        this->tips = nullptr;
    }
    this->tips_update_flag = 0;

    main_wnd->vis_right_panel->RemoveChild(this->select_info_panel);
    Rect& panel_rect = this->select_info_panel->GetRect();
    Point pt(0x280 - panel_rect.Width(), 0);
    panel_rect.OffsetRect(pt.x, pt.y);
    this->select_info_panel->SetRect(&panel_rect);
    this->AddChild(this->select_info_panel);

    g_StructEnter.RebuildFromMap();
    this->selected_units = g_StructEnter.structure_list;
    this->select_index = g_StructEnter.FindFlaggedStructureUnit();

    this->to_sell->visible_startref = &this->selected_units[0]->shopInventoryVisibleStart;
    *this->assortiment->visible_startref = 0;
    this->select_category = 100;
    this->shop_compass->SelectCategory(0);
    this->to_sell->BindGridSource(&this->selected_units[this->select_index]->tokenEntries);
    this->assortiment->SelectCategoryGrid(0);
    this->assortiment->ClearCategoryGrids();
    this->to_buy->ClearBuyEntries();
    this->gameplay->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    this->selected_units[this->select_index]->SetSelected(1);
    this->gameplay->UpdateSelectionState();
    this->selected_units[this->select_index]->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->to_sell->RefreshGrid();
    this->assortiment->RefreshGrid();
    this->to_buy->RefreshGrid();
    this->dirty |= 0x2F;
    this->assortiment->LoadGridSfx();
    this->to_sell->LoadGridSfx();
    this->to_buy->LoadGridSfx();

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    VisScreen::DoOpen();
    this->dialog_active = 1;
    ApplyCursor(g_Cursors[0]);
    this->snd_enter->Play();
    PlayAmbientSfx(&this->snd_inshop);

    if (this->snd_start != nullptr && this->snd_start->FindPlayingChannel() == nullptr) {
        this->snd_start->Play(g_SoundSettings.speech_pos, 0, 0, 0x80, 0);
    }

    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        this->scenario_talk_target = ScenarioEnterShop();
    } else {
        this->scenario_talk_target = 0;
    }

    if (this->scenario_talk_target != 0) {
        int32_t npc_id = ScenarioTavernEntryId(this->scenario_talk_target).talk_or_mission_id;
        std::string npc_name;
        npc_name = StrFormat("shop\\npc31m%d", npc_id);
        ShowRoleKeyDialog(npc_name.c_str());
        ScenarioTalkTo(this->scenario_talk_target);
    }

    g_mousept.EnableHint();
}


// 4bcd79 (client: 4c174a)
void VisShop::ShowBuyPanel() {
    this->spell_panel = nullptr;
    this->AddChild(this->to_buy);
}


// 4bcd4b (client: 4c171c)
void VisShop::ShowSpellPanel() {
    MainWindow* main_wnd = GetMainWindow();
    this->spell_panel = main_wnd->vis_spellbook;
    this->RemoveChild(this->to_buy);
}


// 4bcea4 (client: 4c1875)
void VisShop::ResetInfoPanelButtons() {
    this->buttons->ResetSelected();
    this->dirty &= ~0x200;
    this->dirty &= ~0x400;
    this->dirty &= ~0x80;
    this->dirty &= ~0x100;
    this->dirty |= 0x20;
}


// 4bc8d7 (client: 4c12a4)
void VisShop::UpdateShopTips() {
    if (this->tips != nullptr) {
        if (!this->to_buy->grid_source->empty() && this->tips_update_flag == 0) {
            this->tips_update_flag = 1;
            std::string tips_text;
            MissionGetTips(4, &tips_text);
            ((VisMultiText*)this->tips->FindChild(MAP_CHILD_TIPS_TEXT))->SetText(tips_text.c_str());
        }
    }
}


// 4bcc38 (client: 4c1604)
void VisShop::ReturnPendingBuyItems() {
    TokenEntry* removed = nullptr;
    this->RecalcShopGold();
#ifdef A2CLIENT
    return;
#endif
    while (!this->to_buy->grid_source->empty()) {
        TokenEntry* first = (*this->to_buy->grid_source)[0];
        removed = this->to_buy->PickupSlotItem(0, first->count);
        if (removed != nullptr) {
            if (removed->slot_code == 2) {
                this->to_sell->PlaceDraggedItem(-1);
            } else {
                this->assortiment->PlaceDraggedItem(-1);
            }
        }
    }
}


// 4bd251 (client: 4c1c16)
void VisShop::FreeShopSfx() {
    FreeSfxSample(&this->snd_notif);
    FreeSfxSample(&this->snd_step1);
    FreeSfxSample(&this->snd_step2);
    FreeSfxSample(&this->snd_breath);
    FreeSfxSample(&this->snd_depart);
    FreeSfxSample(&this->snd_buy);
    FreeSfxSample(&this->snd_sell);
    FreeSfxSample(&this->snd_enter);
    FreeSfxSample(&this->snd_start);
    FreeSfxSample(&this->snd_pov1);
    FreeSfxSample(&this->snd_pov2);
    FreeSfxSample(&this->snd_inshop);
    FreeSfxSample(&this->snd_out);
    FreeSfxSample(&this->snd_undo);
}


// 4c6b90 (client: 4cb530)
std::string VisShop::GetAssetSubdir() {
    return std::string();
}


// 4bcda0 (client: 4c1771)
void VisShop::RecalcShopGold() {
#ifdef A2CLIENT
    if (this->gameplay == nullptr || this->gameplay->my_main_unit == nullptr) {
        return;
    }
#endif
    this->current_gold = this->gameplay->my_main_unit->gold;
    this->sell_gold = 0;
    this->buy_gold = 0;
    for (TokenEntry* entry : *this->to_buy->grid_source) {
        if (entry->slot_code == 2) {
            this->sell_gold += (int32_t)(entry->GetAttribute(1) + 1) / 2 * entry->count;
        } else {
            this->buy_gold -= entry->GetAttribute(1) * entry->count;
        }
    }
    this->result_gold = this->current_gold + this->buy_gold + this->sell_gold;
}


// 4bb895 (client: 4c0262)
void VisShop::SelectNextPartyUnit() {
    this->gameplay->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    this->select_index++;
    if (this->select_index >= IntSize(this->selected_units)) {
        this->select_index = 0;
    }
    CUnit* unit = this->selected_units[this->select_index];
    unit->SetSelected(1);
    this->gameplay->UpdateSelectionState();
    this->to_sell->BindGridSource(&this->selected_units[this->select_index]->tokenEntries);
    this->to_sell->visible_startref = &this->selected_units[this->select_index]->shopInventoryVisibleStart;
    this->to_sell->RefreshGrid();
    this->to_sell->ClampVisibleStart();
    this->selected_units[this->select_index]->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->dirty |= 9;
}


// 4bba06 (client: 4c03d3)
void VisShop::SelectPrevPartyUnit() {
    this->gameplay->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    if (this->select_index != 0) {
        this->select_index--;
    } else {
        this->select_index = (IntSize(this->selected_units) - 1);
    }
    CUnit* unit = this->selected_units[this->select_index];
    unit->SetSelected(1);
    this->gameplay->UpdateSelectionState();
    this->to_sell->BindGridSource(&this->selected_units[this->select_index]->tokenEntries);
    this->to_sell->visible_startref = &this->selected_units[this->select_index]->shopInventoryVisibleStart;
    this->to_sell->RefreshGrid();
    this->to_sell->ClampVisibleStart();
    this->selected_units[this->select_index]->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->dirty |= 9;
}


// 4bc97b (client: 4c1348)
void VisShop::CancelItemDrag() {
    MainWindow* main_wnd = GetMainWindow();
    ApplyCursor(g_Cursors[0]);
    switch (main_wnd->drag_src_tab) {
    case 1:
#ifdef A2CLIENT
        if (this->select_info_panel != nullptr) {
            ((VisCharInfo*)this->select_info_panel)->EquipDraggedItem(main_wnd->drag_src_slot);
        }
#else
        ((VisCharInfo*)this->select_info_panel)->EquipDraggedItem(main_wnd->drag_src_slot);
#endif
        this->dirty |= 8;
        break;
    case 2:
        this->to_sell->PlaceDraggedItem(main_wnd->drag_src_slot);
        this->to_sell->RefreshGrid();
        this->dirty |= 1;
        break;
    case 4:
        this->to_buy->PlaceDraggedItem(main_wnd->drag_src_slot);
        this->to_buy->RefreshGrid();
        if (this->spell_panel == nullptr) {
            this->dirty |= 4;
        }
        break;
    case 5:
    case 6:
    case 7:
    case 8:
        this->assortiment->PlaceDraggedItem(main_wnd->drag_src_slot);
        this->assortiment->RefreshGrid();
        this->dirty |= 2;
        break;
    }
    main_wnd->ResetItemCursor();
}

// 4bbbd6 (client: 4c05a3)
void VisShop::SetAssortmentCategory(int32_t category, std::vector<TokenEntry*>* arr) {
    GetMainWindow();
    for (int32_t i = 0; i < IntSize(*arr); i++) {
        (*arr)[i]->slot_code = category + 5;
        (*arr)[i]->gap_0x14 = category;
    }
    std::vector<TokenEntry*>& cat_arr = this->assortiment->category_grids[category];
    for (int32_t i = 0; i < IntSize(cat_arr); i++) {
        if (cat_arr[i] != nullptr) {
            delete cat_arr[i];
        }
        cat_arr[i] = nullptr;
    }
    cat_arr.clear();
    for (int32_t i = 0; i < IntSize(*arr); i++) {
        (*arr)[i]->list_index = i;
    }
    SortTokenEntries(arr);
    cat_arr = *arr;
    arr->clear();
}


// 4bb4fb (client: 4bfec8)
void VisShop::FreeShopGfx() {
    if (this->spr_myitem != nullptr) {
        delete this->spr_myitem;
    }
    this->spr_myitem = nullptr;
    if (this->spr_shopitem != nullptr) {
        delete this->spr_shopitem;
    }
    this->spr_shopitem = nullptr;
    if (this->bmp_backinvg != nullptr) {
        delete this->bmp_backinvg;
    }
    this->bmp_backinvg = nullptr;
    if (this->bmp_backinvb != nullptr) {
        delete this->bmp_backinvb;
    }
    this->bmp_backinvb = nullptr;
    if (this->bmp_backinvs != nullptr) {
        delete this->bmp_backinvs;
    }
    this->bmp_backinvs = nullptr;
    for (int32_t i = 0; i < IntSize(this->bmp_cost_small); i++) {
        if (this->bmp_cost_small[i] != nullptr) {
            delete this->bmp_cost_small[i];
        }
        this->bmp_cost_small[i] = nullptr;
        if (this->bmp_cost_medium[i] != nullptr) {
            delete this->bmp_cost_medium[i];
        }
        this->bmp_cost_medium[i] = nullptr;
    }
    this->bmp_cost_small.clear();
    this->bmp_cost_medium.clear();
}


// 4bb102 (client: 4bfacf)
void VisShop::LoadShopGfx() {
    char fname[0x400];

    this->FreeShopGfx();
    this->spr_myitem = new CSprite256("graphics\\interface\\myitem.256");
    this->spr_myitem->ResetPalette(1, 1, 0);
    g_mousept.Update();
    this->spr_shopitem = new CSprite256("graphics\\interface\\shopitem.256");
    this->spr_shopitem->ResetPalette(1, 1, 0);
    g_mousept.Update();
    for (int32_t i = 0; i < 7; i++) {
        sprintf(fname, "graphics\\interface\\costs%d.bmp", i + 1);
        this->bmp_cost_small.push_back(new CBmp64(fname));
        g_mousept.Update();
        sprintf(fname, "graphics\\interface\\costm%d.bmp", i + 1);
        this->bmp_cost_medium.push_back(new CBmp64(fname));
        g_mousept.Update();
    }
    this->bmp_backinvg = new CBmp64("graphics\\interface\\backinvg.bmp");
    g_mousept.Update();
    this->bmp_backinvb = new CBmp64("graphics\\interface\\backinvb.bmp");
    g_mousept.Update();
    this->bmp_backinvs = new CBmp64("graphics\\interface\\backinvs.bmp");
    g_mousept.Update();
}


// 4bad1d (client: 4bf6ea)
void VisShop::DrawInfoPanelEdge() {
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    if (this->dialog_active && this->select_info_panel) {
        if (GetTerrainGL3().initialized()) {
            // rawgl3: вызывается внутри GPU-прохода VisInvExtBase::Draw (GUI-слой) —
            // левая кромка инфопанели через DrawBmpSubRectMasked (ключ 0).
            SpriteGL3& spr = GetSpriteGL3();
            if (((VisCharInfo*)this->select_info_panel)->info_mode == 0) {
                spr.DrawBmpSubRectMasked(g_bmp_textbackl, screen_rect.left + 0x1D0, screen_rect.top + 0xEE, 0, 0, 0x10, 0xF2);
            } else {
                spr.DrawBmpSubRectMasked(g_bmp_humanbackl, screen_rect.left + 0x1D0, screen_rect.top + 0xEE, 0, 0, 0x10, 0xF2);
            }
        } else if (((VisCharInfo*)this->select_info_panel)->info_mode == 0) {
            g_bmp_textbackl->DrawSubRectMasked(screen_rect.left + 0x1D0, screen_rect.top + 0xEE, 0, 0, 0x10, 0xF2);
        } else {
            g_bmp_humanbackl->DrawSubRectMasked(screen_rect.left + 0x1D0, screen_rect.top + 0xEE, 0, 0, 0x10, 0xF2);
        }
    }
}


// 4bd495 (client: 4c1e5a)
VisShopCompass::VisShopCompass(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    Point topleft = this->rect.TopLeft();
    this->inner_rects[3] = Rect(topleft.x + 0x25, topleft.y + 0x14, topleft.x + 0x95, topleft.y + 0x6C);
    this->inner_rects[2] = Rect(topleft.x + 0x95, topleft.y + 0x14, topleft.x + 0x119, topleft.y + 0x6C);
    this->inner_rects[1] = Rect(topleft.x + 0x21, topleft.y + 0x6C, topleft.x + 0x71, topleft.y + 0xDC);
    this->inner_rects[0] = Rect(topleft.x + 0xBD, topleft.y + 0x6C, topleft.x + 0x10D, topleft.y + 0xDC);
    this->outer_rects[0] = Rect(topleft.x + 0xBE, topleft.y + 0x6E, topleft.x + 0x127, topleft.y + 0x127);
    this->outer_rects[1] = Rect(topleft.x + 5, topleft.y + 0x6E, topleft.x + 0x6E, topleft.y + 0x127);
    this->outer_rects[2] = Rect(topleft.x + 0x96, topleft.y + 5, topleft.x + 0x122, topleft.y + 0x69);
    this->outer_rects[3] = Rect(topleft.x + 8, topleft.y + 5, topleft.x + 0x96, topleft.y + 0x69);
    this->center_rect = Rect(topleft.x + 0x6E, topleft.y + 0x6E, topleft.x + 0xBE, topleft.y + 0x127);
    this->confirm_rect = Rect(0xDC, 0x14, 0x1C7, 0x73);
    this->confirm_yes_rect = Rect((int32_t)(this->confirm_rect.Width() * 0.25) - 9, 0x22, (int32_t)(this->confirm_rect.Width() * 0.25) + 9, 0x2E);
    this->confirm_no_rect = Rect((int32_t)(this->confirm_rect.Width() * 0.75) - 9, 0x22, (int32_t)(this->confirm_rect.Width() * 0.75) + 9, 0x2E);
    this->shop = shop;
    this->frame_sprite = 0;
    this->bkg_bmp = nullptr;
    this->idle_bmp = nullptr;
    this->state = 0;
    for (int i = 0; i < 4; ++i) {
        this->dir_frm[i] = 0;
    }
    this->center_frm = 0;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 11; j++) {
            this->direction_frames[i][j] = nullptr;
        }
    }
    for (int32_t i = 0; i < 12; i++) {
        this->fwd_frames[i] = nullptr;
    }
    for (int32_t i = 0; i < 12; i++) {
        this->ret_frames[i] = nullptr;
    }
    this->trigger_bmp = nullptr;
}


// 4beb77 (client: 4c353c)
void VisShopCompass::Draw() {
    static uint32_t last_frame_tick = GetTicksMs() - 100;
    static uint32_t idle_tick = GetTicksMs();
    Point topleft = this->shop->rect.TopLeft();
    if (this->shop->dialog_active == 0) {
        return;
    }
    if (GetTicksMs() - last_frame_tick >= 100) {
        this->shop->UpdateShopSfx();
        last_frame_tick = GetTicksMs();
        for (int32_t i = 0; i < 4; i++) {
            if ((this->state & (1 << i)) != 0 && this->direction_frames[i][this->dir_frm[i]] != nullptr) {
                this->AdvanceDirectionFrames(i);
            }
        }
        if (GetTicksMs() - idle_tick >= (uint32_t)(rand() % 5 * 1000 + 5000) &&
            (this->state & 0x10) == 0 && (this->state & 0x20) == 0 && (this->state & 0x40) == 0) {
            this->state |= 0x10;
        }
        if (this->state & 0x10) {
            this->AdvanceCenterFrame();
            if (this->center_frm == 0x1C) {
                this->state &= ~0x10;
                idle_tick = GetTicksMs();
                this->center_frm = 0;
            }
        } else if (this->state & 0x20) {
            this->center_frm++;
            if (this->center_frm == 0xC) {
                this->state &= ~0x20;
                idle_tick = GetTicksMs();
                this->center_frm = 0;
                this->FreeYesFrames();
            }
        } else if (this->state & 0x40) {
            this->center_frm++;
            if (this->center_frm == 0xC) {
                this->state &= ~0x40;
                idle_tick = GetTicksMs();
                this->center_frm = 0;
                this->FreeNoFrames();
            }
        }
    }
    if (GetTerrainGL3().initialized()) {
        // rawgl3: компас → GUI-слой. frame_sprite (CSprite256) → DrawSprite;
        // bkg/direction/fwd/ret/trigger/idle (CBmp64, непрозрачный) → DrawBmpSubRect;
        // диалог подтверждения: ShadowRect → полупрозрачный чёрный оверлей,
        // текст g_font2 → GPU-ветка шрифта.
        SpriteGL3& spr = GetSpriteGL3();
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
        const int32_t prev_gpu_text = g_GpuText;
        g_GpuText = 1;

        if (this->frame_sprite != nullptr) {
            spr.DrawSprite(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, this->frame_sprite, nullptr, 0, false);
        }
        if (this->bkg_bmp != nullptr) {
            spr.DrawBmpSubRect(this->bkg_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, this->bkg_bmp->GetWidth(0), this->bkg_bmp->GetHeight(0));
        }
        for (int32_t i = 0; i < 4; i++) {
            if ((this->state & (1 << i)) != 0 && this->direction_frames[i][this->dir_frm[i]] != nullptr) {
                CBmp64* df = this->direction_frames[i][this->dir_frm[i]];
                spr.DrawBmpSubRect(df, topleft.x + this->inner_rects[i].left, topleft.y + this->inner_rects[i].top, 0, 0, df->GetWidth(0), df->GetHeight(0));
            }
        }
        if (this->state & 0x10) {
            spr.DrawBmpSubRect(this->trigger_bmp, topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, this->trigger_bmp->GetWidth(0), this->trigger_bmp->GetHeight(0));
        } else if (this->state & 0x20) {
            spr.DrawBmpSubRect(this->fwd_frames[this->center_frm], topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, this->fwd_frames[this->center_frm]->GetWidth(0), this->fwd_frames[this->center_frm]->GetHeight(0));
        } else if (this->state & 0x40) {
            spr.DrawBmpSubRect(this->ret_frames[this->center_frm], topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, this->ret_frames[this->center_frm]->GetWidth(0), this->ret_frames[this->center_frm]->GetHeight(0));
        } else if (this->idle_bmp != nullptr) {
            spr.DrawBmpSubRect(this->idle_bmp, topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, this->idle_bmp->GetWidth(0), this->idle_bmp->GetHeight(0));
        }
        if (this->state & 0x80) {
            Point pt(g_mousept.GetX(), g_mousept.GetY());
            Rect dlg_rect(pt.x + this->confirm_rect.left, pt.y + this->confirm_rect.top, pt.x + this->confirm_rect.right, pt.y + this->confirm_rect.bottom);
            // CPU ShadowRect(dlg_rect, char_selected=8): затемнение фона диалога.
            spr.DrawRect(dlg_rect.left, dlg_rect.top, dlg_rect.Width(), dlg_rect.Height(), GetColorRGB(0, 0, 0), 0.5f);
            g_font2->DrawTxt(pt.x + this->confirm_rect.left + this->confirm_rect.Width() / 2, pt.y + this->confirm_rect.top + 5, TxtFile::AllLines[0x4F], CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
            g_font2->DrawTxt(pt.x + this->confirm_rect.left + this->confirm_rect.Width() / 2, pt.y + this->confirm_rect.top + 0xF, TxtFile::AllLines[0x50], CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
            Rect yes_rect = this->confirm_yes_rect + this->confirm_rect.TopLeft() + pt;
            uint16_t* color = yes_rect.PtInRect(pt) ? clrsh_DullGold : clrsh_ShockingBlack;
            g_font2->DrawTxt(yes_rect.left + yes_rect.Width() / 2, yes_rect.top + 1, "Yes", CGameFont::ALIGN_HCENTER, color);
            Rect no_rect = this->confirm_no_rect + this->confirm_rect.TopLeft() + pt;
            color = no_rect.PtInRect(pt) ? clrsh_DullGold : clrsh_ShockingBlack;
            g_font2->DrawTxt(no_rect.left + no_rect.Width() / 2, no_rect.top + 1, "No", CGameFont::ALIGN_HCENTER, color);
        }

        g_GpuText = prev_gpu_text;
        spr.EndFrame();
        spr.SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        CVisualObject::Draw();
        return;
    }
    LockBackSurface();
    if (this->frame_sprite != nullptr) {
        this->frame_sprite->Draw(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, 0);
    }
    if (this->bkg_bmp != nullptr) {
        this->bkg_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    for (int32_t i = 0; i < 4; i++) {
        if ((this->state & (1 << i)) != 0 && this->direction_frames[i][this->dir_frm[i]] != nullptr) {
            this->direction_frames[i][this->dir_frm[i]]->Draw(topleft.x + this->inner_rects[i].left, topleft.y + this->inner_rects[i].top, 0, 0, 0);
        }
    }
    if (this->state & 0x10) {
        this->trigger_bmp->Draw(topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, 0);
    } else if (this->state & 0x20) {
        this->fwd_frames[this->center_frm]->Draw(topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, 0);
    } else if (this->state & 0x40) {
        this->ret_frames[this->center_frm]->Draw(topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, 0);
    } else if (this->idle_bmp != nullptr) {
        this->idle_bmp->Draw(topleft.x + this->rect.left + 0x71, topleft.y + this->rect.top + 0x70, 0, 0, 0);
    }
    if (this->state & 0x80) {
        Point pt(g_mousept.GetX(), g_mousept.GetY());
        Rect dlg_rect(pt.x + this->confirm_rect.left, pt.y + this->confirm_rect.top, pt.x + this->confirm_rect.right, pt.y + this->confirm_rect.bottom);
        ShadowRect(dlg_rect, shadow_level::char_selected);
        g_font2->DrawTxt(pt.x + this->confirm_rect.left + this->confirm_rect.Width() / 2, pt.y + this->confirm_rect.top + 5, TxtFile::AllLines[0x4F], CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
        g_font2->DrawTxt(pt.x + this->confirm_rect.left + this->confirm_rect.Width() / 2, pt.y + this->confirm_rect.top + 0xF, TxtFile::AllLines[0x50], CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
        Rect yes_rect = this->confirm_yes_rect + this->confirm_rect.TopLeft() + pt;
        uint16_t* color = yes_rect.PtInRect(pt) ? clrsh_DullGold : clrsh_ShockingBlack;
        g_font2->DrawTxt(yes_rect.left + yes_rect.Width() / 2, yes_rect.top + 1, "Yes", CGameFont::ALIGN_HCENTER, color);
        Rect no_rect = this->confirm_no_rect + this->confirm_rect.TopLeft() + pt;
        color = no_rect.PtInRect(pt) ? clrsh_DullGold : clrsh_ShockingBlack;
        g_font2->DrawTxt(no_rect.left + no_rect.Width() / 2, no_rect.top + 1, "No", CGameFont::ALIGN_HCENTER, color);
    }
    UnlockBackSurface();
    CVisualObject::Draw();
}


// 4bf748 (client: 4c410b)
int32_t VisShopCompass::OnLButtonDown(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    Point topleft = this->shop->rect.TopLeft();
    if (this->state & 0x80) {
        Rect yes_rect = this->confirm_yes_rect + this->confirm_rect.TopLeft() + topleft;
        Rect no_rect = this->confirm_no_rect + this->confirm_rect.TopLeft() + topleft;
        if (yes_rect.PtInRect(pos) || no_rect.PtInRect(pos)) {
            this->state &= ~0x80;
            this->shop->CancelItemDrag();
            main_wnd->ResetItemCursor();
        }
    } else {
        for (int32_t i = 0; i < 4; i++) {
            Rect hit_rect = this->outer_rects[i] + topleft;
            if (hit_rect.PtInRect(pos) && this->SelectCategory(i) != 0) {
                this->state |= 0x20;
                this->LoadYesFrames();
                this->shop->assortiment->SelectCategoryGrid((uint16_t)this->shop->select_category);
                this->shop->assortiment->Redraw();
                break;
            }
        }
    }
    return 0;
}


// 4bea64 (client: 4c3429)
const char* VisShopCompass::GetHint() {
    if (this->shop->dialog_active == 0) {
        return nullptr;
    }
    Point topleft = this->shop->rect.TopLeft();
    Point pt(g_mousept.GetX() - topleft.x, g_mousept.GetY() - topleft.y);
    if (this->state & 0x80) {
        return nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        if (this->outer_rects[i].PtInRect(pt)) {
            return TxtFile::AllLines[i + 0x3E];
        }
    }
    if (this->center_rect.PtInRect(pt)) {
        return TxtFile::AllLines[0x3D];
    }
    return nullptr;
}


// 4be238 (client: 4c2bfd)
void VisShopCompass::LoadBaseGfx() {
    this->FreeBaseGfx();
    this->frame_sprite = new CSprite256("graphics\\interface\\ShopFrame.256");
    this->frame_sprite->ResetPalette(1, 1, 0);
    g_mousept.Update();
    this->bkg_bmp = new CBmp64("graphics\\interface\\shopanim\\ShopMain.bmp");
    this->idle_bmp = new CBmp64("movies\\shopanim\\Pose2-3\\1.bmp");
    g_mousept.Update();
}


// 4be5de (client: 4c2fa3)
void VisShopCompass::LoadYesFrames() {
    char fname[52];

    this->FreeYesFrames();
    this->fwd_frames[0] = new CBmp64("movies\\shopanim\\Pose2-3\\1.bmp");
    for (int32_t i = 1; i < 12; i++) {
        sprintf(fname, "movies\\shopanim\\Yes\\%d.bmp", i + 1);
        this->fwd_frames[i] = new CBmp64(fname);
    }
}


// 4be6df (client: 4c30a4)
void VisShopCompass::LoadNoFrames() {
    char fname[52];

    this->FreeNoFrames();
    this->ret_frames[0] = new CBmp64("movies\\shopanim\\Pose2-3\\1.bmp");
    for (int32_t i = 1; i < 12; i++) {
        sprintf(fname, "movies\\shopanim\\No\\%d.bmp", i + 1);
        this->ret_frames[i] = new CBmp64(fname);
    }
}


// 4bf4e8 (client: 4c3eab)
int32_t VisShopCompass::SelectCategory(int32_t arg) {
    if ((uint16_t)this->shop->select_category == (uint16_t)arg) {
        return 0;
    }
    StopSfx(&this->shop->snd_depart);
    CSound::Play((CSound&)this->shop->snd_depart);
    if (this->shop->select_category == 100) {
        this->state = 0;
        this->dir_frm[3] = 0;
        this->dir_frm[2] = 0;
        this->dir_frm[1] = 0;
        this->dir_frm[0] = 0;
        this->FreeAllAnimFrames();
    } else {
        this->dir_frm[(uint16_t)this->shop->select_category] = 9;
    }
    this->state |= 1 << (arg & 0x1F);
    this->LoadDirectionFrames((uint16_t)arg);
    this->dir_frm[(uint16_t)arg] = 0;
    this->shop->select_category = arg;
    *this->shop->assortiment->visible_startref = 0;
    return 1;
}


// 4be45d (client: 4c2e22)
void VisShopCompass::LoadDirectionFrames(int32_t arg) {
    char fname[52];

    this->FreeDirectionFrames(arg);
    for (int32_t i = 0; i < 11; i++) {
        sprintf(fname, "graphics\\interface\\shopanim\\%.2d\\%d.bmp", 4 - arg, i + 1);
        this->direction_frames[arg][i] = new CBmp64(fname);
    }
    this->dir_frm[arg] = 0;
}


// 4be372 (client: 4c2d37)
void VisShopCompass::FreeBaseGfx() {
    if (this->frame_sprite != nullptr) {
        delete this->frame_sprite;
    }
    if (this->bkg_bmp != nullptr) {
        delete this->bkg_bmp;
    }
    if (this->idle_bmp != nullptr) {
        delete this->idle_bmp;
    }
    this->frame_sprite = nullptr;
    this->bkg_bmp = nullptr;
    this->idle_bmp = nullptr;
}


// 4be7e0 (client: 4c31a5)
void VisShopCompass::AdvanceCenterFrame() {
    char fname[52];

    this->FreeCenterFrame();
    this->center_frm = (this->center_frm + 1) % 30;
    sprintf(fname, "movies\\shopanim\\Pose2-3\\%d.bmp", this->center_frm + 1);
    this->trigger_bmp = new CBmp64(fname);
}


// 4be541 (client: 4c2f06)
void VisShopCompass::FreeDirectionFrames(int32_t arg) {
    for (int32_t i = 0; i < 11; i++) {
        if (this->direction_frames[arg][i] != nullptr) {
            delete this->direction_frames[arg][i];
        }
        this->direction_frames[arg][i] = nullptr;
    }
}


// 4be8b0 (client: 4c3275)
void VisShopCompass::FreeYesFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->fwd_frames[i] != nullptr) {
            delete this->fwd_frames[i];
        }
        this->fwd_frames[i] = nullptr;
    }
}


// 4be92d (client: 4c32f2)
void VisShopCompass::FreeNoFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->ret_frames[i] != nullptr) {
            delete this->ret_frames[i];
        }
        this->ret_frames[i] = nullptr;
    }
}


// 4bea01 (client: 4c33c6)
void VisShopCompass::FreeAllAnimFrames() {
    for (int32_t i = 0; i < 4; i++) {
        this->FreeDirectionFrames(i);
    }
    this->FreeYesFrames();
    this->FreeNoFrames();
    this->FreeCenterFrame();
}


// 4bf6ce (client: 4c4091)
int32_t VisShopCompass::OnMouseMove(uint32_t wparam, Point pos) {
    if (this->shop->hovered_region != this->GetHoverRegion()) {
        this->shop->hovered_region = this->GetHoverRegion();
        this->shop->buttons->ResetSelected();
        this->shop->dirty |= 0x2F;
    }
    return 0;
}


// 4be9aa (client: 4c336f)
void VisShopCompass::FreeCenterFrame() {
    if (this->trigger_bmp != nullptr) {
        delete this->trigger_bmp;
    }
    this->trigger_bmp = nullptr;
}


// 4be1df (client: 4c2ba4)
VisShopCompass::~VisShopCompass() {
    this->FreeBaseGfx();
    this->FreeAllAnimFrames();
}


// 4bfa01 (client: 4c43bc)
int32_t VisShopCompass::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        this->shop->placement_lock = 0;
        ApplyCursor(g_Cursors[0]);
        this->shop->CancelItemDrag();
        main_wnd->ResetItemCursor();
    }
    return 1;
}


// 4c6bc0 (client: 4cb560)
int32_t VisShopCompass::GetHoverRegion() {
    return 0x64;
}

// 4bf63f (client: 4c4002)
void VisShopCompass::AdvanceDirectionFrames(int32_t dir) {
    ++this->dir_frm[dir];

    if (this->dir_frm[dir] == 9) {
        this->dir_frm[dir] = 3;
    } else if (this->dir_frm[dir] == 10) {
        this->state &= ~(1 << dir);
        this->FreeDirectionFrames(dir);
    }
}


// 4c247b (client: 4c6e34)
VisShopCompassDruid::VisShopCompassDruid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop)
    : VisShopCompass(_id, l, t, r, b, shop) {
    Point topleft = this->rect.TopLeft();
    this->outer_rects[0] = Rect(Point(topleft.x, topleft.y + 0x68), Size(0x58, 0x70));
    this->outer_rects[1] = Rect(Point(topleft.x, topleft.y + 0x2C), Size(0x60, 0x3C));
    this->outer_rects[2] = Rect(Point(topleft.x + 0x74, topleft.y + 0x1C), Size(0x48, 0x70));
    this->outer_rects[3] = Rect(Point(topleft.x + 0x58, topleft.y + 0xA4), Size(0x60, 0x68));
    for (int32_t i = 0; i < 4; i++) {
        this->outer_rects[i].OffsetRect(5, 5);
    }
    this->center_rect = Rect(Point(topleft.x + 0xC0, topleft.y + 0x54), Size(0x48, 0xA4));
    this->center_rect.OffsetRect(5, 5);
    this->armor_bmp = nullptr;
    this->magic_bmp = nullptr;
    this->potions_bmp = nullptr;
    this->sel_goods_bmp = nullptr;
    this->category_bmp = nullptr;
}


// 4c30b4 (client: 4c7a6d)
void VisShopCompassDruid::Draw() {
    static uint32_t last_frame_tick = GetTicksMs() - 100;
    static uint32_t idle_tick = GetTicksMs();
    Point topleft = this->shop->rect.TopLeft();
    if (this->shop->dialog_active == 0) {
        return;
    }
    if (GetTicksMs() - last_frame_tick >= 100) {
        this->shop->UpdateShopSfx();
        last_frame_tick = GetTicksMs();
        if (GetTicksMs() - idle_tick >= (uint32_t)(rand() % 5 * 1000 + 5000) &&
            (this->state & 0x10) == 0 && (this->state & 0x20) == 0) {
            this->state |= 0x10 << (GetRandS16(2) & 0x1F);
        }
        if (this->state & 0x30) {
            this->AdvanceCenterFrame();
            if (this->center_frm == 0) {
                idle_tick = GetTicksMs();
            }
        }
    }
    if (GetTerrainGL3().initialized()) {
        // rawgl3: компас druid → GUI-слой (те же bmp, что и CPU-путь ниже).
        SpriteGL3& spr = GetSpriteGL3();
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);

        if (this->frame_sprite != nullptr) {
            spr.DrawSprite(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, this->frame_sprite, nullptr, 0, false);
        }
        if (this->bkg_bmp != nullptr) {
            spr.DrawBmpSubRect(this->bkg_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, this->bkg_bmp->GetWidth(0), this->bkg_bmp->GetHeight(0));
        }
        if (this->category_bmp != nullptr && this->IsDruidShopAvailable() != 0) {
            if (this->shop->select_category == 3) {
                spr.DrawBmpSubRect(this->sel_goods_bmp, topleft.x + this->rect.left + 0x5D, topleft.y + this->rect.top + 0xAC, 0, 0, this->sel_goods_bmp->GetWidth(0), this->sel_goods_bmp->GetHeight(0));
            } else {
                spr.DrawBmpSubRect(this->category_bmp, topleft.x + this->rect.left + 0x5D, topleft.y + this->rect.top + 0xAC, 0, 0, this->category_bmp->GetWidth(0), this->category_bmp->GetHeight(0));
            }
        }
        if (this->shop->select_category == 0) {
            spr.DrawBmpSubRect(this->armor_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 0x70, 0, 0, this->armor_bmp->GetWidth(0), this->armor_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 1) {
            spr.DrawBmpSubRect(this->magic_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 0x34, 0, 0, this->magic_bmp->GetWidth(0), this->magic_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 2) {
            spr.DrawBmpSubRect(this->potions_bmp, topleft.x + this->rect.left + 0x79, topleft.y + this->rect.top + 0x24, 0, 0, this->potions_bmp->GetWidth(0), this->potions_bmp->GetHeight(0));
        }
        if ((this->state & 0x30) == 0) {
            if (this->idle_bmp != nullptr) {
                spr.DrawBmpSubRect(this->idle_bmp, topleft.x + this->rect.left + 0xC5, topleft.y + this->rect.top + 0x5C, 0, 0, this->idle_bmp->GetWidth(0), this->idle_bmp->GetHeight(0));
            }
        } else if (this->trigger_bmp != nullptr) {
            spr.DrawBmpSubRect(this->trigger_bmp, topleft.x + this->rect.left + 0xC5, topleft.y + this->rect.top + 0x5C, 0, 0, this->trigger_bmp->GetWidth(0), this->trigger_bmp->GetHeight(0));
        }

        spr.EndFrame();
        spr.SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        CVisualObject::Draw();
        return;
    }
    LockBackSurface();
    if (this->frame_sprite != nullptr) {
        this->frame_sprite->Draw(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, 0);
    }
    if (this->bkg_bmp != nullptr) {
        this->bkg_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    if (this->category_bmp != nullptr && this->IsDruidShopAvailable() != 0) {
        if (this->shop->select_category == 3) {
            this->sel_goods_bmp->Draw(topleft.x + this->rect.left + 0x5D, topleft.y + this->rect.top + 0xAC, 0, 0, 0);
        } else {
            this->category_bmp->Draw(topleft.x + this->rect.left + 0x5D, topleft.y + this->rect.top + 0xAC, 0, 0, 0);
        }
    }
    if (this->shop->select_category == 0) {
        this->armor_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 0x70, 0, 0, 0);
    }
    if (this->shop->select_category == 1) {
        this->magic_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 0x34, 0, 0, 0);
    }
    if (this->shop->select_category == 2) {
        this->potions_bmp->Draw(topleft.x + this->rect.left + 0x79, topleft.y + this->rect.top + 0x24, 0, 0, 0);
    }
    if ((this->state & 0x30) == 0) {
        if (this->idle_bmp != nullptr) {
            this->idle_bmp->Draw(topleft.x + this->rect.left + 0xC5, topleft.y + this->rect.top + 0x5C, 0, 0, 0);
        }
    } else if (this->trigger_bmp != nullptr) {
        this->trigger_bmp->Draw(topleft.x + this->rect.left + 0xC5, topleft.y + this->rect.top + 0x5C, 0, 0, 0);
    }
    UnlockBackSurface();
    CVisualObject::Draw();
}


// 4c2882 (client: 4c723b)
void VisShopCompassDruid::LoadBaseGfx() {
    this->FreeBaseGfx();
    this->frame_sprite = new CSprite256("graphics\\interface\\shop_druid\\ShopFrame.256");
    this->frame_sprite->ResetPalette(1, 1, 0);
    g_mousept.Update();
    this->bkg_bmp = new CBmp64("graphics\\interface\\shop_druid\\ShopMain.bmp");
    this->idle_bmp = new CBmp64("movies\\shop_druid\\a10001.bmp");
    this->armor_bmp = new CBmp64("graphics\\interface\\shop_druid\\hili_armor.bmp");
    this->magic_bmp = new CBmp64("graphics\\interface\\shop_druid\\hili_magic.bmp");
    this->potions_bmp = new CBmp64("graphics\\interface\\shop_druid\\hili_potion.bmp");
    this->sel_goods_bmp = new CBmp64("graphics\\interface\\shop_druid\\hili_elven.bmp");
    this->category_bmp = new CBmp64("graphics\\interface\\shop_druid\\elven.bmp");
    g_mousept.Update();
}


// 4c2b29 (client: 4c74e2)
void VisShopCompassDruid::FreeBaseGfx() {
    if (this->frame_sprite != nullptr) {
        delete this->frame_sprite;
    }
    if (this->bkg_bmp != nullptr) {
        delete this->bkg_bmp;
    }
    if (this->idle_bmp != nullptr) {
        delete this->idle_bmp;
    }
    if (this->category_bmp != nullptr) {
        delete this->category_bmp;
    }
    this->frame_sprite = nullptr;
    this->bkg_bmp = nullptr;
    this->idle_bmp = nullptr;
    this->category_bmp = nullptr;
    if (this->armor_bmp != nullptr) {
        delete this->armor_bmp;
    }
    this->armor_bmp = nullptr;
    if (this->magic_bmp != nullptr) {
        delete this->magic_bmp;
    }
    this->magic_bmp = nullptr;
    if (this->potions_bmp != nullptr) {
        delete this->potions_bmp;
    }
    this->potions_bmp = nullptr;
    if (this->sel_goods_bmp != nullptr) {
        delete this->sel_goods_bmp;
    }
    this->sel_goods_bmp = nullptr;
}


// 4c2dbc (client: 4c7775)
void VisShopCompassDruid::AdvanceCenterFrame() {
    char fname[52];

    this->FreeCenterFrame();
    this->center_frm = (this->center_frm + 1) % 30;
    if (this->center_frm == 0) {
        this->state &= 0xf;
    }
    if ((this->state & 0x10) == 0) {
        if ((this->state & 0x20) == 0) {
            sprintf(fname, "movies\\shop_druid\\a10001.bmp");
        } else {
            sprintf(fname, "movies\\shop_druid\\a2%04d.bmp", this->center_frm + 1);
        }
    } else {
        sprintf(fname, "movies\\shop_druid\\a1%04d.bmp", this->center_frm + 1);
    }
    this->trigger_bmp = new CBmp64(fname);
}


// 4c3690 (client: 4c8047)
const char* VisShopCompassDruid::GetHint() {
    if (this->shop->dialog_active == 0) {
        return nullptr;
    }
    Point topleft = this->shop->rect.TopLeft();
    Point pt(g_mousept.GetX() - topleft.x, g_mousept.GetY() - topleft.y);
    if (this->state & 0x80) {
        return nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        if (this->outer_rects[i].PtInRect(pt)) {
            return TxtFile::AllLines[i + 0x112];
        }
    }
    if (this->center_rect.PtInRect(pt)) {
        return TxtFile::AllLines[0x3D];
    }
    return nullptr;
}


// 4c4693 (client: 4c904a)
VisShopCompassKaarg::VisShopCompassKaarg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop)
    : VisShopCompass(_id, l, t, r, b, shop) {
    Point topleft = this->rect.TopLeft();
    this->outer_rects[0] = Rect(Point(topleft.x, topleft.y), Size(0x3C, 0xCA));
    this->outer_rects[1] = Rect(Point(topleft.x + 0x3C, topleft.y + 0x3A), Size(0x30, 0x96));
    this->outer_rects[2] = Rect(Point(topleft.x + 0x3C, topleft.y), Size(0x7C, 0x3A));
    this->outer_rects[3] = Rect(Point(topleft.x + 0xBE, topleft.y), Size(0x62, 0x104));
    for (int32_t i = 0; i < 4; i++) {
        this->outer_rects[i].OffsetRect(5, 5);
    }
    this->center_rect = Rect(Point(topleft.x + 0x78, topleft.y + 0x6C), Size(0x48, 0x60));
    this->center_rect.OffsetRect(5, 5);
    this->armor_bmp = nullptr;
    this->magic_bmp = nullptr;
    this->scrolls_bmp = nullptr;
    this->weapons_bmp = nullptr;
    for (int32_t i = 0; i < 18; i++) {
        this->tail_frames[i] = nullptr;
    }
    for (int32_t i = 0; i < 18; i++) {
        this->wpn_tail_frames[i] = nullptr;
    }
}


// 4c4a78 (client: 4c942f)
void VisShopCompassKaarg::LoadBaseGfx() {
    this->FreeBaseGfx();
    this->frame_sprite = new CSprite256("graphics\\interface\\shop_kaarg\\ShopFrame.256");
    this->frame_sprite->ResetPalette(1, 1, 0);
    g_mousept.Update();
    this->bkg_bmp = new CBmp64("graphics\\interface\\shop_kaarg\\ShopMain.bmp");
    this->idle_bmp = new CBmp64("movies\\shop_kaarg\\a10000.bmp");
    this->armor_bmp = new CBmp64("graphics\\interface\\shop_kaarg\\hili_armor.bmp");
    this->magic_bmp = new CBmp64("graphics\\interface\\shop_kaarg\\hili_magic.bmp");
    this->scrolls_bmp = new CBmp64("graphics\\interface\\shop_kaarg\\hili_potion.bmp");
    this->weapons_bmp = new CBmp64("graphics\\interface\\shop_kaarg\\hili_weapon.bmp");
    for (int32_t i = 0; i < 6; i++) {
        this->tail_frames[i] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\dark\\lite") + (char)('1' + i) + ".bmp").c_str());
        this->wpn_tail_frames[i] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\select\\lite") + (char)('1' + i) + ".bmp").c_str());
    }
    for (int32_t i = 0; i < 6; i++) {
        this->tail_frames[i + 6] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\dark\\burn") + (char)('1' + i) + ".bmp").c_str());
        this->wpn_tail_frames[i + 6] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\select\\burn") + (char)('1' + i) + ".bmp").c_str());
    }
    for (int32_t i = 0; i < 6; i++) {
        this->tail_frames[i + 12] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\dark\\cicle") + (char)('1' + i) + ".bmp").c_str());
        this->wpn_tail_frames[i + 12] = new CBmp64((std::string("graphics\\interface\\shop_kaarg\\fire\\select\\cicle") + (char)('1' + i) + ".bmp").c_str());
    }
    g_mousept.Update();
    this->tail_frame = 0;
    this->wpn_tail_frame = 0;
}


// 4c608e (client: 4caa2b)
void VisShopCompassKaarg::Draw() {
    static uint32_t last_frame_tick = GetTicksMs() - 100;
    static uint32_t idle_tick = GetTicksMs();
    Point topleft = this->shop->rect.TopLeft();
    if (this->shop->dialog_active == 0) {
        return;
    }
    if (GetTicksMs() - last_frame_tick >= 100) {
        this->shop->UpdateShopSfx();
        last_frame_tick = GetTicksMs();
        if (GetTicksMs() - idle_tick >= (uint32_t)(rand() % 5 * 1000 + 5000) &&
            (this->state & 0x10) == 0 && (this->state & 0x20) == 0) {
            this->state |= 0x10 << (GetRandS16(2) & 0x1F);
        }
        if (this->state & 0x30) {
            this->AdvanceCenterFrame();
            if (this->center_frm == 0) {
                idle_tick = GetTicksMs();
            }
        }
        if (this->wpn_tail_frame == 0) {
            this->tail_frame++;
            if (this->tail_frame == 6) {
                this->tail_frame = 0;
            }
            if (0x11 < this->tail_frame) {
                this->tail_frame = 0xc;
            }
        } else {
            this->tail_frame += this->wpn_tail_frame;
            if (this->tail_frame < 1) {
                this->wpn_tail_frame = 0;
            }
            if (0x10 < this->tail_frame) {
                this->wpn_tail_frame = 0;
            }
        }
    }
    if (GetTerrainGL3().initialized()) {
        // rawgl3: компас kaarg → GUI-слой (те же bmp, что и CPU-путь ниже).
        SpriteGL3& spr = GetSpriteGL3();
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);

        if (this->frame_sprite != nullptr) {
            spr.DrawSprite(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, this->frame_sprite, nullptr, 0, false);
        }
        if (this->bkg_bmp != nullptr) {
            spr.DrawBmpSubRect(this->bkg_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, this->bkg_bmp->GetWidth(0), this->bkg_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 0) {
            spr.DrawBmpSubRect(this->armor_bmp, topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, this->armor_bmp->GetWidth(0), this->armor_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 1) {
            spr.DrawBmpSubRect(this->magic_bmp, topleft.x + this->rect.left + 0x31, topleft.y + this->rect.top + 0x48, 0, 0, this->magic_bmp->GetWidth(0), this->magic_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 2) {
            spr.DrawBmpSubRect(this->scrolls_bmp, topleft.x + this->rect.left + 0x31, topleft.y + this->rect.top + 8, 0, 0, this->scrolls_bmp->GetWidth(0), this->scrolls_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 3) {
            spr.DrawBmpSubRect(this->weapons_bmp, topleft.x + this->rect.left + 0x99, topleft.y + this->rect.top + 8, 0, 0, this->weapons_bmp->GetWidth(0), this->weapons_bmp->GetHeight(0));
        }
        if ((this->state & 0x30) == 0) {
            if (this->idle_bmp != nullptr) {
                spr.DrawBmpSubRect(this->idle_bmp, topleft.x + this->rect.left + 0x7D, topleft.y + this->rect.top + 0x74, 0, 0, this->idle_bmp->GetWidth(0), this->idle_bmp->GetHeight(0));
            }
        } else if (this->trigger_bmp != nullptr) {
            spr.DrawBmpSubRect(this->trigger_bmp, topleft.x + this->rect.left + 0x7D, topleft.y + this->rect.top + 0x74, 0, 0, this->trigger_bmp->GetWidth(0), this->trigger_bmp->GetHeight(0));
        }
        if (this->shop->select_category == 3) {
            spr.DrawBmpSubRect(this->wpn_tail_frames[this->tail_frame], topleft.x + this->rect.left + 0xC1, topleft.y + this->rect.top + 0xCC, 0, 0, this->wpn_tail_frames[this->tail_frame]->GetWidth(0), this->wpn_tail_frames[this->tail_frame]->GetHeight(0));
        } else {
            spr.DrawBmpSubRect(this->tail_frames[this->tail_frame], topleft.x + this->rect.left + 0xC1, topleft.y + this->rect.top + 0xCC, 0, 0, this->tail_frames[this->tail_frame]->GetWidth(0), this->tail_frames[this->tail_frame]->GetHeight(0));
        }

        spr.EndFrame();
        spr.SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        CVisualObject::Draw();
        return;
    }
    LockBackSurface();
    if (this->frame_sprite != nullptr) {
        this->frame_sprite->Draw(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, 0);
    }
    if (this->bkg_bmp != nullptr) {
        this->bkg_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    if (this->shop->select_category == 0) {
        this->armor_bmp->Draw(topleft.x + this->rect.left + 5, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    if (this->shop->select_category == 1) {
        this->magic_bmp->Draw(topleft.x + this->rect.left + 0x31, topleft.y + this->rect.top + 0x48, 0, 0, 0);
    }
    if (this->shop->select_category == 2) {
        this->scrolls_bmp->Draw(topleft.x + this->rect.left + 0x31, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    if (this->shop->select_category == 3) {
        this->weapons_bmp->Draw(topleft.x + this->rect.left + 0x99, topleft.y + this->rect.top + 8, 0, 0, 0);
    }
    if ((this->state & 0x30) == 0) {
        if (this->idle_bmp != nullptr) {
            this->idle_bmp->Draw(topleft.x + this->rect.left + 0x7D, topleft.y + this->rect.top + 0x74, 0, 0, 0);
        }
    } else if (this->trigger_bmp != nullptr) {
        this->trigger_bmp->Draw(topleft.x + this->rect.left + 0x7D, topleft.y + this->rect.top + 0x74, 0, 0, 0);
    }
    if (this->shop->select_category == 3) {
        this->wpn_tail_frames[this->tail_frame]->Draw(topleft.x + this->rect.left + 0xC1, topleft.y + this->rect.top + 0xCC, 0, 0, 0);
    } else {
        this->tail_frames[this->tail_frame]->Draw(topleft.x + this->rect.left + 0xC1, topleft.y + this->rect.top + 0xCC, 0, 0, 0);
    }
    UnlockBackSurface();
    CVisualObject::Draw();
}


// 4c5a80 (client: 4ca41d)
void VisShopCompassKaarg::FreeBaseGfx() {
    if (this->frame_sprite != nullptr) {
        delete this->frame_sprite;
    }
    if (this->bkg_bmp != nullptr) {
        delete this->bkg_bmp;
    }
    if (this->idle_bmp != nullptr) {
        delete this->idle_bmp;
    }
    this->frame_sprite = nullptr;
    this->bkg_bmp = nullptr;
    this->idle_bmp = nullptr;
    if (this->armor_bmp != nullptr) {
        delete this->armor_bmp;
    }
    this->armor_bmp = nullptr;
    if (this->magic_bmp != nullptr) {
        delete this->magic_bmp;
    }
    this->magic_bmp = nullptr;
    if (this->scrolls_bmp != nullptr) {
        delete this->scrolls_bmp;
    }
    this->scrolls_bmp = nullptr;
    if (this->weapons_bmp != nullptr) {
        delete this->weapons_bmp;
    }
    this->weapons_bmp = nullptr;
    for (int32_t i = 0; i < 18; i++) {
        if (this->tail_frames[i] != nullptr) {
            delete this->tail_frames[i];
        }
        this->tail_frames[i] = nullptr;
        if (this->wpn_tail_frames[i] != nullptr) {
            delete this->wpn_tail_frames[i];
        }
        this->wpn_tail_frames[i] = nullptr;
    }
}


// 4c5d96 (client: 4ca733)
void VisShopCompassKaarg::AdvanceCenterFrame() {
    char fname[52];

    this->FreeCenterFrame();
    this->center_frm = (this->center_frm + 1) % 20;
    if (this->center_frm == 0) {
        this->state &= 0xf;
    }
    if ((this->state & 0x10) == 0) {
        if ((this->state & 0x20) == 0) {
            sprintf(fname, "movies\\shop_kaarg\\a10000.bmp");
        } else {
            sprintf(fname, "movies\\shop_kaarg\\a2%04d.bmp", this->center_frm + 1);
        }
    } else {
        sprintf(fname, "movies\\shop_kaarg\\a1%04d.bmp", this->center_frm + 1);
    }
    this->trigger_bmp = new CBmp64(fname);
}


// 4c6800 (client: 4cb19b)
const char* VisShopCompassKaarg::GetHint() {
    if (this->shop->dialog_active == 0) {
        return nullptr;
    }
    Point topleft = this->shop->rect.TopLeft();
    Point pt(g_mousept.GetX() - topleft.x, g_mousept.GetY() - topleft.y);
    if (this->state & 0x80) {
        return nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        if (this->outer_rects[i].PtInRect(pt)) {
            return TxtFile::AllLines[i + 0x116];
        }
    }
    if (this->center_rect.PtInRect(pt)) {
        return TxtFile::AllLines[0x3D];
    }
    return nullptr;
}


// 4c65ba (client: 4caf57)
int32_t VisShopCompassKaarg::SelectCategory(int32_t arg) {
    if ((uint16_t)this->shop->select_category == (uint16_t)arg) {
        return 0;
    }
    StopSfx(&this->shop->snd_depart);
    CSound::Play((CSound&)this->shop->snd_depart);
    if (this->shop->select_category == 100) {
        this->state = 0;
        this->dir_frm[3] = 0;
        this->dir_frm[2] = 0;
        this->dir_frm[1] = 0;
        this->dir_frm[0] = 0;
    } else {
        this->dir_frm[(uint16_t)this->shop->select_category] = 9;
    }
    this->dir_frm[(uint16_t)arg] = 0;
    if (this->shop->select_category != 100) {
        if ((uint16_t)arg == 3) {
            if (this->tail_frame < 0xc) {
                this->wpn_tail_frame = 1;
            }
        } else if (0 < this->tail_frame) {
            this->wpn_tail_frame = -1;
        }
    }
    this->shop->select_category = arg;
    *this->shop->assortiment->visible_startref = 0;
    return 1;
}


// 4c359d (client: 4c7f56)
int32_t VisShopCompassDruid::OnLButtonDown(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    Point topleft = this->shop->rect.TopLeft();
    for (int32_t i = 0; i < 4; i++) {
        Rect hit_rect = this->outer_rects[i] + topleft;
        if (hit_rect.PtInRect(pos) && (i != 3 || this->IsDruidShopAvailable() != 0) && this->SelectCategory(i) != 0) {
            this->shop->assortiment->SelectCategoryGrid((uint16_t)this->shop->select_category);
            this->shop->assortiment->Redraw();
            break;
        }
    }
    return 0;
}


// 4c34e6 (client: 4c7e9f)
int32_t VisShopCompassDruid::SelectCategory(int32_t arg) {
    if ((uint16_t)arg == 3 && this->IsDruidShopAvailable() == 0) {
        return 0;
    }
    int32_t result = 0;
    if ((uint16_t)this->shop->select_category != (uint16_t)arg) {
        StopSfx(&this->shop->snd_depart);
        CSound::Play((CSound&)this->shop->snd_depart);
        this->dir_frm[(uint16_t)arg] = 0;
        this->shop->select_category = arg;
        *this->shop->assortiment->visible_startref = 0;
        result = 1;
    }
    return result;
}


// 4c2ced (client: 4c76a6)
void VisShopCompassDruid::FreeDirectionFrames(int32_t arg) {
    for (int32_t i = 0; i < 11; i++) {
        if (this->direction_frames[arg][i] != nullptr) {
            delete this->direction_frames[arg][i];
        }
        this->direction_frames[arg][i] = nullptr;
    }
}


// 4c2f00 (client: 4c78b9)
void VisShopCompassDruid::FreeYesFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->fwd_frames[i] != nullptr) {
            delete this->fwd_frames[i];
        }
        this->fwd_frames[i] = nullptr;
    }
}


// 4c2f7d (client: 4c7936)
void VisShopCompassDruid::FreeNoFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->ret_frames[i] != nullptr) {
            delete this->ret_frames[i];
        }
        this->ret_frames[i] = nullptr;
    }
}


// 4c2ffa (client: 4c79b3)
void VisShopCompassDruid::FreeCenterFrame() {
    if (this->trigger_bmp != nullptr) {
        delete this->trigger_bmp;
    }
    this->trigger_bmp = nullptr;
}


// 4c3051 (client: 4c7a0a)
void VisShopCompassDruid::FreeAllAnimFrames() {
    for (int32_t i = 0; i < 4; i++) {
        this->FreeDirectionFrames(i);
    }
    this->FreeYesFrames();
    this->FreeNoFrames();
    this->FreeCenterFrame();
}


// 4c2cce (client: 4c7687)
void VisShopCompassDruid::LoadDirectionFrames(int32_t arg) {
    this->FreeDirectionFrames(arg);
}


// 4c2d8a (client: 4c7743)
void VisShopCompassDruid::LoadYesFrames() {
    this->FreeYesFrames();
}


// 4c2da3 (client: 4c775c)
void VisShopCompassDruid::LoadNoFrames() {
    this->FreeNoFrames();
}


// 4c6a30 (client: 4cb3d0)
VisShopCompassDruid::~VisShopCompassDruid() {
}


// 4c2842 (client: 4c71fb)
int32_t VisShopCompassDruid::IsDruidShopAvailable() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        if (ScenarioGetVar(0x302) != 0) {
            return 1;
        }
        return 0;
    }
    return 1;
}


// 4c671f (client: 4cb0bc)
int32_t VisShopCompassKaarg::OnLButtonDown(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    Point topleft = this->shop->rect.TopLeft();
    for (int32_t i = 0; i < 4; i++) {
        Rect hit_rect = this->outer_rects[i] + topleft;
        if (hit_rect.PtInRect(pos) && this->SelectCategory(i) != 0) {
            this->shop->assortiment->SelectCategoryGrid((uint16_t)this->shop->select_category);
            this->shop->assortiment->Redraw();
            break;
        }
    }
    return 0;
}


// 4c5cc7 (client: 4ca664)
void VisShopCompassKaarg::FreeDirectionFrames(int32_t arg) {
    for (int32_t i = 0; i < 11; i++) {
        if (this->direction_frames[arg][i] != nullptr) {
            delete this->direction_frames[arg][i];
        }
        this->direction_frames[arg][i] = nullptr;
    }
}


// 4c5eda (client: 4ca877)
void VisShopCompassKaarg::FreeYesFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->fwd_frames[i] != nullptr) {
            delete this->fwd_frames[i];
        }
        this->fwd_frames[i] = nullptr;
    }
}


// 4c5f57 (client: 4ca8f4)
void VisShopCompassKaarg::FreeNoFrames() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->ret_frames[i] != nullptr) {
            delete this->ret_frames[i];
        }
        this->ret_frames[i] = nullptr;
    }
}


// 4c5fd4 (client: 4ca971)
void VisShopCompassKaarg::FreeCenterFrame() {
    if (this->trigger_bmp != nullptr) {
        delete this->trigger_bmp;
    }
    this->trigger_bmp = nullptr;
}


// 4c602b (client: 4ca9c8)
void VisShopCompassKaarg::FreeAllAnimFrames() {
    for (int32_t i = 0; i < 4; i++) {
        this->FreeDirectionFrames(i);
    }
    this->FreeYesFrames();
    this->FreeNoFrames();
    this->FreeCenterFrame();
}


// 4c5ca8 (client: 4ca645)
void VisShopCompassKaarg::LoadDirectionFrames(int32_t arg) {
    this->FreeDirectionFrames(arg);
}


// 4c5d64 (client: 4ca701)
void VisShopCompassKaarg::LoadYesFrames() {
    this->FreeYesFrames();
}


// 4c5d7d (client: 4ca71a)
void VisShopCompassKaarg::LoadNoFrames() {
    this->FreeNoFrames();
}


// 4c6ad0 (client: 4cb470)
VisShopCompassKaarg::~VisShopCompassKaarg() {
}


// 4bfa5a (client: 4c4415)
VisShopButtons::VisShopButtons(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    this->shop = shop;
    this->outer_rects[0] = Rect(0x1EE, 0x0F, 0x266, 0x43);
    this->outer_rects[1] = Rect(0x1E3, 0x43, 0x26F, 0x71);
    this->outer_rects[2] = Rect(0x1E3, 0x72, 0x26F, 0xA0);
    this->outer_rects[3] = Rect(0x1EE, 0xA0, 0x266, 0xD4);
    this->inner_rects[0] = Rect(0x203, 0x0F, 0x24E, 0x23);
    this->inner_rects[1] = Rect(0x1EE, 0x23, 0x27B, 0x43);
    this->inner_rects[2] = Rect(0x1EE, 0xA0, 0x266, 0xC0);
    this->inner_rects[3] = Rect(0x203, 0xC0, 0x24E, 0xD4);
    this->menu_bmp = nullptr;
    this->button_bmps[3] = nullptr;
    this->button_bmps[2] = nullptr;
    this->button_bmps[1] = nullptr;
    this->button_bmps[0] = nullptr;
    this->pressed_btn = -1;
    this->hovered_btn = -1;
}


// 4c0020 (client: 4c49db)
VisShopButtons::~VisShopButtons() {
    this->shop = nullptr;
    this->ReleaseBmp();
    this->pressed_btn = -1;
}


// 4c6bd0 (client: 4cb570)
int32_t VisShopButtons::GetHoverRegion() {
    return 0x65;
}


// 4c10c4 (client: 4c5a7d)
int32_t VisShopButtons::OnMouseMove(uint32_t wparam, Point pos) {
    if (this->shop->hovered_region != this->GetHoverRegion()) {
        this->shop->hovered_region = this->GetHoverRegion();
        this->shop->dirty |= 0x2F;
    }
    this->UpdateHoveredState(wparam, pos);
    return 0;
}


// 4c1134 (client: 4c5aed)
int32_t VisShopButtons::OnLButtonDown(uint32_t wparam, Point pos) {
    this->pressed_btn = this->GetButtonAt(pos);
    this->shop->dirty |= 0x20;
    switch (this->pressed_btn) {
    case 0:
        this->shop->snd_undo->Play();
        break;
    case 3:
        this->shop->snd_out->Play();
        break;
    }
    return 1;
}


// 4c11c2 (client: 4c5b7b)
int32_t VisShopButtons::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        this->shop->CancelItemDrag();
        this->pressed_btn = -1;
        this->UpdateHoveredState(wparam, pos);
        this->shop->dirty |= 0x20;
        return 1;
    }
    if (this->pressed_btn >= 0 && this->pressed_btn < 4 && this->GetButtonAt(pos) == this->pressed_btn) {
        int32_t button = this->pressed_btn;
        this->pressed_btn = -1;
        this->UpdateHoveredState(wparam, pos);
        switch (button) {
        case 0:
            this->shop->CancelAllPendingBuys();
            break;
        case 1:
            this->shop->CommitBuy();
            break;
        case 2:
            this->shop->CommitSell();
            break;
        case 3:
            this->shop->CloseShopDialog();
            if (main_wnd->dialogsMask == DIALOG_MASK_SHOP) {
                main_wnd->PostMessageA(MAIN_MSG_SHOW_CURRENT_TOWN, 0, 0);
            }
            break;
        }
    }
    this->shop->dirty |= 0x20;
    this->pressed_btn = -1;
    this->UpdateHoveredState(wparam, pos);
    return 1;
}


// 4c04b1 (client: 4c4e6a)
void VisShopButtons::Draw() {
    Point topleft = this->shop->rect.TopLeft();
    std::string str;
    if (this->shop->dialog_active == 0) {
        return;
    }
    if (this->button_bmps[0] == nullptr || this->button_bmps[1] == nullptr || this->button_bmps[2] == nullptr || this->button_bmps[3] == nullptr || this->menu_bmp == nullptr) {
        return;
    }
    if (GetTerrainGL3().initialized()) {
        // rawgl3: кнопки магазина → GUI-слой. menu_bmp/button_bmps (CBmp64, ключ 0)
        // → DrawBmpSubRectMasked; текст g_font4 (CSpriteFont16a) → GPU-ветка шрифта
        // (pal — указатель палитры, передаётся в DrawGlyph16 напрямую).
        SpriteGL3& spr = GetSpriteGL3();
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
        const int32_t prev_gpu_text = g_GpuText;
        g_GpuText = 1;

        spr.DrawBmpSubRectMasked(this->menu_bmp, topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, this->rect.Width(), this->rect.Height());
        uint16_t* pal;
        if (this->hovered_btn == 0) {
            pal = palette_paris_daisy->GetPalette(0);
        } else {
            pal = palette_husk->GetPalette(0);
        }
        str = TxtFile::AllLines[0x48];
        g_font4->DrawTxt(topleft.x + this->outer_rects[0].left + this->outer_rects[0].Width() / 2, topleft.y + this->outer_rects[0].top + 6 + this->outer_rects[0].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        str = StrFormat("%d", this->shop->current_gold);
        InsertThousandsSeparators(&str);
        g_font4->DrawTxt(topleft.x + this->outer_rects[0].left + this->outer_rects[0].Width() / 2, topleft.y + this->outer_rects[0].top - 2 + this->outer_rects[0].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        if (this->hovered_btn == 1) {
            pal = palette_paris_daisy->GetPalette(0);
        } else {
            pal = palette_husk->GetPalette(0);
        }
        str = TxtFile::AllLines[0x46];
        g_font4->DrawTxt(topleft.x + this->outer_rects[1].left + this->outer_rects[1].Width() / 2, topleft.y + this->outer_rects[1].top + 6 + this->outer_rects[1].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        str = StrFormat("%d", this->shop->buy_gold);
        InsertThousandsSeparators(&str);
        g_font4->DrawTxt(topleft.x + this->outer_rects[1].left + this->outer_rects[1].Width() / 2, topleft.y + this->outer_rects[1].top - 2 + this->outer_rects[1].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        if (this->hovered_btn == 2) {
            pal = palette_paris_daisy->GetPalette(0);
        } else {
            pal = palette_husk->GetPalette(0);
        }
        str = TxtFile::AllLines[0x47];
        g_font4->DrawTxt(topleft.x + this->outer_rects[2].left + this->outer_rects[2].Width() / 2, topleft.y + this->outer_rects[2].top + 8 + this->outer_rects[2].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        str = StrFormat("%d", this->shop->sell_gold);
        InsertThousandsSeparators(&str);
        g_font4->DrawTxt(topleft.x + this->outer_rects[2].left + this->outer_rects[2].Width() / 2, topleft.y + this->outer_rects[2].top + this->outer_rects[2].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        if (this->hovered_btn == 3) {
            pal = palette_paris_daisy->GetPalette(0);
        } else {
            pal = palette_husk->GetPalette(0);
        }
        str = TxtFile::AllLines[0x49];
        g_font4->DrawTxt(topleft.x + this->outer_rects[3].left + this->outer_rects[3].Width() / 2, topleft.y + this->outer_rects[3].top + 6 + this->outer_rects[3].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        str = StrFormat("%d", this->shop->result_gold);
        InsertThousandsSeparators(&str);
        g_font4->DrawTxt(topleft.x + this->outer_rects[3].left + this->outer_rects[3].Width() / 2, topleft.y + this->outer_rects[3].top - 2 + this->outer_rects[3].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
        if (this->hovered_btn >= 0 && this->pressed_btn >= 0 && this->pressed_btn == this->hovered_btn) {
            Rect& rect = this->outer_rects[this->hovered_btn];
            spr.DrawBmpSubRectMasked(this->button_bmps[this->hovered_btn], topleft.x + rect.left, topleft.y + rect.top, 0, 0, rect.Width(), rect.Height());
            pal = palette_paris_daisy->GetPalette(0);
            switch (this->hovered_btn) {
            case 0:
                str = TxtFile::AllLines[0x48];
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                str = StrFormat("%d", this->shop->current_gold);
                InsertThousandsSeparators(&str);
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                break;
            case 1:
                str = TxtFile::AllLines[0x46];
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                str = StrFormat("%d", this->shop->buy_gold);
                InsertThousandsSeparators(&str);
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                break;
            case 2:
                str = TxtFile::AllLines[0x47];
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 9 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                str = StrFormat("%d", this->shop->sell_gold);
                InsertThousandsSeparators(&str);
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                break;
            case 3:
                str = TxtFile::AllLines[0x49];
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                str = StrFormat("%d", this->shop->result_gold);
                InsertThousandsSeparators(&str);
                g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
                break;
            }
        }

        g_GpuText = prev_gpu_text;
        spr.EndFrame();
        spr.SetRenderTarget(0);
        GetTerrainGL3().EndGuiFrame();
        return;
    }
    LockBackSurface();
    this->menu_bmp->DrawSubRectMasked(topleft.x + this->rect.left, topleft.y + this->rect.top, 0, 0, this->rect.Width(), this->rect.Height());
    uint16_t* pal;
    if (this->hovered_btn == 0) {
        pal = palette_paris_daisy->GetPalette(0);
    } else {
        pal = palette_husk->GetPalette(0);
    }
    str = TxtFile::AllLines[0x48];
    g_font4->DrawTxt(topleft.x + this->outer_rects[0].left + this->outer_rects[0].Width() / 2, topleft.y + this->outer_rects[0].top + 6 + this->outer_rects[0].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    str = StrFormat("%d", this->shop->current_gold);
    InsertThousandsSeparators(&str);
    g_font4->DrawTxt(topleft.x + this->outer_rects[0].left + this->outer_rects[0].Width() / 2, topleft.y + this->outer_rects[0].top - 2 + this->outer_rects[0].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    if (this->hovered_btn == 1) {
        pal = palette_paris_daisy->GetPalette(0);
    } else {
        pal = palette_husk->GetPalette(0);
    }
    str = TxtFile::AllLines[0x46];
    g_font4->DrawTxt(topleft.x + this->outer_rects[1].left + this->outer_rects[1].Width() / 2, topleft.y + this->outer_rects[1].top + 6 + this->outer_rects[1].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    str = StrFormat("%d", this->shop->buy_gold);
    InsertThousandsSeparators(&str);
    g_font4->DrawTxt(topleft.x + this->outer_rects[1].left + this->outer_rects[1].Width() / 2, topleft.y + this->outer_rects[1].top - 2 + this->outer_rects[1].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    if (this->hovered_btn == 2) {
        pal = palette_paris_daisy->GetPalette(0);
    } else {
        pal = palette_husk->GetPalette(0);
    }
    str = TxtFile::AllLines[0x47];
    g_font4->DrawTxt(topleft.x + this->outer_rects[2].left + this->outer_rects[2].Width() / 2, topleft.y + this->outer_rects[2].top + 8 + this->outer_rects[2].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    str = StrFormat("%d", this->shop->sell_gold);
    InsertThousandsSeparators(&str);
    g_font4->DrawTxt(topleft.x + this->outer_rects[2].left + this->outer_rects[2].Width() / 2, topleft.y + this->outer_rects[2].top + this->outer_rects[2].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    if (this->hovered_btn == 3) {
        pal = palette_paris_daisy->GetPalette(0);
    } else {
        pal = palette_husk->GetPalette(0);
    }
    str = TxtFile::AllLines[0x49];
    g_font4->DrawTxt(topleft.x + this->outer_rects[3].left + this->outer_rects[3].Width() / 2, topleft.y + this->outer_rects[3].top + 6 + this->outer_rects[3].Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    str = StrFormat("%d", this->shop->result_gold);
    InsertThousandsSeparators(&str);
    g_font4->DrawTxt(topleft.x + this->outer_rects[3].left + this->outer_rects[3].Width() / 2, topleft.y + this->outer_rects[3].top - 2 + this->outer_rects[3].Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
    if (this->hovered_btn >= 0 && this->pressed_btn >= 0 && this->pressed_btn == this->hovered_btn) {
        Rect& rect = this->outer_rects[this->hovered_btn];
        this->button_bmps[this->hovered_btn]->DrawSubRectMasked(topleft.x + rect.left, topleft.y + rect.top, 0, 0, rect.Width(), rect.Height());
        pal = palette_paris_daisy->GetPalette(0);
        switch (this->hovered_btn) {
        case 0:
            str = TxtFile::AllLines[0x48];
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            str = StrFormat("%d", this->shop->current_gold);
            InsertThousandsSeparators(&str);
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            break;
        case 1:
            str = TxtFile::AllLines[0x46];
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            str = StrFormat("%d", this->shop->buy_gold);
            InsertThousandsSeparators(&str);
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            break;
        case 2:
            str = TxtFile::AllLines[0x47];
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 9 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            str = StrFormat("%d", this->shop->sell_gold);
            InsertThousandsSeparators(&str);
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            break;
        case 3:
            str = TxtFile::AllLines[0x49];
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top + 7 + rect.Height() / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            str = StrFormat("%d", this->shop->result_gold);
            InsertThousandsSeparators(&str);
            g_font4->DrawTxt(topleft.x + rect.left + rect.Width() / 2, topleft.y + rect.top - 1 + rect.Height() * 3 / 4, str.c_str(), CGameFont::ALIGN_CENTER, pal);
            break;
        }
    }
    UnlockBackSurface();
}


// 4c1358 (client: 4c5d11)
void VisShopButtons::ResetSelected() {
    this->pressed_btn = -1;
    this->hovered_btn = -1;
}


// 4c0352 (client: 4c4d0b)
void VisShopButtons::ReleaseBmp() {
    for (int32_t i = 0; i < 4; i++) {
        if (this->button_bmps[i] != nullptr) {
            delete this->button_bmps[i];
        }
    }
    if (this->menu_bmp != nullptr) {
        delete this->menu_bmp;
    }
    this->menu_bmp = nullptr;
    this->button_bmps[3] = nullptr;
    this->button_bmps[2] = nullptr;
    this->button_bmps[1] = nullptr;
    this->button_bmps[0] = nullptr;
}


// 4c0088 (client: 4c4a43)
void VisShopButtons::LoadBmp() {
    this->ReleaseBmp();
    std::string base = "graphics\\interface\\";
    if (this->shop != nullptr) {
        base += this->shop->GetAssetSubdir();
    }

    for (int32_t i = 0; i < 4; i++) {
        std::string fname = base + "ShopButton" + std::string(1, static_cast<char>('1' + i)) + ".bmp";
        this->button_bmps[i] = new CBmp64(fname.c_str());
        g_mousept.Update();
    }
    this->menu_bmp = new CBmp64((base + "ShopMenu.bmp").c_str());
    g_mousept.Update();
}

// 4c14c4 (client: 4c5e7d)
void VisShopButtons::UpdateHoveredState(uint32_t wparam, Point pos) {
    int32_t idx = this->GetButtonAt(pos);
    if (idx < 0 || (wparam & 1) != 0) {
        if (idx < 0 || idx != this->pressed_btn || (wparam & 1) == 0) {
            this->hovered_btn = -1;
        } else {
            this->hovered_btn = idx;
        }
    } else {
        this->hovered_btn = idx;
    }

    this->shop->dirty |= 0x20;
}

// 4c137d (client: 4c5d36)
int32_t VisShopButtons::GetButtonAt(Point pos) {
    Point pt = pos - this->shop->rect.TopLeft();
    int32_t idx = -1;
    for (int i = 0; i < 4; i++) {
        if (this->outer_rects[i].PtInRect(pt)) {
            idx = i;
            break;
        }
    }

    if (idx < 0) {
        return -1;
    }

    if (idx == 0) {
        if (this->inner_rects[0].PtInRect(pt) || this->inner_rects[1].PtInRect(pt)) {
            return 0;
        }
        return -1;
    }

    if (idx != 3) {
        return idx;
    }

    if (this->inner_rects[2].PtInRect(pt) || this->inner_rects[3].PtInRect(pt)) {
        return 3;
    }

    return -1;
}


// 4c69e0 (client: 4cb380)
VisShopDruid::~VisShopDruid() {
}


// 4c15ad (client: 4c5f66)
VisShopDruid::VisShopDruid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* btm)
    : VisShop(_id, l, t, r, b, btm) {
}


// 4c15e6 (client: 4c5f9f)
void VisShopDruid::OnCreate() {
    this->tips = nullptr;
    this->to_buy = new VisShopBuyGrid(0x3EB, 0, 0x12F, 0x1E0, 0x186, this);
    this->to_sell = new VisShopBagGrid(0x3E9, 0, 0x186, 0x1E0, 0x1E0, this);
    this->assortiment = new VisShopShelfGridDruid(0x3EA, 0, 0, 0xA4, 0x12F, this);
    this->shop_compass = new VisShopCompassDruid(0x3ED, 0xA4, 0, 0x1E0, 0x12F, this);
    this->buttons = new VisShopButtons(0x3EE, 0x1D0, 0, 0x280, 0xEE, this);

    this->AddChild(this->assortiment);
    this->AddChild(this->to_sell);
    this->AddChild(this->to_buy);
    this->AddChild(this->shop_compass);
    this->AddChild(this->buttons);

    this->gameplay = nullptr;
    this->select_info_panel = nullptr;
    this->spell_panel = nullptr;
    this->spr_myitem = nullptr;
    this->spr_shopitem = nullptr;
    this->bmp_backinvg = nullptr;
    this->bmp_backinvb = nullptr;
    this->bmp_backinvs = nullptr;
    this->snd_notif = nullptr;
    this->snd_step1 = nullptr;
    this->snd_step2 = nullptr;
    this->snd_breath = nullptr;
    this->snd_depart = nullptr;
    this->snd_buy = nullptr;
    this->snd_sell = nullptr;
    this->snd_enter = nullptr;
    this->snd_start = nullptr;
    this->snd_pov1 = nullptr;
    this->snd_pov2 = nullptr;
    this->snd_inshop = nullptr;
    this->snd_out = nullptr;
    this->snd_undo = nullptr;
    for (int32_t i = 0; i < 3; i++) {
        this->snd_bird[i] = nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        this->snd_tool[i] = nullptr;
    }
}


// 4c1b8b (client: 4c6544)
void VisShopDruid::LoadShopSfx() {
    this->FreeShopSfx();
    ReloadSfx(&this->snd_notif, "SFX\\Town\\Shop\\nofit.wav");
    ReloadSfx(&this->snd_depart, "SFX\\Town_Druid\\Shop\\Dotdel.wav");
    ReloadSfx(&this->snd_buy, "SFX\\Town\\buy.wav");
    ReloadSfx(&this->snd_sell, "SFX\\Town\\sell.wav");
    ReloadSfx(&this->snd_enter, "SFX\\Town_Druid\\Shop\\Din2.wav");
    ReloadSfx(&this->snd_pov1, "SFX\\Town_Druid\\Shop\\Ddruid5.wav");
    ReloadSfx(&this->snd_pov2, "SFX\\Town_Druid\\Shop\\Ddruid6.wav");
    ReloadSfx(&this->snd_inshop, "SFX\\Town_Druid\\Inn\\Dforest2.wav");
    ReloadSfx(&this->snd_out, "SFX\\Out.wav");
    ReloadSfx(&this->snd_undo, "SFX\\Undo.wav");
#ifndef A2CLIENT
    // dem_shop.xck (4c664a): return before loading bird/tool ambient SFX
    ReloadSfx(&this->snd_bird[0], "SFX\\Town_druid\\Inn\\Dbird4.wav");
    ReloadSfx(&this->snd_bird[1], "SFX\\Town_druid\\Inn\\Dbird41.wav");
    ReloadSfx(&this->snd_bird[2], "SFX\\Town_druid\\Inn\\Dbird42.wav");
    ReloadSfx(&this->snd_tool[0], "SFX\\Town_druid\\shop\\Dtools1.wav");
    ReloadSfx(&this->snd_tool[1], "SFX\\Town_druid\\shop\\Dtools2.wav");
    ReloadSfx(&this->snd_tool[2], "SFX\\Town_druid\\shop\\Dtools3.wav");
    ReloadSfx(&this->snd_tool[3], "SFX\\Town_druid\\shop\\Dtools4.wav");
#endif
}


// 4c1958 (client: 4c6311)
void VisShopDruid::UpdateShopSfx() {
    static uint8_t snd_timing_init = 0; // 665D9C
    static uint32_t last_snd_time; // 665DD4

    if ((snd_timing_init & 1) == 0) {
        snd_timing_init |= 1;
        last_snd_time = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    GetRandS16(30000);
    if ((this->shop_compass->state & 0x10) != 0 && this->shop_compass->center_frm == 1) {
        this->snd_pov1->Play();
    }
    if ((this->shop_compass->state & 0x20) != 0 && this->shop_compass->center_frm == 1) {
        this->snd_pov2->Play();
    }
    if (now - this->bird_tick > (uint32_t)this->next_bird) {
        int32_t bird = GetRandS16(3) + 1;
#ifndef A2CLIENT
        // dem_shop.xck (4c6416..4c6469): skip bird ambient SFX Play() calls
        if (bird == 1) {
            this->snd_bird[0]->Play();
        } else if (bird == 2) {
            this->snd_bird[1]->Play();
        } else if (bird == 3) {
            this->snd_bird[2]->Play();
        }
#else
        (void)bird;
#endif
        this->next_bird = GetRandS16(2000) + 2000;
        this->bird_tick = GetTicksMs();
    }
    if (now - this->tool_tick > (uint32_t)this->next_tool) {
        int32_t tool = GetRandS16(4) + 1;
#ifndef A2CLIENT
        // dem_shop.xck (4c64a8..4c64fe): skip tool ambient SFX Play() calls
        switch (tool) {
        case 1:
            this->snd_tool[0]->Play();
            break;
        case 2:
            this->snd_tool[1]->Play();
            break;
        case 3:
            this->snd_tool[2]->Play();
            break;
        case 4:
            this->snd_tool[3]->Play();
            break;
        }
#else
        (void)tool;
#endif
        this->next_tool = GetRandS16(2000) + 2000;
        this->tool_tick = GetTicksMs();
    }
}


// 4c1e5c (client: 4c6815)
void VisShopDruid::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();

    g_mousept.DisableHint();
    this->buttons->ResetSelected();
    this->to_buy->LoadBitmaps();
    this->assortiment->LoadBitmaps();
    this->shop_compass->LoadBaseGfx();
    this->buttons->LoadBmp();
    this->LoadShopGfx();
    this->LoadShopSfx();

    this->gameplay = main_wnd->vis_map_context;
    this->select_info_panel = main_wnd->vis_charinfo;

    if (g_settings.TipsMode != 0 && main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        std::string tips_text;
        MissionGetTips(3, &tips_text);
        this->tips = new VisTipsDialog(0x3F3, 0, 0xA2, 0x138, 0x12A, tips_text.c_str());
        this->shop_compass->AddChild(this->tips);
    } else {
        if (this->tips != nullptr) {
            this->shop_compass->RemoveChild(this->tips);
            delete this->tips;
        }
        this->tips = nullptr;
    }
    this->tips_update_flag = 0;

    main_wnd->vis_right_panel->RemoveChild(this->select_info_panel);
    Rect& panel_rect = this->select_info_panel->GetRect();
    Point pt(0x280 - panel_rect.Width(), 0);
    panel_rect.OffsetRect(pt.x, pt.y);
    this->select_info_panel->SetRect(&panel_rect);
    this->AddChild(this->select_info_panel);

    g_StructEnter.RebuildFromMap();
    this->selected_units = g_StructEnter.structure_list;
    this->select_index = g_StructEnter.FindFlaggedStructureUnit();

    this->to_sell->visible_startref = &this->selected_units[0]->shopInventoryVisibleStart;
    *this->assortiment->visible_startref = 0;
    this->select_category = 100;
    this->shop_compass->SelectCategory(0);
    this->to_sell->BindGridSource(&this->selected_units[this->select_index]->tokenEntries);
    this->assortiment->SelectCategoryGrid(0);
    this->assortiment->ClearCategoryGrids();
    this->to_buy->ClearBuyEntries();
    this->gameplay->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    this->selected_units[this->select_index]->SetSelected(1);
    this->gameplay->UpdateSelectionState();
    this->selected_units[this->select_index]->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->to_sell->RefreshGrid();
    this->assortiment->RefreshGrid();
    this->to_buy->RefreshGrid();
    this->dirty |= 0x2F;
    this->assortiment->LoadGridSfx();
    this->to_sell->LoadGridSfx();
    this->to_buy->LoadGridSfx();

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    VisScreen::DoOpen();
    this->dialog_active = 1;
    ApplyCursor(g_Cursors[0]);
    this->snd_enter->Play();
    PlayAmbientSfx(&this->snd_inshop);

    this->next_bird = GetRandS16(2000) + 2000;
    this->bird_tick = GetTicksMs();
    this->next_tool = GetRandS16(2000) + 2000;
    this->tool_tick = GetTicksMs();

    if (this->snd_start != nullptr && this->snd_start->FindPlayingChannel() == nullptr) {
        this->snd_start->Play(g_SoundSettings.speech_pos, 0, 0, 0x80, 0);
    }

    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        this->scenario_talk_target = ScenarioEnterShop();
    } else {
        this->scenario_talk_target = 0;
    }

    if (this->scenario_talk_target != 0) {
        int32_t npc_id = ScenarioTavernEntryId(this->scenario_talk_target).talk_or_mission_id;
        std::string npc_name;
        npc_name = StrFormat("shop\\npc31m%d", npc_id);
        ShowRoleKeyDialog(npc_name.c_str());
        ScenarioTalkTo(this->scenario_talk_target);
    }

    g_mousept.EnableHint();
}


// 4c1d25 (client: 4c66de)
void VisShopDruid::FreeShopSfx() {
    FreeSfxSample(&this->snd_notif);
    FreeSfxSample(&this->snd_depart);
    FreeSfxSample(&this->snd_buy);
    FreeSfxSample(&this->snd_sell);
    FreeSfxSample(&this->snd_enter);
    FreeSfxSample(&this->snd_pov1);
    FreeSfxSample(&this->snd_pov2);
    FreeSfxSample(&this->snd_inshop);
    FreeSfxSample(&this->snd_out);
    FreeSfxSample(&this->snd_undo);
#ifndef A2CLIENT
    // dem_shop.xck (4c679f..4c6809): skip freeing unloaded bird/tool ambient SFX
    FreeSfxSample(&this->snd_bird[0]);
    FreeSfxSample(&this->snd_bird[1]);
    FreeSfxSample(&this->snd_bird[2]);
    FreeSfxSample(&this->snd_tool[0]);
    FreeSfxSample(&this->snd_tool[1]);
    FreeSfxSample(&this->snd_tool[2]);
    FreeSfxSample(&this->snd_tool[3]);
#endif
}


// 4c6be0 (client: 4cb580)
std::string VisShopDruid::GetAssetSubdir() {
    return "shop_druid\\";
}


// 4c453d (client: 4c8ef4)
void VisShopKaarg::FreeShopSfx() {
    FreeSfxSample(&this->snd_notif);
    FreeSfxSample(&this->snd_depart);
    FreeSfxSample(&this->snd_buy);
    FreeSfxSample(&this->snd_sell);
    FreeSfxSample(&this->snd_enter);
    FreeSfxSample(&this->snd_pov1);
    FreeSfxSample(&this->snd_pov2);
    FreeSfxSample(&this->snd_inshop);
    FreeSfxSample(&this->snd_out);
    FreeSfxSample(&this->snd_undo);
    FreeSfxSample(&this->snd_voice[0]);
    FreeSfxSample(&this->snd_voice[1]);
    FreeSfxSample(&this->snd_voice[2]);
    FreeSfxSample(&this->snd_tool[0]);
    FreeSfxSample(&this->snd_tool[1]);
    FreeSfxSample(&this->snd_tool[2]);
    FreeSfxSample(&this->snd_tool[3]);
}


// 4c6c10 (client: 4cb5b0)
std::string VisShopKaarg::GetAssetSubdir() {
    return "shop_kaarg\\";
}


// 4c6a80 (client: 4cb420)
VisShopKaarg::~VisShopKaarg() {
}


// 4c37c5 (client: 4c817c)
VisShopKaarg::VisShopKaarg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* btm)
    : VisShop(_id, l, t, r, b, btm) {
}


// 4c43a3 (client: 4c8d5a)
void VisShopKaarg::LoadShopSfx() {
    this->FreeShopSfx();
    ReloadSfx(&this->snd_notif, "SFX\\Town\\Shop\\nofit.wav");
    ReloadSfx(&this->snd_depart, "SFX\\Town_kaarg\\Shop\\Kotdel.wav");
    ReloadSfx(&this->snd_buy, "SFX\\Town\\buy.wav");
    ReloadSfx(&this->snd_sell, "SFX\\Town\\sell.wav");
    ReloadSfx(&this->snd_enter, "SFX\\Town_kaarg\\Shop\\Kin2.wav");
    ReloadSfx(&this->snd_pov1, "SFX\\Town_kaarg\\Shop\\Kman4.wav");
    ReloadSfx(&this->snd_pov2, "SFX\\Town_kaarg\\Shop\\Kman4.wav");
    ReloadSfx(&this->snd_inshop, "SFX\\Town_kaarg\\Inn\\Kvox5.wav");
    ReloadSfx(&this->snd_out, "SFX\\Out.wav");
    ReloadSfx(&this->snd_undo, "SFX\\Undo.wav");
    ReloadSfx(&this->snd_voice[0], "SFX\\Town_kaarg\\Inn\\Kvox6.wav");
    ReloadSfx(&this->snd_voice[1], "SFX\\Town_kaarg\\Inn\\Kvox7.wav");
    ReloadSfx(&this->snd_voice[2], "SFX\\Town_kaarg\\Inn\\Kvox8.wav");
    ReloadSfx(&this->snd_tool[0], "SFX\\Town_kaarg\\shop\\Ktools1.wav");
    ReloadSfx(&this->snd_tool[1], "SFX\\Town_kaarg\\shop\\Ktools2.wav");
    ReloadSfx(&this->snd_tool[2], "SFX\\Town_kaarg\\shop\\Ktools3.wav");
    ReloadSfx(&this->snd_tool[3], "SFX\\Town_kaarg\\shop\\Ktools4.wav");
}


// 4c4170 (client: 4c8b27)
void VisShopKaarg::UpdateShopSfx() {
    static uint8_t snd_timing_init = 0; // 665DA4
    static uint32_t last_snd_time; // 665DB8

    if ((snd_timing_init & 1) == 0) {
        snd_timing_init |= 1;
        last_snd_time = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    GetRandS16(30000);
    if ((this->shop_compass->state & 0x10) != 0 && this->shop_compass->center_frm == 1) {
        this->snd_pov1->Play();
    }
    if ((this->shop_compass->state & 0x20) != 0 && this->shop_compass->center_frm == 1) {
        this->snd_pov2->Play();
    }
    if (now - this->voice_tick > (uint32_t)this->next_voice) {
        int32_t voice = GetRandS16(3) + 1;
        if (voice == 1) {
            this->snd_voice[0]->Play();
        } else if (voice == 2) {
            this->snd_voice[1]->Play();
        } else if (voice == 3) {
            this->snd_voice[2]->Play();
        }
        this->next_voice = GetRandS16(2000) + 2000;
        this->voice_tick = GetTicksMs();
    }
    if (now - this->tool_tick > (uint32_t)this->next_tool) {
        int32_t tool = GetRandS16(4) + 1;
        switch (tool) {
        case 1:
            this->snd_tool[0]->Play();
            break;
        case 2:
            this->snd_tool[1]->Play();
            break;
        case 3:
            this->snd_tool[2]->Play();
            break;
        case 4:
            this->snd_tool[3]->Play();
            break;
        }
        this->next_tool = GetRandS16(2000) + 2000;
        this->tool_tick = GetTicksMs();
    }
}


// 4c37fe (client: 4c81b5)
void VisShopKaarg::OnCreate() {
    this->tips = nullptr;
    this->to_buy = new VisShopBuyGrid(0x3EB, 0, 0x12F, 0x1E0, 0x186, this);
    this->to_sell = new VisShopBagGrid(0x3E9, 0, 0x186, 0x1E0, 0x1E0, this);
    this->assortiment = new VisShopShelfGridKaarg(0x3EA, 0, 0, 0xA4, 0x12F, this);
    this->shop_compass = new VisShopCompassKaarg(0x3ED, 0xA4, 0, 0x1E0, 0x12F, this);
    this->buttons = new VisShopButtons(0x3EE, 0x1D0, 0, 0x280, 0xEE, this);

    this->AddChild(this->assortiment);
    this->AddChild(this->to_sell);
    this->AddChild(this->to_buy);
    this->AddChild(this->shop_compass);
    this->AddChild(this->buttons);

    this->gameplay = nullptr;
    this->select_info_panel = nullptr;
    this->spell_panel = nullptr;
    this->spr_myitem = nullptr;
    this->spr_shopitem = nullptr;
    this->bmp_backinvg = nullptr;
    this->bmp_backinvb = nullptr;
    this->bmp_backinvs = nullptr;
    this->snd_notif = nullptr;
    this->snd_step1 = nullptr;
    this->snd_step2 = nullptr;
    this->snd_breath = nullptr;
    this->snd_depart = nullptr;
    this->snd_buy = nullptr;
    this->snd_sell = nullptr;
    this->snd_enter = nullptr;
    this->snd_start = nullptr;
    this->snd_pov1 = nullptr;
    this->snd_pov2 = nullptr;
    this->snd_inshop = nullptr;
    this->snd_out = nullptr;
    this->snd_undo = nullptr;
    for (int32_t i = 0; i < 3; i++) {
        this->snd_voice[i] = nullptr;
    }
    for (int32_t i = 0; i < 4; i++) {
        this->snd_tool[i] = nullptr;
    }
}


// 4c3b70 (client: 4c8527)
void VisShopKaarg::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();

    g_mousept.DisableHint();
    this->buttons->ResetSelected();
    this->to_buy->LoadBitmaps();
    this->assortiment->LoadBitmaps();
    this->shop_compass->LoadBaseGfx();
    this->buttons->LoadBmp();
    this->LoadShopGfx();
    this->LoadShopSfx();

    this->gameplay = main_wnd->vis_map_context;
    this->select_info_panel = main_wnd->vis_charinfo;

    if (g_settings.TipsMode != 0 && main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        std::string tips_text;
        MissionGetTips(3, &tips_text);
        this->tips = new VisTipsDialog(0x3F3, 0, 0xA2, 0x138, 0x12A, tips_text.c_str());
        this->shop_compass->AddChild(this->tips);
    } else {
        if (this->tips != nullptr) {
            this->shop_compass->RemoveChild(this->tips);
            delete this->tips;
        }
        this->tips = nullptr;
    }
    this->tips_update_flag = 0;

    main_wnd->vis_right_panel->RemoveChild(this->select_info_panel);
    Rect& panel_rect = this->select_info_panel->GetRect();
    Point pt(0x280 - panel_rect.Width(), 0);
    panel_rect.OffsetRect(pt.x, pt.y);
    this->select_info_panel->SetRect(&panel_rect);
    this->AddChild(this->select_info_panel);

    g_StructEnter.RebuildFromMap();
    this->selected_units = g_StructEnter.structure_list;
    this->select_index = g_StructEnter.FindFlaggedStructureUnit();

    this->to_sell->visible_startref = &this->selected_units[0]->shopInventoryVisibleStart;
    *this->assortiment->visible_startref = 0;
    this->select_category = 100;
    this->shop_compass->SelectCategory(0);
    this->to_sell->BindGridSource(&this->selected_units[this->select_index]->tokenEntries);
    this->assortiment->SelectCategoryGrid(0);
    this->assortiment->ClearCategoryGrids();
    this->to_buy->ClearBuyEntries();
    this->gameplay->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
    this->selected_units[this->select_index]->SetSelected(1);
    this->gameplay->UpdateSelectionState();
    this->selected_units[this->select_index]->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
    this->to_sell->RefreshGrid();
    this->assortiment->RefreshGrid();
    this->to_buy->RefreshGrid();
    this->dirty |= 0x2F;
    this->assortiment->LoadGridSfx();
    this->to_sell->LoadGridSfx();
    this->to_buy->LoadGridSfx();

    LockBackSurface();
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    UnlockBackSurface();
    FlushScreen();

    VisScreen::DoOpen();
    this->dialog_active = 1;
    ApplyCursor(g_Cursors[0]);
    this->snd_enter->Play();
    PlayAmbientSfx(&this->snd_inshop);

    this->next_voice = GetRandS16(2000) + 2000;
    this->voice_tick = GetTicksMs();
    this->next_tool = GetRandS16(2000) + 2000;
    this->tool_tick = GetTicksMs();

    if (this->snd_start != nullptr && this->snd_start->FindPlayingChannel() == nullptr) {
        this->snd_start->Play(g_SoundSettings.speech_pos, 0, 0, 0x80, 0);
    }

    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        this->scenario_talk_target = ScenarioEnterShop();
    } else {
        this->scenario_talk_target = 0;
    }

    if (this->scenario_talk_target != 0) {
        int32_t npc_id = ScenarioTavernEntryId(this->scenario_talk_target).talk_or_mission_id;
        std::string npc_name;
        npc_name = StrFormat("shop\\npc31m%d", npc_id);
        ShowRoleKeyDialog(npc_name.c_str());
        ScenarioTalkTo(this->scenario_talk_target);
    }

    g_mousept.EnableHint();
}


// 4bcce1 (client: 4c16b2)
void VisShop::CancelAllPendingBuys() {
    this->ReturnPendingBuyItems();
    this->gameplay->SendShopTakeBack();
}


// 4bcaf1 (client: 4c14bd)
void VisShop::CommitSell() {
    this->RecalcShopGold();
    if (this->sell_gold != 0) {
        this->shop_compass->LoadYesFrames();
        this->shop_compass->state |= 0x20;
        this->gameplay->SendShopSell();
        this->snd_sell->Play();
    }
}

// 4bcb63 (client: 4c152f)
int VisShop::CommitBuy() {
    this->RecalcShopGold();

    if (this->buy_gold == 0) {
        return 0;
    }
  
    if (this->current_gold + this->buy_gold < 0) {
        this->shop_compass->LoadNoFrames();
        this->shop_compass->state |= 0x40;
        this->snd_notif->Play();
        return 0;
    }
    
    this->shop_compass->LoadYesFrames();
    this->shop_compass->state |= 0x20;
    this->gameplay->SendShopBuy();
    this->snd_buy->Play();
    return 1;
}
