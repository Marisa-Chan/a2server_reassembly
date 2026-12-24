#include "editor/editor_dialogs_items.h"

#include <cstring>

#include "editor/editor_assets.h"

// ============================================================================
// CDiplomacyDlg (IDD 270)
// ============================================================================

static const int kDiplomacyRadioIds[16] = {
    0x44D, 0x44A, 0x450, 0x455, 0x459, 0x45D, 0x461, 0x465,
    0x469, 0x46D, 0x471, 0x475, 0x479, 0x47D, 0x481, 0x485
};

static const int kDiplomacyNameIds[16] = {
    0x44B, 0x44F, 0x457, 0x45B, 0x45F, 0x463, 0x467, 0x46B,
    0x46F, 0x473, 0x477, 0x47B, 0x47F, 0x483, 0x487, 0x48B
};

static const int kDiplomacyVisionIds[16] = {
    0x4D1, 0x4D2, 0x4D3, 0x4D4, 0x4D5, 0x4D6, 0x4D7, 0x4D8,
    0x4D9, 0x4DA, 0x4DB, 0x4DC, 0x4DD, 0x4DE, 0x4DF, 0x4E0
};

BEGIN_MESSAGE_MAP(CDiplomacyDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4057a0
CDiplomacyDlg::CDiplomacyDlg(CWnd* parent)
    : CDialog(270, parent) {
    this->player_name = "";
    for (int32_t i = 0; i < 16; i++) {
        this->relations[i] = -1;
        this->names[i] = "";
        this->vision[i] = 0;
    }
}

// editor: 405a90
CDiplomacyDlg::~CDiplomacyDlg() {
}

// editor: 405be0
void CDiplomacyDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Text(pDX, 0x445, this->player_name);
    for (int32_t i = 0; i < 16; i++) {
        DDX_Radio(pDX, kDiplomacyRadioIds[i], this->relations[i]);
    }
    for (int32_t i = 0; i < 16; i++) {
        DDX_Text(pDX, kDiplomacyNameIds[i], this->names[i]);
    }
    for (int32_t i = 0; i < 16; i++) {
        DDX_Check(pDX, kDiplomacyVisionIds[i], this->vision[i]);
    }
}

// ============================================================================
// CPlayersDlg (IDD 225)
// ============================================================================

BEGIN_MESSAGE_MAP(CPlayersDlg, CDialog)
    ON_BN_CLICKED(0x0405, &CPlayersDlg::OnRadioHuman)
    ON_BN_CLICKED(0x0404, &CPlayersDlg::OnRadioComputer)
    ON_CBN_SELCHANGE(0x040D, &CPlayersDlg::OnSelChangePlayer)
    ON_BN_CLICKED(0x040E, &CPlayersDlg::OnAddPlayer)
    ON_BN_CLICKED(0x040F, &CPlayersDlg::OnDeletePlayer)
    ON_BN_CLICKED(0x0444, &CPlayersDlg::OnDiplomacy)
END_MESSAGE_MAP()

// editor: 42d450
CPlayersDlg::CPlayersDlg(CWnd* parent)
    : CDialog(225, parent)
    , color_idx(0)
    , money(0)
    , flag_bit1(0)
    , is_human(0)
    , players_ptr(nullptr)
    , active_player_idx(0) {
}

// editor: 420d10
CPlayersDlg::~CPlayersDlg() {
}

// editor: 42d550
void CPlayersDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x040B, this->spin_color);
    DDX_Control(pDX, 0x0408, this->spin_money);
    DDX_Control(pDX, 0x040D, this->combo_players);
    DDX_Control(pDX, 0x0404, this->radio_computer);
    DDX_Control(pDX, 0x0405, this->radio_human);
    DDX_Text(pDX, 0x040A, this->color_idx);
    DDV_MinMaxInt(pDX, this->color_idx, 0, 15);
    DDX_Text(pDX, 0x0407, this->money);
    DDV_MinMaxInt(pDX, this->money, 0, 0x7FFFFFFF);
    DDX_Text(pDX, 0x040D, this->player_name);
    DDV_MaxChars(pDX, this->player_name, 32);
    DDX_Check(pDX, 0x04F1, this->flag_bit1);
}

