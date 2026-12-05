#include "editor/editor_dialogs_scripts.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "editor/editor_templates.h"

// Global dirty flag for trigger name edit (4a36b4)
static int32_t g_TriggerNameDirty = 0;

static bool IsEditableParamName(const char* param_name) {
    CString s(param_name);
    if (s == "Const") {
        return false;
    }
    if (s == "<None>") {
        return false;
    }
    return true;
}

// ============================================================================
// CCheckManagerDlg (IDD 277)
// ============================================================================

BEGIN_MESSAGE_MAP(CCheckManagerDlg, CDialog)
    ON_BN_CLICKED(0x049C, &CCheckManagerDlg::OnAddCheck)
    ON_BN_CLICKED(0x049D, &CCheckManagerDlg::OnRemoveCheck)
    ON_CBN_EDITCHANGE(0x04AD, &CCheckManagerDlg::OnEditChangeCombo)
    ON_LBN_SELCHANGE(0x0455, &CCheckManagerDlg::OnSelChangeTemplate)
    ON_CBN_SELCHANGE(0x04AD, &CCheckManagerDlg::OnSelChangeCheck)
    ON_BN_CLICKED(0x04C4, &CCheckManagerDlg::OnValidate)
    ON_LBN_DBLCLK(0x0455, &CCheckManagerDlg::OnDblClkTemplate)
    ON_CBN_DBLCLK(0x04AD, &CCheckManagerDlg::OnDblClkCheck)
END_MESSAGE_MAP()

// editor: 401000
CCheckManagerDlg::CCheckManagerDlg(CWnd* parent)
    : CDialog(277, parent)
    , check_run_once(0)
    , combo_text("")
    , checks_ptr(nullptr)
    , map_ptr(nullptr)
    , initial_sel(-1)
    , group_id(0)
    , obj_id(0)
    , tile_x(0)
    , tile_y(0) {
}

// editor: 4010e0
CCheckManagerDlg::~CCheckManagerDlg() {
}

// editor: 401150
void CCheckManagerDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x0455, this->list_templates);
    DDX_Control(pDX, 0x04AD, this->combo_checks);
    DDX_Check(pDX, 0x0472, this->check_run_once);
    DDX_CBString(pDX, 0x04AD, this->combo_text);
}

// editor: 4011c0
BOOL CCheckManagerDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    for (int32_t i = 0; i < g_CheckTemplates.GetSize(); i++) {
        LogicItem* tmpl = g_CheckTemplates[i];
        int32_t idx = this->list_templates.AddString(tmpl->name);
        this->list_templates.SetItemData(idx, static_cast<DWORD_PTR>(tmpl->type_id));
    }

    this->combo_checks.LimitText(0x3F);

    POSITION pos = this->checks_ptr->GetHeadPosition();
    int32_t list_idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        int32_t cb_idx = this->combo_checks.AddString(item->name);

        if (list_idx == this->initial_sel) {
            this->current.type_id = item->type_id;
            this->current.id = item->id;
            this->current.run_once = item->run_once;
            strcpy(this->current.name, item->name);

            int32_t ctrl_id = 0x45B;
            for (int32_t p = 0; p < 10; p++) {
                strcpy(this->current.param_names[p], item->param_names[p]);
                this->current.param_types[p] = item->param_types[p];
                this->current.values[p] = item->values[p];

                if (IsEditableParamName(item->param_names[p])) {
                    this->SetDlgItemTextA(ctrl_id, item->param_names[p]);
                    char num_buf[32];
                    _itoa(item->values[p], num_buf, 10);
                    this->SetDlgItemTextA(ctrl_id + 12, num_buf);
                    ctrl_id++;
                }
            }
        }

        this->combo_checks.SetItemData(cb_idx, static_cast<DWORD_PTR>(item->type_id));
        list_idx++;
    }

    this->check_run_once = this->current.run_once;
    this->UpdateData(FALSE);

    if (this->initial_sel != -1) {
        this->combo_checks.SetCurSel(this->initial_sel);
    }

    return TRUE;
}

// editor: 4014c0
void CCheckManagerDlg::OnOK() {
    this->UpdateData(TRUE);

    POSITION pos = this->checks_ptr->GetHeadPosition();
    int32_t idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        if (item->id == this->current.id) {
            strcpy(item->name, this->current.name);
            this->combo_checks.DeleteString(idx);
            this->combo_checks.InsertString(idx, this->current.name);

            for (int32_t slot = 0; slot < 10; slot++) {
                CString label;
                CString val_str;
                this->GetDlgItemTextA(0x45B + slot, label);
                this->GetDlgItemTextA(0x467 + slot, val_str);

                for (int32_t p = 0; p < 10; p++) {
                    if (CString(this->current.param_names[p]) == label) {
                        item->values[p] = atoi(static_cast<const char*>(val_str));
                    }
                }
            }
            item->run_once = this->check_run_once;
        }
        idx++;
    }

    CDialog::OnOK();
}

// editor: 4016a0
void CCheckManagerDlg::OnAddCheck() {
    this->UpdateData(TRUE);
    strcpy(this->current.name, static_cast<const char*>(this->combo_text));

    for (int32_t slot = 0; slot < 10; slot++) {
        CString label;
        CString val_str;
        this->GetDlgItemTextA(0x45B + slot, label);
        this->GetDlgItemTextA(0x467 + slot, val_str);

        for (int32_t p = 0; p < 10; p++) {
            if (IsEditableParamName(this->current.param_names[p]) &&
                CString(this->current.param_names[p]) == label) {
                this->current.values[p] = atoi(static_cast<const char*>(val_str));
            }
        }
    }

    this->current.run_once = this->check_run_once;
    if (this->checks_ptr->GetCount() < 1) {
        this->current.id = 1;
    } else {
        this->current.id = this->checks_ptr->GetTail()->id + 1;
    }

    LogicItem* copy = new LogicItem(this->current);
    this->checks_ptr->AddTail(copy);

    this->combo_checks.ResetContent();
    int32_t count = 0;
    POSITION pos = this->checks_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        int32_t cb_idx = this->combo_checks.AddString(item->name);
        this->combo_checks.SetItemData(cb_idx, static_cast<DWORD_PTR>(item->type_id));
        count++;
    }

    this->UpdateData(FALSE);
    this->combo_checks.SetCurSel(count - 1);
}

