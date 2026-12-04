#include "editor/editor_dialogs_effects.h"

// Global previous selection index for CTileEffectDlg (47dd9c, init -1)
static int32_t g_TileEffectPrevSel = -1;

// ============================================================================
// CStructEffectDlg (IDD 284)
// ============================================================================

BEGIN_MESSAGE_MAP(CStructEffectDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4337e0
CStructEffectDlg::CStructEffectDlg(CWnd* parent)
    : CDialog(284, parent)
    , edit_owner_id(0)
    , edit_radius(0)
    , edit_power(0)
    , effects_ptr(nullptr)
    , tile_x(0)
    , tile_y(0)
    , owner_id(0)
    , effect_idx(-1) {
}

// editor: 41dfa0
CStructEffectDlg::~CStructEffectDlg() {
}

// editor: 4338b0
void CStructEffectDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x03EC, this->spin_radius);
    DDX_Control(pDX, 0x04BE, this->spin_power);
    DDX_Control(pDX, 0x04C1, this->combo_spell);
    DDX_Text(pDX, 0x04BD, this->edit_owner_id);
    DDX_Text(pDX, 0x04C3, this->edit_radius);
    DDX_Text(pDX, 0x04C2, this->edit_power);
}

// editor: 433940
BOOL CStructEffectDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->spin_power.SendMessage(UDM_SETRANGE, 0, 100);
    this->spin_radius.SendMessage(UDM_SETRANGE, 0, 0x000100F0);

    this->edit_owner_id = this->owner_id;
    this->edit_radius = 4;
    this->effect_idx = -1;

    for (int32_t i = 0; i < this->effects_ptr->GetSize(); i++) {
        EffectData* eff = (*this->effects_ptr)[i];
        if (eff->x == static_cast<int32_t>(this->tile_x) &&
            eff->y == this->tile_y &&
            eff->type == 4 &&
            eff->target_id == this->owner_id) {
            this->effect_idx = i;
            this->edit_power = eff->field_18;
            this->edit_radius = eff->item_idx;
        }
    }

    this->UpdateData(FALSE);

    if (this->effect_idx == -1) {
        EffectData* eff = new EffectData();
        eff->type = 4;
        eff->x = static_cast<int32_t>(this->tile_x);
        eff->y = this->tile_y;
        eff->target_id = this->owner_id;
        eff->item_idx = 4;

        this->combo_spell.SetCurSel(0);
        this->effect_idx = this->effects_ptr->Add(eff);
    } else {
        this->combo_spell.SetCurSel((*this->effects_ptr)[this->effect_idx]->field_16);
    }

    return TRUE;
}

// editor: 433c10
void CStructEffectDlg::OnOK() {
    int32_t sel = this->combo_spell.GetCurSel();
    this->UpdateData(TRUE);

    if (sel != 0) {
        EffectData* eff = (*this->effects_ptr)[this->effect_idx];
        eff->field_16 = static_cast<uint16_t>(sel);
        eff->field_18 = static_cast<uint16_t>(this->edit_power);
        eff->item_idx = this->edit_radius;
        CDialog::OnOK();
        return;
    }

    this->effects_ptr->RemoveAt(this->effect_idx);
    for (int32_t i = this->effect_idx; i < this->effects_ptr->GetSize(); i++) {
        EffectData* eff = (*this->effects_ptr)[i];
        if (eff->sack_ptr != nullptr) {
            eff->sack_ptr->effect_indices[eff->item_idx] = static_cast<DWORD>(i + 1);
        }
    }

    CDialog::OnOK();
}

// ============================================================================
// CTileEffectDlg (IDD 282)
// ============================================================================

BEGIN_MESSAGE_MAP(CTileEffectDlg, CDialog)
    ON_BN_CLICKED(0x04B8, OnAddEffect)
    ON_LBN_SELCHANGE(0x04B6, OnSelChangeEffect)
    ON_BN_CLICKED(0x04B9, OnRemoveEffect)
    ON_CBN_DBLCLK(0x04C1, OnDblClkCombo)
    ON_LBN_DBLCLK(0x04B6, OnDblClkList)
END_MESSAGE_MAP()

