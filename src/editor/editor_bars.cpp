#include "editor/editor_bars.h"

#include "editor/editor_assets.h"
#include "editor/editor_dialogs_items.h"
#include "editor/editor_dialogs_util.h"
#include "editor/editor_doc.h"
#include "editor/editor_gfx.h"
#include "editor/editor_state.h"
#include "editor/editor_templates.h"
#include "editor/editor_view.h"

// Global state flags used by dialog bars
int32_t g_StructBarHasSettings = 0;      // editor: 4a4a2c
static int32_t g_UnitBarInitialized = 0; // editor: 4a4adc
static int32_t g_UnitBarResetOnRadio = 1;// editor: 47ddb0

static void ReplaceStaticBitmap(CWnd* pic_wnd, CBitmap* new_bmp) {
    HBITMAP old_hbmp = reinterpret_cast<HBITMAP>(
        ::SendMessageA(pic_wnd->m_hWnd, STM_GETIMAGE, IMAGE_BITMAP, 0));
    if (old_hbmp != nullptr) {
        CGdiObject* obj = CGdiObject::FromHandle(old_hbmp);
        if (obj != nullptr) {
            delete obj;
        }
    }
    HBITMAP hbmp = (new_bmp != nullptr) ? static_cast<HBITMAP>(new_bmp->m_hObject) : nullptr;
    ::SendMessageA(pic_wnd->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(hbmp));
}

static CBitmap* MakeUnitPreviewBitmap(UnitInfo* uinfo) {
    if (uinfo->palette_count != 0) {
        if (uinfo->palettes[0]->colors == nullptr) {
            uinfo->palettes[0]->SetPalette(uinfo->raw_palettes[0], 16, 2, 1);
        }
        UnitSpriteFile* sf = g_UnitSpriteFiles[uinfo->file_idx];
        if (sf->loaded == 0) {
            sf->Load();
        }
        return sf->sprites->CreateCBitmap(
            0xB4, 0xB4, 1, 1, 1, reinterpret_cast<intptr_t>(uinfo->palettes[0]));
    }
    UnitSpriteFile* sf = g_UnitSpriteFiles[uinfo->file_idx];
    if (sf->loaded == 0) {
        sf->Load();
    }
    return sf->sprites->CreateCBitmap(
        0xB4, 0xB4, 1, 1, 1, reinterpret_cast<intptr_t>(g_PlayerPalettes[1]));
}

// ============================================================================
// CObjectBar (IDD 185)
// ============================================================================

BEGIN_MESSAGE_MAP(CObjectBar, CDialogBar)
    ON_MESSAGE(WM_INITDIALOG, &CObjectBar::OnInitDialogMsg)
    ON_LBN_SELCHANGE(0x04DC, &CObjectBar::OnSelChangeObject)
    ON_WM_PAINT()
END_MESSAGE_MAP()

// editor: 42d060
CObjectBar::CObjectBar() {
}

// editor: 42d080
void CObjectBar::DoDataExchange(CDataExchange* pDX) {
    CDialogBar::DoDataExchange(pDX);
}

// editor: 42d440
LRESULT CObjectBar::OnInitDialogMsg(WPARAM /*wParam*/, LPARAM /*lParam*/) {
    return this->OnInitDialog();
}

// editor: 42d0a0
BOOL CObjectBar::OnInitDialog() {
    this->GetDlgItem(0x04DB);
    CWnd* list_wnd = this->GetDlgItem(0x04DC);
    this->UpdateData(FALSE);

    for (int32_t i = 0; i < g_ObjectInfos.GetSize(); i++) {
        ObjectInfo* info = g_ObjectInfos[i];
        if (info->in_map_editor != 0) {
            LRESULT idx = ::SendMessageA(list_wnd->m_hWnd, LB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(info->desc_text));
            if (static_cast<int32_t>(g_SelectedObjectId) - 1 == info->id) {
                ::SendMessageA(list_wnd->m_hWnd, LB_SETCURSEL, static_cast<WPARAM>(idx), 0);
            }
            ::SendMessageA(list_wnd->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(idx),
                           static_cast<LPARAM>(info->id));
        }
    }

    LRESULT sel = ::SendMessageA(list_wnd->m_hWnd, LB_GETCURSEL, 0, 0);
    ::SendMessageA(list_wnd->m_hWnd, LB_SETTOPINDEX, static_cast<WPARAM>(sel), 0);
    return TRUE;
}