// editor: 401970
void CCheckManagerDlg::OnRemoveCheck() {
    int32_t cur_sel = this->combo_checks.GetCurSel();
    this->UpdateData(TRUE);

    POSITION pos = this->checks_ptr->GetHeadPosition();
    int32_t idx = 0;
    while (pos != nullptr) {
        POSITION cur_pos = pos;
        LogicItem* item = this->checks_ptr->GetNext(pos);
        if (item->id == this->current.id) {
            this->checks_ptr->RemoveAt(cur_pos);
            delete item;
            this->combo_checks.DeleteString(idx);
        }
        idx++;
    }

    this->UpdateData(FALSE);
    if (cur_sel > 0) {
        this->combo_checks.SetCurSel(cur_sel - 1);
    }
    this->OnSelChangeCheck();
}

// editor: 431cc0
void CCheckManagerDlg::OnEditChangeCombo() {
    this->UpdateData(TRUE);
    strcpy(this->current.name, static_cast<const char*>(this->combo_text));
}

// editor: 401ab0
void CCheckManagerDlg::OnSelChangeTemplate() {
    for (int32_t slot = 0; slot < 10; slot++) {
        this->SetDlgItemTextA(0x45B + slot, "");
        this->SetDlgItemTextA(0x467 + slot, "");
    }

    int32_t sel = this->list_templates.GetCurSel();
    LogicItem* tmpl = g_CheckTemplates[sel];
    this->current.type_id = tmpl->type_id;
    strcpy(this->current.name, tmpl->name);

    int32_t val_ctrl = 0x467;
    char buf[256];
    for (int32_t p = 0; p < 10; p++) {
        strcpy(this->current.param_names[p], tmpl->param_names[p]);
        this->current.param_types[p] = tmpl->param_types[p];
        this->current.values[p] = tmpl->values[p];

        if (IsEditableParamName(tmpl->param_names[p])) {
            this->SetDlgItemTextA(val_ctrl - 12, tmpl->param_names[p]);
            _itoa(tmpl->values[p], buf, 10);
            this->SetDlgItemTextA(val_ctrl, buf);

            int32_t ptype = tmpl->param_types[p];
            if (ptype == 2) {
                _itoa(this->group_id, buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 4 || ptype == 9) {
                _itoa(static_cast<int32_t>(this->obj_id), buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 5) {
                _itoa(static_cast<int32_t>(this->tile_x), buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 6) {
                _itoa(this->tile_y, buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            val_ctrl++;
        }
    }

    CString tmpl_text;
    this->list_templates.GetText(sel, tmpl_text);
    this->combo_text = tmpl_text;
    this->check_run_once = 1;
    this->UpdateData(FALSE);
}

// editor: 401e40
void CCheckManagerDlg::OnSelChangeCheck() {
    int32_t sel = this->combo_checks.GetCurSel();
    this->UpdateData(TRUE);

    POSITION pos = this->checks_ptr->GetHeadPosition();
    int32_t idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        if (item->id == this->current.id) {
            strcpy(item->name, this->current.name);
            this->combo_checks.DeleteString(idx);
            this->combo_checks.InsertString(idx, this->current.name);

            for (int32_t slot = 0; slot < 10; slot++) {
                CString label;
                CString val_str;
                this->GetDlgItemTextA(0x45B + slot, label);
                this->GetDlgItemTextA(0x467 + slot, val_str);

                for (int32_t p = 0; p < 10; p++) {
                    if (IsEditableParamName(this->current.param_names[p]) &&
                        CString(this->current.param_names[p]) == label) {
                        item->values[p] = atoi(static_cast<const char*>(val_str));
                    }
                }
            }
            item->run_once = this->check_run_once;
        }
        idx++;
    }

    for (int32_t slot = 0; slot < 10; slot++) {
        this->SetDlgItemTextA(0x45B + slot, "");
        this->SetDlgItemTextA(0x467 + slot, "");
    }

    pos = this->checks_ptr->GetHeadPosition();
    idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        if (idx == sel) {
            this->current.type_id = item->type_id;
            this->current.id = item->id;
            this->check_run_once = item->run_once;
            this->current.run_once = item->run_once;
            strcpy(this->current.name, item->name);
            this->combo_text = item->name;

            int32_t ctrl_id = 0x45B;
            char buf[256];
            for (int32_t p = 0; p < 10; p++) {
                strcpy(this->current.param_names[p], item->param_names[p]);
                this->current.param_types[p] = item->param_types[p];
                this->current.values[p] = item->values[p];

                if (IsEditableParamName(item->param_names[p])) {
                    this->SetDlgItemTextA(ctrl_id, item->param_names[p]);
                    _itoa(item->values[p], buf, 10);
                    this->SetDlgItemTextA(ctrl_id + 12, buf);
                    ctrl_id++;
                }
            }
        }
        idx++;
    }

    this->UpdateData(FALSE);
    this->combo_checks.SetCurSel(sel);

    for (int32_t t = 0; t < g_CheckTemplates.GetSize(); t++) {
        LogicItem* tmpl = g_CheckTemplates[t];
        if (tmpl->type_id == this->current.type_id &&
            this->current.param_types[0] == tmpl->param_types[0] &&
            (this->current.param_types[0] != 7 || this->current.values[0] == tmpl->values[0])) {
            this->list_templates.SetCurSel(t);
        }
    }
}

// editor: 402360
void CCheckManagerDlg::OnValidate() {
    int32_t err_count = 0;
    char msg[256];

    POSITION pos = this->checks_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);
        for (int32_t p = 0; p < 10; p++) {
            if ((item->param_types[p] == 4 || item->param_types[p] == 9) &&
                item->values[p] < 10000 &&
                this->map_ptr->FindObjectById(static_cast<uint32_t>(item->values[p])) == nullptr) {
                sprintf(msg, "Error: Unresolved unit ID=%d in check [%s]", item->values[p], item->name);
                AfxMessageBox(msg, MB_ICONHAND, 0);
                err_count++;
            }
        }
    }

    sprintf(msg, "Done, %d errors found.", err_count);
    AfxMessageBox(msg, 0, 0);
}

// editor: 402450
void CCheckManagerDlg::OnDblClkTemplate() {
    this->OnAddCheck();
}

// editor: 402460
void CCheckManagerDlg::OnDblClkCheck() {
    this->OnRemoveCheck();
}

// ============================================================================
// CInstanceManagerDlg (IDD 272)
// ============================================================================

BEGIN_MESSAGE_MAP(CInstanceManagerDlg, CDialog)
    ON_LBN_SELCHANGE(0x0455, &CInstanceManagerDlg::OnSelChangeTemplate)
    ON_BN_CLICKED(0x049C, &CInstanceManagerDlg::OnAddInstance)
    ON_CBN_SELCHANGE(0x04AD, &CInstanceManagerDlg::OnSelChangeInstance)
    ON_CBN_EDITCHANGE(0x04AD, &CInstanceManagerDlg::OnEditChangeCombo)
    ON_BN_CLICKED(0x049D, &CInstanceManagerDlg::OnRemoveInstance)
    ON_BN_CLICKED(0x04C4, &CInstanceManagerDlg::OnValidate)
    ON_LBN_DBLCLK(0x0455, &CInstanceManagerDlg::OnDblClkTemplate)
    ON_CBN_DBLCLK(0x04AD, &CInstanceManagerDlg::OnDblClkInstance)
END_MESSAGE_MAP()

// editor: 430b30
CInstanceManagerDlg::CInstanceManagerDlg(CWnd* parent)
    : CDialog(272, parent)
    , check_run_once(0)
    , combo_text("")
    , instances_ptr(nullptr)
    , map_ptr(nullptr)
    , initial_sel(-1)
    , group_id(0)
    , obj_id(0)
    , tile_x(0)
    , tile_y(0) {
}

// editor: 4159a0
CInstanceManagerDlg::~CInstanceManagerDlg() {
}

// editor: 430c10
void CInstanceManagerDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x04AD, this->combo_instances);
    DDX_Control(pDX, 0x0455, this->list_templates);
    DDX_Check(pDX, 0x0472, this->check_run_once);
    DDX_CBString(pDX, 0x04AD, this->combo_text);
}