// editor: 434920
CTileEffectDlg::CTileEffectDlg(CWnd* parent)
    : CDialog(282, parent)
    , edit_target_id(0)
    , edit_area_x1(0)
    , edit_area_y1(0)
    , combo_text("")
    , edit_power(0)
    , radio_trigger(-1)
    , edit_area_y2(0)
    , edit_area_x2(0)
    , radio_mode(-1)
    , edit_cast_x(0)
    , edit_cast_y(0)
    , effects_ptr(nullptr)
    , tile_x(0)
    , tile_y(0)
    , owner_id(0) {
}

// editor: 41e010
CTileEffectDlg::~CTileEffectDlg() {
}

// editor: 434a30
void CTileEffectDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x04BE, this->spin_power);
    DDX_Control(pDX, 0x04B6, this->list_effects);
    DDX_Control(pDX, 0x04C1, this->combo_spell);
    DDX_Text(pDX, 0x04BD, this->edit_target_id);
    DDX_Text(pDX, 0x0482, this->edit_area_x1);
    DDX_Text(pDX, 0x04BC, this->edit_area_y1);
    DDX_CBString(pDX, 0x04C1, this->combo_text);
    DDX_Text(pDX, 0x04C2, this->edit_power);
    DDV_MinMaxDWord(pDX, this->edit_power, 0, 100);
    DDX_Radio(pDX, 0x04BF, this->radio_trigger);
    DDX_Text(pDX, 0x0484, this->edit_area_y2);
    DDX_Text(pDX, 0x0483, this->edit_area_x2);
    DDX_Radio(pDX, 0x04BA, this->radio_mode);
    DDX_Text(pDX, 0x0485, this->edit_cast_x);
    DDX_Text(pDX, 0x04C3, this->edit_cast_y);
}

// editor: 434b60
BOOL CTileEffectDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->spin_power.SendMessage(UDM_SETRANGE, 0, 100);
    this->radio_mode = 0;
    this->radio_trigger = 0;
    g_TileEffectPrevSel = -1;

    for (int32_t i = 0; i < this->effects_ptr->GetSize(); i++) {
        CString label;
        EffectData* eff = (*this->effects_ptr)[i];
        if ((eff->x != 0 || eff->y != 0) && eff->type != 8 && eff->type != 4) {
#ifdef A2EDITOR_PATCH
            if (eff->field_16 > 0) {
                this->combo_spell.GetLBText(eff->field_16 - 1, label);
            }
#else
            this->combo_spell.GetLBText(eff->field_16 - 1, label);
#endif
            int32_t lb_idx = this->list_effects.AddString(label);
            this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(i));

#ifdef A2EDITOR_PATCH
            if ((eff->x == static_cast<int32_t>(this->tile_x) && eff->y == this->tile_y) &&
                eff->type != 8 && eff->type != 4) {
#else
            if ((eff->x == static_cast<int32_t>(this->tile_x) || eff->y == this->tile_y) &&
                eff->type != 8 && eff->type != 4) {
#endif
                this->combo_text = label;
                this->radio_mode = eff->type & 1;
                this->radio_trigger = eff->type >> 1;
                this->edit_cast_x = static_cast<DWORD>(eff->x);
                this->edit_cast_y = static_cast<DWORD>(eff->y);
                this->edit_area_x1 = eff->sub_items[0].w0;
                this->edit_area_y1 = eff->sub_items[0].w1;
                this->edit_area_x2 = eff->sub_items[1].w0;
                this->edit_area_y2 = eff->sub_items[1].w1;
                this->edit_power = eff->field_18;
                this->edit_target_id = eff->target_id;
                this->list_effects.SetCurSel(lb_idx);
                g_TileEffectPrevSel = lb_idx;
            }
        }
    }

    this->UpdateData(FALSE);
    return TRUE;
}