// editor: 42d640
void CPlayersDlg::OnRadioHuman() {
    this->is_human = 1;
}

// editor: 42d650
void CPlayersDlg::OnRadioComputer() {
    this->is_human = 0;
}

// editor: 42d660
BOOL CPlayersDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    for (int32_t i = 0; i < this->players_ptr->GetSize(); i++) {
        this->combo_players.AddString((*this->players_ptr)[i]->name);
    }

    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    this->is_human = cur->flags & 1;
    this->money = cur->money;
    this->color_idx = cur->color_idx;
    this->flag_bit1 = (static_cast<uint32_t>(cur->flags) >> 1) & 1;

    this->spin_money.SendMessage(UDM_SETRANGE, 0, 0x9680);
    this->spin_color.SendMessage(UDM_SETRANGE, 0, 0x000F);

    if (this->is_human == 0) {
        this->radio_computer.SetCheck(1);
    } else {
        this->radio_human.SetCheck(1);
    }

    this->UpdateData(FALSE);
    this->combo_players.SetCurSel(this->active_player_idx);
    return TRUE;
}

// editor: 42d770
void CPlayersDlg::OnSelChangePlayer() {
    this->UpdateData(TRUE);

    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    cur->flags = this->is_human | (this->flag_bit1 << 1);
    cur->money = this->money;
    cur->color_idx = this->color_idx;
    if (this->active_player_idx != 0) {
        strcpy(cur->name, static_cast<const char*>(this->player_name));
    }

    this->combo_players.DeleteString(this->active_player_idx);
    this->combo_players.InsertString(this->active_player_idx, cur->name);

    int32_t sel = this->combo_players.GetCurSel();
    if (sel < 0) {
        this->player_name = cur->name;
    } else {
        this->active_player_idx = sel;
    }

    CPlayer* next_p = (*this->players_ptr)[this->active_player_idx];
    this->is_human = next_p->flags & 1;
    this->flag_bit1 = (static_cast<uint32_t>(next_p->flags) >> 1) & 1;
    this->money = next_p->money;
    this->color_idx = next_p->color_idx;

    this->radio_human.SetCheck(0);
    this->radio_computer.SetCheck(0);
    if (this->is_human == 0) {
        this->radio_computer.SetCheck(1);
    } else {
        this->radio_human.SetCheck(1);
    }

    this->UpdateData(FALSE);
    this->combo_players.SetCurSel(this->active_player_idx);
}

// editor: 42d970
void CPlayersDlg::OnAddPlayer() {
    this->UpdateData(TRUE);

    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    cur->flags = this->is_human | (this->flag_bit1 << 1);
    cur->money = this->money;
    cur->color_idx = this->color_idx;
    strcpy(cur->name, static_cast<const char*>(this->player_name));

    if (this->players_ptr->GetSize() >= 16) {
        return;
    }

    int32_t count = this->players_ptr->GetSize();
    CPlayer* new_p = new CPlayer(count + 1, count);
    this->players_ptr->Add(new_p);
    new_p->flags = 1;
    new_p->money = 5000;
    sprintf(new_p->name, "New Player %d", new_p->id - 1);

    this->combo_players.AddString(new_p->name);
    this->active_player_idx = this->players_ptr->GetSize() - 1;

    CPlayer* sel_p = (*this->players_ptr)[this->active_player_idx];
    this->is_human = sel_p->flags;
    this->money = sel_p->money;
    this->color_idx = sel_p->color_idx;

    this->radio_human.SetCheck(0);
    this->radio_computer.SetCheck(0);
    if (this->is_human == 0) {
        this->radio_computer.SetCheck(1);
    } else {
        this->radio_human.SetCheck(1);
    }

    this->UpdateData(FALSE);
    this->combo_players.SetCurSel(this->active_player_idx);
}