// editor: 430c80
BOOL CInstanceManagerDlg::OnInitDialog() {
    CDialog::OnInitDialog();

    for (int32_t i = 0; i < g_InstantTemplates.GetSize(); i++) {
        LogicItem* tmpl = g_InstantTemplates[i];
        int32_t idx = this->list_templates.AddString(tmpl->name);
        this->list_templates.SetItemData(idx, static_cast<DWORD_PTR>(tmpl->type_id));
    }

    this->combo_instances.LimitText(0x3F);

    POSITION pos = this->instances_ptr->GetHeadPosition();
    int32_t list_idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        int32_t cb_idx = this->combo_instances.AddString(item->name);

        if (list_idx == this->initial_sel) {
            this->current.type_id = item->type_id;
            this->current.id = item->id;
            this->current.run_once = item->run_once;
            strcpy(this->current.name, item->name);

            int32_t ctrl_id = 0x45B;
            for (int32_t p = 0; p < 10; p++) {
                strcpy(this->current.param_names[p], item->param_names[p]);
                this->current.param_types[p] = item->param_types[p];
                this->current.values[p] = item->values[p];

                if (IsEditableParamName(item->param_names[p])) {
                    this->SetDlgItemTextA(ctrl_id, item->param_names[p]);
                    char num_buf[32];
                    _itoa(item->values[p], num_buf, 10);
                    this->SetDlgItemTextA(ctrl_id + 12, num_buf);
                    ctrl_id++;
                }
            }
        }

        this->combo_instances.SetItemData(cb_idx, static_cast<DWORD_PTR>(item->type_id));
        list_idx++;
    }

    this->check_run_once = this->current.run_once;
    this->UpdateData(FALSE);

    if (this->initial_sel != -1) {
        this->combo_instances.SetCurSel(this->initial_sel);
    }

    return TRUE;
}

// editor: 430f80
void CInstanceManagerDlg::OnOK() {
    this->UpdateData(TRUE);

    LogicItem* found = nullptr;
    POSITION pos = this->instances_ptr->GetHeadPosition();
    if (pos != nullptr) {
        found = this->instances_ptr->GetNext(pos);
        int32_t count = this->instances_ptr->GetCount();
        for (int32_t i = 0; i < count - 1; i++) {
            if (found->id == this->current.id) {
                break;
            }
            found = this->instances_ptr->GetNext(pos);
        }
    }

    if (found != nullptr && found->id == this->current.id) {
        strcpy(found->name, this->current.name);

        for (int32_t slot = 0; slot < 10; slot++) {
            CString label;
            CString val_str;
            this->GetDlgItemTextA(0x45B + slot, label);
            this->GetDlgItemTextA(0x467 + slot, val_str);

            for (int32_t p = 0; p < 10; p++) {
                if (CString(this->current.param_names[p]) == label) {
                    found->values[p] = atoi(static_cast<const char*>(val_str));
                }
            }
        }
        found->run_once = this->check_run_once;
    }

    CDialog::OnOK();
}