// editor: 434db0
void CTileEffectDlg::OnAddEffect() {
    int32_t sel = this->combo_spell.GetCurSel();
    this->UpdateData(TRUE);

    if (sel != -1) {
        EffectData* eff = new EffectData();
#ifdef A2EDITOR_PATCH
        eff->field_16 = static_cast<uint16_t>(sel + 1);
#else
        eff->field_16 = static_cast<uint16_t>(sel);
#endif
        eff->field_18 = static_cast<uint16_t>(this->edit_power);

        this->edit_cast_x = this->tile_x;
        eff->x = static_cast<int32_t>(this->tile_x);
        this->edit_cast_y = static_cast<DWORD>(this->tile_y);
        eff->y = this->tile_y;

        this->edit_area_x1 = this->tile_x;
        this->edit_area_y1 = static_cast<DWORD>(this->tile_y);
        EffectSubItem sub0;
        sub0.w0 = static_cast<uint16_t>(this->tile_x);
        sub0.w1 = static_cast<uint16_t>(this->tile_y);
        sub0.w2 = 0;
        eff->sub_items.Add(sub0);

        this->edit_area_x2 = this->tile_x;
        this->edit_area_y2 = static_cast<DWORD>(this->tile_y);
        EffectSubItem sub1;
        sub1.w0 = static_cast<uint16_t>(this->tile_x);
        sub1.w1 = static_cast<uint16_t>(this->tile_y);
        sub1.w2 = 0;
        eff->sub_items.Add(sub1);

        eff->type = static_cast<uint16_t>(this->radio_trigger * 2 + this->radio_mode);
        this->edit_target_id = this->owner_id;
        eff->target_id = this->owner_id;

        int32_t eff_idx = this->effects_ptr->Add(eff);
        int32_t lb_idx = this->list_effects.AddString(this->combo_text);
        this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(eff_idx));
        this->list_effects.SetCurSel(lb_idx);
    }

    this->UpdateData(FALSE);
}

// editor: 434f90
void CTileEffectDlg::OnSelChangeEffect() {
    int32_t cur_sel = this->list_effects.GetCurSel();
    this->UpdateData(TRUE);

    if (g_TileEffectPrevSel != -1) {
        int32_t prev_eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(g_TileEffectPrevSel));
        EffectData* prev_eff = (*this->effects_ptr)[prev_eff_idx];
        int32_t spell_sel = this->combo_spell.GetCurSel();
        prev_eff->field_16 = static_cast<uint16_t>(spell_sel + 1);
        prev_eff->field_18 = static_cast<uint16_t>(this->edit_power);
        prev_eff->x = static_cast<int32_t>(this->edit_cast_x);
        prev_eff->y = static_cast<int32_t>(this->edit_cast_y);
        prev_eff->sub_items[0].w0 = static_cast<uint16_t>(this->edit_area_x1);
        prev_eff->sub_items[0].w1 = static_cast<uint16_t>(this->edit_area_y1);
        prev_eff->sub_items[1].w0 = static_cast<uint16_t>(this->edit_area_x2);
        prev_eff->sub_items[1].w1 = static_cast<uint16_t>(this->edit_area_y2);
        prev_eff->type = static_cast<uint16_t>(this->radio_trigger * 2 + this->radio_mode);
        prev_eff->target_id = this->edit_target_id;
    }

    int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(cur_sel));
    CString label;
    this->list_effects.GetText(cur_sel, label);
    this->combo_text = label;

    EffectData* eff = (*this->effects_ptr)[eff_idx];
    this->radio_mode = eff->type & 1;
    this->radio_trigger = eff->type >> 1;
    this->edit_cast_x = static_cast<DWORD>(eff->x);
    this->edit_cast_y = static_cast<DWORD>(eff->y);
    this->edit_area_x1 = eff->sub_items[0].w0;
    this->edit_area_y1 = eff->sub_items[0].w1;
    this->edit_area_x2 = eff->sub_items[1].w0;
    this->edit_area_y2 = eff->sub_items[1].w1;
    this->edit_power = eff->field_18;
    this->edit_target_id = eff->target_id;

    g_TileEffectPrevSel = cur_sel;
    this->UpdateData(FALSE);
}