// editor: 42d180
void CObjectBar::OnSelChangeObject() {
    this->UpdateData(TRUE);
    CWnd* pic_wnd = this->GetDlgItem(0x04DB);
    CWnd* list_wnd = this->GetDlgItem(0x04DC);

    LRESULT sel = ::SendMessageA(list_wnd->m_hWnd, LB_GETCURSEL, 0, 0);
    LRESULT obj_id = ::SendMessageA(list_wnd->m_hWnd, LB_GETITEMDATA, static_cast<WPARAM>(sel), 0);

    int32_t found_idx = 0;
    for (; found_idx < g_ObjectInfos.GetSize(); found_idx++) {
        if (g_ObjectInfos[found_idx]->id == obj_id) {
            break;
        }
    }

    if (found_idx < g_ObjectInfos.GetSize() && g_ObjectInfos[found_idx]->in_map_editor != 0) {
        ObjectInfo* info = g_ObjectInfos[found_idx];
        ObjectSpriteFile* sf = g_ObjectSpriteFiles[info->file_idx];
        if (sf->loaded == 0) {
            sf->Load();
        }
        if (sf->sprites != nullptr) {
            CBitmap* bmp = sf->sprites->CreateCBitmap(0x80, 0x80, info->sprite_idx, 1, 1, 8);
            ReplaceStaticBitmap(pic_wnd, bmp);
        }
    }

    g_SelectedObjectId = static_cast<uint8_t>(obj_id + 1);
}

// editor: 42d2b0
void CObjectBar::OnPaint() {
    CPaintDC dc(this);
    CWnd* pic_wnd = this->GetDlgItem(0x04DB);
    CWnd* list_wnd = this->GetDlgItem(0x04DC);

    int32_t target_id = static_cast<int32_t>(g_SelectedObjectId) - 1;
    int32_t found_idx = 0;
    for (; found_idx < g_ObjectInfos.GetSize(); found_idx++) {
        if (g_ObjectInfos[found_idx]->id == target_id) {
            break;
        }
    }

    if (found_idx < g_ObjectInfos.GetSize() && g_ObjectInfos[found_idx]->in_map_editor != 0) {
        ObjectInfo* info = g_ObjectInfos[found_idx];
        ObjectSpriteFile* sf = g_ObjectSpriteFiles[info->file_idx];
        if (sf->loaded == 0) {
            sf->Load();
        }
        if (sf->sprites != nullptr) {
            CBitmap* bmp = sf->sprites->CreateCBitmap(0x80, 0x80, info->sprite_idx, 1, 1, 8);
            ReplaceStaticBitmap(pic_wnd, bmp);
        }

        WPARAM lb_idx = 0;
        LRESULT item_id = ::SendMessageA(list_wnd->m_hWnd, LB_GETITEMDATA, 0, 0);
        while (item_id != target_id && item_id != LB_ERR) {
            lb_idx++;
            item_id = ::SendMessageA(list_wnd->m_hWnd, LB_GETITEMDATA, lb_idx, 0);
        }
        ::SendMessageA(list_wnd->m_hWnd, LB_SETCURSEL, lb_idx, 0);
        ::SendMessageA(list_wnd->m_hWnd, LB_SETTOPINDEX, lb_idx, 0);
    }
}

// ============================================================================
// CStructBar (IDD 226)
// ============================================================================

BEGIN_MESSAGE_MAP(CStructBar, CDialogBar)
    ON_CBN_SELCHANGE(0x0410, &CStructBar::OnSelChangePlayer)
    ON_LBN_SELCHANGE(0x04D9, &CStructBar::OnSelChangeStruct)
    ON_WM_PAINT()
    ON_EN_KILLFOCUS(0x0411, &CStructBar::OnKillFocusHp)
    ON_EN_CHANGE(0x0411, &CStructBar::OnChangeHp)
    ON_BN_CLICKED(0x052C, &CStructBar::OnStructProps)
    ON_MESSAGE(WM_INITDIALOG, &CStructBar::OnInitDialogMsg)
END_MESSAGE_MAP()

// editor: 432ec0
CStructBar::CStructBar()
    : players_ptr(nullptr)
    , instances_ptr(nullptr)
    , list_structs(nullptr)
    , pic_preview(nullptr)
    , spin_hp(nullptr)
    , combo_players(nullptr)
    , selected_flags_102(0) {
}

// editor: 417770
CStructBar::~CStructBar() {
}

// editor: 432f50
void CStructBar::DoDataExchange(CDataExchange* pDX) {
    CDialogBar::DoDataExchange(pDX);
    DDX_Control(pDX, 0x052C, this->btn_props);
}

// editor: 42d440
LRESULT CStructBar::OnInitDialogMsg(WPARAM /*wParam*/, LPARAM /*lParam*/) {
    return this->OnInitDialog();
}