// editor: 431140
void CInstanceManagerDlg::OnSelChangeTemplate() {
    for (int32_t slot = 0; slot < 10; slot++) {
        this->SetDlgItemTextA(0x45B + slot, "");
        this->SetDlgItemTextA(0x467 + slot, "");
    }

    int32_t sel = this->list_templates.GetCurSel();
    LogicItem* tmpl = g_InstantTemplates[sel];
    this->current.type_id = tmpl->type_id;
    strcpy(this->current.name, tmpl->name);

    int32_t val_ctrl = 0x467;
    char buf[256];
    for (int32_t p = 0; p < 10; p++) {
        strcpy(this->current.param_names[p], tmpl->param_names[p]);
        this->current.param_types[p] = tmpl->param_types[p];
        this->current.values[p] = tmpl->values[p];

        if (IsEditableParamName(tmpl->param_names[p])) {
            this->SetDlgItemTextA(val_ctrl - 12, tmpl->param_names[p]);
            _itoa(tmpl->values[p], buf, 10);
            this->SetDlgItemTextA(val_ctrl, buf);

            int32_t ptype = tmpl->param_types[p];
            if (ptype == 2) {
                _itoa(this->group_id, buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 4 || ptype == 9) {
                _itoa(static_cast<int32_t>(this->obj_id), buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 5) {
                _itoa(static_cast<int32_t>(this->tile_x), buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            if (ptype == 6) {
                _itoa(this->tile_y, buf, 10);
                this->SetDlgItemTextA(val_ctrl, buf);
            }
            val_ctrl++;
        }
    }

    CString tmpl_text;
    this->list_templates.GetText(sel, tmpl_text);
    this->combo_text = tmpl_text;
    this->check_run_once = 1;
    this->UpdateData(FALSE);
}

// editor: 4314e0
void CInstanceManagerDlg::OnAddInstance() {
    this->UpdateData(TRUE);
    strcpy(this->current.name, static_cast<const char*>(this->combo_text));

    for (int32_t slot = 0; slot < 10; slot++) {
        CString label;
        CString val_str;
        this->GetDlgItemTextA(0x45B + slot, label);
        this->GetDlgItemTextA(0x467 + slot, val_str);

        for (int32_t p = 0; p < 10; p++) {
            if (IsEditableParamName(this->current.param_names[p]) &&
                CString(this->current.param_names[p]) == label) {
                this->current.values[p] = atoi(static_cast<const char*>(val_str));
            }
        }
    }

    this->current.run_once = this->check_run_once;
    if (this->instances_ptr->GetCount() < 1) {
        this->current.id = 1;
    } else {
        this->current.id = this->instances_ptr->GetTail()->id + 1;
    }

    LogicItem* copy = new LogicItem(this->current);
    this->instances_ptr->AddTail(copy);

    this->combo_instances.ResetContent();
    int32_t count = 0;
    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        int32_t cb_idx = this->combo_instances.AddString(item->name);
        this->combo_instances.SetItemData(cb_idx, static_cast<DWORD_PTR>(item->type_id));
        count++;
    }

    this->UpdateData(FALSE);
    this->combo_instances.SetCurSel(count - 1);
}

// editor: 4317a0
void CInstanceManagerDlg::OnSelChangeInstance() {
    int32_t sel = this->combo_instances.GetCurSel();
    this->UpdateData(TRUE);

    POSITION pos = this->instances_ptr->GetHeadPosition();
    int32_t idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        if (item->id == this->current.id) {
            strcpy(item->name, this->current.name);
            this->combo_instances.DeleteString(idx);
            this->combo_instances.InsertString(idx, this->current.name);

            for (int32_t slot = 0; slot < 10; slot++) {
                CString label;
                CString val_str;
                this->GetDlgItemTextA(0x45B + slot, label);
                this->GetDlgItemTextA(0x467 + slot, val_str);

                for (int32_t p = 0; p < 10; p++) {
                    if (IsEditableParamName(this->current.param_names[p]) &&
                        CString(this->current.param_names[p]) == label) {
                        item->values[p] = atoi(static_cast<const char*>(val_str));
                    }
                }
            }
            item->run_once = this->check_run_once;
        }
        idx++;
    }

    for (int32_t slot = 0; slot < 10; slot++) {
        this->SetDlgItemTextA(0x45B + slot, "");
        this->SetDlgItemTextA(0x467 + slot, "");
    }

    pos = this->instances_ptr->GetHeadPosition();
    idx = 0;
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        if (idx == sel) {
            this->current.type_id = item->type_id;
            this->current.id = item->id;
            this->check_run_once = item->run_once;
            this->current.run_once = item->run_once;
            strcpy(this->current.name, item->name);
            this->combo_text = item->name;

            int32_t ctrl_id = 0x45B;
            char buf[256];
            for (int32_t p = 0; p < 10; p++) {
                strcpy(this->current.param_names[p], item->param_names[p]);
                this->current.param_types[p] = item->param_types[p];
                this->current.values[p] = item->values[p];

                if (IsEditableParamName(item->param_names[p])) {
                    this->SetDlgItemTextA(ctrl_id, item->param_names[p]);
                    _itoa(item->values[p], buf, 10);
                    this->SetDlgItemTextA(ctrl_id + 12, buf);
                    ctrl_id++;
                }
            }
        }
        idx++;
    }

    this->UpdateData(FALSE);
    this->combo_instances.SetCurSel(sel);

    for (int32_t t = 0; t < g_InstantTemplates.GetSize(); t++) {
        LogicItem* tmpl = g_InstantTemplates[t];
        if (tmpl->type_id == this->current.type_id &&
            this->current.param_types[0] == tmpl->param_types[0] &&
            (this->current.param_types[0] != 7 || this->current.values[0] == tmpl->values[0])) {
            this->list_templates.SetCurSel(t);
        }
    }
}

// editor: 431cc0
void CInstanceManagerDlg::OnEditChangeCombo() {
    this->UpdateData(TRUE);
    strcpy(this->current.name, static_cast<const char*>(this->combo_text));
}

// editor: 431d00
void CInstanceManagerDlg::OnRemoveInstance() {
    int32_t cur_sel = this->combo_instances.GetCurSel();
    this->UpdateData(TRUE);

    POSITION pos = this->instances_ptr->GetHeadPosition();
    int32_t idx = 0;
    while (pos != nullptr) {
        POSITION cur_pos = pos;
        LogicItem* item = this->instances_ptr->GetNext(pos);
        if (item->id == this->current.id) {
            this->instances_ptr->RemoveAt(cur_pos);
            delete item;
            this->combo_instances.DeleteString(idx);
        }
        idx++;
    }

    this->UpdateData(FALSE);
    if (cur_sel > 0) {
        this->combo_instances.SetCurSel(cur_sel - 1);
    }
    this->OnSelChangeInstance();
}

// editor: 431e40
void CInstanceManagerDlg::OnValidate() {
    int32_t err_count = 0;
    char msg[256];

    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        for (int32_t p = 0; p < 10; p++) {
            if ((item->param_types[p] == 4 || item->param_types[p] == 9) &&
                item->values[p] < 10000 &&
                this->map_ptr->FindObjectById(static_cast<uint32_t>(item->values[p])) == nullptr) {
                sprintf(msg, "Error: Unresolved unit ID=%d in instance [%s]", item->values[p], item->name);
                AfxMessageBox(msg, MB_ICONHAND, 0);
                err_count++;
            }
        }
    }

    sprintf(msg, "Done, %d errors found.", err_count);
    AfxMessageBox(msg, 0, 0);
}

