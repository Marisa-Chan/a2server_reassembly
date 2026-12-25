#include "editor/editor_dialogs_util.h"

#include <cstdio>

#include "core/math.h"
#include "editor/editor_assets.h"
#include "editor/editor_embedded_data.h"
#include "editor/editor_state.h"
#include "editor/editor_view.h"

// =========================================================================
// CMapInfoDlg (IDD 274)
// =========================================================================

BEGIN_MESSAGE_MAP(CMapInfoDlg, CDialog)
END_MESSAGE_MAP()

// editor: 40f180
CMapInfoDlg::CMapInfoDlg(CWnd* pParent)
    : CDialog(274, pParent)
    , author("")
    , map_name("")
    , level(0)
    , rec_players(0) {
}

// editor: 40f230
CMapInfoDlg::~CMapInfoDlg() {
}

// editor: 40f290
void CMapInfoDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Text(pDX, 0x458, this->author);
    DDV_MaxChars(pDX, this->author, 510);
    DDX_Text(pDX, 0x457, this->map_name);
    DDV_MaxChars(pDX, this->map_name, 60);
    DDX_Text(pDX, 0x45A, this->level);
    DDX_Text(pDX, 0x459, this->rec_players);
}

// =========================================================================
// CMapPropsDlg (IDD 137)
// =========================================================================

BEGIN_MESSAGE_MAP(CMapPropsDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4143b0
CMapPropsDlg::CMapPropsDlg(CWnd* pParent)
    : CDialog(137, pParent)
    , map_ptr(nullptr)
    , init_sun_pos(0)
    , init_bright_pos(0)
    , init_contrast_pos(0)
    , init_time_pos(0) {
}

// editor: 414480
CMapPropsDlg::~CMapPropsDlg() {
}

// editor: 414500
void CMapPropsDlg::LoadFromMap(MapData* map) {
    this->map_ptr = map;
}

// editor: 414510
void CMapPropsDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x43A, this->m_sldTime);
    DDX_Control(pDX, 0x3F1, this->m_sldContrast);
    DDX_Control(pDX, 0x3F0, this->m_sldBrightness);
    DDX_Control(pDX, 0x3F2, this->m_sldSunAngle);
}

// editor: 414580
BOOL CMapPropsDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->m_sldSunAngle.SetRange(-45, 45, TRUE);
    this->m_sldSunAngle.SetTicFreq(5);
    this->init_sun_pos = static_cast<int32_t>(static_cast<double>(this->map_ptr->sun_angle) * (-kRadToDeg));
    this->m_sldSunAngle.SetPos(this->init_sun_pos);

    this->m_sldBrightness.SetRange(0, 64, TRUE);
    this->m_sldBrightness.SetTicFreq(4);
    this->init_bright_pos = 64 - this->map_ptr->darkness;
    this->m_sldBrightness.SetPos(this->init_bright_pos);

    this->m_sldContrast.SetRange(0, 64, TRUE);
    this->m_sldContrast.SetTicFreq(4);
    this->init_contrast_pos = this->map_ptr->contrast;
    this->m_sldContrast.SetPos(this->init_contrast_pos);

    this->m_sldTime.SetRange(0, 96, TRUE);
    this->m_sldTime.SetTicFreq(4);
    this->init_time_pos = this->map_ptr->time_in_minutes / 15;
    this->m_sldTime.SetPos(this->init_time_pos);

    return TRUE;
}

// editor: 4146a0
void CMapPropsDlg::OnOK() {
    int32_t sun_pos = this->m_sldSunAngle.GetPos();
    int32_t bright_pos = this->m_sldBrightness.GetPos();
    int32_t contrast_pos = this->m_sldContrast.GetPos();
    int32_t time_pos = this->m_sldTime.GetPos();

    if (sun_pos != this->init_sun_pos) {
        this->map_ptr->sun_angle = static_cast<float>(static_cast<double>(sun_pos) * (-kDegToRad));
    }
    if (bright_pos != this->init_bright_pos) {
        this->map_ptr->darkness = 64 - bright_pos;
    }
    if (contrast_pos != this->init_contrast_pos) {
        this->map_ptr->contrast = contrast_pos;
    }
    if (time_pos != this->init_time_pos) {
        this->map_ptr->time_in_minutes = time_pos * 15;
    }
    CDialog::OnOK();
}

// editor: 414730
void CMapPropsDlg::OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized) {
    CDialog::OnActivate(nState, pWndOther, bMinimized);
}