// editor: 432f80
BOOL CStructBar::OnInitDialog() {
    this->list_structs = this->GetDlgItem(0x04D9);
    this->pic_preview = this->GetDlgItem(0x04DA);
    this->spin_hp = this->GetDlgItem(0x0412);

    ::SendMessageA(this->spin_hp->m_hWnd, UDM_SETRANGE, 0, 0x0001270F);
    this->UpdateData(FALSE);

    for (int32_t i = 0; i < g_StructureInfos.GetSize(); i++) {
        StructureInfo* info = g_StructureInfos[i];
        if (info != nullptr && info->variable_size == 0) {
            LRESULT idx = ::SendMessageA(this->list_structs->m_hWnd, LB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(info->desc_text));
            ::SendMessageA(this->list_structs->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(idx),
                           static_cast<LPARAM>(info->id));
        }
    }

    return TRUE;
}

// editor: 433050
void CStructBar::OnSelChangePlayer() {
    this->combo_players = this->GetDlgItem(0x0410);
    LRESULT sel = ::SendMessageA(this->combo_players->m_hWnd, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && this->players_ptr != nullptr) {
        g_CurrentStructTemplate.player = (*this->players_ptr)[static_cast<int32_t>(sel)];
    }
}

// editor: 433090
void CStructBar::OnSelChangeStruct() {
    this->list_structs = this->GetDlgItem(0x04D9);
    this->pic_preview = this->GetDlgItem(0x04DA);
    this->combo_players = this->GetDlgItem(0x0410);

    LRESULT sel = ::SendMessageA(this->list_structs->m_hWnd, LB_GETCURSEL, 0, 0);
    LRESULT st_id = ::SendMessageA(this->list_structs->m_hWnd, LB_GETITEMDATA, static_cast<WPARAM>(sel), 0);
    this->UpdateData(TRUE);

    if (st_id >= 0 && st_id < g_StructureInfos.GetSize()) {
        StructureInfo* info = g_StructureInfos[static_cast<int32_t>(st_id)];
        if (info != nullptr && info->variable_size == 0) {
            if (info->loaded == 0) {
                info->Load();
            }
            CBitmap* bmp = info->sprites->CreateCBitmap(
                0xE6, 0xE0, 0, info->tile_width, info->full_height, 8);
            ReplaceStaticBitmap(this->pic_preview, bmp);
        }
    }

    CString item_text;
    static_cast<CListBox*>(this->list_structs)->GetText(static_cast<int>(sel), item_text);
    if (item_text.Find("Shop") != -1 || item_text.Find("Inn") != -1 || item_text.Find("Usable") != -1) {
        g_StructBarHasSettings = 1;
    } else {
        g_StructBarHasSettings = 0;
    }

    g_CurrentStructTemplate.type_id = static_cast<int32_t>(st_id);
}

