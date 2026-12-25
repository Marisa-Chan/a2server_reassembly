#pragma once

#include <afxwin.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Base class shared by Check Manager (IDD 277) and Instance Manager (IDD 272)
class CLogicItemManagerDlg : public CDialog {
public:
    CLogicItemManagerDlg(UINT dialog_id,
                         CArray<LogicItem*>& templates,
                         const char* kind_label,
                         CWnd* parent = nullptr);
    virtual ~CLogicItemManagerDlg();

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override;
    virtual BOOL OnInitDialog() override;
    virtual void OnOK() override;

    afx_msg void OnAddItem();
    afx_msg void OnRemoveItem();
    afx_msg void OnEditChangeCombo();
    afx_msg void OnSelChangeTemplate();
    afx_msg void OnSelChangeItem();
    afx_msg void OnValidate();
    afx_msg void OnDblClkTemplate();
    afx_msg void OnDblClkItem();

    DECLARE_MESSAGE_MAP()

public:
    CListBox list_templates;            // (IDC 0x455)
    CComboBox combo_items;              // (IDC 0x4AD)
    int32_t check_run_once;             // (IDC 0x472)
    CString combo_text;                 // (IDC 0x4AD)
    CList<LogicItem*, LogicItem*>* items_ptr;
    MapData* map_ptr;
    int32_t initial_sel;
    int32_t group_id;
    uint32_t obj_id;
    uint32_t tile_x;
    int32_t tile_y;
    LogicItem current;

protected:
    CArray<LogicItem*>& templates_ref;
    const char* kind_name;
};

// Check Manager dialog (IDD 277, vtable 4686f0)
class CCheckManagerDlg : public CLogicItemManagerDlg {
public:
    explicit CCheckManagerDlg(CWnd* parent = nullptr); // editor: 401000
    virtual ~CCheckManagerDlg(); // editor: 4010e0
};

// Instance Manager dialog (IDD 272, vtable 46b190)
class CInstanceManagerDlg : public CLogicItemManagerDlg {
public:
    explicit CInstanceManagerDlg(CWnd* parent = nullptr); // editor: 430b30
    virtual ~CInstanceManagerDlg(); // editor: 4159a0
};

// Triggers editor dialog (IDD 273, vtable 469998)
class CTriggersDlg : public CDialog {
public:
    explicit CTriggersDlg(CWnd* parent = nullptr); // editor: 414910
    virtual ~CTriggersDlg(); // editor: 414b00

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 414c10
    virtual BOOL OnInitDialog() override; // editor: 414da0
    virtual void OnOK() override; // editor: 4151e0

    afx_msg void OnInstanceManager(); // editor: 4153b0
    afx_msg void OnSetInst0(); // editor: 415a10
    afx_msg void OnClearInst0(); // editor: 415a80
    afx_msg void OnSetInst1(); // editor: 415ab0
    afx_msg void OnSetInst2(); // editor: 415b20
    afx_msg void OnSetInst3(); // editor: 415b90
    afx_msg void OnClearInst1(); // editor: 415c00
    afx_msg void OnClearInst2(); // editor: 415c30
    afx_msg void OnClearInst3(); // editor: 415c60
    afx_msg void OnCheckManager(); // editor: 415c90
    afx_msg void OnEditChangeTrigger(); // editor: 416150
    afx_msg void OnAddTrigger(); // editor: 4161a0
    afx_msg void OnSelChangeTrigger(); // editor: 4163a0
    afx_msg void OnDeleteTrigger(); // editor: 4169f0
    afx_msg void OnSelChangeCheck1(); // editor: 416e90
    afx_msg void OnSelChangeCheck2(); // editor: 416eb0
    afx_msg void OnSelChangeCheck3(); // editor: 416ed0

    DECLARE_MESSAGE_MAP()

private:
    void SaveCurrentFields();
    void PopulateCheckCombos();
    void SetInstSlotFromList(int32_t slot);

public:
    CComboBox combo_triggers;                      // +0x5C (IDC 0x47B)
    CListBox list_instances;                       // +0x98 (IDC 0x4A6)
    CComboBox combo_check3_b;                      // +0xD4 (IDC 0x480)
    CComboBox combo_check3_a;                      // +0x110 (IDC 0x47E)
    CComboBox combo_check2_b;                      // +0x14C (IDC 0x47D)
    CComboBox combo_check2_a;                      // +0x188 (IDC 0x47A)
    CComboBox combo_check1_b;                      // +0x1C4 (IDC 0x478)
    CComboBox combo_check1_a;                      // +0x200 (IDC 0x476)
    CString trigger_name;                          // +0x23C (IDC 0x47B)
    int32_t enable_check2;                         // +0x240 (IDC 0x482)
    int32_t enable_check3;                         // +0x244 (IDC 0x483)
    int32_t enable_check1;                         // +0x248 (IDC 0x481)
    CString inst_names[4];                         // +0x24C..+0x258 (IDC 0x492..0x495)
    int32_t check_run_once;                        // +0x25C (IDC 0x472)
    int32_t radio_op1;                             // +0x260 (IDC 0x50E)
    int32_t radio_op2;                             // +0x264 (IDC 0x47C)
    int32_t radio_op3;                             // +0x268 (IDC 0x47F)
    CList<LogicItem*, LogicItem*>* checks_ptr;     // +0x26C
    CList<LogicItem*, LogicItem*>* instances_ptr;  // +0x270
    CArray<TriggerEntry, TriggerEntry>* triggers_ptr; // +0x274
    MapData* map_ptr;                              // +0x278
    int32_t active_trigger_idx;                    // +0x27C
    uint32_t tile_x;                               // +0x280
    int32_t tile_y;                                // +0x284
    uint32_t obj_id;                               // +0x288
    int32_t group_id;                              // +0x28C
    TriggerEntry current;                          // +0x290..+0x347
};