// editor: 4351c0
void CTileEffectDlg::OnRemoveEffect() {
    this->UpdateData(TRUE);

    int32_t sel = this->list_effects.GetCurSel();
    if (sel != -1) {
        int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(sel));
        this->effects_ptr->RemoveAt(eff_idx);
        for (int32_t i = eff_idx; i < this->effects_ptr->GetSize(); i++) {
            EffectData* eff = (*this->effects_ptr)[i];
            if (eff->sack_ptr != nullptr) {
                eff->sack_ptr->effect_indices[eff->item_idx] = static_cast<DWORD>(i + 1);
            }
        }
        g_TileEffectPrevSel = -1;
    }

    this->list_effects.ResetContent();
    for (int32_t i = 0; i < this->effects_ptr->GetSize(); i++) {
        CString label;
        EffectData* eff = (*this->effects_ptr)[i];
        if ((eff->x != 0 || eff->y != 0) && eff->type != 8 && eff->type != 4) {
#ifdef A2EDITOR_PATCH
            if (eff->field_16 > 0) {
                this->combo_spell.GetLBText(eff->field_16 - 1, label);
            }
#else
            this->combo_spell.GetLBText(eff->field_16, label);
#endif
            int32_t lb_idx = this->list_effects.AddString(label);
            this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(i));

#ifdef A2EDITOR_PATCH
            if ((eff->x == static_cast<int32_t>(this->tile_x) && eff->y == this->tile_y) &&
                eff->type != 8 && eff->type != 4) {
#else
            if ((eff->x == static_cast<int32_t>(this->tile_x) || eff->y == this->tile_y) &&
                eff->type != 8 && eff->type != 4) {
#endif
                this->combo_text = label;
                this->radio_mode = eff->type & 1;
                this->radio_trigger = eff->type >> 1;
                this->edit_cast_x = static_cast<DWORD>(eff->x);
                this->edit_cast_y = static_cast<DWORD>(eff->y);
                this->edit_area_x1 = eff->sub_items[0].w0;
                this->edit_area_y1 = eff->sub_items[0].w1;
                this->edit_area_x2 = eff->sub_items[1].w0;
                this->edit_area_y2 = eff->sub_items[1].w1;
                this->edit_power = eff->field_18;
                this->edit_target_id = eff->target_id;
                this->list_effects.SetCurSel(lb_idx);
                g_TileEffectPrevSel = lb_idx;
            }
        }
    }

    this->UpdateData(FALSE);
}

// editor: 435490
void CTileEffectDlg::OnOK() {
    int32_t sel = this->list_effects.GetCurSel();
    this->UpdateData(TRUE);

    if (sel != -1) {
        int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(sel));
        EffectData* eff = (*this->effects_ptr)[eff_idx];
        int32_t spell_sel = this->combo_spell.GetCurSel();
        eff->field_16 = static_cast<uint16_t>(spell_sel + 1);
        eff->field_18 = static_cast<uint16_t>(this->edit_power);
        eff->x = static_cast<int32_t>(this->edit_cast_x);
        eff->y = static_cast<int32_t>(this->edit_cast_y);
        eff->sub_items[0].w0 = static_cast<uint16_t>(this->edit_area_x1);
        eff->sub_items[0].w1 = static_cast<uint16_t>(this->edit_area_y1);
        eff->sub_items[1].w0 = static_cast<uint16_t>(this->edit_area_x2);
        eff->sub_items[1].w1 = static_cast<uint16_t>(this->edit_area_y2);
        eff->type = static_cast<uint16_t>(this->radio_trigger * 2 + this->radio_mode);
        eff->target_id = this->edit_target_id;
    }

    CDialog::OnOK();
}

// editor: 435580
void CTileEffectDlg::OnDblClkCombo() {
    this->OnAddEffect();
}

// editor: 435590
void CTileEffectDlg::OnDblClkList() {
    this->OnRemoveEffect();
}

// ============================================================================
// CUnitEffectDlg (IDD 283)
// ============================================================================

BEGIN_MESSAGE_MAP(CUnitEffectDlg, CDialog)
    ON_BN_CLICKED(0x04B8, OnAddEffect)
    ON_BN_CLICKED(0x04B9, OnRemoveEffect)
    ON_LBN_SELCHANGE(0x04B6, OnSelChangeEffect)
END_MESSAGE_MAP()

// editor: 436a80
CUnitEffectDlg::CUnitEffectDlg(CWnd* parent)
    : CDialog(283, parent)
    , combo_text("")
    , edit_power(0)
    , edit_owner_id(0)
    , effects_ptr(nullptr)
    , tile_x(0)
    , tile_y(0)
    , owner_id(0)
    , prev_sel(-1) {
}

// editor: 41df20
CUnitEffectDlg::~CUnitEffectDlg() {
}

// editor: 436b70
void CUnitEffectDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x04BE, this->spin_power);
    DDX_Control(pDX, 0x04B6, this->list_effects);
    DDX_Control(pDX, 0x04C1, this->combo_spell);
    DDX_CBString(pDX, 0x04C1, this->combo_text);
    DDX_Text(pDX, 0x04C2, this->edit_power);
    DDX_Text(pDX, 0x04BD, this->edit_owner_id);
}