// editor: 433270
void CStructBar::OnPaint() {
    CPaintDC dc(this);
    this->list_structs = this->GetDlgItem(0x04D9);
    this->pic_preview = this->GetDlgItem(0x04DA);
    this->combo_players = this->GetDlgItem(0x0410);

    this->UpdateData(TRUE);
    this->selected_flags_102 = g_CurrentStructTemplate.hp;
    this->SetDlgItemInt(0x0411, static_cast<UINT>(g_CurrentStructTemplate.hp), FALSE);
    this->SetDlgItemInt(0x0454, static_cast<UINT>(g_CurrentStructTemplate.id), FALSE);

    if (this->players_ptr != nullptr) {
        ::SendMessageA(this->combo_players->m_hWnd, CB_RESETCONTENT, 0, 0);
        if (g_CurrentStructTemplate.player == nullptr && this->players_ptr->GetSize() > 0) {
            g_CurrentStructTemplate.player = (*this->players_ptr)[0];
        }
        for (int32_t i = 0; i < this->players_ptr->GetSize(); i++) {
            CPlayer* p = (*this->players_ptr)[i];
            ::SendMessageA(this->combo_players->m_hWnd, CB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(p->name));
            if (g_CurrentStructTemplate.player == p) {
                ::SendMessageA(this->combo_players->m_hWnd, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            }
        }
    }

    this->UpdateData(FALSE);

    WPARAM lb_idx = 0;
    LRESULT item_id = ::SendMessageA(this->list_structs->m_hWnd, LB_GETITEMDATA, 0, 0);
    while (item_id != g_CurrentStructTemplate.type_id && item_id != LB_ERR) {
        lb_idx++;
        item_id = ::SendMessageA(this->list_structs->m_hWnd, LB_GETITEMDATA, lb_idx, 0);
    }

    int32_t st_id = g_CurrentStructTemplate.type_id;
    if (st_id >= 0 && st_id < g_StructureInfos.GetSize()) {
        StructureInfo* info = g_StructureInfos[st_id];
        if (info != nullptr && info->variable_size == 0) {
            if (info->loaded == 0) {
                info->Load();
            }
            CBitmap* bmp = info->sprites->CreateCBitmap(
                0xE6, 0xE0, 0, info->tile_width, info->full_height, 8);
            ReplaceStaticBitmap(this->pic_preview, bmp);

            ::SendMessageA(this->list_structs->m_hWnd, LB_SETCURSEL, lb_idx, 0);
            ::SendMessageA(this->list_structs->m_hWnd, LB_SETTOPINDEX, lb_idx, 0);
        }
    }

    CString item_text;
    static_cast<CListBox*>(this->list_structs)->GetText(static_cast<int>(lb_idx), item_text);
    if (item_text.Find("Shop") != -1 || item_text.Find("Inn") != -1 || item_text.Find("Usable") != -1) {
        g_StructBarHasSettings = 1;
    } else {
        g_StructBarHasSettings = 0;
    }
}

// editor: 433590
void CStructBar::OnKillFocusHp() {
    this->UpdateData(TRUE);
}

// editor: 4335a0
void CStructBar::OnChangeHp() {
    this->selected_flags_102 = static_cast<int32_t>(this->GetDlgItemInt(0x0411, nullptr, FALSE));
}

// editor: 4335c0
void CStructBar::OnStructProps() {
    this->list_structs = this->GetDlgItem(0x04D9);
    LRESULT sel = ::SendMessageA(this->list_structs->m_hWnd, LB_GETCURSEL, 0, 0);
    if (sel < 0) {
        return;
    }

    CString item_text;
    static_cast<CListBox*>(this->list_structs)->GetText(static_cast<int>(sel), item_text);

    if (item_text.Find("Shop") != -1) {
        CShopSettingsDlg dlg;
        dlg.DoModal();
    }
    if (item_text.Find("Inn") != -1) {
        CTavernQuestsDlg dlg;
        dlg.DoModal();
    }
    if (item_text.Find("Usable") != -1) {
        CPointerInfoDlg dlg;
        dlg.instances_ptr = this->instances_ptr;
        dlg.DoModal();
    }
}

// ============================================================================
// CUnitBar (IDD 227)
// ============================================================================

BEGIN_MESSAGE_MAP(CUnitBar, CDialogBar)
    ON_CBN_SELCHANGE(0x0410, &CUnitBar::OnSelChangePlayer)
    ON_LBN_SELCHANGE(0x04CF, &CUnitBar::OnSelChangeUnit)
    ON_BN_CLICKED(0x04CD, &CUnitBar::OnRadioHuman)
    ON_BN_CLICKED(0x04CE, &CUnitBar::OnRadioMonster)
    ON_WM_PAINT()
    ON_EN_CHANGE(0x0451, &CUnitBar::OnChangeGroupId)
    ON_BN_CLICKED(0x04E6, &CUnitBar::OnCheckFlags)
    ON_BN_CLICKED(0x04D8, &CUnitBar::OnGroupRepop)
    ON_EN_KILLFOCUS(0x04D6, &CUnitBar::OnKillFocusHp)
    ON_EN_KILLFOCUS(0x04D7, &CUnitBar::OnKillFocusMaxHp)
    ON_MESSAGE(WM_INITDIALOG, &CUnitBar::OnInitDialogMsg)
    ON_BN_CLICKED(0x04E5, &CUnitBar::OnCheckFlags)
    ON_BN_CLICKED(0x04E4, &CUnitBar::OnCheckFlags)
    ON_BN_CLICKED(0x04E7, &CUnitBar::OnCheckFlags)
END_MESSAGE_MAP()

// editor: 4355a0
CUnitBar::CUnitBar()
    : players_ptr(nullptr)
    , edit_hp(0)
    , edit_max_hp(0)
    , edit_unit_id(0)
    , radio_unit_kind(-1)
    , edit_4b3(0)
    , flag_bit2(0)
    , flag_bit1(0)
    , flag_bit0(0)
    , flag_bit3(0)
    , group_id(0)
    , groups_ptr(nullptr)
    , instances_ptr(nullptr)
    , pic_preview(nullptr)
    , list_units(nullptr)
    , spin_group(nullptr)
    , combo_players(nullptr) {
}

// editor: 435620
void CUnitBar::DoDataExchange(CDataExchange* pDX) {
    CDialogBar::DoDataExchange(pDX);
    DDX_Text(pDX, 0x04D6, this->edit_hp);
    DDX_Text(pDX, 0x04D7, this->edit_max_hp);
    DDX_Text(pDX, 0x0453, this->edit_unit_id);
    DDX_Radio(pDX, 0x04CD, this->radio_unit_kind);
    DDX_Text(pDX, 0x04B3, this->edit_4b3);
    DDX_Check(pDX, 0x04E6, this->flag_bit2);
    DDX_Check(pDX, 0x04E5, this->flag_bit1);
    DDX_Check(pDX, 0x04E4, this->flag_bit0);
    DDX_Check(pDX, 0x04E7, this->flag_bit3);
    DDX_Text(pDX, 0x0451, this->group_id);
}

// editor: 42d440
LRESULT CUnitBar::OnInitDialogMsg(WPARAM /*wParam*/, LPARAM /*lParam*/) {
    return this->OnInitDialog();
}

// editor: 435700
BOOL CUnitBar::OnInitDialog() {
    this->list_units = this->GetDlgItem(0x04CF);
    this->pic_preview = this->GetDlgItem(0x04D0);
    this->spin_group = this->GetDlgItem(0x04B2);
    this->combo_players = this->GetDlgItem(0x0410);

    ::SendMessageA(this->spin_group->m_hWnd, UDM_SETRANGE, 0, 16000);

    this->players_ptr = nullptr;
    this->group_id = g_CurrentUnitTemplate->group_id;
    this->edit_unit_id = g_CurrentUnitTemplate->id;
    this->edit_hp = g_CurrentUnitTemplate->hp;
    this->edit_max_hp = g_CurrentUnitTemplate->max_hp;
    this->radio_unit_kind = static_cast<int32_t>((~g_CurrentUnitTemplate->unit_flags >> 4) & 1u);
    this->flag_bit2 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 2) & 1u);
    this->flag_bit1 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 1) & 1u);
    this->flag_bit0 = static_cast<int32_t>(static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) & 1u);
    this->flag_bit3 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 3) & 1u);

    WPARAM matched_idx = 0;
    if (this->radio_unit_kind == 0) {
        for (int32_t i = 0; i < g_HumanTemplates.GetSize(); i++) {
            HumanTemplate* ht = g_HumanTemplates[i];
            if (ht->server_id >= 100) {
                LRESULT lb_idx = ::SendMessageA(
                    this->list_units->m_hWnd, LB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(static_cast<const char*>(ht->name)));
                ::SendMessageA(this->list_units->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(lb_idx), i);
                if (g_CurrentUnitTemplate->server_id == ht->server_id) {
                    matched_idx = static_cast<WPARAM>(lb_idx);
                    CBitmap* bmp = MakeUnitPreviewBitmap(g_UnitInfos[ht->type_id]);
                    HBITMAP hbmp = (bmp != nullptr) ? static_cast<HBITMAP>(bmp->m_hObject) : nullptr;
                    ::SendMessageA(this->pic_preview->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP,
                                   reinterpret_cast<LPARAM>(hbmp));
                }
            }
        }
    } else {
        for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); i++) {
            MonsterTemplate* mt = g_MonsterTemplates[i];
            if (mt->server_id >= 100) {
                LRESULT lb_idx = ::SendMessageA(
                    this->list_units->m_hWnd, LB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(static_cast<const char*>(mt->name)));
                ::SendMessageA(this->list_units->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(lb_idx), i);
                if (g_CurrentUnitTemplate->server_id == mt->server_id) {
                    matched_idx = static_cast<WPARAM>(lb_idx);
                    CBitmap* bmp = MakeUnitPreviewBitmap(g_UnitInfos[mt->type_id]);
                    HBITMAP hbmp = (bmp != nullptr) ? static_cast<HBITMAP>(bmp->m_hObject) : nullptr;
                    ::SendMessageA(this->pic_preview->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP,
                                   reinterpret_cast<LPARAM>(hbmp));
                }
            }
        }
    }

    this->UpdateData(FALSE);
    g_UnitBarInitialized = 1;
    ::SendMessageA(this->list_units->m_hWnd, LB_SETCURSEL, matched_idx, 0);
    return TRUE;
}

