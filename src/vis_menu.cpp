#include "core/win_ui_compat.h"
#include "director.h"
#include "patch/client_config.h"
#include "patch/locale.h"
#include "patch/menu.h"
#include "core/dir_finder.h"
#include "core/fs_util.h"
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
#include "player_file.h"
#include "unit.h"
#include "unit_list.h"
#include "buildings_list.h"
#include "packet.h"
#include "vis_menu.h"
#include "vis_shop.h"
#include "vis_net.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "gfx_render_pipeline.h"
#include "vis_inventory.h"

char g_EmptyStrConfirmHint[4]; //659a54 "" hint string of the action menu confirm button
char g_EmptyStrCancelHint[4]; //659a58 "" hint string of the action menu cancel button
static int32_t startgame_tips_cycle_len = 1;      // 62CD00 frames per cycle for the active tips section (-1 = none)
// Main menu button layout. 60CC30 — [x, y, w, h] per button.
static const int32_t s_MainMenuButtonRects[8][4] = {
    {0xCC, 0x34, 0x68, 0x60}, {0x7C, 0x9C, 0x6C, 0x4C}, {0x7C, 0xFC, 0x60, 0x58},
    {0xD0, 0x154, 0x64, 0x64}, {0x154, 0x34, 0x58, 0x64}, {0x1A8, 0x98, 0x54, 0x58},
    {0x19C, 0x104, 0x60, 0x54}, {0x158, 0x15C, 0x48, 0x50},
};

// Main menu label layout. 60CCB0 — [x, y, w, h] per label.
static const int32_t s_MainMenuLabelRects[8][4] = {
    {0x74, 0x40, 0xD0, 0x8A}, {0x58, 0x58, 0xEC, 0x98}, {0x58, 0xEC, 0xEC, 0x98},
    {0x74, 0x110, 0xD0, 0x8C}, {0x140, 0x40, 0xD4, 0x8C}, {0x144, 0x58, 0xE8, 0x98},
    {0x144, 0xEC, 0xEC, 0x98}, {0x140, 0x110, 0xD4, 0x8C},
};

// RoM 1 (Allods 1) main menu button layouts from ROM.EXE (hover 0x198ed8, pressed 0x198f58).
static const int32_t s_A1MainMenuButtonRects[8][4] = {
    {112, 64, 212, 136}, {84, 88, 236, 148},  {84, 236, 236, 152},  {112, 276, 212, 136},
    {320, 60, 212, 140}, {324, 88, 236, 148}, {324, 236, 236, 152}, {324, 276, 208, 136},
};
static const int32_t s_A1MainMenuPressedRects[8][4] = {
    {116, 64, 208, 138}, {88, 88, 236, 152},  {88, 236, 236, 152},  {116, 272, 208, 140},
    {320, 64, 212, 140}, {324, 88, 232, 152}, {324, 236, 236, 152}, {320, 272, 212, 140},
};

static bool HasA1LocaleMainMenu() {
    const char* lang = tangar_cfg::z_russian ? "ru" : "en";
    std::string path = StrFormat("data\\a1\\locale\\%s\\graphics\\mainmenu\\menu_.bmp", lang);
    return FsIsRegularFile(path.c_str());
}

static bool UseA1MainMenu() {
    if (!tangar_cfg::IsA1Menu()) {
        return false;
    }
    return HasA1LocaleMainMenu() || FsIsRegularFile("data\\a1\\main\\graphics\\mainmenu\\menu_.bmp");
}

char g_EmptyStrLoadHint[4]; //659a4c "" hint string of the mission-failed load button
char g_EmptyStrRetryHint[4]; //659a50 "" hint string of the mission-failed retry button

// Statics for VisStartGame::Draw (659514-659534 in the binary).
static uint8_t startgame_init_flags = 0;    // 659514 init-done flags for the three timestamps/delays below
static uint32_t startgame_blind_delay = 0;  // 659528 delay before the next blind-spawn event (ms)
static uint32_t startgame_blind_ts = 0;     // 65954C blind animation timestamp
static uint32_t startgame_frame_ts = 0;     // 659534 frame throttle timestamp

// Statics for VisStartGame::DrawTipsHighlight (65951C-659554, 62CCFC-62CD00 in the binary).
static uint8_t startgame_tips_init_flags = 0;     // 65951C init-done flags for the two timestamps below
static uint32_t startgame_tips_show_ts = 0;       // 659524 timestamp when the cursor entered the current hotspot
static uint32_t startgame_tips_frame_ts = 0;      // 65952C timestamp of the last highlight frame advance
static uint32_t startgame_tips_frame = 0;         // 659554 current highlight animation frame
static int32_t startgame_tips_last_hotspot = -1;  // 62CCFC hotspot id the highlight is currently locked to

const int32_t VisStartGame::PortraitPlayerTypes[4] = {0, 2, 3, 1};

// 4dceba (client: 4e183d)
VisListBoxDiplomacy::~VisListBoxDiplomacy() {
    delete this->enemy_radios;
    delete this->ally_radios;
    delete this->mute_radios;
    delete this->see_radios;
}


// 4dc9fb (client: 4e137e)
VisListBoxDiplomacy::VisListBoxDiplomacy(int32_t _id, const RECT& r, std::vector<DiplomacyEntry*>* _diplomacy, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _entry_height)
: VisListBox(_id, r, _font, _clr1, _clr2, -1, nullptr) {
    this->diplomacy = _diplomacy;
    if (_entry_height == 0) {
        _entry_height = this->entry_height;
    }
    if ((uint32_t)_entry_height <= 0x18) {
        _entry_height = 0x18;
    }
    // long_dip.txt (4e13ff): compact diplomacy row spacing (+8 -> +1)
    this->entry_height_full = _entry_height + 1;
    this->num_vis_entry = this->rect.Height() / this->entry_height_full;

    this->enemy_radios = new std::vector<VisCheckBoxGroup*>();
    this->ally_radios = new std::vector<VisCheckBoxGroup*>();
    this->see_radios = new std::vector<VisCheckBoxGroup*>();
    this->mute_radios = new std::vector<VisCheckBoxGroup*>();

    int32_t count = IntSize(*this->diplomacy);
    this->enemy_radios->resize(count);
    this->ally_radios->resize(count);
    this->see_radios->resize(count);
    this->mute_radios->resize(count);

    const bool lock_campaign_diplo = ActiveCampaign().client_synced;
    for (int32_t i = 0; i < count; i++) {
        DiplomacyEntry* entry = (*this->diplomacy)[i];

        VisCheckBoxGroup* radio = new VisCheckBoxGroup(i, 0, 0, 0, 0, _font, _clr1, nullptr);
        (*this->enemy_radios)[i] = radio;
        radio->AddEntry(" ");
        radio->ReadData(&entry->enemy);
        if (lock_campaign_diplo) {
            radio->ChangeFlags(FLAG_ENABLED, false);
        }
        this->AddChild(radio);

        radio = new VisCheckBoxGroup(i + count, 0, 0, 0, 0, _font, _clr1, nullptr);
        (*this->ally_radios)[i] = radio;
        radio->AddEntry(" ");
        radio->ReadData(&entry->ally);
        if (lock_campaign_diplo) {
            radio->ChangeFlags(FLAG_ENABLED, false);
        }
        this->AddChild(radio);

        radio = new VisCheckBoxGroup(i + count * 2, 0, 0, 0, 0, _font, _clr1, nullptr);
        (*this->see_radios)[i] = radio;
        radio->AddEntry(" ");
        radio->ReadData(&entry->see);
        if (lock_campaign_diplo) {
            radio->ChangeFlags(FLAG_ENABLED, false);
        }
        this->AddChild(radio);

        radio = new VisCheckBoxGroup(i + count * 3, 0, 0, 0, 0, _font, _clr1, nullptr);
        (*this->mute_radios)[i] = radio;
        radio->AddEntry(" ");
        radio->ReadData(&entry->mute);
        this->AddChild(radio);
    }

    this->UpdateRadioPositions(0);
}


// 4dd1b2 (client: 4e1b35)
void VisListBoxDiplomacy::WriteRadioState() {
    this->diplomacy->resize(IntSize(*this->enemy_radios));
    for (int32_t i = 0; i < IntSize(*this->enemy_radios); i++) {
        DiplomacyEntry* entry = (*this->diplomacy)[i];
        (*this->enemy_radios)[i]->WriteData(&entry->enemy);
        (*this->ally_radios)[i]->WriteData(&entry->ally);
        (*this->see_radios)[i]->WriteData(&entry->see);
        (*this->mute_radios)[i]->WriteData(&entry->mute);
    }
}


// 4dd2c7 (client: 4e1c4a)
void VisListBoxDiplomacy::UpdateScrollBar() {
    if (this->parent == nullptr) {
        return;
    }

    this->num_vis_entry = this->rect.Height() / this->entry_height_full;
    int32_t content_height = this->entry_height_full * IntSize(*this->diplomacy);
    int32_t height = this->rect.Height();
    if (content_height <= height) {
        return;
    }

    if (this->scrollbox_id < 0) {
        this->rect.right -= 0x1A;
        this->scrollbox_id = IntSize(this->parent->childs) + 1;
        VisScrollBar* scrollbar = new VisScrollBar(this->scrollbox_id, this->rect.right, this->rect.top, this->rect.right + 0x18, this->rect.bottom, nullptr);
        this->parent->AddChild(scrollbar);
    } else {
        VisScrollBar* scrollbar = (VisScrollBar*)this->FindChild(this->scrollbox_id);
        scrollbar->SetPos(this->selected_index, IntSize(*this->diplomacy));
    }
}


// 4dd424 (client: 4e1da7)
void VisListBoxDiplomacy::RestoreRect() {
    if (this->scrollbox_id >= 0) {
        this->rect.right += 0x1A;
    }
}


// 445bcb (client: 44829c)
VisDiplomacy::VisDiplomacy(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::vector<DiplomacyEntry*>* _payload)
: VisMessageBox(_id, l, t, r, b, *(std::vector<DiplomacyEntry*>**)_payload, txt_dialogs.GetLine(0x4F), 1, txt_dialogs.GetLine(0x91)) {
    this->diplomacy = (std::vector<DiplomacyEntry*>**)_payload;
}


// 445d18 (client: 4483e9)
VisDiplomacy::~VisDiplomacy() {
}


// 445d34 (client: 448405)
void VisDiplomacy::ReadData(const void* buf) {
    this->diplomacy = (std::vector<DiplomacyEntry*>**)buf;

    VisListBoxDiplomacy* old_listbox = (VisListBoxDiplomacy*)this->FindChild(2);
    int32_t old_vis_start = 0;
    int32_t old_selected = -1;
    if (old_listbox != nullptr) {
        old_vis_start = old_listbox->vis_start_index;
        old_selected = old_listbox->selected_index;
        if (old_listbox->scrollbox_id >= 0) {
            this->DestroyChildById(old_listbox->scrollbox_id);
        }
    }
    old_listbox->RestoreRect();
    Rect rc = old_listbox->GetRect();
    this->DestroyChild(old_listbox);

    VisListBoxDiplomacy* listbox = new VisListBoxDiplomacy(2, rc, *this->diplomacy, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0);

    this->cursor_over_obj_last = nullptr;
    this->cursor_over_obj = nullptr;
    this->last_focus_obj = nullptr;
    this->focus_obj = nullptr;

    this->AddChild(listbox);
    listbox->UpdateScrollBar();
    listbox->SetCaptionLabel((VisLabel*)this->FindChild(-1));
    const int32_t btn_ids[3] = {5, 6, 4};
    for (int32_t i = 0; i < 3; i++) {
        CVisualObject* dobj = this->FindChild(btn_ids[i]);
        if (dobj != nullptr) {
            listbox->SetDownObj(dobj);
        }
    }
    if (old_vis_start > 0 && IntSize(*listbox->diplomacy) > listbox->num_vis_entry) {
        listbox->SelectItem(old_vis_start);
    }
    if (old_selected >= 0 && old_selected < IntSize(*listbox->diplomacy)) {
        listbox->selected_index = old_selected;
    }
}


// 445c2e (client: 4482ff)
CVisualObject* VisDiplomacy::CreateContent(const void* data, const RECT& r) {
    ((RECT&)r).top = 0x50;

    VisListBoxDiplomacy* listbox = new VisListBoxDiplomacy(2, r, (std::vector<DiplomacyEntry*>*)data, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0);
    this->AddChild(listbox);
    listbox->UpdateScrollBar();

    listbox->SetCaptionLabel((VisLabel*)this->FindChild(-1));
    return listbox;
}


// 44e875 (client: 451b9a)
VisMissionFailed::VisMissionFailed(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::string& _txt)
    : VisMessageBoxWithList(_id, l, t, r, b, _txt.c_str(), TxtFile::AllLines[0x8D], 0xFFFF) {
}

// 450b30 (client: 454830) - (this address is the deleting dtor ??_G; the real dtor 450B30 only calls the base dtor)
VisMissionFailed::~VisMissionFailed() = default;

// 44e8ca (client: 451bef)
void VisMissionFailed::OnCreate() {
    VisMessageBox::OnCreate();
    this->rect.bottom += 0x40;

    Rect retry_rect(this->rect.Width() / 8, this->rect.Height() - 0x60, this->rect.Width() * 7 / 8, this->rect.Height() - 0x48);
    Rect load_rect(this->rect.Width() / 8, this->rect.Height() - 0x48, this->rect.Width() * 7 / 8, this->rect.Height() - 0x30);

    VisButton* retry_btn = new VisButton(4, retry_rect, txt_dialogs.GetLine(0x2C), g_font1, nullptr, 0x445, 0, g_EmptyStrLoadHint);
    this->AddChild(retry_btn);
    VisButton* load_btn = new VisButton(5, load_rect, txt_dialogs.GetLine(0x23), g_font1, nullptr, 0x446, 0, g_EmptyStrRetryHint);
    this->AddChild(load_btn);

    this->SetUpObj(this->FindChild(4));
    if (AppHasAnySaveFile() == 0) {
        load_btn->ChangeFlags(FLAG_ENABLED, false);
    }
}

// 44eabb (client: 451de0)
VisCutScenesDlg::VisCutScenesDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::vector<std::string>& _payload)
    : VisMessageBox(_id, l, t, r, b, (const void*)&_payload, nullptr, 1, txt_dialogs.GetLine(0x99)) {
}

// 450b80 (client: 454880) - (this address is the deleting dtor ??_G; the real dtor 450B80 only calls the base dtor)
VisCutScenesDlg::~VisCutScenesDlg() = default;

// 44eb08 (client: 451e2d)
CVisualObject* VisCutScenesDlg::CreateContent(const void* data, const RECT& r) {
    RECT& rect = const_cast<RECT&>(r);
    rect.right -= 0x18;

    VisListBox* list = new VisListBox(2, r, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 0x29B, nullptr);
    list->ReadData(&data);
    list->SetSelectedIndex(g_SelCutsceneIndex);
    this->AddChild(list);

    VisScrollBar* scrollbar = new VisScrollBar(0x29B, rect.right, rect.top, rect.right + 0x18, rect.bottom, nullptr);
    this->AddChild(scrollbar);

    return list;
}


// 445cf1 (client: 4483c2)
void VisDiplomacy::OnResult(int32_t code) {
    if (code == VIS_MSG_HIDE_SCREEN) {
        ((VisListBoxDiplomacy*)this->FindChild(2))->WriteRadioState();
    }
}


std::string FormatQuestDescription(MainWindow* main_wnd, Quest* quest, const std::string& unit_name, bool include_progress) {
    std::string area_name;
    std::string building_name;
    CGameObject* landmark;
    if (MapLookup(main_wnd->vis_map_context->objects, quest->GetLandmarkId().building_id, landmark)) {
        building_name = txt_building.GetLine(landmark->typeId - 1);
        int32_t cell_x = ((landmark->tileX - 8) * 5) / (main_wnd->vis_map_context->map_width - 0x10);
        int32_t cell_y = ((landmark->tileY - 8) * 5) / (main_wnd->vis_map_context->map_height - 0x10);
        area_name = TxtFile::AllLines[cell_x + 0x13D + cell_y * 5];
    }

    std::string quest_text;
    switch (quest->Kind()) {
    case Quest::KIND_KILL_MOB:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], unit_name.c_str(), area_name.c_str(), building_name.c_str());
        break;
    case Quest::KIND_KILL_N:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], quest->GetLimit(), unit_name.c_str());
        if (include_progress && quest->progress != Quest::PROGRESS_UNKNOWN) {
            quest_text += StrFormat(" (%u/%u)", quest->progress, quest->GetLimit());
        }
        break;
    case Quest::KIND_KILL_GROUP:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], area_name.c_str(), building_name.c_str());
        break;
    case Quest::KIND_ESCORT:
    case Quest::KIND_DELIVER_ITEM:
    case Quest::KIND_KILL_INN_DEFENDERS:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], area_name.c_str());
        break;
    case Quest::KIND_DELIVER_MAIL:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], quest->GetLimit() / 0x3C0, (quest->GetLimit() >> 4) % 0x3C, area_name.c_str());
        break;
    case Quest::KIND_RAISE_ZOMBIES:
    case Quest::KIND_RAISE_SKELETONS:
    case Quest::KIND_RAISE_GHOSTS:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], quest->GetLimit());
        break;
    case Quest::KIND_INTERCEPT_UNIT:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C], unit_name.c_str());
        break;
    case Quest::KIND_INTERCEPT_GROUP:
        quest_text = StrFormat(TxtFile::AllLines[quest->Kind() + 0x11C]);
        break;
    default:
        break;
    }
    return quest_text;
}

namespace {

void PopulateSaveGameList(HintedListBox* list,
                          std::vector<std::string>& file_names,
                          std::vector<std::string>& save_times,
                          int32_t include_autosave) {
    std::vector<DirEntry> files;
    AppFindSavesList(&files, include_autosave);

    for (int32_t i = 0; i < IntSize(files); i++) {
        DirEntry* inf = &files[i];
        FILE* f = fopen(inf->filename.c_str(), "rb");
        if (f == nullptr) {
            continue;
        }

        uint32_t headers[2] = {};
        if (fread(headers, 4, 2, f) == 2 && headers[0] == save_file::SAV_MAGIC) {
            fseek(f, headers[1], SEEK_SET);

            char savename[257] = {};
            fread(savename, 1, 256, f);
            savename[256] = 0;

            list->AddItem(savename);
            file_names.push_back(inf->filename);

            std::tm t = FileTimeToDateTime(inf->last_write_time).ToLocalTm();
            std::string str = StrFormat("%s  %02d.%02d.%d  %02d:%02d:%02d",
                                        savename, t.tm_mday, t.tm_mon + 1, t.tm_year + 1900,
                                        t.tm_hour, t.tm_min, t.tm_sec);
            save_times.push_back(str);
        } else {
            inf->filename.clear(); // disable this save
        }

        fclose(f);
        g_mousept.Update(); // do not freeze
    }
}

} // namespace