// editor: 42dbd0
void CPlayersDlg::OnOK() {
    this->UpdateData(TRUE);

    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    cur->flags = this->is_human | (this->flag_bit1 << 1);
    cur->money = this->money;
    cur->color_idx = this->color_idx;
    strcpy(cur->name, static_cast<const char*>(this->player_name));

    for (int32_t i = 0; i < this->players_ptr->GetSize(); i++) {
        (*this->players_ptr)[i]->id = i + 1;
    }

    CDialog::OnOK();
}

// editor: 42dcc0
void CPlayersDlg::OnDeletePlayer() {
    if (this->active_player_idx <= 0) {
        return;
    }

    this->players_ptr->RemoveAt(this->active_player_idx);
    this->combo_players.DeleteString(this->active_player_idx);
    this->active_player_idx -= 1;

    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    this->is_human = cur->flags & 1;
    this->flag_bit1 = (static_cast<uint32_t>(cur->flags) >> 1) & 1;
    this->money = cur->money;
    this->color_idx = cur->color_idx;

    for (int32_t i = 0; i < this->players_ptr->GetSize(); i++) {
        (*this->players_ptr)[i]->id = i + 1;
    }

    this->radio_human.SetCheck(0);
    this->radio_computer.SetCheck(0);
    if (this->is_human == 0) {
        this->radio_computer.SetCheck(1);
    } else {
        this->radio_human.SetCheck(1);
    }

    this->UpdateData(FALSE);
    this->combo_players.SetCurSel(this->active_player_idx);
}

// editor: 42de10
void CPlayersDlg::OnDiplomacy() {
    CDiplomacyDlg dlg;
    CPlayer* cur = (*this->players_ptr)[this->active_player_idx];
    dlg.player_name = cur->name;

    int32_t count = this->players_ptr->GetSize();
    for (int32_t j = 0; j < 16; j++) {
        if (j < count) {
            dlg.names[j] = (*this->players_ptr)[j]->name;
            uint8_t dip = static_cast<uint8_t>(cur->diplomacy[j]);
            uint8_t rel = dip & 3;
            if (rel == 0) {
                dlg.relations[j] = 1;
            } else if (rel == 1 || rel != 2) {
                dlg.relations[j] = 0;
            } else {
                dlg.relations[j] = 2;
            }
            dlg.vision[j] = (dip & 0x10) >> 4;
        }
    }

    if (dlg.DoModal() == IDOK) {
        for (int32_t j = 0; j < 16; j++) {
            uint32_t r = static_cast<uint32_t>(dlg.relations[j]) & 3;
            uint16_t dip_bits;
            if (r == 0) {
                dip_bits = 1;
            } else if (r == 1 || r != 2) {
                dip_bits = 0;
            } else {
                dip_bits = 2;
            }
            cur->diplomacy[j] = static_cast<uint16_t>((dlg.vision[j] << 4) | dip_bits);
        }
    }
}

// ============================================================================
// CShopMaterialsDlg (IDD 290)
// ============================================================================

static const int kShopMatCtrlIds[30] = {
    0x4FD, 0x4F8, 0x4F7, 0x504, 0x503, 0x4FB, 0x502, 0x501, 0x500, 0x4FE,
    0x4FC, 0x505, 0x507, 0x509, 0x50B, 0x508, 0x50A, 0x506, 0x4FA, 0x4F9,
    0x50C, 0x50D, 0x4FF, 0x52A, 0x524, 0x525, 0x526, 0x527, 0x528, 0x529
};

static const int kShopMatBits[30] = {
     6,  1,  0, 13, 12,  4, 11, 10,  9,  7,
     5, 14, 24, 25, 26, 23, 27, 22,  3,  2,
    28, 29,  8, 15, 16, 17, 18, 19, 20, 21
};

BEGIN_MESSAGE_MAP(CShopMaterialsDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4324a0
CShopMaterialsDlg::CShopMaterialsDlg(CWnd* parent)
    : CDialog(290, parent)
    , mask(0) {
    for (int32_t i = 0; i < 30; i++) {
        this->flags[i] = 0;
    }
}

// editor: 432560
void CShopMaterialsDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    for (int32_t i = 0; i < 30; i++) {
        DDX_Check(pDX, kShopMatCtrlIds[i], this->flags[i]);
    }
}

