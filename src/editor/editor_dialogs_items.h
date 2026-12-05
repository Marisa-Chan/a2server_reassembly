#pragma once

#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Diplomacy settings dialog (IDD 270, vtable 468eb0)
class CDiplomacyDlg : public CDialog {
public:
    explicit CDiplomacyDlg(CWnd* parent = nullptr); // editor: 4057a0
    virtual ~CDiplomacyDlg(); // editor: 405a90

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 405be0

    DECLARE_MESSAGE_MAP()

public:
    CString player_name; // +0x5C (IDC 0x445)
    int32_t relations[16];
    CString names[16];
    int32_t vision[16];
};

// Players management dialog (IDD 225, vtable 46ae78)
class CPlayersDlg : public CDialog {
public:
    explicit CPlayersDlg(CWnd* parent = nullptr); // editor: 42d450
    virtual ~CPlayersDlg(); // editor: 420d10

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 42d550
    virtual BOOL OnInitDialog() override; // editor: 42d660
    virtual void OnOK() override; // editor: 42dbd0

    afx_msg void OnRadioHuman(); // editor: 42d640
    afx_msg void OnRadioComputer(); // editor: 42d650
    afx_msg void OnSelChangePlayer(); // editor: 42d770
    afx_msg void OnAddPlayer(); // editor: 42d970
    afx_msg void OnDeletePlayer(); // editor: 42dcc0
    afx_msg void OnDiplomacy(); // editor: 42de10

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl spin_color;   // +0x5C (IDC 0x40B)
    CSpinButtonCtrl spin_money;   // +0x98 (IDC 0x408)
    CComboBox combo_players;      // +0xD4 (IDC 0x40D)
    CButton radio_computer;       // +0x110 (IDC 0x404)
    CButton radio_human;          // +0x14C (IDC 0x405)
    int32_t color_idx;            // +0x188 (IDC 0x40A)
    int32_t money;                // +0x18C (IDC 0x407)
    CString player_name;          // +0x190 (IDC 0x40D)
    int32_t flag_bit1;            // +0x194 (IDC 0x4F1)
    int32_t is_human;             // +0x198
    CArray<CPlayer*, CPlayer*>* players_ptr; // +0x19C
    int32_t active_player_idx;    // +0x1A0
};

// Shop shelf materials/types selection dialog (IDD 290, vtable 46b3d0)
class CShopMaterialsDlg : public CDialog {
public:
    explicit CShopMaterialsDlg(CWnd* parent = nullptr); // editor: 4324a0
    virtual ~CShopMaterialsDlg() = default;

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 432560
    virtual BOOL OnInitDialog() override; // editor: 432780
    virtual void OnOK() override; // editor: 432930

    DECLARE_MESSAGE_MAP()

public:
    int32_t flags[30]; // +0x5C..+0xD0
    uint32_t mask;     // +0xD4
};

// Shop settings dialog (IDD 287, vtable 46b2e0)
class CShopSettingsDlg : public CDialog {
public:
    explicit CShopSettingsDlg(CWnd* parent = nullptr); // editor: 431f50
    virtual ~CShopSettingsDlg() = default;

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 431ff0
    virtual BOOL OnInitDialog() override; // editor: 432320
    virtual void OnOK() override; // editor: 4323e0

    afx_msg void OnShelf0Materials(); // editor: 432120
    afx_msg void OnShelf1Materials(); // editor: 4321a0
    afx_msg void OnShelf2Materials(); // editor: 432220
    afx_msg void OnShelf3Materials(); // editor: 4322a0

    DECLARE_MESSAGE_MAP()

public:
    DWORD values[16]; // +0x5C..+0x98
};

// Magic item effect editor dialog (IDD 280, vtable 469b00)
class CSelectMagicDlg : public CDialog {
public:
    explicit CSelectMagicDlg(CWnd* parent = nullptr); // editor: 417080
    virtual ~CSelectMagicDlg(); // editor: 413f10

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 417140
    virtual BOOL OnInitDialog() override; // editor: 4171f0
    virtual void OnOK() override; // editor: 4172c0

    afx_msg void OnSelChangeActive(); // editor: 417350
    afx_msg void OnAddSubEffect(); // editor: 417390
    afx_msg void OnRemoveSubEffect(); // editor: 417570
    afx_msg void OnSetFocusAllList(); // editor: 4175e0
    afx_msg void OnKillFocusValue(); // editor: 417600

    DECLARE_MESSAGE_MAP()

public:
    CListBox list_active;   // +0x5C (IDC 0x49E)
    CListBox list_all;      // +0x98 (IDC 0x49B)
    int32_t combo_type1;          // +0xD4 (IDC 0x499)
    int32_t combo_type2;          // +0xD8 (IDC 0x49A)
    uint32_t edit_damage_spread;  // +0xDC (IDC 0x4A0)
    uint32_t edit_damage_min;     // +0xE0 (IDC 0x49F)
    uint32_t edit_spell_strength; // +0xE4 (IDC 0x4A1)
    int32_t edit_sub_val;   // +0xE8 (IDC 0x4A2)
    EffectData* effect_ptr; // +0xEC
};

// Sack / unit inventory properties dialog (IDD 279, vtable 4694a0)
class CSackPropsDlg : public CDialog {
public:
    explicit CSackPropsDlg(CWnd* parent = nullptr); // editor: 412ed0
    virtual ~CSackPropsDlg(); // editor: 412fa0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 413010
    virtual BOOL OnInitDialog() override; // editor: 413090
    virtual void OnOK() override; // editor: 414080

    afx_msg void OnAddItem(); // editor: 413940
    afx_msg void OnRemoveItem(); // editor: 413a30
    afx_msg void OnCheckItemFlag(); // editor: 413ac0
    afx_msg void OnSelChangeItem(); // editor: 413b20
    afx_msg void OnAddMagic(); // editor: 413b60
    afx_msg void OnRemoveMagic(); // editor: 413f70
    afx_msg void OnDblClkTree(NMHDR* pNMHDR, LRESULT* pResult); // editor: 4140b0

    DECLARE_MESSAGE_MAP()

public:
    CTreeCtrl tree_items;                        // +0x5C (IDC 0x48A)
    CSpinButtonCtrl spin_money;                  // +0x98 (IDC 0x4BE)
    CListBox list_items;                         // +0xD4 (IDC 0x489)
    int32_t item_flag;                           // +0x110 (IDC 0x48D)
    int32_t money;                               // +0x114 (IDC 0x4CC)
    SackData* sack_ptr;                          // +0x118
    CArray<EffectData*, EffectData*>* effects_ptr; // +0x11C
};