// 445173 (client: 447841)
QuestObjectivesHeaderDialogVisualObject::QuestObjectivesHeaderDialogVisualObject(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisMessageBoxWithList(_id, l, t, r, b, g_MissionBriefing.c_str(), txt_dialogs.GetLine(68), 0xffff)
{}

// 4451e1 (client: 4478af)
void QuestObjectivesHeaderDialogVisualObject::OnCreate() {
    VisMessageBox::OnCreate();

    std::vector<std::string> sarr;

    Rect r(0, 0, this->rect.Width() - 128, 480);
    int32_t pos = this->FindChild(2)->GetRect().bottom + 16;

    for (int i = 0; i < IntSize(g_MissionSubjs); i++) {
        sarr = g_font1->StringArrayForRect(r, g_MissionSubjs[i].c_str());

        Rect opos(48, pos - 3, 72, pos + 21);
        uint8_t bits = ScenarioGetVar(752 + i);
        if (bits) {
            uint16_t* colorsh = nullptr;
            CGameBitmap* bitmap = nullptr;
            VisBitmap* vis_bitmap = nullptr;

            if (bits & 2) {
                colorsh = clrsh_ShockingBlack;
                bitmap = new CSprite256("graphics\\interface\\subobj.256");
                bitmap->ResetPalette(1, 1, 0);
                vis_bitmap = new VisBitmap(pos + 1, opos, bitmap, 11);
            } else if (bits & 4) {
                colorsh = clrsh_CoralRed;
                bitmap = new CSprite256("graphics\\interface\\subobj.256");
                bitmap->ResetPalette(1, 1, 0);
                vis_bitmap = new VisBitmap(pos + 1, opos, bitmap, 12);
            } else if (bits & 1) {
                colorsh = clrsh_TechBlack;
                bitmap = new CSprite256("graphics\\interface\\subobj.256");
                bitmap->ResetPalette(1, 1, 0);
                vis_bitmap = new VisBitmap(pos + 1, opos, bitmap, 10);
            }

            this->AddChild(new VisMultiText(pos, 80, pos, this->rect.Width() - 48, pos + IntSize(sarr) * (g_font1->GetHeight() + 4), g_MissionSubjs[i].c_str(), g_font1, colorsh, 0));
            if (vis_bitmap) {
                this->AddChild(vis_bitmap);
            }

            int32_t dy = 10 + IntSize(sarr) * (g_font1->GetHeight() + 4);
            pos += dy;
            this->rect.bottom += dy;
        }
    }

    this->rect.bottom += 40;
    VisWindow::UpdateWinRect();

    int32_t rh = this->rect.Height();
    int32_t rw = this->rect.Width();

    const bool has_campaign_dialogs = ActiveCampaign().client_synced &&
        !ActiveCampaign().client_is_city &&
        !ActiveCampaign().client_mission_dialogs.empty();
    if (has_campaign_dialogs) {
        const char* dlg_label = tangar_locale::GetSettingsString("mission_dialogs", "Mission dialogs");
        Rect dr(rw / 2 - 180, rh - 60, rw / 2 - 10, rh - 36);
        this->AddChild(new VisButton(10, dr, dlg_label, g_font1, nullptr, 0x448, 0, ""));
        Rect cr(rw / 2 + 10, rh - 60, rw / 2 + 130, rh - 36);
        this->AddChild(new VisButton(4, cr, txt_dialogs.GetLine(0), g_font1, nullptr, 0x445, 0, "")); //accept
    } else {
        Rect cr(rw / 2 - 48, rh - 60, rw / 2 + 48, rh - 36);
        this->AddChild(new VisButton(4, cr, txt_dialogs.GetLine(0), g_font1, nullptr, 0x445, 0, "")); //accept
    }
}

int32_t QuestObjectivesHeaderDialogVisualObject::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == 0x448) {
        VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        GetMainWindow()->PostMessage(MAIN_MSG_SHOW_MISSION_DIALOGS, 0, 0);
        return 1;
    }
    return VisMessageBoxWithList::MsgProc(msg, wparam, lparam);
}

VisMissionDialogs::VisMissionDialogs(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisWindow(_id, l, t, r, b, nullptr) {
    this->page = 0;
}

VisMissionDialogs::~VisMissionDialogs() {
}

void VisMissionDialogs::OnCreate() {
    VisWindow::UpdateWinRect();
    this->RebuildPage();
}

void VisMissionDialogs::RebuildPage() {
    this->RemoveAllChilds();
    this->cursor_over_obj_last = nullptr;
    this->cursor_over_obj = nullptr;
    this->last_focus_obj = nullptr;
    this->focus_obj = nullptr;

    const auto& dialogs = ActiveCampaign().client_mission_dialogs;
    const int32_t per_page = 8;
    int32_t total = IntSize(dialogs);
    int32_t total_pages = (total > 0) ? ((total + per_page - 1) / per_page) : 1;
    if (this->page < 0) {
        this->page = 0;
    }
    if (this->page >= total_pages) {
        this->page = total_pages - 1;
    }

    int32_t rw = this->rect.Width();
    int32_t rh = this->rect.Height();

    const char* title = tangar_locale::GetSettingsString("mission_dialogs", "Mission dialogs");
    this->AddChild(new VisLabel(1, 32, 22, rw - 32, 46, title, g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER));

    int32_t start = this->page * per_page;
    int32_t end = (std::min)(start + per_page, total);
    int32_t y = 56;
    for (int32_t i = start; i < end; i++) {
        const CampaignMissionDialogEntry& entry = dialogs[i];
        std::string caption = entry.unread ? ("(!) " + entry.title) : entry.title;
        uint16_t* clr = entry.unread ? p_clrsh_Gold : nullptr;
        Rect br(36, y, rw - 36, y + 26);
        this->AddChild(new VisButton(100 + i, br, caption.c_str(), g_font1, clr, 0x5000 + i, 0, ""));
        y += 30;
    }

    int32_t btn_y = rh - 54;
    if (total_pages > 1) {
        VisButton* prev_btn = new VisButton(2, Rect(36, btn_y, 84, btn_y + 24), "<", g_font1, nullptr, 0x4F01, 0, "");
        if (this->page <= 0) {
            prev_btn->ChangeFlags(FLAG_ENABLED, false);
        }
        this->AddChild(prev_btn);

        VisButton* next_btn = new VisButton(3, Rect(rw - 84, btn_y, rw - 36, btn_y + 24), ">", g_font1, nullptr, 0x4F02, 0, "");
        if (this->page >= total_pages - 1) {
            next_btn->ChangeFlags(FLAG_ENABLED, false);
        }
        this->AddChild(next_btn);
    }

    Rect close_rc(rw / 2 - 56, btn_y, rw / 2 + 56, btn_y + 24);
    VisButton* close_btn = new VisButton(4, close_rc, txt_dialogs.GetLine(0), g_font1, nullptr, 0x4F00, 0, "");
    close_btn->ChangeFlags(FLAG_DEFAULT_BUTTON, true);
    this->AddChild(close_btn);
    this->Redraw();
}

int32_t VisMissionDialogs::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == 0x4F00) {
        VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        return 1;
    }
    if (msg == 0x4F01) {
        if (this->page > 0) {
            this->page--;
            this->RebuildPage();
        }
        return 1;
    }
    if (msg == 0x4F02) {
        this->page++;
        this->RebuildPage();
        return 1;
    }
    if (msg >= 0x5000 && msg < 0x5800) {
        int32_t idx = static_cast<int32_t>(msg - 0x5000);
        auto& dialogs = ActiveCampaign().client_mission_dialogs;
        if (idx >= 0 && idx < IntSize(dialogs)) {
            uint32_t ev_id = dialogs[idx].event_id;
            dialogs[idx].unread = false;
            VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
            GetMainWindow()->PostMessage(MAIN_MSG_OPEN_MISSION_DIALOG, ev_id, 0);
            return 1;
        }
        return 1;
    }
    return VisWindow::MsgProc(msg, wparam, lparam);
}

int32_t VisMissionDialogs::OnKeyDown(uint32_t wparam) {
    if (wparam == VK_ESCAPE) {
        return VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
    }
    return VisWindow::OnKeyDown(wparam);
}


// 4e2f76 (client: 4e78fa)
void VisQuestStatus::Draw() {
    MainWindow* main_wnd = GetMainWindow();
    QuestMap* quest_map = main_wnd->vis_map_context->quest_map;

    this->rect.bottom = this->rect.top + 0x48 + quest_map->GetQuestCount() * 0x20;

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    screen_rect.right -= 8;
    screen_rect.bottom -= 8;

    {
    RenderScope scope(RenderLayer::Gui);

    gfx_interface_lm->DrawBrightened(screen_rect.right - 0x18, screen_rect.top + 8, 0xC, 6, 0);
    gfx_interface_lm->DrawBrightened(screen_rect.left + 8, screen_rect.bottom - 0x18, 0xF, 6, 0);
    gfx_interface_lm->DrawBrightened(screen_rect.right - 0x18, screen_rect.bottom - 0x18, 0x11, 6, 0);
    for (int32_t i = 0; i < (screen_rect.Width() - 0x40) / 0x30; i++) {
        gfx_interface_lm->DrawBrightened(screen_rect.left + 0x28 + i * 0x30, screen_rect.bottom - 0x18, 0x10, 6, 0);
    }
    for (int32_t i = 0; i < (screen_rect.Height() - 0x40) / 0x20; i++) {
        gfx_interface_lm->DrawBrightened(screen_rect.right - 0x18, screen_rect.top + 0x28 + i * 0x20, 0xE, 6, 0);
    }

    gfx_interface_lm->Draw(screen_rect.left, screen_rect.top, 0xA, 0, 0);
    gfx_interface_lm->Draw(screen_rect.right - 0x20, screen_rect.top, 0xC, 0, 0);
    gfx_interface_lm->Draw(screen_rect.left, screen_rect.bottom - 0x20, 0xF, 0, 0);
    gfx_interface_lm->Draw(screen_rect.right - 0x20, screen_rect.bottom - 0x20, 0x11, 0, 0);
    for (int32_t i = 0; i < (screen_rect.Width() - 0x40) / 0x30; i++) {
        gfx_interface_lm->Draw(screen_rect.left + 0x20 + i * 0x30, screen_rect.top, 0xB, 0, 0);
        gfx_interface_lm->Draw(screen_rect.left + 0x20 + i * 0x30, screen_rect.bottom - 0x20, 0x10, 0, 0);
    }
    for (int32_t i = 0; i < (screen_rect.Height() - 0x40) / 0x20; i++) {
        gfx_interface_lm->Draw(screen_rect.left, screen_rect.top + 0x20 + i * 0x20, 0xD, 0, 0);
        gfx_interface_lm->Draw(screen_rect.right - 0x20, screen_rect.top + 0x20 + i * 0x20, 0xE, 0, 0);
    }
    for (int32_t i = 0; i < (screen_rect.Width() - 0x40) / 0x30; i++) {
        for (int32_t j = 0; j < (screen_rect.Height() - 0x40) / 0x20; j++) {
            gfx_interface_lm->Draw(screen_rect.left + 0x20 + i * 0x30, screen_rect.top + 0x20 + j * 0x20, 9, 0, 0);
        }
    }

    int32_t col_x = this->rect.left + 0x20;
    int32_t row_y = this->rect.top + 0x28;

    if (quest_map->GetQuestCount() != 0) {
        g_font2->DrawTextWithShadow(this->rect.left + this->rect.Width() / 2, row_y - 0xE, TxtFile::AllLines[0x156], CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 1);
    } else {
        g_font2->DrawTextWithShadow(this->rect.left + this->rect.Width() / 2, row_y - 0xE, TxtFile::AllLines[0x157], CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 1);
    }

    auto quest_it = quest_map->quests_map.begin();
    uint32_t quest_key;
    Quest* quest;
    while (quest_it != quest_map->quests_map.end()) {
        auto _cur_quest_it = quest_it++; quest_key = _cur_quest_it->first; quest = _cur_quest_it->second;

        bool is_shown = (
            main_wnd->vis_map_context->quest_some_id_2 == quest->GetQuestId() ||
            main_wnd->vis_map_context->quest_landmark_some_id == quest->GetQuestId() ||
            main_wnd->vis_map_context->quest_building_some_id == quest->GetQuestId() ||
            main_wnd->vis_map_context->quest_some_id == quest->GetQuestId()
        );

        if (is_shown) {
            FillRectBrightness(col_x + 0x16, row_y - 2, col_x + this->rect.Width() - 0x46, row_y + 0x18, 4);
        }

        std::string unit_name;
        switch (quest->Kind()) {
        case Quest::KIND_KILL_MOB:
        case Quest::KIND_ESCORT:
        case Quest::KIND_INTERCEPT_UNIT: {
            CGameObject* obj;
            if (MapLookup(main_wnd->vis_map_context->objects, (uint16_t)quest->GetObj(), obj)) {
                CUnit* unit = (CUnit*)obj;
                if ((unit->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0) {
                    if (unit->typeId < unit_type::zombie || unit->typeId > unit_type::merc_troll) {
                        unit_name = StrFormat("%s[%d]", txt_unitname.GetLine(unit->typeId), unit->face);
                    } else {
                        unit_name = txt_unitname.GetLine(unit->typeId);
                    }
                } else {
                    unit_name = txt_npcnames.GetLine(unit->serverId - 1);
                }
            }
            break;
        }
        case Quest::KIND_KILL_N: {
            if ((quest->GetObj() & 0xFF) < 0x52 || (quest->GetObj() & 0xFF) > 0x66) {
                unit_name = StrFormat("%s[%d]", txt_unitname.GetLine(quest->GetObj() & 0xFF), quest->GetObj() >> 8);
            } else {
                unit_name = txt_unitname.GetLine(quest->GetObj() & 0xFF);
            }
            break;
        }
        default:
            break;
        }

        std::string quest_text = FormatQuestDescription(main_wnd, quest, unit_name, true);

        Rect text_rect(Point(col_x + 0x18, row_y), Size(this->rect.Width() - 0x60, 0x20));

        uint16_t* clr = clrsh_TechBlack;
        int32_t icon_index = 0xA;
        if (quest->quest_data.state == Quest::STATE_IN_WORK) {
            clr = clrsh_TechBlack;
            icon_index = 0;
        } else if (quest->quest_data.state == Quest::STATE_COMPLETED) {
            clr = clrsh_ShockingBlack;
            icon_index = 1;
        } else if (quest->quest_data.state == Quest::STATE_FAILED) {
            clr = clrsh_CoralRed;
            icon_index = 2;
        }

        g_font2->DrawTextJustifyInRectShadow(text_rect, quest_text.c_str(), clr, 0xA);
        this->icon->Draw(col_x - 6, row_y - 2, icon_index, 0, 0);

        row_y += 0x20;
    }

    }
}


// 4e4530 (client: 4e9cd0)
int32_t VisQuestStatus::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    return 0;
}


// 4e2e3d (client: 4e77c1)
VisQuestStatus::VisQuestStatus(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {
    this->icon = new CSprite256("graphics\\interface\\subobj.256");
    this->icon->ResetPalette(1, 1, 0);
}


// 4e2ef4 (client: 4e7878)
VisQuestStatus::~VisQuestStatus() {
    delete this->icon;
}


// 4e27cd (client: 4e7151)
void VisTipsDialog::DrawBackground(Rect* rect) {
    Rect r;
    this->ClientRectToScreen(&r, this->rect);

    r.right -= 8;
    r.bottom -= 8;

    Rect tmp;
    GetClipRect(&tmp);
    SetClipRect(*rect);
    {
    RenderScope scope(RenderLayer::Gui);

    gfx_interface_lm->DrawBrightened(r.right - 24, r.top + 8, 0xC, 6, 0);
    gfx_interface_lm->DrawBrightened(r.left + 8, r.bottom - 24, 0xF, 6, 0);
    gfx_interface_lm->DrawBrightened(r.right - 24, r.bottom - 24, 0x11, 6, 0);

    for (int32_t i = 0; i < (r.Width() - 0x40) / 0x30; i++) {
        gfx_interface_lm->DrawBrightened(r.left + 0x28 + i * 0x30, r.bottom - 0x18, 0x10, 6, 0);
    }

    for (int32_t i = 0; i < (r.Height() - 0x40) / 0x20; i++) {
        gfx_interface_lm->DrawBrightened(r.right - 0x18, r.top + 0x28 + i * 0x20, 0xE, 6, 0);
    }

    gfx_interface_lm->Draw(r.left, r.top, 0xA, 0, 0);
    gfx_interface_lm->Draw(r.right - 0x20, r.top, 0xC, 0, 0);
    gfx_interface_lm->Draw(r.left, r.bottom - 0x20, 0xF, 0, 0);
    gfx_interface_lm->Draw(r.right - 0x20, r.bottom - 0x20, 0x11, 0, 0);

    for (int32_t i = 0; i < (r.Width() - 0x40) / 0x30; i++) {
        gfx_interface_lm->Draw(r.left + 0x20 + i * 0x30, r.top, 0xB, 0, 0);
        gfx_interface_lm->Draw(r.left + 0x20 + i * 0x30, r.bottom - 0x20, 0x10, 0, 0);
    }

    for (int32_t i = 0; i < (r.Height() - 0x40) / 0x20; i++) {
        gfx_interface_lm->Draw(r.left, r.top + 0x20 + i * 0x20, 0xD, 0, 0);
        gfx_interface_lm->Draw(r.right - 0x20, r.top + 0x20 + i * 0x20, 0xE, 0, 0);
    }

    for (int32_t i = 0; i < (r.Width() - 0x40) / 0x30; i++) {
        for (int32_t j = 0; j < (r.Height() - 0x40) / 0x20; j++) {
            gfx_interface_lm->Draw(r.left + 0x20 + i * 0x30, r.top + 0x20 + j * 0x20, 9, 0, 0);
        }
    }

    }
    SetClipRect(tmp);
}


// 4e2b73 (client: 4e74f7)
void VisTipsDialog::SetText(const char* text) {
    VisMultiText* mt = (VisMultiText*)this->FindChild(MAP_CHILD_TIPS_TEXT);
    mt->SetText(text);
}


// 4e2b95 (client: 4e7519)
int32_t VisTipsDialog::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    // client 4e7519: the radio id is build-shifted (0xF server, 0x10 client).
    if (msg == VIS_MSG_SET_OPTION && wparam == MAP_CHILD_TIPS_SHOW_RADIO) {
        g_settings.TipsMode = lparam;
    }

    if (msg == 0x100 || msg == VIS_MSG_HIDE_SCREEN || msg == VIS_MSG_CLOSE_SCREEN) {
        return 0;
    }

    if (msg == 0x202) {
        Point pos(lparam & 0xFFFF, lparam >> 0x10);
        this->OnLButtonUp(wparam, pos);
    }

    return VisScreen::MsgProc(msg, wparam, lparam);
}


// 4e2c42 (client: 4e75c6)
int32_t VisTipsDialog::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->drag_entry != nullptr) {
        if ((main_wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
            CVisualObject* obj = main_wnd->vis_root->FindChild(1000);
            if (obj != nullptr) {
                ((VisShop*)obj)->shop_compass->OnLButtonUp(wparam, pos);
                return 1;
            }
        } else {
            if (main_wnd->dialogsMask == DIALOG_MASK_INGAME) {
                main_wnd->vis_map_context->OnLButtonUp(wparam, pos);
                return 1;
            }
        }
    }
    return 0;
}


// 4e2541 (client: 4e6ec5)
VisTipsDialog::VisTipsDialog(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const char* txt)
: VisScreen(_id, l, t, r, b, nullptr) {
    this->InitTipsDialog(l, t, r, b, txt);
}

// 4e25c1 (client: 4e6f45)
void VisTipsDialog::InitTipsDialog(int32_t l, int32_t t, int32_t r, int32_t b, const char* txt) {
    VisMultiText* multitext = new VisMultiText(MAP_CHILD_TIPS_TEXT, 0x14, 0x18, this->rect.Width() - 0x1C, this->rect.Height() - 0x24, txt, g_font2, clrsh_DullGold, 0);
    this->AddChild(multitext);

    VisButton* ok_btn = new VisButton(MAP_CHILD_TIPS_OK_BUTTON, this->rect.Width() - 0x78, this->rect.Height() - 0x28, this->rect.Width() - 0x28, this->rect.Height() - 0x16, TxtFile::AllLines[0x7F], g_font2, clrsh_DullGold, 0x45A, 0, nullptr);
    this->AddChild(ok_btn);

    VisServerScreenRadio* radio = new VisServerScreenRadio(MAP_CHILD_TIPS_SHOW_RADIO, 0x28, this->rect.Height() - 0x28, this->rect.Width() - 0x7C, this->rect.Height() - 0x18, g_font2, clrsh_DullGold, nullptr);
    radio->AddEntry(TxtFile::AllLines[0x80]);
    this->AddChild(radio);

    int32_t selected = 1;
    radio->ReadData(&selected);
}

// 4e4510 (client: 4e98b0)
VisTipsDialog::~VisTipsDialog() {
}