// editor: 414750
void CMapPropsDlg::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar) {
    CMDIFrameWnd* main_frame = static_cast<CMDIFrameWnd*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        CMDIChildWnd* child = main_frame->MDIGetActive();
        if (child != nullptr) {
            CMapEditorView* view = static_cast<CMapEditorView*>(child->GetActiveView());
            if (view != nullptr && view->GetDocument() != nullptr) {
                view->GetDocument()->UpdateAllViews(nullptr, 0, nullptr);
            }
        }
    }
    CDialog::OnHScroll(nSBCode, nPos, pScrollBar);
}

// =========================================================================
// CFindIdDlg (IDD 285)
// =========================================================================

BEGIN_MESSAGE_MAP(CFindIdDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4147c0
CFindIdDlg::CFindIdDlg(CWnd* pParent)
    : CDialog(285, pParent)
    , target_id(0) {
}

// editor: 414850
CFindIdDlg::~CFindIdDlg() {
}

// editor: 4148a0
void CFindIdDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x4BE, this->m_spinId);
    DDX_Text(pDX, 0x45B, this->target_id);
}

// editor: 4148e0
BOOL CFindIdDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    this->m_spinId.SetRange(0, 0xFFFF);
    return TRUE;
}

// =========================================================================
// CMusicDlg (IDD 295)
// =========================================================================

BEGIN_MESSAGE_MAP(CMusicDlg, CDialog)
    ON_LBN_SELCHANGE(0x525, &CMusicDlg::OnSelChangeMelodies)
END_MESSAGE_MAP()

// editor: 42c9f0
CMusicDlg::CMusicDlg(CWnd* pParent)
    : CDialog(295, pParent)
    , radius(0)
    , music_data{} {
}

// editor: 41f950
CMusicDlg::~CMusicDlg() {
}

// editor: 42ca80
void CMusicDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x525, this->m_lstMelodies);
    DDX_Text(pDX, 0x527, this->radius);
}

// editor: 42cac0
BOOL CMusicDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->radius = this->music_data[2];

    char key[32];
    char name[256];
    EditorIniReader ini;
    ini.LoadWithFallback(g_MusicIniPath, EditorEmbeddedIni::Music);
    int32_t count = ini.GetInt("Global", "Count", 0);
    for (int32_t i = 1; i <= count; ++i) {
        std::sprintf(key, "Melody%d", i);
        ini.GetString("Global", key, "Unnamed", name, sizeof(name));
        this->m_lstMelodies.AddString(name);
    }

    this->UpdateData(FALSE);

    for (int32_t i = 0; i < 4; ++i) {
        if (this->music_data[3 + i] != -1) {
            this->m_lstMelodies.SetSel(this->music_data[3 + i], TRUE);
        }
    }

    return TRUE;
}

// editor: 42cba0
void CMusicDlg::OnSelChangeMelodies() {
    if (this->m_lstMelodies.GetSelCount() > 4) {
        int cur = this->m_lstMelodies.GetCurSel();
        this->m_lstMelodies.SetSel(cur, FALSE);
    }
}

// editor: 42cbe0
void CMusicDlg::OnOK() {
    this->UpdateData(TRUE);
    this->music_data[2] = this->radius;
    this->music_data[3] = -1;
    this->music_data[4] = -1;
    this->music_data[5] = -1;
    this->music_data[6] = -1;
    this->m_lstMelodies.GetSelItems(4, &this->music_data[3]);
    CDialog::OnOK();
}

// =========================================================================
// CNewMapDlg (IDD 130)
// =========================================================================

BEGIN_MESSAGE_MAP(CNewMapDlg, CDialog)
END_MESSAGE_MAP()

// editor: 42cc30
CNewMapDlg::CNewMapDlg(CWnd* pParent)
    : CDialog(130, pParent)
    , default_height(0)
    , default_tile(0x11)
    , random_tiles(FALSE)
    , random_heights(FALSE)
    , map_width(64)
    , map_height(64) {
}

// editor: 419c80
CNewMapDlg::~CNewMapDlg() {
}

// editor: 42cd00
void CNewMapDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x521, this->m_sldSize);
    DDX_Control(pDX, 0x3FE, this->m_cmbTerrain);
    DDX_Control(pDX, 0x3F8, this->m_sldHeight);
    DDX_Check(pDX, 0x430, this->random_tiles);
    DDX_Check(pDX, 0x431, this->random_heights);
}