// editor: 432780
BOOL CShopMaterialsDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    for (int32_t i = 0; i < 30; i++) {
        this->flags[i] = static_cast<int32_t>((this->mask >> kShopMatBits[i]) & 1u);
    }
    this->UpdateData(FALSE);
    return TRUE;
}

// editor: 432930
void CShopMaterialsDlg::OnOK() {
    this->UpdateData(TRUE);
    uint32_t out = 0;
    for (int32_t i = 0; i < 30; i++) {
        out |= (static_cast<uint32_t>(this->flags[i]) << kShopMatBits[i]);
    }
    this->mask = out;
    CDialog::OnOK();
}

// ============================================================================
// CShopSettingsDlg (IDD 287)
// ============================================================================

static const int kShopSettingsCtrlIds[16] = {
    0x4EE, 0x4F8, 0x502, 0x507,
    0x4ED, 0x4F7, 0x501, 0x506,
    0x4EC, 0x4F6, 0x500, 0x505,
    0x4F9, 0x4EF, 0x503, 0x508
};

static const int kShopSettingsDataIdx[16] = {
    12, 13, 14, 15,
     8,  9, 10, 11,
     4,  5,  6,  7,
    17, 16, 18, 19
};

BEGIN_MESSAGE_MAP(CShopSettingsDlg, CDialog)
    ON_BN_CLICKED(0x04F0, &CShopSettingsDlg::OnShelf0Materials)
    ON_BN_CLICKED(0x04FA, &CShopSettingsDlg::OnShelf1Materials)
    ON_BN_CLICKED(0x0504, &CShopSettingsDlg::OnShelf2Materials)
    ON_BN_CLICKED(0x0509, &CShopSettingsDlg::OnShelf3Materials)
END_MESSAGE_MAP()

// editor: 431f50
CShopSettingsDlg::CShopSettingsDlg(CWnd* parent)
    : CDialog(287, parent) {
    for (int32_t i = 0; i < 16; i++) {
        this->values[i] = 0;
    }
}

// editor: 431ff0
void CShopSettingsDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    for (int32_t i = 0; i < 16; i++) {
        DDX_Text(pDX, kShopSettingsCtrlIds[i], this->values[i]);
    }
}

// editor: 432120
void CShopSettingsDlg::OnShelf0Materials() {
    CShopMaterialsDlg dlg;
    dlg.mask = static_cast<uint32_t>(g_DefaultShop.data[0]);
    dlg.DoModal();
    g_DefaultShop.data[0] = static_cast<int32_t>(dlg.mask);
}

// editor: 4321a0
void CShopSettingsDlg::OnShelf1Materials() {
    CShopMaterialsDlg dlg;
    dlg.mask = static_cast<uint32_t>(g_DefaultShop.data[1]);
    dlg.DoModal();
    g_DefaultShop.data[1] = static_cast<int32_t>(dlg.mask);
}

// editor: 432220
void CShopSettingsDlg::OnShelf2Materials() {
    CShopMaterialsDlg dlg;
    dlg.mask = static_cast<uint32_t>(g_DefaultShop.data[2]);
    dlg.DoModal();
    g_DefaultShop.data[2] = static_cast<int32_t>(dlg.mask);
}

// editor: 4322a0
void CShopSettingsDlg::OnShelf3Materials() {
    CShopMaterialsDlg dlg;
    dlg.mask = static_cast<uint32_t>(g_DefaultShop.data[3]);
    dlg.DoModal();
    g_DefaultShop.data[3] = static_cast<int32_t>(dlg.mask);
}

// editor: 432320
BOOL CShopSettingsDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    for (int32_t i = 0; i < 16; i++) {
        this->values[i] = static_cast<DWORD>(g_DefaultShop.data[kShopSettingsDataIdx[i]]);
    }
    this->UpdateData(FALSE);
    return TRUE;
}

// editor: 4323e0
void CShopSettingsDlg::OnOK() {
    this->UpdateData(TRUE);
    for (int32_t i = 0; i < 16; i++) {
        g_DefaultShop.data[kShopSettingsDataIdx[i]] = static_cast<int32_t>(this->values[i]);
    }
    CDialog::OnOK();
}