// 440f23 (client: 44338a)
IngameMenu::IngameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, uint32_t unk, const Rect& _r)
: VisMenuWnd(_id, l, t, r, b, _bitmap, unk, _r) {
    MainWindow* mwnd = GetMainWindow();

    const bool is_campaign = (mwnd->sessionMode != SESSION_LOCAL_BATTLE) &&
        (ActiveCampaign().client_synced ||
         (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
          mwnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN));

    MenuButton* btn = nullptr;
    if (is_campaign) {
        if (ActiveCampaign().client_synced && ActiveCampaign().client_is_city) {
            // "Start Mission" (opens Global Map in town)
            btn = new MenuButton(1, TxtFile::AllLines[0xED], g_font1, 0, MAIN_MSG_CAMPAIGN_OPEN_GLOBAL_MAP, 'M', "");
            this->AddElement(btn, 30);
        } else {
            // Victory! (enabled for main player once mission objectives are complete)
            btn = new MenuButton(1, txt_dialogs.GetLine(43), g_font1, 0, MAIN_MSG_CAMPAIGN_VICTORY, 'V', "");
            const bool can_victory = ActiveCampaign().client_synced &&
                !ActiveCampaign().client_is_city &&
                ActiveCampaign().client_mission_complete &&
                mwnd->vis_map_context != nullptr &&
                mwnd->vis_map_context->my_main_unit != nullptr &&
                ActiveCampaign().client_main_player_id == mwnd->vis_map_context->my_main_unit->index;
            if (!can_victory) {
                btn->ChangeFlags(FLAG_ENABLED, false);
            }
            this->AddElement(btn, 30);
        }

        // Diplomacy (shows players and who is the campaign main player)
        btn = new MenuButton(7, txt_dialogs.GetLine(76), g_font1, 0, 0x43c, 'D', "");
        this->AddElement(btn, 30);

        // Make camp (available directly from the ESC menu in campaign mode)
        btn = new MenuButton(9, txt_patch.GetLine(208), g_font1, 0, 0x41d, 'C', "");
        this->AddElement(btn, 30);
    } else {
        //Save game
        btn = new MenuButton(1, txt_dialogs.GetLine(34), g_font1, 0, 0x41a, 'S', "");

        if (mwnd->sessionMode == SESSION_SINGLEPLAYER || mwnd->sessionMode == SESSION_CLIENT) {
            btn->ChangeFlags(FLAG_ENABLED, false);
        }

        this->AddElement(btn, 30);

        if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
            //Load game
            btn = new MenuButton(2, txt_dialogs.GetLine(35), g_font1, 0, 0x418, 'L', "");

            if (AppHasAnySaveFile() == 0) {
                btn->ChangeFlags(FLAG_ENABLED, false);
            }
        } else {
            //Diplomacy
            btn = new MenuButton(7, txt_dialogs.GetLine(76), g_font1, 0, 0x43c, 'D', "");
        }

        this->AddElement(btn, 30);
    }


    //options
    btn = new MenuButton(3, txt_dialogs.GetLine(36), g_font1, 0, 0x41b, 'O', "");
    this->AddElement(btn, 30);


    //objectives
    if (mwnd->net_session.internet_game == 0 || mwnd->hat_settings.ishat == 0 || mwnd->hat_settings.deathmatch != 3) {
        btn = new MenuButton(5, txt_dialogs.GetLine(38), g_font1, 0, 0x420, 'M', "");
        this->AddElement(btn, 30);
        const bool has_campaign_objectives = is_campaign && ActiveCampaign().client_synced && !ActiveCampaign().client_is_city;
        if (mwnd->sessionMode != SESSION_LOCAL_BATTLE && !has_campaign_objectives) {
            btn->ChangeFlags(FLAG_ENABLED, false);
        }
    } else {
        btn = new MenuButton(5, txt_patch.GetLine(209), g_font1, 0, 0x420, 'C', "");
        this->AddElement(btn, 30);
    }


    //end mission
    btn = new MenuButton(6, txt_dialogs.GetLine(39), g_font1, 0, 0x41c, 'E', "");

    this->AddElement(btn, 30);


    //resume
    btn = new MenuButton(8, txt_dialogs.GetLine(40), g_font1, 0, 0x446, 'R', "");

    this->AddElement(btn, 30);
}



// 43f63c (client: 441aa0)
int32_t LoadGameWindow::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    MainWindow* mwnd = GetMainWindow();

    switch (msg) {
    default:
        return VisScreen::MsgProc(msg, wparam, lparam);

    case VIS_MSG_LIST_ACTIVATE:
    case VIS_MSG_CONFIRM: {
        if (this->selected_index < 0) {
            return VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        }

        std::vector<std::string> arr;
        ((VisListBox*)this->FindChild(3))->WriteData(&arr);

        strcpy(this->out_info->title, arr[this->selected_index].c_str());
        strcpy(this->out_info->filename, this->file_names[this->selected_index].c_str());

        return VisScreen::MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
    }

    case VIS_MSG_SET_OPTION:
        if (wparam == 3) {
            this->selected_index = lparam;
        }
        return 1;

    case VIS_MSG_LIST_SECONDARY: {
        VisListBox* lb = (VisListBox*)this->FindChild(3);
        int32_t idx = lb->GetSelectedIndex();
        if (idx > -1) {
            std::string str = txt_patch.GetLine(50) + lb->GetItem(idx) + txt_patch.GetLine(51); // want to delete save ### ?
            mwnd->vis_msgbox_list = new VisMessageBoxWithList(1, 64, 100, 380, 594, str.c_str(), nullptr, 4);
            mwnd->ModalScreen(mwnd->vis_msgbox_list);
            if (mwnd->vis_msgbox_list->GetCloseCode() == VIS_MSG_BOX_OK) {
                FsRemoveFile(this->file_names[idx].c_str());
                VecRemoveAt(this->file_names, idx);
                VecRemoveAt(this->save_times, idx);

                lb->RemoveItem(idx);
                lb->SelectItem(idx);

                this->MsgProc(VIS_MSG_SET_OPTION, lb->GetId(), lb->GetSelectedIndex());

                if (this->file_names.empty()) {
                    CVisualObject* obj = this->FindChild(4);
                    obj->ChangeFlags(FLAG_ENABLED, false);
                    obj->Redraw();

                    obj = this->FindChild(6);
                    obj->ChangeFlags(FLAG_ENABLED, false);
                    obj->Redraw();
                }

            }
        }
        return 1;
    }

    case VIS_MSG_CANCEL:
        VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        return 1;
    }

    return 1;
}

// 43ed94 (client: 4411f8)
void LoadGameWindow::OnCreate() {

    this->AddChild(new VisLabel(1, 40, 32, this->rect.Width() - 40, 56, txt_dialogs.GetLine(151), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER)); //restore saved game

    VisLabel* caption = new VisLabel(2, 40, 68, this->rect.Width() - 40, 92, txt_dialogs.GetLine(24), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);//saved games
    this->AddChild(caption);

    HintedListBox* list = new HintedListBox(3, 40, 92, this->rect.Width() - 64, 284, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 10, txt_dialogs.GetLine(25)); //select game for restore

    PopulateSaveGameList(list, this->file_names, this->save_times, 1);

    Rect& lr = list->GetRect();
    VisScrollBar* scrl = new VisScrollBar(10, lr.right, lr.top, lr.right + 24, lr.bottom, nullptr);

    this->AddChild(scrl);
    this->AddChild(list);
    list->SetCaptionLabel(caption);
    list->SetHints(&this->save_times);

    Rect local_17c((this->rect.Width() * 3) / 20, lr.bottom + 24, (this->rect.Width() * 7) / 20, lr.bottom + 48);
    Rect local_190((this->rect.Width() * 8) / 20, lr.bottom + 24, (this->rect.Width() * 12) / 20, lr.bottom + 48);
    Rect local_1a0((this->rect.Width() * 13) / 20, lr.bottom + 24, (this->rect.Width() * 17) / 20, lr.bottom + 48);

    VisButton* btn = new VisButton(4, local_17c, txt_dialogs.GetLine(0), g_font1, nullptr, 0x479, 0, txt_dialogs.GetLine(26));
    this->AddChild(btn);

    btn->ChangeFlags(FLAG_DEFAULT_BUTTON, true);

    if (this->file_names.empty()) {
        btn->ChangeFlags(FLAG_ENABLED, false);
    }

    VisButton* btn2 = new VisButton(6, local_190, txt_dialogs.GetLine(157), g_font1, nullptr, 0x475, 0, txt_dialogs.GetLine(158));
    this->AddChild(btn2);

    VisButton* btn3 = new VisButton(5, local_1a0, txt_dialogs.GetLine(1), g_font1, nullptr, 0x47a, 0, txt_dialogs.GetLine(27));
    this->AddChild(btn3);

    btn->SetRightObj(btn3);
    btn->SetLeftObj(btn2);
    btn->SetUpObj(list);
    btn3->SetUpObj(list);
}

// 43ecfb (client: 44115f)
LoadGameWindow::LoadGameWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SaveFileInfo* unk)
: VisWindow(_id, l, t, r, b, _bitmap) {
    this->out_info = unk;
    this->selected_index = 0;
}

// 440726 (client: 442b8d)
int32_t SaveGameWindow::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    MainWindow* mwnd = GetMainWindow();

    switch (msg) {
    default:
        return VisScreen::MsgProc(msg, wparam, lparam);

    case VIS_MSG_LIST_ACTIVATE:
    case VIS_MSG_CONFIRM: {
        if (this->FindChild(4)->TestFlags(FLAG_ENABLED) != 0) {
            char buf[256];
            this->FindChild(1)->WriteData(buf);

            strcpy(this->out_info->title, buf);

            std::vector<std::string> arr;
            ((VisListBox*)this->FindChild(3))->WriteData(&arr);

            for (int i = 1; i < IntSize(arr); i++) {
                if (strcmp(arr[i].c_str(), buf) == 0) {
                    this->selected_index = i;
                    break;
                }
            }

            strcpy(this->out_info->filename, this->file_names[this->selected_index].c_str());

            VisScreen::MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        }
        return 1;
    }

    case VIS_MSG_SET_OPTION:
        if (wparam == 3) {
            this->selected_index = lparam;
            std::vector<std::string> local_158;

            const char* str = "";
            if (this->selected_index >= 1) {
                this->FindChild(3)->WriteData(&local_158);
                str = local_158[this->selected_index].c_str();
            }
            CVisualObject* obj = this->FindChild(1);
            obj->ReadData(str);
            obj->Redraw();
            this->CheckInput();
            return 1;
        } else if (wparam == 1) {
            this->CheckInput();
        }
        return VisScreen::MsgProc(msg, wparam, lparam);

    case VIS_MSG_LIST_SECONDARY: {
        VisListBox* lb = (VisListBox*)this->FindChild(3);
        int32_t idx = lb->GetSelectedIndex();
        if (idx != 0) {
            std::string str = txt_patch.GetLine(50) + lb->GetItem(idx) + txt_patch.GetLine(51); // want to delete save ### ?
            mwnd->vis_msgbox_list = new VisMessageBoxWithList(1, 64, 100, 380, 594, str.c_str(), nullptr, 4);
            mwnd->ModalScreen(mwnd->vis_msgbox_list);
            if (mwnd->vis_msgbox_list->GetCloseCode() == VIS_MSG_BOX_OK) {
                FsRemoveFile(this->file_names[idx].c_str());
                VecRemoveAt(this->file_names, idx);
                VecRemoveAt(this->save_times, idx);

                lb->RemoveItem(idx);
                lb->SelectItem(idx);

                this->MsgProc(VIS_MSG_SET_OPTION, lb->GetId(), lb->GetSelectedIndex());
            }
        }
        return 1;
    }

    case VIS_MSG_CANCEL:
        VisScreen::MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
        return 1;
    }

    return 1;
}

// 43faf4 (client: 441f58)
int __cdecl SaveGameWindow::Compare(void const* a, void const* b) {
    if (*(const int*)a > *(const int*)b) {
        return 1;
    } else if (*(const int*)a < *(const int*)b) {
        return -1;
    }
    return 0;
}

// 43fb2c (client: 441f90)
void SaveGameWindow::OnCreate() {

    this->AddChild(new VisLabel(2, 40, 32, this->rect.Width() - 40, 56, txt_dialogs.GetLine(29), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER));

    VisLabel* caption = new VisLabel(0, 40, 104, this->rect.Width() - 40, 128, txt_dialogs.GetLine(144), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);//saved games
    this->AddChild(caption);

    VisTextBox* textbox = new VisTextBox(1, 40, 68, this->rect.Width() - 40, 92, g_font1, p_clrsh_Black, txt_dialogs.GetLine(30));
    this->AddChild(textbox);

    HintedListBox* list = new HintedListBox(3, 40, 128, this->rect.Width() - 64, 272, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 10, txt_dialogs.GetLine(31)); //saved games

    textbox->SetDownObj(list);

    list->AddItem(this->empty_cell_text);
    this->file_names.push_back("");
    this->save_times.push_back("");

    PopulateSaveGameList(list, this->file_names, this->save_times, 0);

    int next_save_id = 0;
    int sz = IntSize(this->file_names) - 1;
    if (sz >= 1) {
        int* ids = new int[sz];
        for (int i = 0; i < sz; i++) {
            std::string& s = this->file_names[i + 1];
            ids[i] = (s[4] - '0') * 1000 + (s[5] - '0') * 100 + (s[6] - '0') * 10 + (s[7] - '0');
        }
        qsort(ids, sz, sizeof(int), Compare);
        next_save_id = ids[sz - 1] + 1;
        for (int i = 0; i < sz; i++) {
            if (ids[i] != i) {
                next_save_id = i;
                break;
            }
        }
        delete[] ids;
    }

    this->file_names[0] = StrFormat("game%04ld.sav", next_save_id);

    Rect& lr = list->GetRect();
    VisScrollBar* scrl = new VisScrollBar(10, lr.right, lr.top, lr.right + 24, lr.bottom, nullptr);

    this->AddChild(scrl);
    this->AddChild(list);
    list->SetCaptionLabel(caption);
    list->SetHints(&this->save_times);

    Rect local_17c((this->rect.Width() * 3) / 20, lr.bottom + 24, (this->rect.Width() * 7) / 20, lr.bottom + 48);
    Rect local_190((this->rect.Width() * 8) / 20, lr.bottom + 24, (this->rect.Width() * 12) / 20, lr.bottom + 48);
    Rect local_1a0((this->rect.Width() * 13) / 20, lr.bottom + 24, (this->rect.Width() * 17) / 20, lr.bottom + 48);

    VisButton* btn = new VisButton(4, local_17c, txt_dialogs.GetLine(0), g_font1, nullptr, 0x479, 0, txt_dialogs.GetLine(32));
    this->AddChild(btn);

    btn->ChangeFlags(FLAG_DEFAULT_BUTTON, true);

    if (this->file_names.empty()) {
        btn->ChangeFlags(FLAG_ENABLED, false);
    }

    VisButton* btn2 = new VisButtonSaveGame(6, local_190, txt_dialogs.GetLine(157), g_font1, nullptr, 0x475, 0, txt_dialogs.GetLine(158));
    this->AddChild(btn2);

    VisButton* btn3 = new VisButtonSaveGame(5, local_1a0, txt_dialogs.GetLine(1), g_font1, nullptr, 0x47a, 0, txt_dialogs.GetLine(33));
    this->AddChild(btn3);

    btn->SetRightObj(btn3);
    btn->SetLeftObj(btn2);
    btn->SetUpObj(list);
    btn3->SetUpObj(list);

    this->CheckInput();
}

// 43fa42 (client: 441ea6)
SaveGameWindow::SaveGameWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SaveFileInfo* unk)
    : VisWindow(_id, l, t, r, b, _bitmap) {
    this->out_info = unk;
    this->selected_index = 0;
    this->empty_cell_text = txt_dialogs.GetLine(28); //empty cell
}

// 440cc4 (client: 44312b)
void SaveGameWindow::CheckInput() {
    char buf[256];
    this->FindChild(1)->WriteData(buf);

    CVisualObject* obj = this->FindChild(4);
    if (strlen(buf) == 0) {
        obj->ChangeFlags(FLAG_ENABLED, false);
    } else {
        obj->ChangeFlags(FLAG_ENABLED, true);
    }

    obj->Redraw();
}


// 44f5f0 (client: 4532b0)
int32_t VisButtonSaveGame::OnKeyDown(uint32_t wparam) {
    if (this->TestFlags(FLAG_FOCUS) == 0) {
        return 0;
    }
    return VisButton::OnKeyDown(wparam);
}

// 44f5a0 (client: 453260)
VisButtonSaveGame::VisButtonSaveGame(int32_t _id, const RECT& r, const char* _caption, CGameFont* _font, uint16_t* _clr, int32_t _msgid, int32_t _charid, const char* hint)
    : VisButton(_id, r, _caption, _font, _clr, _msgid, _charid, hint) {
}

// 44f650 (client: 453310)
VisButtonSaveGame::~VisButtonSaveGame() {
}


// 443cd7 (client: 4462a9)
int32_t GameOptionsWindow::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    int32_t oldshtfl = g_settings.ShowTimeFlow;

    MainWindow* mwnd = GetMainWindow();
    if (msg == VIS_MSG_HIDE_SCREEN) {
        VisScrollBar::Data dat;
        this->FindChild(2)->WriteData(&dat);
        mwnd->SetSpeed(dat.v);

        if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
            this->FindChild(13)->WriteData(&g_settings.TipsMode);
        } else {
            this->FindChild(13)->WriteData(&g_settings.ClanNames);
        }

        this->FindChild(12)->WriteData(&g_settings.ShowTimeFlow);
        this->FindChild(3)->WriteData(&g_settings.Smoothing);
        this->FindChild(31)->WriteData(&g_Shadows);
        this->FindChild(32)->WriteData(&g_Lightning);
        this->FindChild(33)->WriteData(&g_Animation);

        if (g_Animation == 0) {
            g_Lightning = 0;
        }

        this->FindChild(4)->WriteData(g_settings.pShowAllHitPoints);
        this->FindChild(5)->WriteData(g_settings.pShowFlyingHP);
        this->FindChild(41)->WriteData(&g_MessageColors);

        SetMessageColors(g_MessageColors);

        this->FindChild(7)->WriteData(g_settings.pFormationMode);
        this->FindChild(9)->WriteData(g_settings.pWimpyMode);

        AutoCastSettings acast_cfg(AutoCastSettings::TIER_LOW);

        int32_t sel;
        this->FindChild(141)->WriteData(&sel);

        if (sel == 1) {
            acast_cfg |= AutoCastSettings::TIER_MEDIUM;
        } else if (sel == 2) {
            acast_cfg |= AutoCastSettings::TIER_HIGH;
        }

        this->FindChild(131)->WriteData(&sel);
        if (sel != 0) {
            acast_cfg.own_units = 1;
        }

        this->FindChild(132)->WriteData(&sel);
        if (sel != 0) {
            acast_cfg.allied_units = 1;
        }

        this->FindChild(133)->WriteData(&sel);
        if (sel != 0) {
            acast_cfg.neutral_units = 1;
        }

        g_settings.AutoCasting = acast_cfg.raw;


        mwnd->vis_map_context->SendFormationMode(*g_settings.pFormationMode % 3);
        mwnd->vis_map_context->SendWimpyMode(*g_settings.pWimpyMode % 3);
        mwnd->vis_map_context->SendAutoCastSetting();
    }
    if (g_settings.ShowTimeFlow != oldshtfl) {
        mwnd->vis_map_context->UpdateDayNightCycle(1);
    }

    return VisScreen::MsgProc(msg, wparam, lparam);
}