// editor: 431f30
void CInstanceManagerDlg::OnDblClkTemplate() {
    this->OnAddInstance();
}

// editor: 431f40
void CInstanceManagerDlg::OnDblClkInstance() {
    this->OnRemoveInstance();
}

// ============================================================================
// CTriggersDlg (IDD 273)
// ============================================================================

BEGIN_MESSAGE_MAP(CTriggersDlg, CDialog)
    ON_BN_CLICKED(0x04A8, &CTriggersDlg::OnInstanceManager)
    ON_BN_CLICKED(0x048E, &CTriggersDlg::OnSetInst0)
    ON_BN_CLICKED(0x0496, &CTriggersDlg::OnClearInst0)
    ON_BN_CLICKED(0x048F, &CTriggersDlg::OnSetInst1)
    ON_BN_CLICKED(0x0490, &CTriggersDlg::OnSetInst2)
    ON_BN_CLICKED(0x0491, &CTriggersDlg::OnSetInst3)
    ON_BN_CLICKED(0x0497, &CTriggersDlg::OnClearInst1)
    ON_BN_CLICKED(0x0498, &CTriggersDlg::OnClearInst2)
    ON_BN_CLICKED(0x0499, &CTriggersDlg::OnClearInst3)
    ON_BN_CLICKED(0x04AB, &CTriggersDlg::OnCheckManager)
    ON_CBN_EDITCHANGE(0x047B, &CTriggersDlg::OnEditChangeTrigger)
    ON_BN_CLICKED(0x04A4, &CTriggersDlg::OnAddTrigger)
    ON_CBN_SELCHANGE(0x047B, &CTriggersDlg::OnSelChangeTrigger)
    ON_BN_CLICKED(0x04A5, &CTriggersDlg::OnDeleteTrigger)
    ON_CBN_SELCHANGE(0x0476, &CTriggersDlg::OnSelChangeCheck1)
    ON_CBN_SELCHANGE(0x047A, &CTriggersDlg::OnSelChangeCheck2)
    ON_CBN_SELCHANGE(0x0478, &CTriggersDlg::OnSelChangeCheck1)
    ON_CBN_SELCHANGE(0x047E, &CTriggersDlg::OnSelChangeCheck3)
    ON_CBN_SELCHANGE(0x0480, &CTriggersDlg::OnSelChangeCheck3)
    ON_CBN_SELCHANGE(0x047D, &CTriggersDlg::OnSelChangeCheck2)
END_MESSAGE_MAP()

// editor: 414910
CTriggersDlg::CTriggersDlg(CWnd* parent)
    : CDialog(273, parent)
    , trigger_name("")
    , enable_check2(0)
    , enable_check3(0)
    , enable_check1(0)
    , check_run_once(0)
    , radio_op1(-1)
    , radio_op2(-1)
    , radio_op3(-1)
    , checks_ptr(nullptr)
    , instances_ptr(nullptr)
    , triggers_ptr(nullptr)
    , map_ptr(nullptr)
    , active_trigger_idx(0)
    , tile_x(0)
    , tile_y(0)
    , obj_id(0)
    , group_id(0) {
    for (int32_t i = 0; i < 4; i++) {
        this->inst_names[i] = "";
    }
    memset(&this->current, 0, sizeof(this->current));
}

// editor: 414b00
CTriggersDlg::~CTriggersDlg() {
}