// ============================================================================
// CSelectMagicDlg (IDD 280)
// ============================================================================

// editor: 47ac6c..47ad10
static const char* const kMagicEffectNames[42] = {
    "none",
    "price",
    "body",
    "mind",
    "reaction",
    "spirit",
    "health",
    "healthmax",
    "healthregeneration",
    "mana",
    "manamax",
    "manaregeneration",
    "tohit",
    "damagemin",
    "damagemax",
    "defence",
    "absorbtion",
    "speed",
    "rotationspeed",
    "scanrange",
    "protection0",
    "protectionfire",
    "protectionwater",
    "protectionair",
    "protectionearth",
    "protectionastral",
    "fighterskill0",
    "skillblade",
    "skillaxe",
    "skillbludgeon",
    "skillpike",
    "skillshooting",
    "mageskill0",
    "skillfire",
    "skillwater",
    "skillair",
    "skillearth",
    "skillastral",
    "itemlore",
    "magiclore",
    "creaturelore",
    "damagebonus"
};

BEGIN_MESSAGE_MAP(CSelectMagicDlg, CDialog)
    ON_LBN_SELCHANGE(0x049E, &CSelectMagicDlg::OnSelChangeActive)
    ON_BN_CLICKED(0x049C, &CSelectMagicDlg::OnAddSubEffect)
    ON_BN_CLICKED(0x049D, &CSelectMagicDlg::OnRemoveSubEffect)
    ON_LBN_SETFOCUS(0x049B, &CSelectMagicDlg::OnSetFocusAllList)
    ON_EN_KILLFOCUS(0x04A2, &CSelectMagicDlg::OnKillFocusValue)
END_MESSAGE_MAP()

// editor: 417080
CSelectMagicDlg::CSelectMagicDlg(CWnd* parent)
    : CDialog(280, parent)
    , combo_type1(-1)
    , combo_type2(-1)
    , edit_damage_spread(0)
    , edit_damage_min(0)
    , edit_spell_strength(0)
    , edit_sub_val(0)
    , effect_ptr(nullptr) {
}

// editor: 413f10
CSelectMagicDlg::~CSelectMagicDlg() {
}

// editor: 417140
void CSelectMagicDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x049E, this->list_active);
    DDX_Control(pDX, 0x049B, this->list_all);
    DDX_CBIndex(pDX, 0x0499, this->combo_type1);
    DDX_CBIndex(pDX, 0x049A, this->combo_type2);
    DDX_Text(pDX, 0x04A0, this->edit_damage_spread);
    DDX_Text(pDX, 0x049F, this->edit_damage_min);
    DDX_Text(pDX, 0x04A1, this->edit_spell_strength);
    DDX_Text(pDX, 0x04A2, this->edit_sub_val);
}

// editor: 4171f0
BOOL CSelectMagicDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    for (int32_t i = 0; i < 42; i++) {
        this->list_all.AddString(kMagicEffectNames[i]);
    }

    for (int32_t i = 0; i < this->effect_ptr->sub_items.GetSize(); i++) {
        uint16_t eff_id = this->effect_ptr->sub_items[i].w0;
        this->list_active.AddString(kMagicEffectNames[eff_id]);
    }

    this->combo_type1 = this->effect_ptr->type;
    this->edit_damage_min = this->effect_ptr->damage_min;
    this->edit_damage_spread = this->effect_ptr->damage_spread;
    this->combo_type2 = this->effect_ptr->spell_id;
    this->edit_spell_strength = this->effect_ptr->spell_strength;

    this->UpdateData(FALSE);
    return TRUE;
}

// editor: 4172c0
void CSelectMagicDlg::OnOK() {
    this->UpdateData(TRUE);

    this->effect_ptr->type = static_cast<uint16_t>(this->combo_type1);
    this->effect_ptr->damage_min = static_cast<uint16_t>(this->edit_damage_min);
    this->effect_ptr->damage_spread = static_cast<uint16_t>(this->edit_damage_spread);
    this->effect_ptr->spell_id = static_cast<uint16_t>(this->combo_type2);
    this->effect_ptr->spell_strength = static_cast<uint16_t>(this->edit_spell_strength);

    if (this->effect_ptr->type != 0 || this->effect_ptr->spell_id != 0 ||
        this->effect_ptr->sub_items.GetSize() != 0) {
        CDialog::OnOK();
    }
}