// editor: 436c00
BOOL CUnitEffectDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->prev_sel = -1;
    this->spin_power.SendMessage(UDM_SETRANGE, 0, 100);
    this->edit_owner_id = this->owner_id;

    for (int32_t i = 0; i < this->effects_ptr->GetSize(); i++) {
        CString label;
        EffectData* eff = (*this->effects_ptr)[i];
        if ((eff->x != 0 || eff->y != 0) && eff->type == 8 && eff->target_id == this->owner_id) {
            this->combo_spell.GetLBText(eff->field_16, label);
            int32_t lb_idx = this->list_effects.AddString(label);
            this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(i));
        }
    }

    this->UpdateData(FALSE);
    return TRUE;
}

// editor: 436d20
void CUnitEffectDlg::OnOK() {
    int32_t sel = this->list_effects.GetCurSel();
    this->UpdateData(TRUE);

    if (sel != -1) {
        int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(sel));
        EffectData* eff = (*this->effects_ptr)[eff_idx];
        int32_t spell_sel = this->combo_spell.GetCurSel();
        eff->field_16 = static_cast<uint16_t>(spell_sel);
        eff->field_18 = static_cast<uint16_t>(this->edit_power);
        eff->x = static_cast<int32_t>(this->tile_x);
        eff->y = this->tile_y;
        eff->type = 8;
        eff->target_id = this->owner_id;
    }

    CDialog::OnOK();
}

// editor: 436dc0
void CUnitEffectDlg::OnAddEffect() {
    int32_t sel = this->combo_spell.GetCurSel();
    this->UpdateData(TRUE);

    if (sel != -1) {
        EffectData* eff = new EffectData();
        eff->field_16 = static_cast<uint16_t>(sel);
        eff->field_18 = static_cast<uint16_t>(this->edit_power);
        eff->x = static_cast<int32_t>(this->tile_x);
        eff->y = this->tile_y;
        eff->type = 8;
        eff->target_id = this->owner_id;

        int32_t eff_idx = this->effects_ptr->Add(eff);
        int32_t lb_idx = this->list_effects.AddString(this->combo_text);
        this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(eff_idx));
        this->list_effects.SetCurSel(lb_idx);
    }

    this->UpdateData(FALSE);
}

// editor: 436ee0
void CUnitEffectDlg::OnRemoveEffect() {
    this->UpdateData(TRUE);

    int32_t sel = this->list_effects.GetCurSel();
    if (sel != -1) {
        int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(sel));
        this->effects_ptr->RemoveAt(eff_idx);
        for (int32_t i = eff_idx; i < this->effects_ptr->GetSize(); i++) {
            EffectData* eff = (*this->effects_ptr)[i];
            if (eff->sack_ptr != nullptr) {
                eff->sack_ptr->effect_indices[eff->item_idx] = static_cast<DWORD>(i + 1);
            }
        }
        this->prev_sel = -1;
    }

    this->list_effects.ResetContent();
    for (int32_t i = 0; i < this->effects_ptr->GetSize(); i++) {
        CString label;
        EffectData* eff = (*this->effects_ptr)[i];
        if ((eff->x != 0 || eff->y != 0) && eff->type == 8 && eff->target_id == this->owner_id) {
            this->combo_spell.GetLBText(eff->field_16, label);
            int32_t lb_idx = this->list_effects.AddString(label);
            this->list_effects.SetItemData(lb_idx, static_cast<DWORD_PTR>(i));
        }
    }

    this->UpdateData(FALSE);
}

// editor: 437080
void CUnitEffectDlg::OnSelChangeEffect() {
    int32_t cur_sel = this->list_effects.GetCurSel();
    this->UpdateData(TRUE);

    if (this->prev_sel != -1) {
        int32_t prev_eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(this->prev_sel));
        EffectData* prev_eff = (*this->effects_ptr)[prev_eff_idx];
        int32_t spell_sel = this->combo_spell.GetCurSel();
        prev_eff->field_16 = static_cast<uint16_t>(spell_sel);
        prev_eff->field_18 = static_cast<uint16_t>(this->edit_power);
        prev_eff->x = static_cast<int32_t>(this->tile_x);
        prev_eff->y = this->tile_y;
        prev_eff->type = 8;
        prev_eff->target_id = this->owner_id;
    }

    int32_t eff_idx = static_cast<int32_t>(this->list_effects.GetItemData(cur_sel));
    CString label;
    this->list_effects.GetText(cur_sel, label);
    this->combo_text = label;

    EffectData* eff = (*this->effects_ptr)[eff_idx];
    this->edit_power = eff->field_18;
    this->edit_owner_id = eff->target_id;
    this->prev_sel = cur_sel;

    this->UpdateData(FALSE);
}