// editor: 435b30
void CUnitBar::OnSelChangePlayer() {
    this->combo_players = this->GetDlgItem(0x0410);
    LRESULT sel = ::SendMessageA(this->combo_players->m_hWnd, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && this->players_ptr != nullptr) {
        g_CurrentUnitTemplate->player = (*this->players_ptr)[static_cast<int32_t>(sel)];
    }
}

// editor: 435b80
void CUnitBar::OnSelChangeUnit() {
    this->list_units = this->GetDlgItem(0x04CF);
    this->pic_preview = this->GetDlgItem(0x04D0);

    LRESULT sel = ::SendMessageA(this->list_units->m_hWnd, LB_GETCURSEL, 0, 0);
    LRESULT tmpl_idx = ::SendMessageA(this->list_units->m_hWnd, LB_GETITEMDATA, static_cast<WPARAM>(sel), 0);
    this->UpdateData(TRUE);

    int32_t type_id = 0;
    if (this->radio_unit_kind == 0) {
        HumanTemplate* ht = g_HumanTemplates[static_cast<int32_t>(tmpl_idx)];
        type_id = ht->type_id;
        g_CurrentUnitTemplate->type_id = ht->type_id;
        g_CurrentUnitTemplate->server_id = ht->server_id;
        g_CurrentUnitTemplate->view_range = static_cast<int32_t>(
            static_cast<double>(ht->mind + ht->reaction) * 0.04 + 4.0);
        if (this->edit_hp != -1) {
            this->edit_max_hp = ht->health_max;
            this->edit_hp = ht->health_max;
            g_CurrentUnitTemplate->max_hp = static_cast<int16_t>(ht->health_max);
            g_CurrentUnitTemplate->hp = g_CurrentUnitTemplate->max_hp;
        }
    } else {
        MonsterTemplate* mt = g_MonsterTemplates[static_cast<int32_t>(tmpl_idx)];
        type_id = mt->type_id;
        g_CurrentUnitTemplate->type_id = mt->type_id;
        g_CurrentUnitTemplate->face = mt->face;
        g_CurrentUnitTemplate->server_id = mt->server_id;
        g_CurrentUnitTemplate->view_range = mt->vision;
        if (this->edit_hp != -1) {
            this->edit_max_hp = mt->health_max;
            this->edit_hp = mt->health_max;
            g_CurrentUnitTemplate->max_hp = static_cast<int16_t>(mt->health_max);
            g_CurrentUnitTemplate->hp = g_CurrentUnitTemplate->max_hp;
        }
    }

    if (type_id < g_UnitInfos.GetSize() && g_UnitInfos[type_id] != nullptr) {
        CBitmap* bmp = MakeUnitPreviewBitmap(g_UnitInfos[type_id]);
        HBITMAP hbmp = (bmp != nullptr) ? static_cast<HBITMAP>(bmp->m_hObject) : nullptr;
        ::SendMessageA(this->pic_preview->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP,
                       reinterpret_cast<LPARAM>(hbmp));
    }

    this->UpdateData(FALSE);
}