// editor: 417350
void CSelectMagicDlg::OnSelChangeActive() {
    this->UpdateData(TRUE);
    int32_t sel = this->list_active.GetCurSel();
    this->edit_sub_val = this->effect_ptr->sub_items[sel].value;
    this->UpdateData(FALSE);
}

// editor: 417390
void CSelectMagicDlg::OnAddSubEffect() {
    this->UpdateData(TRUE);
    int32_t sel = this->list_all.GetCurSel();
    if (sel != -1) {
        EffectSubItem item;
        item.w0 = static_cast<uint16_t>(sel);
        item.value = this->edit_sub_val;
        this->list_active.AddString(kMagicEffectNames[sel]);
        this->effect_ptr->sub_items.Add(item);
    }
    this->UpdateData(FALSE);
}

// editor: 417570
void CSelectMagicDlg::OnRemoveSubEffect() {
    int32_t sel = this->list_active.GetCurSel();
    if (sel != -1) {
        this->list_active.DeleteString(sel);
        this->effect_ptr->sub_items.RemoveAt(sel);
    }
}

// editor: 4175e0
void CSelectMagicDlg::OnSetFocusAllList() {
    this->list_active.SetCurSel(-1);
}

// editor: 417600
void CSelectMagicDlg::OnKillFocusValue() {
    this->UpdateData(TRUE);
    int32_t sel = this->list_active.GetCurSel();
    if (sel != -1) {
        this->effect_ptr->sub_items[sel].value = this->edit_sub_val;
    }
    this->UpdateData(FALSE);
}

// ============================================================================
// CSackPropsDlg (IDD 279)
// ============================================================================

BEGIN_MESSAGE_MAP(CSackPropsDlg, CDialog)
    ON_BN_CLICKED(0x040E, &CSackPropsDlg::OnAddItem)
    ON_BN_CLICKED(0x040F, &CSackPropsDlg::OnRemoveItem)
    ON_BN_CLICKED(0x048D, &CSackPropsDlg::OnCheckItemFlag)
    ON_LBN_SELCHANGE(0x0489, &CSackPropsDlg::OnSelChangeItem)
    ON_BN_CLICKED(0x0497, &CSackPropsDlg::OnAddMagic)
    ON_BN_CLICKED(0x0498, &CSackPropsDlg::OnRemoveMagic)
    ON_NOTIFY(NM_DBLCLK, 0x048A, &CSackPropsDlg::OnDblClkTree)
    ON_LBN_DBLCLK(0x048A, &CSackPropsDlg::OnAddItem)
    ON_LBN_DBLCLK(0x0489, &CSackPropsDlg::OnRemoveItem)
END_MESSAGE_MAP()

// editor: 412ed0
CSackPropsDlg::CSackPropsDlg(CWnd* parent)
    : CDialog(279, parent)
    , item_flag(0)
    , money(0)
    , sack_ptr(nullptr)
    , effects_ptr(nullptr) {
}

// editor: 412fa0
CSackPropsDlg::~CSackPropsDlg() {
}

// editor: 413010
void CSackPropsDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x048A, this->tree_items);
    DDX_Control(pDX, 0x04BE, this->spin_money);
    DDX_Control(pDX, 0x0489, this->list_items);
    DDX_Check(pDX, 0x048D, this->item_flag);
    DDX_Text(pDX, 0x04CC, this->money);
}

