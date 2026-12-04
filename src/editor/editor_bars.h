#pragma once

#include <afxwin.h>
#include <afxext.h>
#include <afxcmn.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Global struct-bar settings flag (4a4a2c)
extern int32_t g_StructBarHasSettings;

// Object placement dockable dialog bar (IDD 185, vtable 46ace0)
class CObjectBar : public CDialogBar {
public:
    CObjectBar(); // 42d060
    virtual ~CObjectBar() = default;

    virtual BOOL OnInitDialog(); // 42d0a0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 42d080

    afx_msg LRESULT OnInitDialogMsg(WPARAM wParam, LPARAM lParam); // 42d440
    afx_msg void OnSelChangeObject(); // 42d180
    afx_msg void OnPaint(); // 42d2b0

    DECLARE_MESSAGE_MAP()
};

// Structure placement dockable dialog bar (IDD 226, vtable 46b688)
class CStructBar : public CDialogBar {
public:
    CStructBar(); // 432ec0
    virtual ~CStructBar(); // 417770

    virtual BOOL OnInitDialog(); // 432f80

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 432f50

    afx_msg LRESULT OnInitDialogMsg(WPARAM wParam, LPARAM lParam); // 42d440
    afx_msg void OnSelChangePlayer(); // 433050
    afx_msg void OnSelChangeStruct(); // 433090
    afx_msg void OnPaint(); // 433270
    afx_msg void OnKillFocusHp(); // 433590
    afx_msg void OnChangeHp(); // 4335a0
    afx_msg void OnStructProps(); // 4335c0

    DECLARE_MESSAGE_MAP()

public:
    CButton btn_props;                        // +0x88 (IDC 0x52C)
    CArray<CPlayer*, CPlayer*>* players_ptr;  // +0xC4
    CList<LogicItem*, LogicItem*>* checks_ptr;// +0xC8
    CWnd* list_structs;                       // +0xD0 (IDC 0x4D9)
    CWnd* pic_preview;                        // +0xD4 (IDC 0x4DA)
    CWnd* spin_hp;                            // +0xD8 (IDC 0x412)
    CWnd* combo_players;                      // +0xDC (IDC 0x410)
    int32_t selected_flags_102;               // +0xE0 (structure HP)
};

// Unit placement dockable dialog bar (IDD 227, vtable 46bc40)
class CUnitBar : public CDialogBar {
public:
    CUnitBar(); // 4355a0
    virtual ~CUnitBar() = default;

    virtual BOOL OnInitDialog(); // 435700

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // 435620

    afx_msg LRESULT OnInitDialogMsg(WPARAM wParam, LPARAM lParam); // 42d440
    afx_msg void OnSelChangePlayer(); // 435b30
    afx_msg void OnSelChangeUnit(); // 435b80
    afx_msg void OnRadioHuman(); // 435ea0
    afx_msg void OnRadioMonster(); // 436080
    afx_msg void OnPaint(); // 436250
    afx_msg void OnChangeGroupId(); // 436770
    afx_msg void OnCheckFlags(); // 4367a0
    afx_msg void OnGroupRepop(); // 4367f0
    afx_msg void OnKillFocusHp(); // 436a20
    afx_msg void OnKillFocusMaxHp(); // 436a50

    DECLARE_MESSAGE_MAP()

public:
    CArray<CPlayer*, CPlayer*>* players_ptr;  // +0x88
    int32_t edit_hp;                          // +0x8C (IDC 0x4D6)
    int32_t edit_max_hp;                      // +0x90 (IDC 0x4D7)
    int32_t edit_unit_id;                     // +0x94 (IDC 0x453)
    int32_t radio_unit_kind;                  // +0x98 (IDC 0x4CD: 0=Human, 1=Monster)
    DWORD edit_4b3;                           // +0x9C (IDC 0x4B3)
    int32_t flag_bit2;                        // +0xA0 (IDC 0x4E6)
    int32_t flag_bit1;                        // +0xA4 (IDC 0x4E5)
    int32_t flag_bit0;                        // +0xA8 (IDC 0x4E4)
    int32_t flag_bit3;                        // +0xAC (IDC 0x4E7)
    int32_t group_id;                         // +0xB0 (IDC 0x451)
    CArray<GroupData*, GroupData*>* groups_ptr; // +0xB4
    CList<LogicItem*, LogicItem*>* checks_ptr;// +0xB8
    CWnd* pic_preview;                        // +0xBC (IDC 0x4D0)
    CWnd* list_units;                         // +0xC0 (IDC 0x4CF)
    CWnd* spin_group;                         // +0xC4 (IDC 0x4B2)
    CWnd* combo_players;                      // +0xC8 (IDC 0x410)
};