// 442646 (client: 444c18)
void GameOptionsWindow::OnCreate() {

    MainWindow* mwnd = GetMainWindow();

    this->AddChild( new VisLabel(-1, 40, 20, this->rect.Width() - 40, 40, txt_dialogs.GetLine(150), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER) );

    VisLabel* caption = new VisLabel(1, 40, 56, 232, 80, txt_dialogs.GetLine(50), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddChild(caption);

    VisScrollBar* scrl = new VisScrollBar(2, 40, 84, 232, 108, txt_dialogs.GetLine(51));
    this->AddChild(scrl);

    if (mwnd->sessionMode == SESSION_SINGLEPLAYER) {
        scrl->ChangeFlags(FLAG_ENABLED, false);
    }

    VisScrollBar::Data sd;
    sd.v = *g_settings.pGameSpeed;
    sd.vmax = 8;
    scrl->ReadData(&sd);

    scrl->SetCaptionLabel(caption);

    Rect& scr = scrl->GetRect();

    VisCheckBoxGroup* daych = new VisCheckBoxGroup(12, scr.left, scr.bottom + 12, scr.right, scr.bottom + 36, g_font1, p_clrsh_Black, nullptr);
    daych->AddEntry(txt_dialogs.GetLine(55));
    this->AddChild(daych);

    daych->ReadData(&g_settings.ShowTimeFlow);
    daych->SetUpObj(scrl);

    VisCheckBoxGroup* smooth = new VisCheckBoxGroup(3, scr.left, scr.bottom + 40, scr.right, scr.bottom + 64, g_font1, p_clrsh_Black, nullptr);
    smooth->AddEntry(txt_dialogs.GetLine(53));
    this->AddChild(smooth);

    smooth->ReadData(&g_settings.Smoothing);
    smooth->SetUpObj(daych);

    VisCheckBoxGroup* shd = new VisCheckBoxGroup(31, scr.left, scr.bottom + 68, scr.right, scr.bottom + 92, g_font1, p_clrsh_Black, nullptr);
    shd->AddEntry(txt_patch.GetLine(52));
    this->AddChild(shd);

    shd->ReadData(&g_Shadows);
    shd->SetUpObj(smooth);

    VisCheckBoxGroup* light = new VisCheckBoxGroup(32, scr.left, scr.bottom + 96, scr.right, scr.bottom + 120, g_font1, p_clrsh_Black, nullptr);
    light->AddEntry(txt_patch.GetLine(53));
    this->AddChild(light);

    light->ReadData(&g_Lightning);
    light->SetUpObj(shd);

    VisCheckBoxGroup* anims = new VisCheckBoxGroup(33, scr.left, scr.bottom + 124, scr.right, scr.bottom + 148, g_font1, p_clrsh_Black, nullptr);
    anims->AddEntry(txt_patch.GetLine(54));
    this->AddChild(anims);

    anims->ReadData(&g_Animation);
    anims->SetUpObj(light);

    int ypoint = caption->GetRect().top - 15;

    VisCheckBoxGroup* showhit = new VisCheckBoxGroup(4, scr.right + 48, ypoint, scr.right + 264, ypoint + 24, g_font1, p_clrsh_Black, nullptr);
    showhit->AddEntry(txt_dialogs.GetLine(57));
    this->AddChild(showhit);

    showhit->ReadData(g_settings.pShowAllHitPoints);
    showhit->SetLeftObj(scrl);

    VisCheckBoxGroup* showhp = new VisCheckBoxGroup(5, scr.right + 48, ypoint + 28, scr.right + 264, ypoint + 52, g_font1, p_clrsh_Black, nullptr);
    showhp->AddEntry(txt_dialogs.GetLine(78));
    this->AddChild(showhp);

    showhp->ReadData(g_settings.pShowFlyingHP);
    showhp->SetUpObj(showhit);

    VisCheckBoxGroup* clantips = new VisCheckBoxGroup(13, scr.right + 48, ypoint + 56, scr.right + 264, ypoint + 80, g_font1, p_clrsh_Black, nullptr);

    if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        clantips->AddEntry(txt_dialogs.GetLine(156)); //tips
    } else {
        clantips->AddEntry(txt_dialogs.GetLine(175)); //clans
    }

    this->AddChild(clantips);

    if (mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        clantips->ReadData(&g_settings.TipsMode);
    } else {
        clantips->ReadData(&g_settings.ClanNames);
    }
    clantips->SetUpObj(showhp);


    VisCheckBoxGroup* altclr = new VisCheckBoxGroup(41, scr.right + 48, ypoint + 84, scr.right + 264, ypoint + 108, g_font1, p_clrsh_Black, nullptr);

    altclr->AddEntry(txt_patch.GetLine(87)); //alt color
    this->AddChild(altclr);

    altclr->ReadData(&g_MessageColors);
    altclr->SetUpObj(clantips);


    this->AddChild(new VisLabel(15, 280, caption->GetRect().bottom + 74, 472, caption->GetRect().bottom + 98, txt_dialogs.GetLine(166), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));


    VisCheckBoxGroup* ochar = new VisCheckBoxGroup(131, scr.right + 48, scr.bottom + 68, scr.right + 264, scr.bottom + 92, g_font1, p_clrsh_Black, nullptr);

    ochar->AddEntry(txt_dialogs.GetLine(167)); //own chars
    this->AddChild(ochar);

    AutoCastSettings acast_cfg(static_cast<uint8_t>(g_settings.AutoCasting));
    int32_t aflg = acast_cfg.own_units != 0;
    ochar->ReadData(&aflg);
    ochar->SetUpObj(altclr);


    VisCheckBoxGroup* alli = new VisCheckBoxGroup(132, scr.right + 48, scr.bottom + 96, scr.right + 264, scr.bottom + 120, g_font1, p_clrsh_Black, nullptr);

    alli->AddEntry(txt_dialogs.GetLine(168)); //allies
    this->AddChild(alli);

    aflg = acast_cfg.allied_units != 0;
    alli->ReadData(&aflg);
    alli->SetUpObj(ochar);


    VisCheckBoxGroup* neutral = new VisCheckBoxGroup(133, scr.right + 48, scr.bottom + 124, scr.right + 264, scr.bottom + 148, g_font1, p_clrsh_Black, nullptr);

    neutral->AddEntry(txt_dialogs.GetLine(169)); //neutral
    this->AddChild(neutral);

    aflg = acast_cfg.neutral_units != 0;
    neutral->ReadData(&aflg);
    neutral->SetUpObj(alli);


    VisLabel* lbl = new VisLabel(6, 40, scr.bottom + 156, 208, scr.bottom + 180, txt_dialogs.GetLine(58), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);
    this->AddChild(lbl);

    Rect* lr = &lbl->GetRect();

    //formation
    VisRadioGroup* formation = new VisRadioGroup(7, 40, lr->bottom, 208, lr->bottom + 72, g_font1, p_clrsh_Black, txt_dialogs.GetLine(59));
    formation->AddEntry(txt_dialogs.GetLine(60)); //off
    formation->AddEntry(txt_dialogs.GetLine(61)); //auto
    formation->AddEntry(txt_dialogs.GetLine(62)); //on
    this->AddChild(formation);

    formation->ReadData(g_settings.pFormationMode);
    anims->SetDownObj(formation);


    lr = &lbl->GetRect();

    lbl = new VisLabel(8, lr->right, lr->top, lr->right + 168, lr->bottom, txt_dialogs.GetLine(63), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);
    this->AddChild(lbl);


    lr = &formation->GetRect();

    //autoretreat
    VisRadioGroup* retreat = new VisRadioGroup(9, lr->right, lr->top, lr->right + 168, lr->bottom, g_font1, p_clrsh_Black, txt_dialogs.GetLine(64));
    retreat->AddEntry(txt_dialogs.GetLine(65)); //off
    retreat->AddEntry(txt_dialogs.GetLine(66)); //norm
    retreat->AddEntry(txt_dialogs.GetLine(67)); //panic
    this->AddChild(retreat);

    retreat->ReadData(g_settings.pWimpyMode);

    formation->SetRightObj(retreat);
    retreat->SetUpObj(neutral);
    neutral->SetDownObj(retreat);

    lr = &lbl->GetRect();
    lbl = new VisLabel(151, lr->right, lr->top, lr->right + 168, lr->bottom, txt_dialogs.GetLine(170), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);
    this->AddChild(lbl);

    lr = &retreat->GetRect();
    VisRadioGroup* acast = new VisRadioGroup(141, lr->right, lr->top, lr->right + 168, lr->bottom, g_font1, p_clrsh_Black, txt_dialogs.GetLine(174));
    acast->AddEntry(txt_dialogs.GetLine(171)); //min
    acast->AddEntry(txt_dialogs.GetLine(172)); //mid
    acast->AddEntry(txt_dialogs.GetLine(173)); //max
    this->AddChild(acast);

    aflg = acast_cfg.tier_medium != 0;
    if (acast_cfg.tier_high != 0) {
        aflg = 2;
    }

    acast->ReadData(&aflg);

    acast->SetLeftObj(retreat);
    acast->SetUpObj(neutral);
    neutral->SetDownObj(acast);

    Rect local_30(this->rect.Width() / 7, acast->GetRect().bottom + 8, (this->rect.Width() * 3) / 7, acast->GetRect().bottom + 32);
    Rect local_40((this->rect.Width() * 4) / 7, acast->GetRect().bottom + 8, (this->rect.Width() * 6) / 7, acast->GetRect().bottom + 32);

    VisButton* acpt = new VisButton(10, local_30, txt_dialogs.GetLine(0), g_font1, nullptr, 0x445, 0, "");
    this->AddChild(acpt);
    acpt->ChangeFlags(FLAG_DEFAULT_BUTTON, true);

    VisButton* cncl = new VisButton(11, local_40, txt_dialogs.GetLine(1), g_font1, nullptr, 0x446, 0, "");
    this->AddChild(cncl);

    acpt->SetRightObj(cncl);
}




// 441357 (client: 44387d)
EndGameMenu::EndGameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitm, uint32_t unk, const Rect& _r, int32_t unk2)
 : VisMenuWnd(_id, l, t, r, b, _bitm, unk, _r) {
    MainWindow* mwnd = GetMainWindow();

    MenuButton* btn = nullptr;
    const bool is_hat_campable = ActiveCampaign().client_synced ||
        (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
         (mwnd->hat_settings.deathmatch == 0 || mwnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN));
    if (mwnd->sessionMode == SESSION_SINGLEPLAYER && is_hat_campable) {
        btn = new MenuButton(1, txt_patch.GetLine(208), g_font1, nullptr, 0x41d, 'R', "");
    } else if (mwnd->sessionMode == SESSION_CLIENT || mwnd->sessionMode == SESSION_SERVER || mwnd->sessionMode == SESSION_SINGLEPLAYER) {
        btn = new MenuButton(1, txt_dialogs.GetLine(42), g_font1, nullptr, 0x41d, 'C', ""); //restart mission
    } else {
        btn = new MenuButton(1, txt_dialogs.GetLine(43), g_font1, nullptr, 0x41d, 'V', ""); //win
    }
    this->AddElement(btn, 30);

    if (unk2 == 0 && mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
        btn->ChangeFlags(FLAG_ENABLED, false);
    }

    if (g_Director->ll_driver.GetProvider() == PROVIDER_HAT_TCP && !is_hat_campable) {
        btn->ChangeFlags(FLAG_ENABLED, false);
    }

    btn = new MenuButton(2, txt_dialogs.GetLine(44), g_font1, nullptr, 0x41e, 'E', ""); //exit to main
    this->AddElement(btn, 30);

    btn = new MenuButton(3, txt_dialogs.GetLine(45), g_font1, nullptr, WM_CLOSE, 'W', ""); //exit to win
    this->AddElement(btn, 30);

    btn = new MenuButton(4, txt_dialogs.GetLine(40), g_font1, nullptr, 0x446, 'R', ""); //return to game
    this->AddElement(btn, 30);
}


// 44186e (client: 443e3d)
ExitGameMenu::ExitGameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const Rect& _r)
: VisMenuWnd(_id, l, t, r, b, nullptr, 0, _r) {
    MenuButton* btn = new MenuButton(2, txt_dialogs.GetLine(44), g_font1, nullptr, 0x41e, 'E', ""); //exit to main
    this->AddElement(btn, 30);

    btn = new MenuButton(3, txt_dialogs.GetLine(45), g_font1, nullptr, WM_CLOSE, 'W', ""); //exit to win
    this->AddElement(btn, 30);

    btn = new MenuButton(4, txt_dialogs.GetLine(40), g_font1, nullptr, 0x446, 'R', ""); //return to game
    this->AddElement(btn, 30);
}

// 43d917 (client: 43fd7b)
SoundPreferencesDialogVisualObject::SoundPreferencesDialogVisualObject(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SoundSettings *pset)
: VisWindow(_id, l, t, r, b, _bitmap) {
    this->settings = pset;
}


// 43e6f0 (client: 440b54)
int32_t SoundPreferencesDialogVisualObject::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    int32_t result = 0;
    switch (msg) {
    case VIS_MSG_MUSIC_POSITION:
        result = 1;
        break;

    case VIS_MSG_SET_OPTION:
        switch (wparam) {
        case 2:
            this->settings->random = lparam;
            this->music_player->SetRandom(lparam);
            result = 1;
            break;

        case 3:
            this->track_index = lparam;
            result = 1;
            break;

        case 6: {
            int32_t vol = this->ConvSliderToVolume(lparam, this->settings->mus_pos_max);
            int32_t cur_vol = this->music_player->GetVolume();
            if (vol != cur_vol) {
                this->settings->mus_pos = vol;
                if (this->music_player->GetState() != 2) {
                    this->music_player->SetVolume(vol);
                }
            }
            result = 1;
        }   break;


        case 7:
            this->settings->sfx_pos = this->ConvSliderToVolume(lparam, this->settings->sfx_pos_max);
            PostMainWindowMessage(0x485, 0, 0);
            result = 1;
            break;

        case 8:
            this->settings->speech_pos = this->ConvSliderToVolume(lparam, this->settings->speech_pos_max);
            result = 1;
            break;
        default:
            result = 1;
            break;
        }
        break;

    case VIS_MSG_SFX_TEST:
        if (wparam == 7) {
            g_SfxArray[sfx_id::volume_test]->Play(this->settings->sfx_pos, 0, 0, 220, 0);
        } else if (wparam == 8) {
            SoundBank_fighter[0].select[1]->Play(this->settings->speech_pos, 0, 0, 220, 0);
        }
        result = 1;
        break;

    case VIS_MSG_ACKNOWLEDGE:
        this->music_player->SetPlayNotify(0);
        this->FindChild(40)->WriteData(&g_settings.Acknowledgement);
        VisScreen::MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        result = 1;
        break;

    case VIS_MSG_MUSIC_ENABLE:
        this->settings->music_enabled = 1;
        this->music_player->SetFadeout(0);
        if (this->track_index == this->music_player->GetCurrentTrackIndex()) {
            this->music_player->SetVolume(this->settings->mus_pos);
            this->music_player->Play();
        } else {
            this->music_player->OnEndTrack();
            this->music_player->StartPlayTrack(this->track_index);
            this->music_player->SetVolume(this->settings->mus_pos);
            this->music_player->Play();
        }
        result = 1;
        break;

    case VIS_MSG_MUSIC_DISABLE: {
        int32_t state = this->music_player->GetState();
        if (state == 2) {
            this->music_player->OnEndTrack();
        }
        if (state == 1) {
            this->music_player->BeginFadeOut(2000, 8000);
        }

        this->settings->music_enabled = 0;
        result = 1;
        break;
    }

    default:
        result = VisScreen::MsgProc(msg, wparam, lparam);
        break;
    }
    return result;
}