// editor: 435ea0
void CUnitBar::OnRadioHuman() {
    this->list_units = this->GetDlgItem(0x04CF);
    this->pic_preview = this->GetDlgItem(0x04D0);
    this->UpdateData(TRUE);
    ::SendMessageA(this->list_units->m_hWnd, LB_RESETCONTENT, 0, 0);

    if (g_UnitBarResetOnRadio != 0) {
        g_CurrentUnitTemplate->unit_flags |= 0x10;
        HumanTemplate* first = g_HumanTemplates[0];
        g_CurrentUnitTemplate->type_id = first->type_id;
        g_CurrentUnitTemplate->server_id = first->server_id;
        g_CurrentUnitTemplate->view_range = static_cast<int32_t>(
            static_cast<double>(first->mind + first->reaction) * 0.04 + 4.0);
        g_CurrentUnitTemplate->max_hp = -1;
        g_CurrentUnitTemplate->hp = -1;
    }

    this->UpdateData(FALSE);

    for (int32_t i = 0; i < g_HumanTemplates.GetSize(); i++) {
        HumanTemplate* ht = g_HumanTemplates[i];
        int32_t type_id = ht->type_id;
        if (type_id > 0 && type_id < g_UnitInfos.GetSize() && g_UnitInfos[type_id] != nullptr) {
            LRESULT lb_idx = ::SendMessageA(
                this->list_units->m_hWnd, LB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(static_cast<const char*>(ht->name)));
            ::SendMessageA(this->list_units->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(lb_idx), i);
            if (g_CurrentUnitTemplate->server_id == ht->server_id) {
                ::SendMessageA(this->list_units->m_hWnd, LB_SETCURSEL, static_cast<WPARAM>(lb_idx), 0);
                this->edit_hp = g_CurrentUnitTemplate->hp;
                this->edit_max_hp = g_CurrentUnitTemplate->max_hp;
            }
        }
    }
}