// editor: 42cd80
BOOL CNewMapDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    this->m_sldSize.SetRange(1, 5, TRUE);
    this->m_sldSize.SetTicFreq(1);
    this->m_sldSize.SetPos(2);

    this->m_sldHeight.SetRange(0, 126, TRUE);
    this->m_sldHeight.SetTicFreq(6);
    this->m_sldHeight.SetPos(64);

    static const struct { const char* name; DWORD tile; } kTerrains[] = {
        { "Land",       0x014 },
        { "Grass",      0x011 },
        { "Sand",       0x091 },
        { "Savanna",    0x0D1 },
        { "Cracks",     0x051 },
        { "Flowers",    0x191 },
        { "Rocky",      0x111 },
        { "High Rocks", 0x1D1 },
        { "Water",      0x211 },
    };
    for (int i = 0; i < 9; ++i) {
        int idx = this->m_cmbTerrain.AddString(kTerrains[i].name);
        this->m_cmbTerrain.SetItemData(idx, kTerrains[i].tile);
    }
    this->m_cmbTerrain.SetCurSel(2);

    return TRUE;
}

// editor: 42cf80
void CNewMapDlg::OnOK() {
    this->UpdateData(TRUE);
    this->default_height = static_cast<int8_t>(this->m_sldHeight.GetPos());
    switch (this->m_sldSize.GetPos()) {
    case 1:
        this->map_height = 32;
        break;
    case 3:
        this->map_height = 128;
        break;
    case 4:
        this->map_height = 192;
        break;
    case 5:
        this->map_height = 240;
        break;
    default:
        this->map_height = 64;
        break;
    }
    this->map_width = this->map_height;
    this->UpdateData(TRUE);
    int sel = this->m_cmbTerrain.GetCurSel();
    this->default_tile = static_cast<uint16_t>(this->m_cmbTerrain.GetItemData(sel));
    CDialog::OnOK();
}

// =========================================================================
// CGroupRepopDlg (IDD 286)
// =========================================================================

BEGIN_MESSAGE_MAP(CGroupRepopDlg, CDialog)
END_MESSAGE_MAP()

// editor: 42efe0
CGroupRepopDlg::CGroupRepopDlg(CWnd* pParent)
    : CDialog(286, pParent)
    , flag_repop(FALSE)
    , flag_check(FALSE)
    , repop_time(0)
    , flag_quest_intercept(FALSE)
    , flag_quest_kill(FALSE)
    , instances_ptr(nullptr)
    , selected_check_idx(-1) {
}

// editor: 42f0a0
CGroupRepopDlg::~CGroupRepopDlg() {
}

// editor: 42f100
void CGroupRepopDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x4E0, this->m_spinTime);
    DDX_Control(pDX, 0x4E2, this->m_cmbCheck);
    DDX_Check(pDX, 0x4E3, this->flag_repop);
    DDX_Check(pDX, 0x4E1, this->flag_check);
    DDX_Text(pDX, 0x4DF, this->repop_time);
    DDX_Check(pDX, 0x4E9, this->flag_quest_intercept);
    DDX_Check(pDX, 0x4E8, this->flag_quest_kill);
}

// editor: 42f1a0
BOOL CGroupRepopDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    this->UpdateData(FALSE);
    this->m_spinTime.SetRange(0, 32000);
    this->m_cmbCheck.LimitText(63);

    if (this->instances_ptr != nullptr) {
        POSITION pos = this->instances_ptr->GetHeadPosition();
        int32_t idx = 0;
        while (pos != nullptr) {
            LogicItem* item = this->instances_ptr->GetNext(pos);
            int cb_idx = this->m_cmbCheck.AddString(item->name);
            this->m_cmbCheck.SetItemData(cb_idx, static_cast<DWORD>(idx));
            if (idx == this->selected_check_idx) {
                this->m_cmbCheck.SetTopIndex(cb_idx);
                this->m_cmbCheck.SetCurSel(cb_idx);
            }
            idx++;
        }
    }
    return TRUE;
}

// editor: 42f290
void CGroupRepopDlg::OnOK() {
    int sel = this->m_cmbCheck.GetCurSel();
    this->selected_check_idx = static_cast<int32_t>(this->m_cmbCheck.GetItemData(sel));
    CDialog::OnOK();
}

// =========================================================================
// CTavernQuestsDlg (IDD 288)
// =========================================================================

BEGIN_MESSAGE_MAP(CTavernQuestsDlg, CDialog)
END_MESSAGE_MAP()