// 43d959 (client: 43fdbd)
void SoundPreferencesDialogVisualObject::OnCreate() {
    MainWindow *mwnd = GetMainWindow();

    this->music_player = mwnd->music_player;
    this->track_index = 0;

    this->AddChild(new VisLabel(555, 40, 20, this->rect.Width() - 40, 45, txt_dialogs.GetLine(7), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER)); //Sound options

    VisLabel* lbl_melodies = new VisLabel(557, 40, 60, this->rect.Width() - 40, 78, txt_dialogs.GetLine(143), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP); //melodies
    this->AddChild(lbl_melodies);

    VisButton* btn_acpt = new VisButton(1, 40, 290, 252, 314, txt_dialogs.GetLine(0), g_font1, nullptr, 0x476, 0, txt_dialogs.GetLine(8)); //Accept
    btn_acpt->ChangeFlags(FLAG_DEFAULT_BUTTON, true);
    this->AddChild(btn_acpt);

    VisCheckBoxGroup* btn_raport = new VisCheckBoxGroup(40, 40, 190, 252, 214, g_font1, p_clrsh_Black, txt_dialogs.GetLine(165)); //Raports
    btn_raport->AddEntry(txt_dialogs.GetLine(165));
    btn_raport->ReadData(&g_settings.Acknowledgement);
    this->AddChild(btn_raport);

    const bool is_campaign_voice = ActiveCampaign().client_synced ||
        (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
         mwnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN);
    if ((mwnd->sessionMode == SESSION_SINGLEPLAYER || mwnd->sessionMode == SESSION_CLIENT) && !is_campaign_voice) {
        btn_raport->ChangeFlags(FLAG_ENABLED, false);
    }


    VisListBox* lst_melody = new VisListBox(3, 40, 80, this->rect.Width() - 64, 170, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, 10, txt_dialogs.GetLine(11)); //Select melody
    lst_melody->SetSelectedIndex(this->track_index);

    for (int i = 0; i < this->music_player->GetPlaylistSize(); i++) {
        std::string trk = this->music_player->GetPlaylistEntry(i);
        StrMakeLower(trk);
        trk = StrMid(trk, 6); // music/

        std::string name;
        MapLookup(g_TunesMap, trk, name);
        lst_melody->AddItem(name.c_str());
    }
    this->AddChild(lst_melody);

    lst_melody->SetCaptionLabel(lbl_melodies);


    Rect r = lst_melody->GetRect();
    this->AddChild(new VisScrollBar(10, r.right, r.top, r.right + 24, r.bottom, nullptr));

    VisButton* btn_play = new VisButton(4, 40, 256, 140, 280, txt_dialogs.GetLine(12), g_font1, nullptr, 0x477, 0, txt_dialogs.GetLine(13)); //Play
    if (this->settings->music_allowed == 0) {
        btn_play->ChangeFlags(FLAG_ENABLED, false);
        btn_play->SetHint(txt_dialogs.GetLine(23)); //Music disabled
    }
    if (this->music_player->GetPlaylistSize() == 0) {
        btn_play->ChangeFlags(FLAG_ENABLED, 0);
        btn_play->SetHint(txt_dialogs.GetLine(75)); //Music opts now unav
    }
    this->AddChild(btn_play);


    VisButton* btn_stop = new VisButton(5, 150, 256, 252, 280, txt_dialogs.GetLine(14), g_font1, nullptr, 0x478, 0, txt_dialogs.GetLine(15)); //stop
    if (this->settings->music_allowed == 0) {
        btn_stop->ChangeFlags(FLAG_ENABLED, 0);
        btn_stop->SetHint(txt_dialogs.GetLine(23)); //Music unav
    }
    if (this->music_player->GetPlaylistSize() == 0) {
        btn_stop->ChangeFlags(FLAG_ENABLED, 0);
        btn_stop->SetHint(txt_dialogs.GetLine(75)); //Music opts now unav
    }
    this->AddChild(btn_stop);


    btn_stop->SetUpObj(btn_raport);
    btn_play->SetUpObj(btn_raport);

    btn_stop->SetDownObj(btn_acpt);
    btn_play->SetDownObj(btn_acpt);

    btn_play->SetRightObj(btn_stop);

    VisLabel* lbl_mvol = new VisLabel(26, 258, 175, this->rect.Width() - 40, 190, txt_dialogs.GetLine(16), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddChild(lbl_mvol);

    VisScrollBar* scrl_mvol = new VisScrollBar(6, 258, 190, this->rect.Width() - 40, 214, txt_dialogs.GetLine(19));
    this->AddChild(scrl_mvol);

    scrl_mvol->SetCaptionLabel(lbl_mvol);

    VisScrollBar::Data sd;
    sd.v = this->ConvVolumeToSlider(this->settings->mus_pos, this->settings->mus_pos_max);
    sd.vmax = this->settings->mus_pos_max;

    scrl_mvol->ReadData(&sd);

    if (this->settings->music_allowed == 0) {
        scrl_mvol->ChangeFlags(FLAG_ENABLED, false);
        scrl_mvol->SetHint(txt_dialogs.GetLine(23)); //Music unav
    }
    if (this->music_player->GetPlaylistSize() == 0) {
        scrl_mvol->ChangeFlags(FLAG_ENABLED, 0);
        scrl_mvol->SetHint(txt_dialogs.GetLine(75)); //Music opts now unav
    }


    VisLabel* lbl_efvol = new VisLabel(27, 258, 224, this->rect.Width() - 40, 239, txt_dialogs.GetLine(17), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER); //effects vol
    this->AddChild(lbl_efvol);

    VisScrollBar* scrl_efvol = new VisScrollBar(7, 258, 240, this->rect.Width() - 40, 264, txt_dialogs.GetLine(20));
    this->AddChild(scrl_efvol);

    sd.v = this->ConvVolumeToSlider(this->settings->sfx_pos, this->settings->sfx_pos_max);
    sd.vmax = this->settings->sfx_pos_max;

    scrl_efvol->ReadData(&sd);
    scrl_efvol->SetCaptionLabel(lbl_efvol);


    VisLabel* lbl_svol = new VisLabel(28, 258, 275, this->rect.Width() - 40, 290, txt_dialogs.GetLine(18), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER); //speech vol
    this->AddChild(lbl_svol);

    VisScrollBar* scrl_svol = new VisScrollBar(8, 258, 290, this->rect.Width() - 40, 314, txt_dialogs.GetLine(21));
    this->AddChild(scrl_svol);

    sd.v = this->ConvVolumeToSlider(this->settings->speech_pos, this->settings->speech_pos_max);
    sd.vmax = this->settings->sfx_pos_max;

    scrl_svol->ReadData(&sd);
    scrl_svol->SetCaptionLabel(lbl_svol);


    scrl_svol->SetLeftObj(btn_acpt);

    scrl_mvol->SetDownObj(scrl_efvol);
    scrl_efvol->SetDownObj(scrl_svol);

    this->music_player->SetPlayNotify(1);
}

// 4cd4d0 (client: 4d1e20)
VisLogoWnd::VisLogoWnd(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {
    VisLogoWnd::OnCreate();
}

// 4cd53c (client: 4d1e8c)
VisLogoWnd::~VisLogoWnd() {
    if (this->logoBitmap) {
        delete this->logoBitmap;
    }
}

// 4cd8d1 (client: 4d2221)
void VisLogoWnd::Draw() {
    this->drawPendingFlag = 0;

    {
    RenderScope scope(RenderLayer::Gui);

    if (this->logoBitmap) {
        this->logoBitmap->Draw(this->rect.left, this->rect.top, 0, 0, 0);
    }

    }
}

// 4cd72e (client: 4d207e)
int32_t VisLogoWnd::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {

    static const char* logos_files[] =
    {
        "graphics\\interface\\logo\\SSS256.bmp",
        "graphics\\interface\\logo\\Buka256.bmp",
        "graphics\\interface\\logo\\Nival256.bmp",
        "graphics\\interface\\logo\\Allods.bmp",
        "graphics\\interface\\logo\\Intro.bmp",
        "graphics\\interface\\logo\\Web.bmp",
        "graphics\\interface\\logo\\splash1.bmp",
        "graphics\\interface\\logo\\splash2.bmp",
        "graphics\\interface\\logo\\splash3.bmp",
        "graphics\\interface\\logo\\splash4.bmp"
    };

    switch (msg) {
    case VIS_MSG_FRAME_TICK:
        if (this->drawPendingFlag) {
            this->Redraw();
        }

        if (this->timeoutTicks < GetTicksMs() - this->timeoutStart) {
            GetMainWindow()->PostMessage(MAIN_MSG_ADVANCE_LOGO, this->step, 0);
            this->timeoutTicks = 0x7fffffff;
        }
        break;

    case VIS_MSG_DATA_REFRESH:
        this->drawPendingFlag = 1;
        break;

    case VIS_MSG_LOGO_SET_TIMEOUT:
        this->timeoutTicks = wparam;
        this->timeoutStart = GetTicksMs();
        break;

    case VIS_MSG_LOGO_SET_STEP:
        this->step = wparam;
        delete this->logoBitmap;
        this->logoBitmap = new CBmp256(logos_files[wparam]);
        this->logoBitmap->ResetPalette(1, 1, 0);
        break;
    default:
        return VisScreen::MsgProc(msg, wparam, lparam);
    }
    return 1;
}

// 4cd6c2 (client: 4d2012)
int32_t VisLogoWnd::OnLButtonDown(uint32_t wparam, Point pos) {
    GetMainWindow()->PostMessage(MAIN_MSG_ADVANCE_LOGO, this->step, 0);
    this->timeoutTicks = 0x7fffffff;
    return 1;
}

// 4cd6f8 (client: 4d2048)
int32_t VisLogoWnd::OnKeyDown(uint32_t wparam) {
    GetMainWindow()->PostMessage(MAIN_MSG_ADVANCE_LOGO, this->step, 0);
    this->timeoutTicks = 0x7fffffff;
    return 1;
}

// 4cd5be (client: 4d1f0e)
void VisLogoWnd::OnCreate() {
    this->timeoutTicks = 0x7fffffff;
    this->logoBitmap = nullptr;
    this->AddChild(new VisButton(4, 0, 0, 0, 0, "", g_font1, clrsh_TechBlack, 0x445, 0, nullptr)); // WTF?
}

// 4cd666 (client: 4d1fb6) - 29 method
void VisLogoWnd::DoClose(uint32_t code) {
    if (this->logoBitmap) {
        delete this->logoBitmap;
        this->logoBitmap = nullptr;
    }
    VisScreen::DoClose(code);
}

// 435d72 (client: 437ea4)
void VisStartGame::Draw() {
    MainWindow* main_wnd = GetMainWindow();

    if ((startgame_init_flags & 1) == 0) {
        startgame_init_flags |= 1;
        startgame_blind_delay = rand() / 0x41 + 500;
    }
    if ((startgame_init_flags & 2) == 0) {
        startgame_init_flags |= 2;
        startgame_blind_ts = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    Point screen_pt = this->rect.TopLeft();
    int32_t screen_x = screen_pt.x;
    int32_t screen_y = screen_pt.y;

    if ((startgame_init_flags & 4) == 0) {
        startgame_init_flags |= 4;
        startgame_frame_ts = GetTicksMs();
    }
    if (GetTicksMs() - startgame_frame_ts <= 0x43) {
        return;
    }
    startgame_frame_ts = GetTicksMs();

    if (g_mousept.GetCursorSprite() != g_Cursors[CURSOR_SELECT]->GetSprite()) {
        g_Cursors[CURSOR_SELECT]->Use();
    }

    Rect old_clip;
    GetClipRect(&old_clip);
    SetClipRect(this->rect);

    {
    RenderScope scope(RenderLayer::Gui);

    this->mainAreaBitmap->Draw(this->rect.left, this->rect.top, 0, 0, 0);

    if (this->returnToGameHoverBitmap != nullptr) {
        this->returnToGameHoverBitmap->DrawSubRectMasked(
            screen_x + this->returnToGameButtonRect.left,
            screen_y + this->returnToGameButtonRect.top,
            0, 0,
            this->returnToGameButtonRect.Width(),
            this->returnToGameButtonRect.Height());
    }
    if (this->acceptHoverBitmap != nullptr) {
        this->acceptHoverBitmap->DrawSubRectMasked(
            screen_x + this->acceptButtonRect.left,
            screen_y + this->acceptButtonRect.top,
            0, 0,
            this->acceptButtonRect.Width(),
            this->acceptButtonRect.Height());
    }
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        for (int32_t i = 0; i < 3; i++) {
            if (this->difficultyStateFlags[i] == 2) {
                const Rect& r = this->difficultyRects[i];
                this->difficultyHoverBitmaps[i]->DrawSubRectMasked(
                    screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
            }
            if (this->difficultyStateFlags[i] == 1) {
                const Rect& r = this->difficultyRects[i];
                this->difficultySelectedBitmaps[i]->DrawSubRectMasked(
                    screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
            }
            if (this->difficultyStateFlags[i] == 3) {
                const Rect& r = this->difficultyRects[i];
                this->difficultySelectedHoverBitmaps[i]->DrawSubRectMasked(
                    screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
            }
        }
    }
    if (this->portraitStateFlags[0] & 1) {
        if ((this->portraitStateFlags[1] & 2) == 0) {
            this->portraitHoverBitmaps[0]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        } else {
            this->portraitSelectedHoverBitmaps[0]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        }
        if (this->portraitStateFlags[2] & 2) {
            const Rect& r = this->portraitRects[2];
            this->portraitSelectedBitmaps[2]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
        if (this->portraitStateFlags[3] & 2) {
            const Rect& r = this->portraitRects[3];
            this->portraitSelectedBitmaps[3]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    }
    if (this->portraitStateFlags[1] & 1) {
        if ((this->portraitStateFlags[0] & 2) == 0) {
            this->portraitHoverBitmaps[1]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        } else {
            this->portraitSelectedHoverBitmaps[1]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        }
        if (this->portraitStateFlags[2] & 2) {
            const Rect& r = this->portraitRects[2];
            this->portraitSelectedBitmaps[2]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
        if (this->portraitStateFlags[3] & 2) {
            const Rect& r = this->portraitRects[3];
            this->portraitSelectedBitmaps[3]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    }
    if (this->portraitStateFlags[2] & 1) {
        if ((this->portraitStateFlags[3] & 2) == 0) {
            this->portraitHoverBitmaps[2]->DrawSubRectMasked(screen_x + 0x104, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        } else {
            this->portraitSelectedHoverBitmaps[2]->DrawSubRectMasked(screen_x + 0x104, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        }
        if (this->portraitStateFlags[0] & 2) {
            const Rect& r = this->portraitRects[0];
            this->portraitSelectedBitmaps[0]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
        if (this->portraitStateFlags[1] & 2) {
            const Rect& r = this->portraitRects[1];
            this->portraitSelectedBitmaps[1]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    }
    if (this->portraitStateFlags[3] & 1) {
        if ((this->portraitStateFlags[2] & 2) == 0) {
            this->portraitHoverBitmaps[3]->DrawSubRectMasked(screen_x + 0x104, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        } else {
            this->portraitSelectedHoverBitmaps[3]->DrawSubRectMasked(screen_x + 0x104, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        }
        if (this->portraitStateFlags[0] & 2) {
            const Rect& r = this->portraitRects[0];
            this->portraitSelectedBitmaps[0]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
        if (this->portraitStateFlags[1] & 2) {
            const Rect& r = this->portraitRects[1];
            this->portraitSelectedBitmaps[1]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    }
    if (this->returnToGameHoverBitmap != nullptr) {
        this->returnToGameHoverBitmap->DrawSubRectMasked(
            screen_x + this->returnToGameButtonRect.left,
            screen_y + this->returnToGameButtonRect.top,
            0, 0,
            this->returnToGameButtonRect.Width(),
            this->returnToGameButtonRect.Height());
    }
    if (this->acceptHoverBitmap != nullptr) {
        this->acceptHoverBitmap->DrawSubRectMasked(
            screen_x + this->acceptButtonRect.left,
            screen_y + this->acceptButtonRect.top,
            0, 0,
            this->acceptButtonRect.Width(),
            this->acceptButtonRect.Height());
    }
    if (g_settings.TipsMode != 0 && this->tipsPrompt != nullptr) {
        uint32_t hotspot = this->GetHotspotId(g_mousept.GetX(), g_mousept.GetY());
        this->DrawTipsHighlight(hotspot);
    }

    if (this->blindAnimationFrame == 0) {
        if (now - startgame_blind_ts > startgame_blind_delay && !this->blindSpawnRects.empty()) {
            int32_t idx = rand() % IntSize(this->blindSpawnRects);
            Rect spawn_rect = this->blindSpawnRects[idx];
            int32_t w = spawn_rect.Width();
            int32_t h = spawn_rect.Height();
            int32_t x_off = (w > 0) ? (rand() % w) : 0;
            int32_t y_off = (h > 0) ? (rand() % h) : 0;
            this->blindAnimationPosition = spawn_rect.TopLeft() + Point(x_off, y_off);
            startgame_blind_delay = rand() / 0x41 + 500;
            this->blindAnimationFrame = 1;
        }
    } else {
        this->blindAnimation->Draw(
            screen_x + this->blindAnimationPosition.x,
            screen_y + this->blindAnimationPosition.y,
            this->blindAnimationFrame, 0, 0);
        if (now - startgame_blind_ts > 0x3F) {
            this->blindAnimationFrame = (this->blindAnimationFrame + 1) % (int32_t)this->blindAnimation->GetFrameCount();
            startgame_blind_ts = now;
        }
    }

    CVisualObject* obj = this->FindChild(0x464);
    if (obj != nullptr) {
        Point pt = obj->GetRect().TopLeft();
        g_font4->DrawTxt(screen_x + pt.x - 10, screen_y + pt.y, TxtFile::AllLines[0x16D], CGameFont::ALIGN_RIGHT, palette_husk->GetPalette(0));
    }
    obj = this->FindChild(0x465);
    if (obj != nullptr) {
        Point pt = obj->GetRect().TopLeft();
        g_font4->DrawTxt(screen_x + pt.x - 10, screen_y + pt.y, TxtFile::AllLines[0x16E], CGameFont::ALIGN_RIGHT, palette_husk->GetPalette(0));
    }

    this->torchFrameTick = this->torchFrameTick + 1;
    this->leftTorchFrames[this->torchFrameTick % 0xF]->Draw(screen_x + 4, screen_y + 200, 0, 0, 0);
    this->rightTorchFrames[(this->torchFrameTick + 8) % 0xF]->Draw(screen_x + 0x24C, screen_y + 200, 0, 0, 0);

    // Дочерние элементы (текстовые поля, подсказки) рисуем в том же
    // RenderScope(Gui), чтобы весь экран попадал в GUI-FBO за один кадр.
    VisScreen::Draw();
    }
    SetClipRect(old_clip);
}


// 4333b9 (client: 4354f1)
void VisStartGame::OnCreate() {
    this->dialogActiveFlag = 0;
    this->blindAnimationPosition = Point(0, 0);
    this->blindAnimationFrame = 0;
    this->mainAreaBitmap = nullptr;
    this->hotspotMaskBitmap = nullptr;
    this->returnToGameButtonBitmap = nullptr;
    this->acceptButtonBitmap = nullptr;
    this->blindAnimation = nullptr;
    this->tableauBitmap = nullptr;
    this->returnToGameHoverBitmap = nullptr;
    this->acceptHoverBitmap = nullptr;
    this->gap_0x1bc = 0;
    this->gap_0x1c0 = 0;
    this->difficultyLevel1Sound.sample = nullptr;
    this->difficultyLevel2Sound.sample = nullptr;
    this->difficultyLevel3Sound.sample = nullptr;
    this->portraitSelectSound.sample = nullptr;
    this->acceptSound.sample = nullptr;
    this->returnSound.sample = nullptr;
    this->labelInputSound1.sample = nullptr;
    this->labelInputSound2.sample = nullptr;
    this->labelInputSound3.sample = nullptr;
    this->labelInputSoundIndex = 0;

    this->portraitHoverBitmaps.resize(4);
    this->portraitSelectedBitmaps.resize(4);
    this->portraitSelectedHoverBitmaps.resize(4);
    this->difficultySelectedBitmaps.resize(3);
    this->difficultyHoverBitmaps.resize(3);
    this->difficultySelectedHoverBitmaps.resize(3);
    this->portraitRects.resize(4);
    this->difficultyRects.resize(3);
    this->portraitStateFlags.resize(4);
    this->difficultyStateFlags.resize(3);

    this->difficultyRects[0] = Rect(Point(8, 0), Size(0x30, 0x48));
    this->difficultyRects[1] = Rect(Point(0x128, 0), Size(0x30, 0x48));
    this->difficultyRects[2] = Rect(Point(0x244, 0), Size(0x30, 0x48));
    this->portraitRects[0] = Rect(Point(0x74, 0x2C), Size(0x40, 0xF4));
    this->portraitRects[1] = Rect(Point(0xB4, 0x2C), Size(0x40, 0xF4));
    this->portraitRects[2] = Rect(Point(0x188, 0x2C), Size(0x40, 0xF4));
    this->portraitRects[3] = Rect(Point(0x1C8, 0x2C), Size(0x40, 0xF4));
    this->returnToGameButtonRect = Rect(Point(0x10, 400), Size(0x40, 0x4C));
    this->acceptButtonRect = Rect(Point(0x224, 400), Size(0x50, 0x4C));

    this->blindSpawnRects.resize(IntSize(this->difficultyRects) + 2);
    for (int32_t i = 0; i < IntSize(this->difficultyRects); i++) {
        this->blindSpawnRects[i] = this->difficultyRects[i];
    }
    this->blindSpawnRects[IntSize(this->difficultyRects)] = this->returnToGameButtonRect;
    this->blindSpawnRects[IntSize(this->difficultyRects) + 1] = this->acceptButtonRect;

    this->char_name = "Master Oberic";

    this->networkNameLabel = new VisStartGameTextBox(0x464, 0x12C, 0x1B1, 0x1D0, 0x1C1, this);
    this->nameLabel = new VisStartGameTextBox(0x464, 0x12C, 0x1A6, 0x1D0, 0x1B6, this);
    this->clanLabel = new VisStartGameTextBox(0x465, 0x12C, 0x1BC, 0x1D0, 0x1CC, this);
    this->tipsPrompt = nullptr;
    this->tipsProgress = 0;
    this->torchFrameTick = 0;
}


// 43769c (client: 4397ce)
int32_t VisStartGame::OnLButtonDown(uint32_t wparam, Point pos) {
    MainWindow* main_wnd = GetMainWindow();

    VisStartGameTextBox* label;
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        label = this->networkNameLabel;
    } else {
        label = this->nameLabel;
    }
    uint32_t hotspot = this->UpdateHotspots(pos.x, pos.y, 1);
    this->UpdateTipsProgress(hotspot);
    switch (hotspot) {
    case 0x14:
        if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
            this->committedDifficultyIndex = 0;
            StopSfx(&this->difficultyLevel1Sound.sample);
            CSound::Play(this->difficultyLevel1Sound);
        }
        break;
    case 0x28:
        if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
            this->committedDifficultyIndex = 1;
            StopSfx(&this->difficultyLevel2Sound.sample);
            CSound::Play(this->difficultyLevel2Sound);
        }
        break;
    case 0x3C:
        if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
            this->committedDifficultyIndex = 2;
            StopSfx(&this->difficultyLevel3Sound.sample);
            CSound::Play(this->difficultyLevel3Sound);
        }
        break;
    case 0x50:
        if (this->committedPortraitIndex != 0) {
            std::string text = label->GetText();
            if (IsDefaultNpcName(text.c_str())) {
                label->SetText(txt_npcnames.GetLine(0x17));
            }
        }
        this->committedPortraitIndex = 0;
        StopSfx(&this->portraitSelectSound.sample);
        CSound::Play(this->portraitSelectSound);
        break;
    case 100:
        if (this->committedPortraitIndex != 1) {
            std::string text = label->GetText();
            if (IsDefaultNpcName(text.c_str())) {
                label->SetText(txt_npcnames.GetLine(0x18));
            }
        }
        this->committedPortraitIndex = 1;
        StopSfx(&this->portraitSelectSound.sample);
        CSound::Play(this->portraitSelectSound);
        break;
    case 0x78:
        if (this->committedPortraitIndex != 2) {
            std::string text = label->GetText();
            if (IsDefaultNpcName(text.c_str())) {
                label->SetText(txt_npcnames.GetLine(0x1A));
            }
        }
        this->committedPortraitIndex = 2;
        StopSfx(&this->portraitSelectSound.sample);
        CSound::Play(this->portraitSelectSound);
        break;
    case 0x8C:
        if (this->committedPortraitIndex != 3) {
            std::string text = label->GetText();
            if (IsDefaultNpcName(text.c_str())) {
                label->SetText(txt_npcnames.GetLine(0x19));
            }
        }
        this->committedPortraitIndex = 3;
        StopSfx(&this->portraitSelectSound.sample);
        CSound::Play(this->portraitSelectSound);
        break;
    case 0xA0:
        this->Cancel();
        break;
    case 0xB4:
        this->Accept();
        break;
    }
    return VisScreen::OnLButtonDown(wparam, pos);
}

// 436e4b (client: 438f7d)
uint32_t VisStartGame::DrawTipsHighlight(uint32_t hotspot) {
    Point screen_pt = this->rect.TopLeft();
    int32_t screen_x = screen_pt.x;
    int32_t screen_y = screen_pt.y;

    if ((startgame_tips_init_flags & 1) == 0) {
        startgame_tips_init_flags |= 1;
        startgame_tips_show_ts = GetTicksMs();
    }
    if ((startgame_tips_init_flags & 2) == 0) {
        startgame_tips_init_flags |= 2;
        startgame_tips_frame_ts = GetTicksMs();
    }
    uint32_t now = GetTicksMs();
    if (now - startgame_tips_show_ts < 500) {
        startgame_tips_frame_ts = now;
        return now;
    }

    switch (startgame_tips_last_hotspot) {
    case 0x14:
        startgame_tips_frame = 1;
        break;
    case 0x28:
        startgame_tips_frame = 2;
        break;
    case 0x3C:
        startgame_tips_frame = 3;
        break;
    case 0x50:
        startgame_tips_frame = 1;
        break;
    case 0x64:
        startgame_tips_frame = 2;
        break;
    case 0x78:
        startgame_tips_frame = 3;
        break;
    case 0x8C:
        startgame_tips_frame = 4;
        break;
    case 0xA0:
        startgame_tips_frame = 1;
        break;
    case 0xB4:
        startgame_tips_frame = 2;
        break;
    }

    if (this->tipsProgress == 0) {
        if (hotspot == 0x50 || hotspot == 0x64 || hotspot == 0x8C || hotspot == 0x78) {
            startgame_tips_show_ts = now;
            startgame_tips_frame_ts = now;
            startgame_tips_last_hotspot = hotspot;
            return now;
        }
        startgame_tips_cycle_len = 4;
        startgame_tips_frame = startgame_tips_frame % 4;
        if (startgame_tips_frame == 1) {
            this->portraitSelectedHoverBitmaps[0]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        } else {
            this->portraitHoverBitmaps[0]->DrawSubRectMasked(screen_x + 0x70, screen_y + 0x2C, 0, 0, 0x10C, 0x154);
        }
        if (startgame_tips_frame == 2) {
            const Rect& r = this->portraitRects[2];
            this->portraitSelectedBitmaps[2]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
        if (startgame_tips_frame == 3) {
            const Rect& r = this->portraitRects[3];
            this->portraitSelectedBitmaps[3]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    } else if (this->tipsProgress == 1) {
        if (hotspot == 0x14 || hotspot == 0x28 || hotspot == 0x3C) {
            startgame_tips_show_ts = now;
            startgame_tips_frame_ts = now;
            startgame_tips_last_hotspot = hotspot;
            return now;
        }
        startgame_tips_cycle_len = 3;
        startgame_tips_frame = startgame_tips_frame % 3;
        if (this->difficultyStateFlags[startgame_tips_frame] == 1) {
            const Rect& r = this->difficultyRects[startgame_tips_frame];
            this->difficultySelectedHoverBitmaps[startgame_tips_frame]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        } else {
            const Rect& r = this->difficultyRects[startgame_tips_frame];
            this->difficultyHoverBitmaps[startgame_tips_frame]->DrawSubRectMasked(
                screen_x + r.left, screen_y + r.top, 0, 0, r.Width(), r.Height());
        }
    } else if (this->tipsProgress == 2) {
        if (hotspot == 0xA0 || hotspot == 0xB4) {
            startgame_tips_show_ts = now;
            startgame_tips_frame_ts = now;
            startgame_tips_last_hotspot = hotspot;
            return now;
        }
        startgame_tips_cycle_len = 2;
        startgame_tips_frame = startgame_tips_frame % 2;
        if (startgame_tips_frame == 0) {
            this->returnToGameButtonBitmap->DrawSubRectMasked(
                screen_x + this->returnToGameButtonRect.left,
                screen_y + this->returnToGameButtonRect.top,
                0, 0,
                this->returnToGameButtonRect.Width(),
                this->returnToGameButtonRect.Height());
        } else if (startgame_tips_frame == 1) {
            this->acceptButtonBitmap->DrawSubRectMasked(
                screen_x + this->acceptButtonRect.left,
                screen_y + this->acceptButtonRect.top,
                0, 0,
                this->acceptButtonRect.Width(),
                this->acceptButtonRect.Height());
        }
    } else {
        startgame_tips_cycle_len = -1;
    }

    startgame_tips_last_hotspot = -1;
    uint32_t elapsed = now - startgame_tips_frame_ts;
    if (elapsed > 0x12C && startgame_tips_cycle_len != -1) {
        uint32_t next_frame = startgame_tips_frame + 1;
        startgame_tips_frame = next_frame % startgame_tips_cycle_len;
        startgame_tips_frame_ts = now;
        return next_frame / startgame_tips_cycle_len;
    }
    return elapsed;
}


// 435867 (client: 43799b)
uint32_t VisStartGame::UpdateHotspots(int32_t x, int32_t y, uint32_t pressed) {
    uint32_t hotspot = this->GetHotspotId(x, y);
    this->ClearPortraitHoverFlags();
    this->ClearDifficultyHoverFlags();
    if (pressed != 0) {
        switch (hotspot) {
        case 0x14:
            this->ClearDifficultySelectedFlags();
            this->difficultyStateFlags[0] |= 1;
            this->selectedDifficultyIndex = 0;
            break;
        case 0x28:
            this->ClearDifficultySelectedFlags();
            this->difficultyStateFlags[1] |= 1;
            this->selectedDifficultyIndex = 1;
            break;
        case 0x3C:
            this->ClearDifficultySelectedFlags();
            this->difficultyStateFlags[2] |= 1;
            this->selectedDifficultyIndex = 2;
            break;
        case 0x50:
            this->ClearPortraitSelectedFlags();
            this->portraitStateFlags[0] |= 1;
            this->selectedPortraitIndex = 0;
            break;
        case 0x64:
            this->ClearPortraitSelectedFlags();
            this->portraitStateFlags[1] |= 1;
            this->selectedPortraitIndex = 1;
            break;
        case 0x78:
            this->ClearPortraitSelectedFlags();
            this->portraitStateFlags[2] |= 1;
            this->selectedPortraitIndex = 2;
            break;
        case 0x8C:
            this->ClearPortraitSelectedFlags();
            this->portraitStateFlags[3] |= 1;
            this->selectedPortraitIndex = 3;
            break;
        }
    }

    this->acceptHoverBitmap = nullptr;
    this->returnToGameHoverBitmap = nullptr;
    switch (hotspot) {
    case 0x14:
        this->difficultyStateFlags[0] |= 2;
        break;
    case 0x28:
        this->difficultyStateFlags[1] |= 2;
        break;
    case 0x3C:
        this->difficultyStateFlags[2] |= 2;
        break;
    case 0x50:
        this->portraitStateFlags[0] |= 2;
        break;
    case 0x64:
        this->portraitStateFlags[1] |= 2;
        break;
    case 0x78:
        this->portraitStateFlags[2] |= 2;
        break;
    case 0x8C:
        this->portraitStateFlags[3] |= 2;
        break;
    case 0xA0:
        this->returnToGameHoverBitmap = this->returnToGameButtonBitmap;
        break;
    case 0xB4:
        this->acceptHoverBitmap = this->acceptButtonBitmap;
        break;
    }
    return hotspot;
}


// 433e2d (client: 435f65)
void VisStartGame::DoOpen() {
    MainWindow* main_wnd = GetMainWindow();

    g_mousept.DisableHint();
    this->torchFrameTick = 0;
    this->LoadBitmaps();
    this->LoadSamples();
    this->ResetHoverState();
    this->blindAnimationPosition = Point(0, 0);
    this->blindAnimationFrame = 0;

    for (int32_t i = 0; i < IntSize(this->portraitStateFlags); i++) {
        this->portraitStateFlags[i] = 0;
    }
    for (int32_t i = 0; i < IntSize(this->difficultyStateFlags); i++) {
        this->difficultyStateFlags[i] = 0;
    }

    this->selectedPortraitIndex = 0;
    this->portraitStateFlags[this->selectedPortraitIndex] = 1;
    this->difficultyStateFlags[this->selectedDifficultyIndex] = 1;

    if (IsDefaultNpcName(this->char_name.c_str())) {
        this->char_name = txt_npcnames.GetLine(0x14);
    }
    this->committedPortraitIndex = this->selectedPortraitIndex;
    this->committedDifficultyIndex = this->selectedDifficultyIndex;

    this->RemoveChildById(0x464);
    this->RemoveChildById(0x465);

    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        this->AddChild(this->networkNameLabel);
        this->networkNameLabel->SetText(this->char_name);
    } else {
        this->AddChild(this->nameLabel);
        this->nameLabel->SetText(this->char_name);
        this->AddChild(this->clanLabel);
        this->clanLabel->SetText(this->clan_name);
    }

    if (g_settings.TipsMode != 0) {
        std::string tips;
        MissionGetTips(8, &tips);
        this->tipsPrompt = new VisTipsDialog(0x467, 0xE8, 0x30, 0x280, 0xB8, tips.c_str());
        this->AddChild(this->tipsPrompt);
    } else {
        if (this->tipsPrompt != nullptr) {
            this->RemoveChild(this->tipsPrompt);
            delete this->tipsPrompt;
            this->tipsPrompt = nullptr;
        }
    }

    this->tipsProgress = 0;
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
    VisScreen::DoOpen();
    g_Cursors[CURSOR_SELECT]->Use();
    this->dialogActiveFlag = 1;
    g_mousept.EnableHint();
}


// 4341eb (client: 436323)
void VisStartGame::DoClose(uint32_t code) {
    this->Redraw();
    MainWindow* main_wnd = GetMainWindow();
    this->dialogActiveFlag = 0;
    this->FreeBitmaps();
    this->FreeSamples();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        this->char_name = this->networkNameLabel->GetText();
    } else {
        this->char_name = this->nameLabel->GetText();
        this->clan_name = this->clanLabel->GetText();
    }
    if (this->tipsPrompt != nullptr) {
        this->RemoveChild(this->tipsPrompt);
        delete this->tipsPrompt;
        this->tipsPrompt = nullptr;
    }
    VisScreen::DoClose(code);
}


// 437e13 (client: 439f45)
const char* VisStartGame::GetHint() {
    if (this->dialogActiveFlag == 0) {
        return nullptr;
    }

    uint32_t hotspot = this->GetHotspotId(g_mousept.GetX(), g_mousept.GetY());
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        switch (hotspot) {
        case 0x14:
            return TxtFile::AllLines[0xF7];
        case 0x28:
            return TxtFile::AllLines[0xF8];
        case 0x3C:
            return TxtFile::AllLines[0xF9];
        }
    }

    switch (hotspot) {
    case 0x50:
        return TxtFile::AllLines[0xFA];
    case 0x8C:
        return TxtFile::AllLines[0xFB];
    case 0x64:
        return TxtFile::AllLines[0xFC];
    case 0x78:
        return TxtFile::AllLines[0xFD];
    case 0xB4:
        return TxtFile::AllLines[0xFE];
    case 0xA0:
        return TxtFile::AllLines[0xFF];
    }
    return nullptr;
}


// 437c25 (client: 439d57)
void VisStartGame::UpdateTipsProgress(uint32_t hotspot) {
    if (g_settings.TipsMode == 0 || this->tipsPrompt == nullptr) {
        return;
    }

    switch (hotspot) {
    case 0x50:
    case 0x64:
    case 0x78:
    case 0x8C:
        if (this->tipsProgress == 0) {
            this->tipsProgress++;
            std::string tips;
            MissionGetTips(9, &tips);
            static_cast<VisTipsDialog*>(this->tipsPrompt)->SetText(tips.c_str());
        }
        break;
    case 0x14:
    case 0x28:
    case 0x3C:
        if (this->tipsProgress == 1) {
            this->tipsProgress++;
            std::string tips;
            MissionGetTips(10, &tips);
            static_cast<VisTipsDialog*>(this->tipsPrompt)->SetText(tips.c_str());
        }
        break;
    }
}


// 43817d (client: 43a2af)
void VisStartGame::Accept() {
    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        if (!this->networkNameLabel->GetText().empty()) {
            CSound::Play(this->acceptSound);
            this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        }
    } else {
        int32_t min_len = 1;
        if (main_wnd->net_session.internet_game != 0 && main_wnd->hat_settings.ishat != 0) {
            min_len = 3;
        }
        if (IntSize(this->nameLabel->GetText()) >= min_len) {
            if (this->nameLabel->GetText()[0] != ' ') {
                if (main_wnd->hat_settings.ishat != 0 && main_wnd->net_session.internet_game != 0) {
                    main_wnd->SendHatJoinName(this->nameLabel->GetText().c_str());
                }
                CSound::Play(this->acceptSound);
                this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            } else {
                VisScreen* mbox = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(0x1b), nullptr, 0x2000);
                main_wnd->vis_msgbox_list = mbox;
                main_wnd->ModalScreen(mbox);
            }
        } else if (min_len > 1) {
            VisScreen* mbox = new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(0x1c), nullptr, 0x2000);
            main_wnd->vis_msgbox_list = mbox;
            main_wnd->ModalScreen(mbox);
        }
    }
}


// 437571 (client: 4396a3)
int32_t VisStartGame::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == VIS_MSG_FRAME_TICK) {
        this->Redraw();
    } else if (msg == VIS_MSG_CLOSE_TIPS && this->tipsPrompt != nullptr) {
        this->RemoveChild(this->tipsPrompt);
        delete this->tipsPrompt;
        this->tipsPrompt = nullptr;
    }
    return VisScreen::MsgProc(msg, wparam, lparam);
}


// 4356c2 (client: 4377fa)
uint32_t VisStartGame::GetHotspotId(int32_t x, int32_t y) {
    Point pt(x, y);
    if (!this->rect.PtInRect(pt)) {
        return 0xFFFFFFFF;
    }
    Point top_left = this->rect.TopLeft();
    pt.x -= top_left.x;
    pt.y -= top_left.y;
    int32_t index = pt.y * 0x280 + pt.x;
    uint8_t* data = static_cast<uint8_t*>(this->hotspotMaskBitmap->GetData());
    return data[index];
}


// 437617 (client: 439749)
int32_t VisStartGame::OnKeyDown(uint32_t wparam) {
    if (wparam == VK_RETURN) {
        this->Accept();
        return 1;
    }
    if (wparam == VK_ESCAPE) {
        this->Cancel();
        return 1;
    }
    return VisScreen::OnKeyDown(wparam);
}


// 437664 (client: 439796)
int32_t VisStartGame::OnMouseMove(uint32_t wparam, Point pos) {
    this->UpdateHotspots(pos.x, pos.y, wparam & 1);
    return CVisualObject::OnMouseMove(wparam, pos);
}


// 4382a9 (client: 43a5a4)
void VisStartGame::Cancel() {
    CSound::Play(this->returnSound);
    this->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
}

// 4382d9 (client: 43a5d4)
void VisStartGame::PlayLabelInputSound() {
    CSound::Play((&this->labelInputSound1)[this->labelInputSoundIndex]);
}

// 438dc0 (client: 43ac80)
void VisStartGame::DrawBackground(Rect* rect) {
}


// 4331fc (client: 435334)
VisStartGame::~VisStartGame() {
    this->FreeBitmaps();
    this->FreeSamples();
    auto delete_detached = [this](CVisualObject*& child) {
        if (child != nullptr && std::find(this->childs.begin(), this->childs.end(), child) == this->childs.end()) {
            delete child;
            child = nullptr;
        }
    };
    delete_detached(reinterpret_cast<CVisualObject*&>(this->networkNameLabel));
    delete_detached(reinterpret_cast<CVisualObject*&>(this->nameLabel));
    delete_detached(reinterpret_cast<CVisualObject*&>(this->clanLabel));
    if (this->tipsPrompt != nullptr) {
        this->RemoveChild(this->tipsPrompt);
        delete this->tipsPrompt;
        this->tipsPrompt = nullptr;
    }
}


// 43305b (client: 435193)
VisStartGame::VisStartGame(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}


// 435d26 (client: 437e58)
void VisStartGame::ResetHoverState() {
    this->gap_0x204 = 0;
    this->returnToGameHoverBitmap = nullptr;
    this->acceptHoverBitmap = nullptr;
    this->gap_0x1bc = 0;
    this->gap_0x1c0 = 0;
}


// 435743 (client: 43787b)
void VisStartGame::ClearDifficultySelectedFlags() {
    for (int32_t i = 0; i < 3; i++) {
        this->difficultyStateFlags[i] &= ~1u;
    }
}


// 43578c (client: 4378c3)
void VisStartGame::ClearPortraitSelectedFlags() {
    for (int32_t i = 0; i < 4; i++) {
        this->portraitStateFlags[i] &= ~1u;
    }
}


// 4357d5 (client: 43790b)
void VisStartGame::ClearDifficultyHoverFlags() {
    for (int32_t i = 0; i < 3; i++) {
        this->difficultyStateFlags[i] &= ~2u;
    }
}


// 43581e (client: 437953)
void VisStartGame::ClearPortraitHoverFlags() {
    for (int32_t i = 0; i < 4; i++) {
        this->portraitStateFlags[i] &= ~2u;
    }
}


// 4380d3 (client: 43a205)
void VisStartGame::FreeSamples() {
    FreeSfxSample(&this->difficultyLevel1Sound.sample);
    FreeSfxSample(&this->difficultyLevel2Sound.sample);
    FreeSfxSample(&this->difficultyLevel3Sound.sample);
    FreeSfxSample(&this->portraitSelectSound.sample);
    FreeSfxSample(&this->acceptSound.sample);
    FreeSfxSample(&this->labelInputSound1.sample);
    FreeSfxSample(&this->labelInputSound2.sample);
    FreeSfxSample(&this->labelInputSound3.sample);
    FreeSfxSample(&this->returnSound.sample);
}


// 437ff4 (client: 43a126)
void VisStartGame::LoadSamples() {
    this->FreeSamples();
    ReloadSfx(&this->difficultyLevel1Sound.sample, "SFX\\ChrGen\\Level1.wav");
    ReloadSfx(&this->difficultyLevel2Sound.sample, "SFX\\ChrGen\\Level2.wav");
    ReloadSfx(&this->difficultyLevel3Sound.sample, "SFX\\ChrGen\\Level3.wav");
    ReloadSfx(&this->portraitSelectSound.sample, "SFX\\ChrGen\\Char.wav");
    ReloadSfx(&this->acceptSound.sample, "SFX\\ChrGen\\Ok.wav");
    ReloadSfx(&this->labelInputSound1.sample, "SFX\\Letter1.wav");
    ReloadSfx(&this->labelInputSound2.sample, "SFX\\Letter2.wav");
    ReloadSfx(&this->labelInputSound3.sample, "SFX\\Letter3.wav");
    ReloadSfx(&this->returnSound.sample, "SFX\\ChrGen\\Ok.wav");
}


// 435097 (client: 4371cf)
void VisStartGame::FreeBitmaps() {
    if (this->blindAnimation != nullptr) {
        delete this->blindAnimation;
    }
    this->blindAnimation = nullptr;
    if (this->mainAreaBitmap != nullptr) {
        delete this->mainAreaBitmap;
    }
    this->mainAreaBitmap = nullptr;
    if (this->hotspotMaskBitmap != nullptr) {
        delete this->hotspotMaskBitmap;
    }
    this->hotspotMaskBitmap = nullptr;
    if (this->acceptButtonBitmap != nullptr) {
        delete this->acceptButtonBitmap;
    }
    this->acceptButtonBitmap = nullptr;
    if (this->returnToGameButtonBitmap != nullptr) {
        delete this->returnToGameButtonBitmap;
    }
    this->returnToGameButtonBitmap = nullptr;
    if (this->tableauBitmap != nullptr) {
        delete this->tableauBitmap;
    }
    this->tableauBitmap = nullptr;
    this->returnToGameHoverBitmap = nullptr;
    this->acceptHoverBitmap = nullptr;
    this->gap_0x1bc = 0;
    this->gap_0x1c0 = 0;

    for (int32_t i = 0; i < IntSize(this->portraitHoverBitmaps); i++) {
        if (this->portraitHoverBitmaps[i] != nullptr) {
            delete this->portraitHoverBitmaps[i];
        }
        this->portraitHoverBitmaps[i] = nullptr;
        if (this->portraitSelectedBitmaps[i] != nullptr) {
            delete this->portraitSelectedBitmaps[i];
        }
        this->portraitSelectedBitmaps[i] = nullptr;
        if (this->portraitSelectedHoverBitmaps[i] != nullptr) {
            delete this->portraitSelectedHoverBitmaps[i];
        }
        this->portraitSelectedHoverBitmaps[i] = nullptr;
    }

    for (int32_t i = 0; i < IntSize(this->difficultySelectedBitmaps); i++) {
        if (this->difficultySelectedBitmaps[i] != nullptr) {
            delete this->difficultySelectedBitmaps[i];
        }
        this->difficultySelectedBitmaps[i] = nullptr;
        if (this->difficultyHoverBitmaps[i] != nullptr) {
            delete this->difficultyHoverBitmaps[i];
        }
        this->difficultyHoverBitmaps[i] = nullptr;
        if (this->difficultySelectedHoverBitmaps[i] != nullptr) {
            delete this->difficultySelectedHoverBitmaps[i];
        }
        this->difficultySelectedHoverBitmaps[i] = nullptr;
    }

    for (int32_t i = 0; i < IntSize(this->leftTorchFrames); i++) {
        if (this->leftTorchFrames[i] != nullptr) {
            delete this->leftTorchFrames[i];
        }
        this->leftTorchFrames[i] = nullptr;
        if (this->rightTorchFrames[i] != nullptr) {
            delete this->rightTorchFrames[i];
        }
        this->rightTorchFrames[i] = nullptr;
    }

    this->leftTorchFrames.clear();
    this->rightTorchFrames.clear();
}


// 43438b (client: 4364c3)
void VisStartGame::LoadBitmaps() {
    this->FreeBitmaps();
    this->hotspotMaskBitmap = new CBmp256("graphics\\interface\\chrgen\\PreCreate\\Mask.bmp");
    g_mousept.Update();
    this->mainAreaBitmap = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\MainArea.bmp");
    g_mousept.Update();
    this->returnToGameButtonBitmap = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\cancell.bmp");
    g_mousept.Update();
    this->acceptButtonBitmap = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Okl.bmp");
    g_mousept.Update();
    this->tableauBitmap = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\tablol.bmp");
    g_mousept.Update();
    this->blindAnimation = new CA16("graphics\\interface\\chrgen\\PreCreate\\Blind\\sprites.16a");
    this->blindAnimation->ResetPalette(0x10, 4, 0);
    g_mousept.Update();

    this->portraitHoverBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h1sel.bmp");
    g_mousept.Update();
    this->portraitHoverBitmaps[3] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h4sel.bmp");
    g_mousept.Update();
    this->portraitHoverBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h2sel.bmp");
    g_mousept.Update();
    this->portraitHoverBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h3sel.bmp");
    g_mousept.Update();
    this->portraitSelectedBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h1on.bmp");
    g_mousept.Update();
    this->portraitSelectedBitmaps[3] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h4on.bmp");
    g_mousept.Update();
    this->portraitSelectedBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h2on.bmp");
    g_mousept.Update();
    this->portraitSelectedBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h3on.bmp");
    g_mousept.Update();
    this->portraitSelectedHoverBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h1sel2.bmp");
    g_mousept.Update();
    this->portraitSelectedHoverBitmaps[3] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h4sel3.bmp");
    g_mousept.Update();
    this->portraitSelectedHoverBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h2sel1.bmp");
    g_mousept.Update();
    this->portraitSelectedHoverBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Heroes\\h3sel4.bmp");
    g_mousept.Update();
    this->difficultySelectedBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level0on.bmp");
    g_mousept.Update();
    this->difficultySelectedBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level1on.bmp");
    g_mousept.Update();
    this->difficultySelectedBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level2on.bmp");
    g_mousept.Update();
    this->difficultyHoverBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level0l.bmp");
    g_mousept.Update();
    this->difficultyHoverBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level1l.bmp");
    g_mousept.Update();
    this->difficultyHoverBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level2l.bmp");
    g_mousept.Update();
    this->difficultySelectedHoverBitmaps[0] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level0lon.bmp");
    g_mousept.Update();
    this->difficultySelectedHoverBitmaps[1] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level1lon.bmp");
    g_mousept.Update();
    this->difficultySelectedHoverBitmaps[2] = new CBmp64("graphics\\interface\\chrgen\\PreCreate\\Levels\\level2lon.bmp");
    g_mousept.Update();

    for (int32_t i = 0; i < 0xF; i++) {
        std::string name;
        name = StrFormat("graphics\\interface\\chrgen\\PreCreate\\torch1\\t1%04d.bmp", i);
        this->leftTorchFrames.push_back(new CBmp64(name.c_str()));
        name = StrFormat("graphics\\interface\\chrgen\\PreCreate\\torch2\\t2%04d.bmp", i);
        this->rightTorchFrames.push_back(new CBmp64(name.c_str()));
    }
}

// 4ab41e (client: 4af44e)
int32_t VisMainMenu::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == VIS_MSG_FRAME_TICK) {
        this->Redraw();
    }
    if (msg == 0x540 || (msg == WM_KEYDOWN && wparam == VK_F10 && this->is_active != 0)) {
        GetMainWindow()->PostMessage(MAIN_MSG_SHOW_GAME_OPTIONS, 0, 0);
        this->Redraw();
        this->DoClose(MAIN_MSG_SHOW_GAME_OPTIONS);
        return 1;
    }
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu() && msg == WM_KEYDOWN && wparam == VK_RETURN && this->is_active != 0) {
        this->active_button = 5;
        return this->OnLButtonUp(0, Point(-1, -1));
    }
#endif
    return this->VisScreen::MsgProc(msg, wparam, lparam);
}


// 4ab411 (client: 4af441)
void VisMainMenu::DrawBackground(Rect* rect) {
    if (rect != nullptr && this->FindChild(900) != nullptr) {
        FillRectColorSimple(rect->left, rect->top, rect->right, rect->bottom, GetColorRGB(20, 32, 28));
    }
}


// 4ab28f (client: 4af2bf)
void VisMainMenu::Draw() {
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        // Tangar MENU_draw (client 4AF2C8): replaces the whole retail draw block —
        // ClientRectToScreen and the dialogsMask check are skipped as well.
        tangar_menu::Draw();
        return;
    }
#endif
    MainWindow* main_wnd = GetMainWindow();
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    if (main_wnd->dialogsMask != DIALOG_MASK_MAIN_MENU) {
        return;
    }
    {
    RenderScope scope(RenderLayer::Gui);
    this->bmp_menu->Draw(screen_rect.left, screen_rect.top, 0, 0, 0);
    if (this->bmp_active_button != nullptr) {
        this->bmp_active_button->Draw(this->rect_active_button.left, this->rect_active_button.top, 0, 0, 0);
        if (this->active_button >= 0 && this->bmp_labels[this->active_button] != nullptr) {
            this->bmp_labels[this->active_button]->Draw(screen_rect.left + 0xE8, screen_rect.top + 200, 0, 0, 0);
        }
    } else {
        if (this->over_button >= 0 && this->bmp_labels[this->over_button] != nullptr) {
            this->bmp_labels[this->over_button]->Draw(screen_rect.left + 0xE8, screen_rect.top + 200, 0, 0, 0);
        }
    }
    if (this->sprite != nullptr) {
        this->sprite->Draw(screen_rect.left + 0x1E0, screen_rect.top + 0x168, 0, 0, 0);
    }
    }
    CVisualObject* settings_btn = this->FindChild(900);
    if (settings_btn != nullptr) {
        settings_btn->Draw();
    }
}


// 4ab88c (client: 4af8bc)
int32_t VisMainMenu::OnMouseMove(uint32_t wparam, Point pos) {
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        // Tangar MENU_hover2 (client 4AF8C3): replaces UpdateButtonState.
        tangar_menu::Hover(this, pos.x, pos.y, wparam, false);
        return 0;
    }
#endif
    this->UpdateButtonState(wparam, pos);
    return 0;
}


// 4ab8af (client: 4af8df)
int32_t VisMainMenu::OnLButtonDown(uint32_t wparam, Point pos) {
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        // Tangar MENU_hover1 (client 4AF8E6): replaces UpdateButtonState and the
        // retail click sound (the patch plays it from inside the hit-test).
        tangar_menu::Hover(this, pos.x, pos.y, wparam, true);
        return 1;
    }
#endif
    this->UpdateButtonState(wparam, pos);
    if (this->pressed_button != -1) {
        CSound::Play((CSound&)this->snd_btn_click);
    }
    return 1;
}


// 4ab8f3 (client: 4af923)
int32_t VisMainMenu::OnLButtonUp(uint32_t wparam, Point pos) {
    uint32_t msg = 0;
    switch (this->active_button) {
    case 0:
        if ((((uint8_t)this->disable_mask) & 1) == 0) {
            msg = MAIN_MSG_NEW_CAMPAIGN;
        }
        break;
    case 1:
        if ((((uint8_t)this->disable_mask) & 2) == 0) {
            msg = MAIN_MSG_SHOW_CHAR_LOADER;
        }
        break;
    case 2:
        if ((((uint8_t)this->disable_mask) & 4) == 0) {
            msg = 0x43B;
        }
        break;
    case 3:
        if ((((uint8_t)this->disable_mask) & 8) == 0) {
            msg = MAIN_MSG_SHOW_CREDITS;
        }
        break;
    case 4:
        if ((((uint8_t)this->disable_mask) & 0x10) == 0) {
            msg = MAIN_MSG_SHOW_LOAD_GAME;
        }
        break;
    case 5:
        if ((((uint8_t)this->disable_mask) & 0x20) == 0) {
            msg = MAIN_MSG_SHOW_HAT_SERVER_LIST;
        }
        break;
    case 6:
        if ((((uint8_t)this->disable_mask) & 0x40) == 0) {
            msg = MAIN_MSG_SHOW_FAME_HALL;
        }
        break;
    case 7:
        if ((((uint8_t)this->disable_mask) & 0x80) == 0) {
            msg = 0x10;
        }
        break;
    case 8:
        msg = MAIN_MSG_SHOW_GAME_OPTIONS;
        break;
    }
    if (msg != 0) {
        GetMainWindow()->PostMessage(msg, 0, 0);
    }
    this->pressed_button = -1;
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        // Tangar MENU_hover3 (client 4AFA5B): replaces UpdateButtonState. The
        // retail switch above already consumed the active_button value that the
        // hover hook wrote on the preceding button-down event.
        tangar_menu::Hover(this, pos.x, pos.y, wparam);
    } else {
        this->UpdateButtonState(wparam, pos);
    }
#else
    this->UpdateButtonState(wparam, pos);
#endif
    if (msg != 0) {
        this->Redraw();
        this->DoClose(msg);
    }
    return 1;
}