// editor: 436080
void CUnitBar::OnRadioMonster() {
    this->list_units = this->GetDlgItem(0x04CF);
    this->pic_preview = this->GetDlgItem(0x04D0);
    this->UpdateData(TRUE);
    ::SendMessageA(this->list_units->m_hWnd, LB_RESETCONTENT, 0, 0);

    if (g_UnitBarResetOnRadio != 0) {
        g_CurrentUnitTemplate->unit_flags = 0;
        MonsterTemplate* first = g_MonsterTemplates[0];
        g_CurrentUnitTemplate->type_id = first->type_id;
        g_CurrentUnitTemplate->face = first->face;
        g_CurrentUnitTemplate->server_id = first->server_id;
        g_CurrentUnitTemplate->view_range = first->vision;
        g_CurrentUnitTemplate->max_hp = -1;
        g_CurrentUnitTemplate->hp = -1;
    }

    this->UpdateData(FALSE);

    for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); i++) {
        MonsterTemplate* mt = g_MonsterTemplates[i];
        int32_t type_id = mt->type_id;
        if (type_id > 0 && type_id < g_UnitInfos.GetSize() && g_UnitInfos[type_id] != nullptr) {
            LRESULT lb_idx = ::SendMessageA(
                this->list_units->m_hWnd, LB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(static_cast<const char*>(mt->name)));
            ::SendMessageA(this->list_units->m_hWnd, LB_SETITEMDATA, static_cast<WPARAM>(lb_idx), i);
            if (g_CurrentUnitTemplate->server_id == mt->server_id) {
                ::SendMessageA(this->list_units->m_hWnd, LB_SETCURSEL, static_cast<WPARAM>(lb_idx), 0);
                this->edit_hp = g_CurrentUnitTemplate->hp;
                this->edit_max_hp = g_CurrentUnitTemplate->max_hp;
            }
        }
    }
}

// editor: 436250
void CUnitBar::OnPaint() {
    CPaintDC dc(this);
    this->UpdateData(TRUE);

    this->list_units = this->GetDlgItem(0x04CF);
    this->pic_preview = this->GetDlgItem(0x04D0);
    this->combo_players = this->GetDlgItem(0x0410);

    if (this->players_ptr != nullptr) {
        ::SendMessageA(this->combo_players->m_hWnd, CB_RESETCONTENT, 0, 0);
        if (g_CurrentUnitTemplate->player == nullptr && this->players_ptr->GetSize() > 0) {
            g_CurrentUnitTemplate->player = (*this->players_ptr)[0];
        }
        for (int32_t i = 0; i < this->players_ptr->GetSize(); i++) {
            CPlayer* p = (*this->players_ptr)[i];
            ::SendMessageA(this->combo_players->m_hWnd, CB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(p->name));
            if (g_CurrentUnitTemplate->player == p) {
                ::SendMessageA(this->combo_players->m_hWnd, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            }
        }
    }

    int32_t prev_kind = this->radio_unit_kind;
    this->group_id = g_CurrentUnitTemplate->group_id;
    this->edit_unit_id = g_CurrentUnitTemplate->id;
    this->edit_hp = g_CurrentUnitTemplate->hp;
    this->edit_max_hp = g_CurrentUnitTemplate->max_hp;
    this->radio_unit_kind = static_cast<int32_t>((~g_CurrentUnitTemplate->unit_flags >> 4) & 1u);
    this->flag_bit2 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 2) & 1u);
    this->flag_bit1 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 1) & 1u);
    this->flag_bit0 = static_cast<int32_t>(static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) & 1u);
    this->flag_bit3 = static_cast<int32_t>((static_cast<uint32_t>(g_CurrentUnitTemplate->quest_flags) >> 3) & 1u);

    this->UpdateData(FALSE);

    HBITMAP old_hbmp = reinterpret_cast<HBITMAP>(
        ::SendMessageA(this->pic_preview->m_hWnd, STM_GETIMAGE, IMAGE_BITMAP, 0));
    if (old_hbmp != nullptr) {
        CGdiObject* obj = CGdiObject::FromHandle(old_hbmp);
        if (obj != nullptr) {
            delete obj;
        }
    }

    if (this->radio_unit_kind == 0) {
        if (prev_kind != 0) {
            g_UnitBarResetOnRadio = 0;
            this->OnRadioHuman();
            g_UnitBarResetOnRadio = 1;
        }
        for (int32_t i = 0; i < g_HumanTemplates.GetSize(); i++) {
            HumanTemplate* ht = g_HumanTemplates[i];
            if (g_CurrentUnitTemplate->server_id == ht->server_id) {
                CBitmap* bmp = MakeUnitPreviewBitmap(g_UnitInfos[ht->type_id]);
                HBITMAP hbmp = (bmp != nullptr) ? static_cast<HBITMAP>(bmp->m_hObject) : nullptr;
                ::SendMessageA(this->pic_preview->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP,
                               reinterpret_cast<LPARAM>(hbmp));
                LRESULT found = ::SendMessageA(
                    this->list_units->m_hWnd, LB_SELECTSTRING, static_cast<WPARAM>(-1),
                    reinterpret_cast<LPARAM>(static_cast<const char*>(ht->name)));
                ::SendMessageA(this->list_units->m_hWnd, LB_SETTOPINDEX, static_cast<WPARAM>(found), 0);
            }
        }
    } else {
        if (this->radio_unit_kind != prev_kind) {
            g_UnitBarResetOnRadio = 0;
            this->OnRadioMonster();
            g_UnitBarResetOnRadio = 1;
        }
        for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); i++) {
            MonsterTemplate* mt = g_MonsterTemplates[i];
            if (mt->server_id >= 100 && g_CurrentUnitTemplate->server_id == mt->server_id) {
                CBitmap* bmp = MakeUnitPreviewBitmap(g_UnitInfos[mt->type_id]);
                HBITMAP hbmp = (bmp != nullptr) ? static_cast<HBITMAP>(bmp->m_hObject) : nullptr;
                ::SendMessageA(this->pic_preview->m_hWnd, STM_SETIMAGE, IMAGE_BITMAP,
                               reinterpret_cast<LPARAM>(hbmp));
                LRESULT found = ::SendMessageA(
                    this->list_units->m_hWnd, LB_SELECTSTRING, static_cast<WPARAM>(-1),
                    reinterpret_cast<LPARAM>(static_cast<const char*>(mt->name)));
                ::SendMessageA(this->list_units->m_hWnd, LB_SETTOPINDEX, static_cast<WPARAM>(found), 0);
            }
        }
    }
}

