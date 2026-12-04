#pragma once

#include <afxwin.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Check Manager dialog (IDD 277, vtable 4686f0)
class CCheckManagerDlg : public CDialog {
public:
    explicit CCheckManagerDlg(CWnd* parent = nullptr); // 401000
    virtual ~CCheckManagerDlg(); // 4010e0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 401150
    virtual BOOL OnInitDialog() override; // 4011c0
    virtual void OnOK() override; // 4014c0

    afx_msg void OnAddCheck(); // 4016a0
    afx_msg void OnRemoveCheck(); // 401970
    afx_msg void OnEditChangeCombo(); // 431cc0
    afx_msg void OnSelChangeTemplate(); // 401ab0
    afx_msg void OnSelChangeCheck(); // 401e40
    afx_msg void OnValidate(); // 402360
    afx_msg void OnDblClkTemplate(); // 402450
    afx_msg void OnDblClkCheck(); // 402460

    DECLARE_MESSAGE_MAP()

public:
    CListBox list_templates;            // +0x5C (IDC 0x455)
    CComboBox combo_checks;             // +0x98 (IDC 0x4AD)
    int32_t check_run_once;             // +0xD4 (IDC 0x472)
    CString combo_text;                 // +0xD8 (IDC 0x4AD)
    CList<LogicItem*, LogicItem*>* checks_ptr; // +0xDC
    MapData* map_ptr;                   // +0xE0
    int32_t initial_sel;                // +0xE4
    int32_t group_id;                   // +0xE8
    uint32_t obj_id;                    // +0xEC
    uint32_t tile_x;                    // +0xF0
    int32_t tile_y;                     // +0xF4
    LogicItem current;                  // +0xF8..+0x413
};

// Instance Manager dialog (IDD 272, vtable 46b190)
class CInstanceManagerDlg : public CDialog {
public:
    explicit CInstanceManagerDlg(CWnd* parent = nullptr); // 430b30
    virtual ~CInstanceManagerDlg(); // 4159a0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 430c10
    virtual BOOL OnInitDialog() override; // 430c80
    virtual void OnOK() override; // 430f80

    afx_msg void OnSelChangeTemplate(); // 431140
    afx_msg void OnAddInstance(); // 4314e0
    afx_msg void OnSelChangeInstance(); // 4317a0
    afx_msg void OnEditChangeCombo(); // 431cc0
    afx_msg void OnRemoveInstance(); // 431d00
    afx_msg void OnValidate(); // 431e40
    afx_msg void OnDblClkTemplate(); // 431f30
    afx_msg void OnDblClkInstance(); // 431f40

    DECLARE_MESSAGE_MAP()

public:
    CComboBox combo_instances;          // +0x5C (IDC 0x4AD)
    CListBox list_templates;            // +0x98 (IDC 0x455)
    int32_t check_run_once;             // +0xD4 (IDC 0x472)
    CString combo_text;                 // +0xD8 (IDC 0x4AD)
    CList<LogicItem*, LogicItem*>* instances_ptr; // +0xDC
    MapData* map_ptr;                   // +0xE0
    int32_t initial_sel;                // +0xE4
    int32_t group_id;                   // +0xE8
    uint32_t obj_id;                    // +0xEC
    uint32_t tile_x;                    // +0xF0
    int32_t tile_y;                     // +0xF4
    LogicItem current;                  // +0xF8..+0x413
};

// Triggers editor dialog (IDD 273, vtable 469998)
class CTriggersDlg : public CDialog {
public:
    explicit CTriggersDlg(CWnd* parent = nullptr); // 414910
    virtual ~CTriggersDlg(); // 414b00

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 414c10
    virtual BOOL OnInitDialog() override; // 414da0
    virtual void OnOK() override; // 4151e0

    afx_msg void OnInstanceManager(); // 4153b0
    afx_msg void OnSetInst0(); // 415a10
    afx_msg void OnClearInst0(); // 415a80
    afx_msg void OnSetInst1(); // 415ab0
    afx_msg void OnSetInst2(); // 415b20
    afx_msg void OnSetInst3(); // 415b90
    afx_msg void OnClearInst1(); // 415c00
    afx_msg void OnClearInst2(); // 415c30
    afx_msg void OnClearInst3(); // 415c60
    afx_msg void OnCheckManager(); // 415c90
    afx_msg void OnEditChangeTrigger(); // 416150
    afx_msg void OnAddTrigger(); // 4161a0
    afx_msg void OnSelChangeTrigger(); // 4163a0
    afx_msg void OnDeleteTrigger(); // 4169f0
    afx_msg void OnSelChangeCheck1(); // 416e90
    afx_msg void OnSelChangeCheck2(); // 416eb0
    afx_msg void OnSelChangeCheck3(); // 416ed0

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