// 4aab71 (client: 4aeba1)
void VisMainMenu::OnCreate() {
    Rect screen_rect;
    Rect r;
    this->ClientRectToScreen(&screen_rect, this->rect);
    Point top_left = screen_rect.TopLeft();
    this->bmp_menu = nullptr;
    this->bmp_menu_mask = nullptr;
    this->bmp_active_button = nullptr;
    this->snd_btn_click = nullptr;
    this->sprite = nullptr;
    this->rect_buttons.clear();
    this->rect_labels.clear();
    const int32_t (*btn_rects)[4] = s_MainMenuButtonRects;
    const int32_t (*lbl_rects)[4] = s_MainMenuLabelRects;
    if (UseA1MainMenu()) {
        btn_rects = s_A1MainMenuButtonRects;
        lbl_rects = s_A1MainMenuPressedRects;
    }
    for (int32_t i = 0; i < 8; i++) {
        r.SetRect(top_left.x + btn_rects[i][0], top_left.y + btn_rects[i][1],
            top_left.x + btn_rects[i][0] + btn_rects[i][2],
            top_left.y + btn_rects[i][1] + btn_rects[i][3]);
        this->rect_buttons.push_back(r);
        r.SetRect(top_left.x + lbl_rects[i][0], top_left.y + lbl_rects[i][1],
            top_left.x + lbl_rects[i][0] + lbl_rects[i][2],
            top_left.y + lbl_rects[i][1] + lbl_rects[i][3]);
        this->rect_labels.push_back(r);
    }
    this->disable_mask = 0;
    VisButton* btn = new VisButton(4, 0, 0, 0, 0, "", g_font1, clrsh_TechBlack, 0x7fff, 0, nullptr);
    this->AddChild(btn);
}