// editor: 436770
void CUnitBar::OnChangeGroupId() {
    if (g_UnitBarInitialized != 0) {
        this->UpdateData(TRUE);
        g_CurrentUnitTemplate->group_id = this->group_id;
    }
}

// editor: 4367a0
void CUnitBar::OnCheckFlags() {
    if (g_UnitBarInitialized != 0) {
        this->UpdateData(TRUE);
        g_CurrentUnitTemplate->quest_flags =
            (this->flag_bit3 << 3) |
            (this->flag_bit2 << 2) |
            (this->flag_bit1 << 1) |
            this->flag_bit0;
    }
}

// editor: 4367f0
void CUnitBar::OnGroupRepop() {
    if (this->groups_ptr == nullptr) {
        return;
    }

    CGroupRepopDlg dlg;
    int32_t count = this->groups_ptr->GetSize();
    int32_t idx = 0;
    for (; idx < count; idx++) {
        if ((*this->groups_ptr)[idx]->group_id == this->group_id) {
            break;
        }
    }

    if (idx < count) {
        GroupData* grp = (*this->groups_ptr)[idx];
        dlg.flag_repop = (grp->flags & 1) != 0 ? 1 : 0;
        dlg.flag_check = (grp->flags & 2) != 0 ? 1 : 0;
        dlg.flag_quest_kill = (grp->flags & 4) != 0 ? 1 : 0;
        dlg.flag_quest_intercept = (grp->flags & 8) != 0 ? 1 : 0;
        dlg.repop_time = static_cast<uint32_t>(grp->repop_time);
        dlg.selected_check_idx = grp->instance_id;
    } else {
        dlg.flag_repop = 0;
        dlg.flag_check = 1;
        dlg.flag_quest_kill = 0;
        dlg.flag_quest_intercept = 0;
        dlg.repop_time = 0x78;
        dlg.selected_check_idx = -1;
    }
    dlg.instances_ptr = this->instances_ptr;

    if (dlg.DoModal() == IDOK) {
        CMapEditorDoc* doc = nullptr;
        CMDIFrameWnd* main_frame = static_cast<CMDIFrameWnd*>(AfxGetMainWnd());
        if (main_frame != nullptr) {
            CMDIChildWnd* child = main_frame->MDIGetActive();
            if (child != nullptr) {
                CMapEditorView* view = static_cast<CMapEditorView*>(child->GetActiveView());
                if (view != nullptr) {
                    doc = view->GetDocument();
                }
            }
        }
        if (doc != nullptr) {
            doc->BeginUndoTransaction();
        }

        GroupData* grp = nullptr;
        if (idx == count) {
            grp = new GroupData();
            grp->group_id = this->group_id;
            this->groups_ptr->Add(grp);
        } else {
            grp = (*this->groups_ptr)[idx];
        }
        grp->instance_id = dlg.selected_check_idx;
        grp->repop_time = static_cast<int32_t>(dlg.repop_time);
        grp->flags =
            (dlg.flag_quest_intercept ? 8 : 0) |
            (dlg.flag_quest_kill ? 4 : 0) |
            (dlg.flag_check ? 2 : 0) |
            (dlg.flag_repop ? 1 : 0);

        if (doc != nullptr) {
            doc->CommitUndoTransaction();
        }
    }
}

// editor: 436a20
void CUnitBar::OnKillFocusHp() {
    if (g_UnitBarInitialized != 0) {
        this->UpdateData(TRUE);
        g_CurrentUnitTemplate->hp = static_cast<int16_t>(this->edit_hp);
    }
}

// editor: 436a50
void CUnitBar::OnKillFocusMaxHp() {
    if (g_UnitBarInitialized != 0) {
        this->UpdateData(TRUE);
        g_CurrentUnitTemplate->max_hp = static_cast<int16_t>(this->edit_max_hp);
    }
}