// editor: 414c10
void CTriggersDlg::DoDataExchange(CDataExchange* pDX) {
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, 0x047B, this->combo_triggers);
    DDX_Control(pDX, 0x04A6, this->list_instances);
    DDX_Control(pDX, 0x0480, this->combo_check3_b);
    DDX_Control(pDX, 0x047E, this->combo_check3_a);
    DDX_Control(pDX, 0x047D, this->combo_check2_b);
    DDX_Control(pDX, 0x047A, this->combo_check2_a);
    DDX_Control(pDX, 0x0478, this->combo_check1_b);
    DDX_Control(pDX, 0x0476, this->combo_check1_a);
    DDX_Text(pDX, 0x047B, this->trigger_name);
    DDX_Check(pDX, 0x0482, this->enable_check2);
    DDX_Check(pDX, 0x0483, this->enable_check3);
    DDX_Check(pDX, 0x0481, this->enable_check1);
    DDX_Text(pDX, 0x0492, this->inst_names[0]);
    DDX_Text(pDX, 0x0493, this->inst_names[1]);
    DDX_Text(pDX, 0x0494, this->inst_names[2]);
    DDX_Text(pDX, 0x0495, this->inst_names[3]);
    DDX_Check(pDX, 0x0472, this->check_run_once);
    DDX_Radio(pDX, 0x050E, this->radio_op1);
    DDX_Radio(pDX, 0x047C, this->radio_op2);
    DDX_Radio(pDX, 0x047F, this->radio_op3);
}

void CTriggersDlg::SaveCurrentFields() {
    if (this->enable_check1 == 0) {
        this->current.check1_a = 0;
        this->current.check1_b = 0;
    } else {
        int32_t s = this->combo_check1_a.GetCurSel();
        this->current.check1_a = static_cast<int32_t>(this->combo_check1_a.GetItemData(s));
        s = this->combo_check1_b.GetCurSel();
        this->current.check1_b = static_cast<int32_t>(this->combo_check1_b.GetItemData(s));
        this->current.op1 = this->radio_op1;
    }

    if (this->enable_check2 == 0) {
        this->current.check2_a = 0;
        this->current.check2_b = 0;
    } else {
        int32_t s = this->combo_check2_a.GetCurSel();
        this->current.check2_a = static_cast<int32_t>(this->combo_check2_a.GetItemData(s));
        s = this->combo_check2_b.GetCurSel();
        this->current.check2_b = static_cast<int32_t>(this->combo_check2_b.GetItemData(s));
        this->current.op2 = this->radio_op2;
    }

    if (this->enable_check3 == 0) {
        this->current.check3_a = 0;
        this->current.check3_b = 0;
    } else {
        int32_t s = this->combo_check3_a.GetCurSel();
        this->current.check3_a = static_cast<int32_t>(this->combo_check3_a.GetItemData(s));
        s = this->combo_check3_b.GetCurSel();
        this->current.check3_b = static_cast<int32_t>(this->combo_check3_b.GetItemData(s));
        this->current.op3 = this->radio_op3;
    }
}

void CTriggersDlg::PopulateCheckCombos() {
    POSITION pos = this->checks_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->checks_ptr->GetNext(pos);

        int32_t idx = this->combo_check1_a.AddString(item->name);
        this->combo_check1_a.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check1_a) {
            this->combo_check1_a.SetCurSel(idx);
        }

        idx = this->combo_check1_b.AddString(item->name);
        this->combo_check1_b.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check1_b) {
            this->combo_check1_b.SetCurSel(idx);
        }

        idx = this->combo_check2_a.AddString(item->name);
        this->combo_check2_a.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check2_a) {
            this->combo_check2_a.SetCurSel(idx);
        }

        idx = this->combo_check2_b.AddString(item->name);
        this->combo_check2_b.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check2_b) {
            this->combo_check2_b.SetCurSel(idx);
        }

        idx = this->combo_check3_a.AddString(item->name);
        this->combo_check3_a.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check3_a) {
            this->combo_check3_a.SetCurSel(idx);
        }

        idx = this->combo_check3_b.AddString(item->name);
        this->combo_check3_b.SetItemData(idx, static_cast<DWORD_PTR>(item->id));
        if (item->id == this->current.check3_b) {
            this->combo_check3_b.SetCurSel(idx);
        }
    }
}

void CTriggersDlg::SetInstSlotFromList(int32_t slot) {
    int32_t sel = this->list_instances.GetCurSel();
    this->UpdateData(TRUE);
    if (sel != -1) {
        POSITION pos = this->instances_ptr->GetHeadPosition();
        LogicItem* item = this->instances_ptr->GetNext(pos);
        for (int32_t i = 0; i < sel; i++) {
            item = this->instances_ptr->GetNext(pos);
        }
        this->current.inst_ids[slot] = item->id;
        this->list_instances.GetText(sel, this->inst_names[slot]);
    }
    this->UpdateData(FALSE);
}