// editor: 413090
BOOL CSackPropsDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->spin_money.SendMessage(UDM_SETRANGE, 0, 0x4240);
    this->money = this->sack_ptr->money;
    this->UpdateData(FALSE);

    CString categories[12] = {
        "Very Rare", "Rare", "Uncommon", "Common",
        "Elven", "Scroll", "Potion", "Book",
        "Quest", "Good", "Bad", "None"
    };

    CString materials[15] = {
        "Iron", "Bronze", "Steel", "Silver",
        "Gold", "Mithrill", "Adamantium", "Meteoric",
        "Crystal", "Magic Wood", "Wood", "Hard Leather",
        "Dragon Leather", "Leather", "None"
    };

    HTREEITEM cat_nodes[12];
    HTREEITEM mat_nodes[12][15];

    for (int32_t c = 0; c < 12; c++) {
        cat_nodes[c] = this->tree_items.InsertItem(categories[c], TVI_ROOT, TVI_LAST);
        for (int32_t m = 0; m < 15; m++) {
            mat_nodes[c][m] = this->tree_items.InsertItem(materials[m], cat_nodes[c], TVI_LAST);
        }
    }

    int32_t total = g_ItemNameMap.GetCount();
    uint32_t item_id = 0;
    for (int32_t n = 0; n < total; n++) {
        void* val = nullptr;
        while (!g_ItemNameMap.Lookup(static_cast<WORD>(item_id), val)) {
            item_id++;
        }

        const char* raw_name = static_cast<const char*>(val);
        CString name(raw_name);
        CString display_name = FormatEditorItemName(static_cast<uint16_t>(item_id));
        HTREEITEM inserted = nullptr;
        bool not_placed = true;

        for (int32_t c = 0; c < 12; c++) {
            if (!not_placed) {
                break;
            }
            int32_t pos = name.Find(categories[c]);
            if (pos != -1) {
                for (int32_t m = 0; m < 15; m++) {
                    if (!not_placed) {
                        break;
                    }
                    if (name.Find(materials[m], pos + categories[c].GetLength()) != -1) {
                        inserted = this->tree_items.InsertItem(display_name, mat_nodes[c][m], TVI_LAST);
                        not_placed = false;
                    }
                }
                if (not_placed) {
                    inserted = this->tree_items.InsertItem(display_name, cat_nodes[c], TVI_LAST);
                    not_placed = false;
                }
            }
        }

        if (not_placed) {
            for (int32_t m = 0; m < 15; m++) {
                if (!not_placed) {
                    break;
                }
                if (name.Find(materials[m]) != -1) {
                    inserted = this->tree_items.InsertItem(display_name, mat_nodes[11][m], TVI_LAST);
                    not_placed = false;
                }
            }
            if (not_placed) {
                inserted = this->tree_items.InsertItem(display_name, cat_nodes[11], TVI_LAST);
            }
        }

        this->tree_items.SetItem(inserted, TVIF_PARAM, nullptr, 0, 0, 0, 0, static_cast<LPARAM>(item_id));
        item_id++;
    }

    for (int32_t c = 0; c < 12; c++) {
        for (int32_t m = 0; m < 15; m++) {
            if (!this->tree_items.ItemHasChildren(mat_nodes[c][m])) {
                this->tree_items.DeleteItem(mat_nodes[c][m]);
            }
        }
        if (!this->tree_items.ItemHasChildren(cat_nodes[c])) {
            this->tree_items.DeleteItem(cat_nodes[c]);
        }
    }

    for (int32_t i = 0; i < this->sack_ptr->item_ids.GetSize(); i++) {
        CString display_name = FormatEditorItemName(static_cast<uint16_t>(this->sack_ptr->item_ids[i]));
        CString label;
        if (this->sack_ptr->effect_indices[i] == 0) {
            label = display_name;
        } else {
            label = "Magic ";
            label += display_name;
        }
        this->list_items.AddString(label);
    }

    return TRUE;
}

// editor: 413940
void CSackPropsDlg::OnAddItem() {
    this->UpdateData(TRUE);
    HTREEITEM hItem = this->tree_items.GetSelectedItem();
    if (!this->tree_items.ItemHasChildren(hItem)) {
        CString text = this->tree_items.GetItemText(hItem);
        this->list_items.AddString(text);
        this->sack_ptr->item_flags.Add(static_cast<WORD>(this->item_flag));
        DWORD item_id = static_cast<DWORD>(this->tree_items.GetItemData(hItem));
        this->sack_ptr->item_ids.Add(item_id);
        this->sack_ptr->effect_indices.Add(0);
    }
    this->UpdateData(FALSE);
}

