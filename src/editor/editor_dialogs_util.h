#pragma once

#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>

#include "editor/editor_mapdata.h"

// Global map settings dialog (IDD 274, vtable 469270)
class CMapInfoDlg : public CDialog {
public:
    explicit CMapInfoDlg(CWnd* pParent = nullptr); // editor: 40f180
    virtual ~CMapInfoDlg(); // editor: 40f230

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 40f290
    DECLARE_MESSAGE_MAP()

public:
    CString author;       // +0x5C (IDC 0x458, max 510)
    CString map_name;     // +0x60 (IDC 0x457, max 60)
    int32_t level;        // +0x64 (IDC 0x45A)
    int32_t rec_players;  // +0x68 (IDC 0x459)
};

// Map lighting & time-of-day dialog (IDD 137, vtable 4695c8)
class CMapPropsDlg : public CDialog {
public:
    explicit CMapPropsDlg(CWnd* pParent = nullptr); // editor: 4143b0
    virtual ~CMapPropsDlg(); // editor: 414480

    void LoadFromMap(MapData* map); // editor: 414500

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 414510
    virtual BOOL OnInitDialog() override; // editor: 414580
    virtual void OnOK() override; // editor: 4146a0

    afx_msg void OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized); // editor: 414730
    afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar); // editor: 414750

    DECLARE_MESSAGE_MAP()

public:
    MapData* map_ptr;            // +0x5C
    CSliderCtrl m_sldTime;       // +0x60 (IDC 0x43A)
    CSliderCtrl m_sldContrast;   // +0x9C (IDC 0x3F1)
    CSliderCtrl m_sldBrightness; // +0xD8 (IDC 0x3F0)
    CSliderCtrl m_sldSunAngle;   // +0x114 (IDC 0x3F2)
    int32_t init_sun_pos;
    int32_t init_bright_pos;
    int32_t init_contrast_pos;
    int32_t init_time_pos;
};

// Locate Unit / Structure by ID dialog (IDD 285, vtable 4696c8)
class CFindIdDlg : public CDialog {
public:
    explicit CFindIdDlg(CWnd* pParent = nullptr); // editor: 4147c0
    virtual ~CFindIdDlg(); // editor: 414850

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 4148a0
    virtual BOOL OnInitDialog() override; // editor: 4148e0

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl m_spinId; // +0x5C (IDC 0x4BE)
    uint32_t target_id;       // +0x98 (IDC 0x45B)
};

// Music changepoint / global music dialog (IDD 295, vtable 46aab8)
class CMusicDlg : public CDialog {
public:
    explicit CMusicDlg(CWnd* pParent = nullptr); // editor: 42c9f0
    virtual ~CMusicDlg(); // editor: 41f950

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 42ca80
    virtual BOOL OnInitDialog() override; // editor: 42cac0
    virtual void OnOK() override; // editor: 42cbe0

    afx_msg void OnSelChangeMelodies(); // editor: 42cba0

    DECLARE_MESSAGE_MAP()

public:
    CListBox m_lstMelodies; // +0x5C (IDC 0x525)
    int32_t radius;         // +0x98 (IDC 0x527)
    int32_t music_data[7];  // +0x9C..+0xB4
};

// Create NEW Map dialog (IDD 130, vtable 46aba8)
class CNewMapDlg : public CDialog {
public:
    explicit CNewMapDlg(CWnd* pParent = nullptr); // editor: 42cc30
    virtual ~CNewMapDlg(); // editor: 419c80

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 42cd00
    virtual BOOL OnInitDialog() override; // editor: 42cd80
    virtual void OnOK() override; // editor: 42cf80

    DECLARE_MESSAGE_MAP()

public:
    int8_t default_height;      // +0x5C
    uint16_t default_tile;      // +0x60
    CSliderCtrl m_sldSize;      // +0x64 (IDC 0x521)
    CComboBox m_cmbTerrain;     // +0xA0 (IDC 0x3FE)
    CSliderCtrl m_sldHeight;    // +0xDC (IDC 0x3F8)
    BOOL random_tiles;          // +0x118 (IDC 0x430)
    BOOL random_heights;        // +0x11C (IDC 0x431)
    int32_t map_width;          // +0x120
    int32_t map_height;         // +0x124
};

// Group repopulation dialog (IDD 286, vtable 46af68)
class CGroupRepopDlg : public CDialog {
public:
    explicit CGroupRepopDlg(CWnd* pParent = nullptr); // editor: 42efe0
    virtual ~CGroupRepopDlg(); // editor: 42f0a0

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 42f100
    virtual BOOL OnInitDialog() override; // editor: 42f1a0
    virtual void OnOK() override; // editor: 42f290

    DECLARE_MESSAGE_MAP()

public:
    CSpinButtonCtrl m_spinTime;               // +0x5C (IDC 0x4E0)
    CComboBox m_cmbCheck;                     // +0x98 (IDC 0x4E2)
    BOOL flag_repop;                          // +0xD4 (IDC 0x4E3)
    BOOL flag_check;                          // +0xD8 (IDC 0x4E1)
    uint32_t repop_time;                      // +0xDC (IDC 0x4DF)
    BOOL flag_quest_intercept;                // +0xE0 (IDC 0x4E9)
    BOOL flag_quest_kill;                     // +0xE4 (IDC 0x4E8)
    CList<LogicItem*, LogicItem*>* instances_ptr;// +0xE8
    int32_t selected_check_idx;               // +0xEC
};

// Tavern quests settings dialog (IDD 288, vtable 46b880)
class CTavernQuestsDlg : public CDialog {
public:
    explicit CTavernQuestsDlg(CWnd* pParent = nullptr); // editor: 433d10
    virtual ~CTavernQuestsDlg(); // editor: 433740

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 433db0
    virtual BOOL OnInitDialog() override; // editor: 433e40
    virtual void OnOK() override; // editor: 433fd0

    DECLARE_MESSAGE_MAP()

public:
    CListBox m_lstItems; // +0x5C (IDC 0x4F8)
    BOOL flag_bit1;      // +0x98 (IDC 0x4F9)
    BOOL flag_bit4;      // +0x9C (IDC 0x4F2)
    BOOL flag_bit5;      // +0xA0 (IDC 0x4F3)
    BOOL flag_bit6;      // +0xA4 (IDC 0x4F4)
    BOOL flag_bit2;      // +0xA8 (IDC 0x4FA)
};

// Usable pointer / sign info dialog (IDD 289, vtable 46be80)
class CPointerInfoDlg : public CDialog {
public:
    explicit CPointerInfoDlg(CWnd* pParent = nullptr); // editor: 4371d0
    virtual ~CPointerInfoDlg(); // editor: 433790

protected:
    virtual void DoDataExchange(CDataExchange* pDX) override; // editor: 437260
    virtual BOOL OnInitDialog() override; // editor: 4372a0
    virtual void OnOK() override; // editor: 437370

    DECLARE_MESSAGE_MAP()

public:
    CListBox m_lstChecks;                     // +0x5C (IDC 0x4F5)
    BOOL usable_flag;                         // +0x98 (IDC 0x4F6)
    CList<LogicItem*, LogicItem*>* instances_ptr;// +0x9C
};