// editor: 414da0
BOOL CTriggersDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    g_TriggerNameDirty = 0;

    if (this->triggers_ptr->GetSize() < 1) {
        this->current.check1_a = 0;
        this->current.check1_b = 0;
        this->current.check2_a = 0;
        this->current.check2_b = 0;
        this->current.check3_a = 0;
        this->current.check3_b = 0;
        this->current.inst_ids[0] = 0;
        this->current.inst_ids[1] = 0;
        this->current.inst_ids[2] = 0;
        this->current.inst_ids[3] = 0;
        this->current.op1 = 0;
        this->current.op2 = 0;
        this->current.op3 = 0;
        this->current.run_once = 1;
    } else {
        this->current = (*this->triggers_ptr)[0];
        this->active_trigger_idx = 0;
    }

    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        for (int32_t k = 0; k < 4; k++) {
            if (item->id == this->current.inst_ids[k]) {
                this->inst_names[k] = item->name;
            }
        }
        int32_t lb_idx = this->list_instances.AddString(item->name);
        this->list_instances.SetItemData(lb_idx, static_cast<DWORD_PTR>(item->type_id));
    }

    if (this->current.check1_a != 0 || this->current.check1_b != 0) {
        this->enable_check1 = 1;
    }
    if (this->current.check2_a != 0 || this->current.check2_b != 0) {
        this->enable_check2 = 1;
    }
    if (this->current.check3_a != 0 || this->current.check3_b != 0) {
        this->enable_check3 = 1;
    }

    this->check_run_once = this->current.run_once;
    this->radio_op1 = this->current.op1;
    this->radio_op2 = this->current.op2;
    this->radio_op3 = this->current.op3;

    this->UpdateData(FALSE);
    this->trigger_name = this->current.name;

    this->PopulateCheckCombos();

    this->combo_triggers.LimitText(0x7F);
    for (int32_t i = 0; i < this->triggers_ptr->GetSize(); i++) {
        this->combo_triggers.AddString((*this->triggers_ptr)[i].name);
    }
    this->combo_triggers.SetCurSel(this->active_trigger_idx);
    return TRUE;
}

// editor: 4151e0
void CTriggersDlg::OnOK() {
    this->UpdateData(TRUE);
    this->SaveCurrentFields();
    strcpy(this->current.name, static_cast<const char*>(this->trigger_name));
    this->current.run_once = this->check_run_once;

    if (this->triggers_ptr->GetSize() != 0) {
        (*this->triggers_ptr)[this->active_trigger_idx] = this->current;
    }

    CDialog::OnOK();
}

// editor: 4153b0
void CTriggersDlg::OnInstanceManager() {
    this->UpdateData(TRUE);
    this->SaveCurrentFields();
    strcpy(this->current.name, static_cast<const char*>(this->trigger_name));

    CInstanceManagerDlg dlg;
    dlg.instances_ptr = this->instances_ptr;
    dlg.map_ptr = this->map_ptr;
    dlg.initial_sel = this->list_instances.GetCurSel();
    dlg.tile_x = this->tile_x;
    dlg.tile_y = this->tile_y;
    dlg.group_id = this->group_id;
    dlg.obj_id = this->obj_id;
    dlg.DoModal();

    this->list_instances.ResetContent();
    for (int32_t k = 0; k < 4; k++) {
        this->inst_names[k] = "";
    }

    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        for (int32_t k = 0; k < 4; k++) {
            if (item->id == this->current.inst_ids[k]) {
                this->inst_names[k] = item->name;
            }
        }
        int32_t lb_idx = this->list_instances.AddString(item->name);
        this->list_instances.SetItemData(lb_idx, static_cast<DWORD_PTR>(item->type_id));
    }

    this->UpdateData(FALSE);

    this->combo_check1_a.ResetContent();
    this->combo_check1_b.ResetContent();
    this->combo_check2_a.ResetContent();
    this->combo_check2_b.ResetContent();
    this->combo_check3_a.ResetContent();
    this->combo_check3_b.ResetContent();
    this->PopulateCheckCombos();
}

// editor: 415a10
void CTriggersDlg::OnSetInst0() {
    this->SetInstSlotFromList(0);
}

// editor: 415a80
void CTriggersDlg::OnClearInst0() {
    this->current.inst_ids[0] = 0;
    this->UpdateData(TRUE);
    this->inst_names[0] = "";
    this->UpdateData(FALSE);
}

// editor: 415ab0
void CTriggersDlg::OnSetInst1() {
    this->SetInstSlotFromList(1);
}

// editor: 415b20
void CTriggersDlg::OnSetInst2() {
    this->SetInstSlotFromList(2);
}

// editor: 415b90
void CTriggersDlg::OnSetInst3() {
    this->SetInstSlotFromList(3);
}

// editor: 415c00
void CTriggersDlg::OnClearInst1() {
    this->current.inst_ids[1] = 0;
    this->UpdateData(TRUE);
    this->inst_names[1] = "";
    this->UpdateData(FALSE);
}

// editor: 415c30
void CTriggersDlg::OnClearInst2() {
    this->current.inst_ids[2] = 0;
    this->UpdateData(TRUE);
    this->inst_names[2] = "";
    this->UpdateData(FALSE);
}

// editor: 415c60
void CTriggersDlg::OnClearInst3() {
    this->current.inst_ids[3] = 0;
    this->UpdateData(TRUE);
    this->inst_names[3] = "";
    this->UpdateData(FALSE);
}

// editor: 415c90
void CTriggersDlg::OnCheckManager() {
    this->UpdateData(TRUE);
    this->SaveCurrentFields();
    strcpy(this->current.name, static_cast<const char*>(this->trigger_name));

    CCheckManagerDlg dlg;
    dlg.checks_ptr = this->checks_ptr;
    dlg.map_ptr = this->map_ptr;
    dlg.tile_x = this->tile_x;
    dlg.tile_y = this->tile_y;
    dlg.obj_id = this->obj_id;
    dlg.group_id = this->group_id;
    dlg.DoModal();

    this->UpdateData(FALSE);

    this->combo_check1_a.ResetContent();
    this->combo_check1_b.ResetContent();
    this->combo_check2_a.ResetContent();
    this->combo_check2_b.ResetContent();
    this->combo_check3_a.ResetContent();
    this->combo_check3_b.ResetContent();
    this->PopulateCheckCombos();
}