// 4aba8d (client: 4afabd)
void VisMainMenu::DoOpen() {
    this->LoadGraphics();
    this->LoadSfx();
    g_mousept.DisableHint();
    this->active_button = -1;
    this->pressed_button = -1;
    this->over_button = -1;
    this->DestroyChildById(900);
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        tangar_menu::Reset();
    } else
#endif
    {
        const char* settings_lbl = tangar_locale::GetSettingsString("title", "Settings");
        VisButton* settings_btn = new VisButton(900, 512, 444, 628, 468, settings_lbl, g_font1, nullptr, 0x540, 0, "");
        this->AddChild(settings_btn);
    }
    {
        RenderScope scope(RenderLayer::Gui);
        FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    }
    FlushScreen();
    this->VisScreen::DoOpen();
}


// 4abb14 (client: 4afb44)
void VisMainMenu::DoClose(uint32_t code) {
    this->DestroyChildById(900);
    this->FreeGraphics();
    this->FreeSfx();
    this->VisScreen::DoClose(code);
    GetMainWindow()->SendMessage(MAIN_MSG_CHILD_CLOSED, (WPARAM)this, 0);
    g_mousept.EnableHint();
}


// 4ab45d (client: 4af48d)
void VisMainMenu::UpdateButtonState(uint32_t wparam, Point mouse) {
    if (!this->rect.PtInRect(mouse)) {
        return;
    }
    Point top_left = this->rect.TopLeft();
    mouse.x -= top_left.x;
    mouse.y -= top_left.y;
    int32_t idx = mouse.x + mouse.y * 640;
    this->bmp_active_button = nullptr;
    this->over_button = -1;
    uint8_t cell = ((uint8_t*)this->bmp_menu_mask->GetData())[idx];
    switch (cell) {
    case 0x80:
        this->over_button = 0;
        break;
    case 0x90:
        this->over_button = 1;
        break;
    case 0xA0:
        this->over_button = 2;
        break;
    case 0xB0:
        this->over_button = 3;
        break;
    case 0xC0:
        this->over_button = 4;
        break;
    case 0xD0:
        this->over_button = 5;
        break;
    case 0xE0:
        this->over_button = 6;
        break;
    case 0xF0:
        this->over_button = 7;
        break;
    }
    if (wparam == 1) {
        if (this->pressed_button == -1) {
            this->pressed_button = this->over_button;
            this->active_button = this->pressed_button;
        } else if (this->pressed_button != this->over_button) {
            this->active_button = -1;
        } else {
            this->active_button = this->pressed_button;
        }
    } else {
        if (this->pressed_button == -1) {
            this->active_button = this->over_button;
        }
    }
    if (this->pressed_button == -1) {
        if (this->active_button != -1) {
            this->bmp_active_button = this->bmp_button[this->active_button];
            this->rect_active_button = this->rect_buttons[this->active_button];
        }
    } else if (this->over_button == this->pressed_button) {
        this->bmp_active_button = this->bmp_pressed[this->pressed_button];
        if (UseA1MainMenu()) {
            this->rect_active_button = this->rect_labels[this->pressed_button];
        } else {
            this->rect_active_button = this->rect_buttons[this->pressed_button];
        }
        this->active_button = this->pressed_button;
    }
    if ((((uint8_t)this->disable_mask) & (1u << (this->over_button & 0x1f))) != 0) {
        this->bmp_active_button = nullptr;
    }
}


// 4abb5e (client: 4afb8e)
void VisMainMenu::LoadSfx() {
    this->FreeSfx();
    ReloadSfx(&this->snd_btn_click, "SFX\\ChrGen\\Ok.wav");
}


// 4abb87 (client: 4afbb7)
void VisMainMenu::FreeSfx() {
    FreeSfxSample(&this->snd_btn_click);
}


// Resolve an original main-menu BMP: first try the active locale path (which also
// falls back to main\graphics\MainMenu\ via Resources::GetFatInfo), then try the
// other locale if the active locale omitted the original menu BMPs.
static std::string ResolveMainMenuAsset(const char* localized_path, const char* file_name) {
    ResArchiveFile f;
    if (f.Open(localized_path, BinaryFile::kRead)) {
        f.Close();
        return std::string(localized_path);
    }

    std::string other_locale_path;
    other_locale_path = StrFormat("locale\\%s\\graphics\\MainMenu\\%s",
                             tangar_cfg::z_russian ? "en" : "ru", file_name);
    if (f.Open(other_locale_path.c_str(), BinaryFile::kRead)) {
        f.Close();
        return other_locale_path;
    }

    return std::string(localized_path);
}


// 4aada7 (client: 4aedd7)
void VisMainMenu::LoadGraphics() {
#ifdef A2TANGAR_HAT
    if (!tangar_cfg::IsOriginalMenu()) {
        // Tangar MENU_load (client 4AEDF5): the retail graphics load (including
        // the FreeGraphics call) is skipped entirely; the custom menu assets are
        // loaded lazily instead. Fatal error if the files are absent, exactly as
        // in the manager patch.
        tangar_menu::Load();
        return;
    }
#endif
    std::string str;
    this->FreeGraphics();
    if (UseA1MainMenu()) {
        const bool use_locale = HasA1LocaleMainMenu();
        this->bmp_menu_mask = new CBmp256(use_locale ? tangar_locale::gfx_menu_mask : "main\\graphics\\MainMenu\\MenuMask.bmp");
        g_mousept.Update();
        this->bmp_menu = new CBmp64(use_locale ? tangar_locale::gfx_menu : "main\\graphics\\MainMenu\\menu_.bmp");
        g_mousept.Update();
        for (int32_t i = 0; i < 8; i++) {
            str = StrFormat(use_locale ? tangar_locale::gfx_button_p_fmt : "main\\graphics\\MainMenu\\button%dp.bmp", i + 1);
            this->bmp_pressed.push_back(new CBmp64(str.c_str()));
            g_mousept.Update();
            str = StrFormat(use_locale ? tangar_locale::gfx_button_fmt : "main\\graphics\\MainMenu\\button%d.bmp", i + 1);
            this->bmp_button.push_back(new CBmp64(str.c_str()));
            g_mousept.Update();
            this->bmp_labels.push_back(nullptr);
        }
        this->bmp_active_button = nullptr;
        return;
    }
    this->bmp_menu_mask = new CBmp256(ResolveMainMenuAsset(tangar_locale::gfx_menu_mask, "MenuMask.bmp").c_str());
    g_mousept.Update();
    this->bmp_menu = new CBmp64(ResolveMainMenuAsset(tangar_locale::gfx_menu, "menu_.bmp").c_str());
    g_mousept.Update();
    this->sprite = new CA16("graphics\\interface\\sprites.16a");
    this->sprite->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    for (int32_t i = 0; i < 8; i++) {
        std::string rel;
        str = StrFormat(tangar_locale::gfx_button_p_fmt, i + 1);
        rel = StrFormat("button%dp.bmp", i + 1);
        this->bmp_pressed.push_back(new CBmp64(ResolveMainMenuAsset(str.c_str(), rel.c_str()).c_str()));
        g_mousept.Update();
        str = StrFormat(tangar_locale::gfx_button_fmt, i + 1);
        rel = StrFormat("button%d.bmp", i + 1);
        this->bmp_button.push_back(new CBmp64(ResolveMainMenuAsset(str.c_str(), rel.c_str()).c_str()));
        g_mousept.Update();
        str = StrFormat(tangar_locale::gfx_text_fmt, i + 1);
        rel = StrFormat("text%d.bmp", i + 1);
        this->bmp_labels.push_back(new CBmp64(ResolveMainMenuAsset(str.c_str(), rel.c_str()).c_str()));
        g_mousept.Update();
    }
    this->bmp_active_button = nullptr;
}


// 4ab07b (client: 4af0ab)
void VisMainMenu::FreeGraphics() {
    if (this->bmp_menu != nullptr) {
        delete this->bmp_menu;
    }
    this->bmp_menu = nullptr;
    if (this->bmp_menu_mask != nullptr) {
        delete this->bmp_menu_mask;
    }
    this->bmp_menu_mask = nullptr;
    if (this->sprite != nullptr) {
        delete this->sprite;
    }
    this->sprite = nullptr;
    while (!this->bmp_pressed.empty()) {
        if (this->bmp_pressed[0] != nullptr) {
            delete this->bmp_pressed[0];
        }
        VecRemoveAt(this->bmp_pressed, 0);
        if (this->bmp_button[0] != nullptr) {
            delete this->bmp_button[0];
        }
        VecRemoveAt(this->bmp_button, 0);
        if (this->bmp_labels[0] != nullptr) {
            delete this->bmp_labels[0];
        }
        VecRemoveAt(this->bmp_labels, 0);
    }
}