// editor: 433d10
CTavernQuestsDlg::CTavernQuestsDlg(CWnd* pParent)
    : CDialog(288, pParent)
    , flag_bit1(FALSE)
    , flag_bit4(FALSE)
    , flag_bit5(FALSE)
    , flag_bit6(FALSE)
    , flag_bit2(FALSE) {
}

// editor: 433740
CTavernQuestsDlg::~CTavernQuestsDlg() {
}

// editor: 433db0
void CTavernQuestsDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x4F8, this->m_lstItems);
    DDX_Check(pDX, 0x4F9, this->flag_bit1);
    DDX_Check(pDX, 0x4F2, this->flag_bit4);
    DDX_Check(pDX, 0x4F3, this->flag_bit5);
    DDX_Check(pDX, 0x4F4, this->flag_bit6);
    DDX_Check(pDX, 0x4FA, this->flag_bit2);
}

// editor: 433e40
BOOL CTavernQuestsDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    uint32_t flags = static_cast<uint32_t>(g_DefaultInn.flags);
    this->flag_bit1 = (flags >> 1) & 1;
    this->flag_bit2 = (flags >> 2) & 1;
    this->flag_bit4 = (flags >> 4) & 1;
    this->flag_bit5 = (flags >> 5) & 1;
    this->flag_bit6 = (flags >> 6) & 1;
    this->UpdateData(FALSE);

    int32_t total = g_ItemNameMap.GetCount();
    uint32_t item_id = 0;
    for (int32_t seen = 0; seen < total; ++seen) {
        void* val = nullptr;
        while (!g_ItemNameMap.Lookup(static_cast<WORD>(item_id), val)) {
            item_id++;
        }
        const char* name = static_cast<const char*>(val);
        CString s(name);
        if (s.Find("Quest") != -1) {
            CString display_name = FormatEditorItemName(static_cast<uint16_t>(item_id));
            int lb_idx = this->m_lstItems.AddString(display_name);
            this->m_lstItems.SetItemData(lb_idx, item_id);
            if (static_cast<uint32_t>(g_DefaultInn.delivery_item_id) == item_id) {
                this->m_lstItems.SetCurSel(lb_idx);
            }
        }
        item_id++;
    }
    return TRUE;
}

// editor: 433fd0
void CTavernQuestsDlg::OnOK() {
    this->UpdateData(TRUE);
    g_DefaultInn.flags = (this->flag_bit6 << 6) |
                         (this->flag_bit5 << 5) |
                         (this->flag_bit4 << 4) |
                         (this->flag_bit2 << 2) |
                         (this->flag_bit1 << 1);
    int sel = this->m_lstItems.GetCurSel();
    g_DefaultInn.delivery_item_id = static_cast<int32_t>(this->m_lstItems.GetItemData(sel));
    CDialog::OnOK();
}

// =========================================================================
// CPointerInfoDlg (IDD 289)
// =========================================================================

BEGIN_MESSAGE_MAP(CPointerInfoDlg, CDialog)
END_MESSAGE_MAP()

// editor: 4371d0
CPointerInfoDlg::CPointerInfoDlg(CWnd* pParent)
    : CDialog(289, pParent)
    , usable_flag(FALSE)
    , instances_ptr(nullptr) {
}

// editor: 433790
CPointerInfoDlg::~CPointerInfoDlg() {
}

// editor: 437260
void CPointerInfoDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x4F5, this->m_lstChecks);
    DDX_Check(pDX, 0x4F6, this->usable_flag);
}

// editor: 4372a0
BOOL CPointerInfoDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    this->usable_flag = g_DefaultPointer.flags;
    this->UpdateData(FALSE);

    if (this->instances_ptr != nullptr) {
        POSITION pos = this->instances_ptr->GetHeadPosition();
        int32_t idx = 0;
        while (pos != nullptr) {
            LogicItem* item = this->instances_ptr->GetNext(pos);
            int lb_idx = this->m_lstChecks.AddString(item->name);
            this->m_lstChecks.SetItemData(lb_idx, static_cast<DWORD>(idx));
            if (idx == g_DefaultPointer.instance_id) {
                this->m_lstChecks.SetTopIndex(lb_idx);
                this->m_lstChecks.SetCurSel(lb_idx);
            }
            idx++;
        }
    }
    return TRUE;
}

// editor: 437370
void CPointerInfoDlg::OnOK() {
    this->UpdateData(TRUE);
    int sel = this->m_lstChecks.GetCurSel();
    g_DefaultPointer.instance_id = static_cast<int32_t>(this->m_lstChecks.GetItemData(sel));
    g_DefaultPointer.flags = this->usable_flag;
    CDialog::OnOK();
}