// editor: 416150
void CTriggersDlg::OnEditChangeTrigger() {
    this->UpdateData(TRUE);
    strcpy(this->current.name, static_cast<const char*>(this->trigger_name));
    g_TriggerNameDirty = 1;
}

// editor: 4161a0
void CTriggersDlg::OnAddTrigger() {
    this->UpdateData(TRUE);
    this->SaveCurrentFields();
    this->current.run_once = this->check_run_once;

    int32_t new_idx = this->triggers_ptr->Add(this->current);
    this->active_trigger_idx = new_idx;
    this->combo_triggers.AddString(this->current.name);

    this->UpdateData(FALSE);
    this->combo_triggers.SetCurSel(this->active_trigger_idx);
}

// editor: 4163a0
void CTriggersDlg::OnSelChangeTrigger() {
    int32_t new_sel = this->combo_triggers.GetCurSel();
    this->UpdateData(TRUE);
    this->SaveCurrentFields();
    this->current.run_once = this->check_run_once;

    (*this->triggers_ptr)[this->active_trigger_idx] = this->current;

    if (g_TriggerNameDirty != 0) {
        this->combo_triggers.DeleteString(this->active_trigger_idx);
        this->combo_triggers.InsertString(this->active_trigger_idx, this->current.name);
        g_TriggerNameDirty = 0;
    }

    this->current = (*this->triggers_ptr)[new_sel];
    this->active_trigger_idx = new_sel;

    this->combo_check1_a.ResetContent();
    this->combo_check1_b.ResetContent();
    this->combo_check2_a.ResetContent();
    this->combo_check2_b.ResetContent();
    this->combo_check3_a.ResetContent();
    this->combo_check3_b.ResetContent();

    for (int32_t k = 0; k < 4; k++) {
        this->inst_names[k] = "";
    }

    int32_t found[4] = {0, 0, 0, 0};
    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        for (int32_t k = 0; k < 4; k++) {
            if (this->current.inst_ids[k] == item->id) {
                this->inst_names[k] = item->name;
                found[k] = 1;
            }
        }
    }

    for (int32_t k = 0; k < 4; k++) {
        if (found[k] == 0 && this->current.inst_ids[k] != 0) {
            this->current.inst_ids[k] = 0;
        }
    }

    this->enable_check1 = (this->current.check1_a == 0 && this->current.check1_b == 0) ? 0 : 1;
    this->enable_check2 = (this->current.check2_a == 0 && this->current.check2_b == 0) ? 0 : 1;
    this->enable_check3 = (this->current.check3_a == 0 && this->current.check3_b == 0) ? 0 : 1;

    this->trigger_name = this->current.name;
    this->check_run_once = this->current.run_once;
    this->radio_op2 = this->current.op2;
    this->radio_op1 = this->current.op1;
    this->radio_op3 = this->current.op3;

    this->UpdateData(FALSE);
    this->PopulateCheckCombos();
    this->combo_triggers.SetCurSel(this->active_trigger_idx);
}

// editor: 4169f0
void CTriggersDlg::OnDeleteTrigger() {
    if (this->triggers_ptr->GetSize() <= 0) {
        return;
    }

    this->triggers_ptr->RemoveAt(this->active_trigger_idx);
    this->combo_triggers.DeleteString(this->active_trigger_idx);
    if (this->active_trigger_idx > 0) {
        this->active_trigger_idx -= 1;
    }

    if (this->triggers_ptr->GetSize() > 0) {
        this->current = (*this->triggers_ptr)[this->active_trigger_idx];
    }

    this->combo_check1_a.ResetContent();
    this->combo_check1_b.ResetContent();
    this->combo_check2_a.ResetContent();
    this->combo_check2_b.ResetContent();
    this->combo_check3_a.ResetContent();
    this->combo_check3_b.ResetContent();

    for (int32_t k = 0; k < 4; k++) {
        this->inst_names[k] = "";
    }

    POSITION pos = this->instances_ptr->GetHeadPosition();
    while (pos != nullptr) {
        LogicItem* item = this->instances_ptr->GetNext(pos);
        if (this->current.inst_ids[0] == item->id) {
            this->inst_names[0] = item->name;
        }
        if (this->current.inst_ids[1] == item->id) {
            this->inst_names[1] = item->name;
        }
        if (this->current.inst_ids[2] == item->id) {
            this->inst_names[2] = item->name;
        }
        if (this->current.inst_ids[3] == item->id) {
            this->inst_names[3] = item->name;
        }
    }

    this->enable_check1 = (this->current.check1_a == 0 && this->current.check1_b == 0) ? 0 : 1;
    this->enable_check2 = (this->current.check2_a == 0 && this->current.check2_b == 0) ? 0 : 1;
    this->enable_check3 = (this->current.check3_a == 0 && this->current.check3_b == 0) ? 0 : 1;

    this->trigger_name = this->current.name;
    this->check_run_once = this->current.run_once;
    this->radio_op1 = this->current.op1;
    this->radio_op2 = this->current.op2;
    this->radio_op3 = this->current.op3;

    this->UpdateData(FALSE);
    this->PopulateCheckCombos();
    this->combo_triggers.SetCurSel(this->active_trigger_idx);
}

// editor: 416e90
void CTriggersDlg::OnSelChangeCheck1() {
    this->UpdateData(TRUE);
    this->enable_check1 = 1;
    this->UpdateData(FALSE);
}

// editor: 416eb0
void CTriggersDlg::OnSelChangeCheck2() {
    this->UpdateData(TRUE);
    this->enable_check2 = 1;
    this->UpdateData(FALSE);
}

// editor: 416ed0
void CTriggersDlg::OnSelChangeCheck3() {
    this->UpdateData(TRUE);
    this->enable_check3 = 1;
    this->UpdateData(FALSE);
}