// 4aa926 (client: 4ae956)
VisMainMenu::VisMainMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
: VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}


// 4aaab6 (client: 4aeae6) - (deleting dtor thunk ??_G at 4ABBB0 is compiler-generated)
VisMainMenu::~VisMainMenu() {
    this->FreeGraphics();
    this->FreeSfx();
}

// 44f0e8 (client: 45240d)
void VisConfirmMenu::OnCreate() {
    VisLabel* label = new VisLabel(1, 0x28, 0x20, 0xE8, 0x50, this->txt, g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddChild(label);

    Rect ok_rect(
        this->rect.Width() / 8,
        this->rect.Height() - 0x60,
        this->rect.Width() * 7 / 8,
        this->rect.Height() - 0x48);

    Rect cancel_rect(
        this->rect.Width() / 8,
        this->rect.Height() - 0x48,
        this->rect.Width() * 7 / 8,
        this->rect.Height() - 0x30);

    MenuButton* ok_btn = new MenuButton(2, ok_rect, txt_dialogs.GetLine(0x2B), g_font1, nullptr, 0x41D, 0x56, g_EmptyStrConfirmHint);
    this->AddElement(ok_btn, ok_rect.Height());

    MenuButton* cancel_btn = new MenuButton(3, cancel_rect, txt_dialogs.GetLine(0x9A), g_font1, nullptr, 0x446, 0x43, g_EmptyStrCancelHint);
    this->AddElement(cancel_btn, cancel_rect.Height());
}

// 44f30d (client: 452632)
int32_t VisConfirmMenu::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    return VisMenuWnd::MsgProc(msg, wparam, lparam);
}

// 44f0a2 (client: 4523c7)
VisConfirmMenu::VisConfirmMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const char* _txt, const Rect& _r)
: VisMenuWnd(_id, l, t, r, b, nullptr, 0, _r) {
    this->txt = _txt;
}

// 450bd0 (client: 4548d0)
VisConfirmMenu::~VisConfirmMenu() {
}

// 43c60c (client: 43ea1c)
void VisCredits::Draw() {
    if (this->flag == 0) {
        return;
    }

    static uint8_t credits_timing_init = 0; // 65995C
    static uint32_t credits_scroll_time = 0; // 659958
    if (credits_timing_init == 0) {
        credits_timing_init = 1;
        credits_scroll_time = GetTicksMs();
    }

    uint32_t now = GetTicksMs();
    int32_t line_height = g_font1->GetHeight();
    int32_t left = this->rect.TopLeft().x;
    int32_t top = this->rect.TopLeft().y;
    Rect saved_clip;
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);

    if (now - credits_scroll_time < 0x17) {
        return;
    }

    this->scroll -= 1;
    if (this->scroll < 0) {
        this->first_visible = abs(this->scroll) / line_height;
    } else {
        this->first_visible = 0;
    }

    GetClipRect(&saved_clip);
    SetClipRect(screen_rect);
    int32_t last = this->first_visible + 1 + 0x1e0 / line_height;
    if (last > this->text.GetCount()) {
        last = this->text.GetCount();
    }
    int32_t first = (this->first_visible - 10 < 0) ? 0 : this->first_visible - 10;

    {
    RenderScope scope(RenderLayer::Gui);
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);

    for (int32_t i = first; i < last; i++) {
        char* line = this->text.GetLine(i);
        if (*line == '"') {
            CBmp64* bmp = nullptr;
            if (MapLookup(this->bitmaps, std::string(this->text.GetLine(i)), bmp) && bmp != nullptr) {
                int32_t width = bmp->GetWidth();
                bmp->Draw(left + 0x140 - width / 2, top + this->scroll + i * line_height, 0, 0, 0);
            }
        } else if (i == 0) {
            g_font1->DrawTxt(left + 0x140, top + this->scroll + i * line_height, this->text.GetLine(0), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
        } else {
            if (strlen(this->text.GetLine(i - 1)) == 0) {
                g_font1->DrawTxt(left + 0x140, top + this->scroll + i * line_height, this->text.GetLine(i), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
            } else {
                g_font1->DrawTxt(left + 0x140, top + this->scroll + i * line_height, this->text.GetLine(i), CGameFont::ALIGN_HCENTER, clrsh_TechBlack);
            }
        }
    }

    }
    SetClipRect(saved_clip);

    if (this->first_visible >= last) {
        this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
    }

    credits_scroll_time = GetTicksMs();
}

// 43c438 (client: 43e848)
void VisCredits::OnCreate() {
    this->bitmaps.clear();
    this->AddChild(new VisButton(4, 0, 0, 0, 0, " ", g_font1, clrsh_TechBlack, 0x445, 0, nullptr));
}

// 43c595 (client: 43e9a5)
int32_t VisCredits::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if (msg == VIS_MSG_FRAME_TICK) {
        this->Redraw();
    }
    return VisScreen::MsgProc(msg, wparam, lparam);
}

// 43c4d6 (client: 43e8e6)
void VisCredits::DoOpen() {
    g_mousept.DisableHint();
    this->scroll = 0x1e0;
    this->LoadContent();
    this->flag = 1;
    g_mousept.HideMouse();
    {
    RenderScope scope(RenderLayer::Gui);
    FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
    }
    FlushScreen();
    VisScreen::DoOpen();
}

// 43c9b5 (client: 43edc5)
void VisCredits::LoadContent() {
    this->FreeContent();
    this->text.LoadChunkFile(tangar_locale::credits);
    for (int32_t i = 0; i < this->text.GetCount(); i++) {
        char* line = this->text.GetLine(i);
        if (*line != '"') {
            continue;
        }
        std::string name(line);
        name = StrMid(name, 1);
        name = StrLeft(name, IntSize(name) - 1);
        name = std::string(tangar_locale::gfx_logo_dir) + name;
        this->bitmaps[this->text.GetLine(i)] = new CBmp64(name.c_str());
    }
}

// 43cb77 (client: 43ef87)
void VisCredits::FreeContent() {
    for (auto& kv : this->bitmaps) {
        delete kv.second;
    }
    this->bitmaps.clear();
    this->text.Free();
}

// 43c553 (client: 43e963)
void VisCredits::DoClose(uint32_t code) {
    this->FreeContent();
    g_mousept.ShowMouse();
    this->flag = 0;
    VisScreen::DoClose(code);
    g_mousept.EnableHint();
}

// 43c5d4 (client: 43e9e4)
int32_t VisCredits::OnKeyDown(uint32_t wparam) {
    this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
    return VisScreen::OnKeyDown(wparam);
}

// 43c5f5 (client: 43ea05)
int32_t VisCredits::OnLButtonDown(uint32_t wparam, Point pos) {
    this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
    return 0;
}

// 43c9a8 (client: 43edb8)
void VisCredits::DrawBackground(Rect* rect) {
}

// 43c337 (client: 43e747)
VisCredits::VisCredits(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b)
    : VisScreen(_id, l, t, r, b, nullptr) {
    this->OnCreate();
}

// 43c3c6 (client: 43e7d6)
VisCredits::~VisCredits() {
    this->FreeContent();
}

// 441c7f (client: 44424e)
void VisDropGold::OnCreate() {
    VisTextBox* textbox = new VisTextBox(10000005, 30, 65, 266, 85, g_font1, clrsh_TechBlack, nullptr);
    this->AddChild(textbox);

    VisButton* btn_ok = new VisButton(10000001, 68, this->rect.Height() - 50, 138, this->rect.Height() - 30, txt_dialogs.GetLine(0), g_font1, clrsh_TechBlack, 0x445, 0, txt_dialogs.GetLine(0x2e));
    this->AddChild(btn_ok);

    VisButton* btn_cancel = new VisButton(10000002, 158, this->rect.Height() - 50, 228, this->rect.Height() - 30, txt_dialogs.GetLine(1), g_font1, clrsh_TechBlack, 0x446, 0, txt_dialogs.GetLine(0x2f));
    this->AddChild(btn_cancel);

    VisLabel* lbl_title = new VisLabel(10000003, 20, 20, 276, 40, txt_dialogs.GetLine(0x30), g_font1, clrsh_TechBlack, CGameFont::ALIGN_HCENTER);
    this->AddChild(lbl_title);

    VisLabel* lbl_subtitle = new VisLabel(10000004, 20, 40, 276, 60, txt_dialogs.GetLine(0x31), g_font1, clrsh_TechBlack, CGameFont::ALIGN_HCENTER);
    this->AddChild(lbl_subtitle);
}

// 441fee (client: 4445c0)
void VisDropGold::DoClose(uint32_t code) {
    MainWindow* main_wnd = GetMainWindow();

    if (code == VIS_MSG_HIDE_SCREEN) {
        VisTextBox* textbox = (VisTextBox*)this->FindChild(10000005);
        if (textbox != nullptr) {
            strncpy(this->amount_text, textbox->text.c_str(), sizeof(this->amount_text) - 1);
            this->amount_text[sizeof(this->amount_text) - 1] = '\0';
        } else {
            this->amount_text[0] = '\0';
        }

        float amount = 0.0f;
        sscanf(this->amount_text, "%f", &amount);

        if (amount < 0.0f) {
            amount = 0.0f;
        }

        if ((float)(int32_t)main_wnd->vis_map_context->my_main_unit->gold < amount) {
            amount = (float)(int32_t)main_wnd->vis_map_context->my_main_unit->gold;
        }

        TokenEntry* entry = main_wnd->vis_invtype1->PickupSlotItem(this->selection, (int32_t)amount);
        if (entry != nullptr) {
            main_wnd->vis_map_context->my_main_unit->gold -= entry->count;
            main_wnd->vis_map_context->SendDropGold(entry->count, main_wnd->vis_map_context->my_unit->tileX | (main_wnd->vis_map_context->my_unit->tileY << 8));
            main_wnd->ResetItemCursor();
            delete entry;
        }
    }

    VisScreen::DoClose(code);
}

// 441f3c (client: 44450e)
int32_t VisDropGold::OnKeyDown(uint32_t wparam) {
    MainWindow* main_wnd = GetMainWindow();

    if (wparam == VK_RETURN) {
        main_wnd->PostMessage(0x445, 0, 0);
        return 1;
    }

    if (wparam == VK_ESCAPE) {
        main_wnd->PostMessage(0x446, 0, 0);
        return 1;
    }

    return VisScreen::OnKeyDown(wparam);
}

// 441fa3 (client: 444575)
void VisDropGold::DoOpen() {
    strcpy(this->amount_text, "0");

    CVisualObject* textbox = this->FindChild(10000005);
    textbox->ReadData(this->amount_text);

    VisScreen::DoOpen();
}

// 441f1f (client: 4444f1)
void VisDropGold::Redraw() {
    {
    RenderScope scope(RenderLayer::Gui);
    CVisualObject::Redraw();
    }
}

// 4a7a30 (client: 4aba60)
void VisDropGold::SetSelection(int32_t idx) {
    this->selection = idx;
}

// 441bec (client: 4441bb)
VisDropGold::VisDropGold(int32_t _id, int32_t _x, int32_t _y)
    : VisScreen(_id, _x, _y, _x + 0x128, _y + 0xA8, nullptr) {
    this->OnCreate();
}

// 441c63 (client: 444232) - (44F870 is the ??_G thunk)
VisDropGold::~VisDropGold() {
}

// 432d58 (client: 434e90)
void VisStartGameTextBox::Draw() {
    Point tl = this->screen->GetRect().TopLeft();
    uint32_t now = GetTicksMs();

    std::string str;

    {
    RenderScope scope(RenderLayer::Gui);
    if (this->is_active != 0 && this->TestFlags(FLAG_FOCUS)) {
        str = this->text + '|';
    } else {
        str = this->text;
    }

    g_font4->DrawTxt(tl.x + this->rect.left, tl.y + this->rect.bottom - g_font4->GetHeight(), str.c_str(), CGameFont::ALIGN_LEFT_TOP, this->clr);

    if ((now - this->ts) > 500) {
        this->ts = now;
        this->is_active = this->is_active ^ 1;
    }
    }
}

// 432c1f (client: 434d56)
int32_t VisStartGameTextBox::OnMouseMove(uint32_t wparam, Point pos) {
    Point tl = this->screen->GetRect().TopLeft();

    if ((this->rect + tl).PtInRect(pos)) {
        this->clr = this->clr_active;
    } else {
        this->clr = this->clr_inactive;
    }

    return 0;
}

// 432c9e (client: 434dd5)
int32_t VisStartGameTextBox::OnLButtonDown(uint32_t wparam, Point pos) {
    if (this->rect.PtInRect(pos)) {
        this->screen->FocusTo(this, true);
    }

    return 0;
}

// 432ce3 (client: 434e1a)
int32_t VisStartGameTextBox::OnKeyDown(uint32_t wparam) {
    if (wparam == VK_BACK) {
        this->BackspaceChar();
        return 1;
    }

    return CVisualObject::OnKeyDown(wparam);
}

// 432d1b (client: 434e52)
int32_t VisStartGameTextBox::OnChar(uint32_t wparam) {
    int32_t len = IntSize(this->text);
    if (len < 10) {
        this->AcceptChar(EncodeChar((uint8_t)wparam));
    }
    return 1;
}

// 432ea3 (client: 434fdb)
const char* VisStartGameTextBox::GetHint() {
    if (this->screen->dialogActiveFlag == 0) {
        return nullptr;
    }

    return TxtFile::AllLines[0x100];
}

// 438d80 (client: 43add0)
std::string VisStartGameTextBox::GetText() {
    return this->text;
}

// 432c03 (client: 434d3a)
void VisStartGameTextBox::SetText(const std::string& text) {
    this->text = text;
}

// 432b80 (client: 434cb7)
void VisStartGameTextBox::BackspaceChar() {
    this->text = StrLeft(this->text, IntSize(this->text) - 1);
    this->screen->PlayLabelInputSound();
}

// 432ad1 (client: 434c02)
void VisStartGameTextBox::InitTextBox() {
    this->clr_active = palette_paris_daisy->GetPalette(0);
    this->clr_inactive = palette_paris_daisy->GetPalette(0);
    this->clr = this->clr_inactive;
    this->is_active = 1;
    this->ts = GetTicksMs();
    this->flags |= 2;
}

// client: 434c63 (client variant also rejects '~')
// 432b33 (client: 434c63)
void VisStartGameTextBox::AcceptChar(uint8_t ch) {
    this->is_active = 1;
    this->ts = GetTicksMs();
    if (ch >= ' ' && ch != '~') {
        this->screen->PlayLabelInputSound();
        this->text += (char)ch;
    }
}

// 4329f9 (client: 434b2a)
VisStartGameTextBox::VisStartGameTextBox(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisStartGame* screen)
    : CVisualObject(_id, l, t, r, b, nullptr) {
    this->screen = screen;
    this->InitTextBox();
}

// 4dd54c (client: 4e1ecf)
void VisListBoxDiplomacy::UpdateRadioPositions(int32_t vis_start_index) {
    for (int32_t i = 0; i < IntSize(*this->diplomacy); i++) {
        bool hidden;
        if (i < this->vis_start_index || this->vis_start_index + this->num_vis_entry <= i) {
            hidden = true;
        } else {
            hidden = false;
        }

        (*this->enemy_radios)[i]->ChangeFlags(FLAG_HIDDEN, hidden);
        (*this->ally_radios)[i]->ChangeFlags(FLAG_HIDDEN, hidden);
        (*this->see_radios)[i]->ChangeFlags(FLAG_HIDDEN, hidden);
        (*this->mute_radios)[i]->ChangeFlags(FLAG_HIDDEN, hidden);

        int32_t top = (i - vis_start_index) * this->entry_height_full;
        int32_t bottom = top + 0x18;
        (*this->enemy_radios)[i]->SetRect(200, top, 0xfa, bottom);
        (*this->ally_radios)[i]->SetRect(0x10e, top, 0x140, bottom);
        (*this->see_radios)[i]->SetRect(0x154, top, 0x186, bottom);
        (*this->mute_radios)[i]->SetRect(0x19a, top, 0x1cc, bottom);
    }
}

// 4dd0bd (client: 4e1a40)
void VisListBoxDiplomacy::DrawItem(int32_t idx, Point pos, uint16_t* clr) {
    if (this->IsValidIndex(idx)) {
        DiplomacyEntry* entry = (*this->diplomacy)[idx];
        std::string label = entry->name;
        if (ActiveCampaign().client_synced &&
            ActiveCampaign().client_main_player_id != 0 &&
            entry->player_id == ActiveCampaign().client_main_player_id) {
            label += " (!)";
        }
        this->font->DrawTextWithShadow(pos.x, pos.y + (this->entry_height_full - this->entry_height) / 2, label.c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

        (*this->enemy_radios)[idx]->Draw();
        (*this->ally_radios)[idx]->Draw();
        (*this->see_radios)[idx]->Draw();
        (*this->mute_radios)[idx]->Draw();
    }
}

// 4dd7f3 (client: 4e2176)
int32_t VisListBoxDiplomacy::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    int32_t count = IntSize(*this->diplomacy);

    if (msg == VIS_MSG_SET_OPTION) {
        if ((int32_t)wparam < count * 2) {
            CVisualObject* radio = this->FindChild(wparam);
            CVisualObject* other_radio = this->FindChild((wparam + count) % (count << 1));

            int32_t state = 0;
            int32_t other_state = 0;
            radio->WriteData(&state);
            other_radio->WriteData(&other_state);

            if (state != 0 && other_state != 0) {
                other_state = 0;
                other_radio->ReadData(&other_state);
                other_radio->Redraw();
            }

            return 1;
        }

        return 0;
    }

    return VisListBox::MsgProc(msg, wparam, lparam);
}

// 4dcf98 (client: 4e191b)
void VisListBoxDiplomacy::SelectItem(int32_t idx) {
    if (idx < 0) {
        idx = 0;
    }

    int32_t count = IntSize(*this->diplomacy);

    int32_t start;
    if (idx < count - this->num_vis_entry) {
        start = idx;
    } else {
        start = count - this->num_vis_entry;
    }

    this->vis_start_index = start;
    this->selected_index = start;

    this->UpdateRadioPositions(this->vis_start_index);
    this->Redraw();

    VisScrollBar* scrollbar = (VisScrollBar*)this->parent->FindChild(this->scrollbox_id);
    if (scrollbar != nullptr) {
        scrollbar->SetPos(this->vis_start_index, (count - this->num_vis_entry) + 1);
    }

    this->parent->MsgProc(VIS_MSG_SET_OPTION, this->id, this->vis_start_index);
}

// 4dd44a (client: 4e1dcd)
int32_t VisListBoxDiplomacy::OnLButtonDown(uint32_t wparam, Point pos) {
    int32_t idx = this->YToIndex(pos.y);
    if (idx < this->num_vis_entry) {
        if (this->vis_start_index + idx < IntSize(*this->diplomacy) - 1) {
            idx = this->vis_start_index + idx;
        } else {
            idx = IntSize(*this->diplomacy) - 1;
        }
        this->selected_index = idx;
    }

    this->Redraw();

    if (0 < this->scrollbox_id) {
        VisScrollBar* scrollbar = (VisScrollBar*)this->parent->FindChild(this->scrollbox_id);
        if (scrollbar != nullptr) {
            scrollbar->SetPos(this->selected_index, IntSize(*this->diplomacy));
        }
    }

    this->parent->MsgProc(VIS_MSG_SET_OPTION, this->id, this->selected_index);
    return 1;
}

// 4dd098 (client: 4e1a1b)
int32_t VisListBoxDiplomacy::IsValidIndex(int32_t idx) {
    return idx < IntSize(*this->enemy_radios);
}

// 4dd8c5 (client: 4e2248)
int32_t VisListBoxDiplomacy::OnKeyDown(uint32_t wparam) {
    return CVisualObject::OnKeyDown(wparam);
}

// 4e3d30 (client: 4e9cc0)
void VisListBoxDiplomacy::DrawSelection(Point pos, const Rect& r) {
}
