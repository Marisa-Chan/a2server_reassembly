#pragma once

#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Structure spell/trap effect dialog (IDD 284, vtable 46b790)
class CStructEffectDlg : public CDialog {
public:
    explicit CStructEffectDlg(CWnd* parent = nullptr); // editor: 4337e0
    virtual ~CStructEffectDlg(); // editor: 41dfa0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 4338b0
    virtual BOOL OnInitDialog() override; // editor: 433940
    virtual void OnOK() override; // editor: 433c10

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl spin_radius;                 // +0x5C (IDC 0x3EC)
    CSpinButtonCtrl spin_power;                  // +0x98 (IDC 0x4BE)
    CComboBox combo_spell;                       // +0xD4 (IDC 0x4C1)
    DWORD edit_owner_id;                         // +0x110 (IDC 0x4BD)
    DWORD edit_radius;                           // +0x114 (IDC 0x4C3)
    DWORD edit_power;                            // +0x118 (IDC 0x4C2)
    CArray<EffectData*, EffectData*>* effects_ptr; // +0x11C
    uint32_t tile_x;                             // +0x120
    int32_t tile_y;                              // +0x124
    uint32_t owner_id;                           // +0x128
    int32_t effect_idx;                          // +0x12C
};

// Tile / area trap effect dialog (IDD 282, vtable 46ba00)
class CTileEffectDlg : public CDialog {
public:
    explicit CTileEffectDlg(CWnd* parent = nullptr); // editor: 434920
    virtual ~CTileEffectDlg(); // editor: 41e010

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 434a30
    virtual BOOL OnInitDialog() override; // editor: 434b60
    virtual void OnOK() override; // editor: 435490

    afx_msg void OnAddEffect(); // editor: 434db0
    afx_msg void OnSelChangeEffect(); // editor: 434f90
    afx_msg void OnRemoveEffect(); // editor: 4351c0
    afx_msg void OnDblClkCombo(); // editor: 435580
    afx_msg void OnDblClkList(); // editor: 435590

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl spin_power;                  // +0x5C (IDC 0x4BE)
    CListBox list_effects;                       // +0x98 (IDC 0x4B6)
    CComboBox combo_spell;                       // +0xD4 (IDC 0x4C1)
    DWORD edit_target_id;                        // +0x110 (IDC 0x4BD)
    DWORD edit_area_x1;                          // +0x114 (IDC 0x482)
    DWORD edit_area_y1;                          // +0x118 (IDC 0x4BC)
    CString combo_text;                          // +0x11C (IDC 0x4C1)
    DWORD edit_power;                            // +0x120 (IDC 0x4C2)
    int32_t radio_trigger;                       // +0x124 (IDC 0x4BF)
    DWORD edit_area_y2;                          // +0x128 (IDC 0x484)
    DWORD edit_area_x2;                          // +0x12C (IDC 0x483)
    int32_t radio_mode;                          // +0x130 (IDC 0x4BA)
    DWORD edit_cast_x;                           // +0x134 (IDC 0x485)
    DWORD edit_cast_y;                           // +0x138 (IDC 0x4C3)
    CArray<EffectData*, EffectData*>* effects_ptr; // +0x13C
    uint32_t tile_x;                             // +0x140
    int32_t tile_y;                              // +0x144
    uint32_t owner_id;                           // +0x148
};

// Unit spell effect dialog (IDD 283, vtable 46bd90)
class CUnitEffectDlg : public CDialog {
public:
    explicit CUnitEffectDlg(CWnd* parent = nullptr); // editor: 436a80
    virtual ~CUnitEffectDlg(); // editor: 41df20

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 436b70
    virtual BOOL OnInitDialog() override; // editor: 436c00
    virtual void OnOK() override; // editor: 436d20

    afx_msg void OnAddEffect(); // editor: 436dc0
    afx_msg void OnRemoveEffect(); // editor: 436ee0
    afx_msg void OnSelChangeEffect(); // editor: 437080

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl spin_power;                  // +0x5C (IDC 0x4BE)
    CListBox list_effects;                       // +0x98 (IDC 0x4B6)
    CComboBox combo_spell;                       // +0xD4 (IDC 0x4C1)
    CString combo_text;                          // +0x110 (IDC 0x4C1)
    DWORD edit_power;                            // +0x114 (IDC 0x4C2)
    DWORD edit_owner_id;                         // +0x118 (IDC 0x4BD)
    CArray<EffectData*, EffectData*>* effects_ptr; // +0x11C
    uint32_t tile_x;                             // +0x120
    int32_t tile_y;                              // +0x124
    uint32_t owner_id;                           // +0x128
    int32_t prev_sel;                            // +0x12C
};