// editor: 413a30
void CSackPropsDlg::OnRemoveItem() {
    int32_t sel = this->list_items.GetCurSel();
    if (sel != -1) {
        this->list_items.DeleteString(sel);
        this->sack_ptr->item_flags.RemoveAt(sel);
        this->sack_ptr->item_ids.RemoveAt(sel);
        this->sack_ptr->effect_indices.RemoveAt(sel);
    }
    this->UpdateData(FALSE);
}

// editor: 413ac0
void CSackPropsDlg::OnCheckItemFlag() {
    this->UpdateData(TRUE);
    int32_t sel = this->list_items.GetCurSel();
    if (sel != -1) {
        this->sack_ptr->item_flags[sel] = static_cast<WORD>(this->item_flag);
    }
}

// editor: 413b20
void CSackPropsDlg::OnSelChangeItem() {
    int32_t sel = this->list_items.GetCurSel();
    this->item_flag = this->sack_ptr->item_flags[sel];
    this->UpdateData(FALSE);
}

// editor: 413b60
void CSackPropsDlg::OnAddMagic() {
    CSelectMagicDlg dlg;
    int32_t sel = this->list_items.GetCurSel();
    if (sel == -1) {
        return;
    }

    if (this->sack_ptr->effect_indices[sel] == 0) {
        EffectData* eff = new EffectData();
        dlg.effect_ptr = eff;
        if (dlg.DoModal() == IDOK) {
            eff->sack_ptr = this->sack_ptr;
            eff->item_idx = static_cast<uint32_t>(sel);
            int32_t idx = this->effects_ptr->Add(eff);
            this->sack_ptr->effect_indices[sel] = static_cast<DWORD>(idx + 1);

            char buf[256];
            this->list_items.GetText(sel, buf);
            this->list_items.DeleteString(sel);
            CString magic_name("Magic ");
            magic_name += buf;
            this->list_items.InsertString(sel, magic_name);
        } else {
            delete eff;
        }
    } else {
        int32_t eff_idx = static_cast<int32_t>(this->sack_ptr->effect_indices[sel]) - 1;
        EffectData* copy = new EffectData(*(*this->effects_ptr)[eff_idx]);
        dlg.effect_ptr = copy;
        if (dlg.DoModal() == IDOK) {
            this->effects_ptr->RemoveAt(eff_idx);
            this->effects_ptr->InsertAt(eff_idx, copy);
        } else {
            delete copy;
        }
    }
}

// editor: 413f70
void CSackPropsDlg::OnRemoveMagic() {
    this->UpdateData(TRUE);
    int32_t sel = this->list_items.GetCurSel();
    if (sel != -1 && this->sack_ptr->effect_indices[sel] != 0) {
        int32_t eff_idx = static_cast<int32_t>(this->sack_ptr->effect_indices[sel]) - 1;
        this->sack_ptr->effect_indices[sel] = 0;
        delete (*this->effects_ptr)[eff_idx];
        this->effects_ptr->RemoveAt(eff_idx);

        for (int32_t i = eff_idx; i < this->effects_ptr->GetSize(); i++) {
            EffectData* eff = (*this->effects_ptr)[i];
            if (eff->sack_ptr != nullptr) {
                eff->sack_ptr->effect_indices[eff->item_idx] = static_cast<DWORD>(i + 1);
            }
        }

        char buf[260];
        this->list_items.GetText(sel, buf);
        this->list_items.DeleteString(sel);
        this->list_items.InsertString(sel, buf + 6);
    }
    this->UpdateData(FALSE);
}

// editor: 414080
void CSackPropsDlg::OnOK() {
    this->UpdateData(TRUE);
    this->sack_ptr->money = this->money;
    CDialog::OnOK();
}

// editor: 4140b0
void CSackPropsDlg::OnDblClkTree(NMHDR* /*pNMHDR*/, LRESULT* pResult) {
    this->OnAddItem();
    *pResult = 0;
}
