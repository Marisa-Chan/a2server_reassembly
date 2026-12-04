#pragma once

#include <afxwin.h>
#include <afxext.h>
#include <cstdint>

#include "editor/editor_bars.h"

// Main MDI frame window (CRuntimeClass 469c50, vtable 469d70)
class CMainFrame : public CMDIFrameWnd {
    DECLARE_DYNAMIC(CMainFrame)
public:
    CMainFrame(); // editor: 417670
    virtual ~CMainFrame(); // editor: 4177c0

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct); // editor: 417890
    afx_msg void OnHelpMainWindow(); // editor: 417b80
    afx_msg void OnHelpTopics(); // editor: 417bd0
    afx_msg void OnUpdateDate(CCmdUI* pCmdUI); // editor: 417c20
    afx_msg void OnUpdateTime(CCmdUI* pCmdUI); // editor: 417d50
    afx_msg void OnHelpShortcuts(); // editor: 417e80
    afx_msg void OnClose(); // editor: 417ed0
    afx_msg void OnToggleTimeOfDay(); // editor: 417ee0
    afx_msg void OnDummyCmd(); // editor: 40ae00

    DECLARE_MESSAGE_MAP()

public:
    int32_t pane_date;        // +0x0C0
    int32_t pane_time;        // +0x0C4
    CToolBar m_wndToolsBar;   // +0x0C8 (res 132)
    CToolBar m_wndTerrainBar; // +0x164 (res 147)
    CObjectBar m_wndObjectBar;// +0x200 (res 185)
    CStructBar m_wndStructBar;// +0x288 (res 226)
    CUnitBar m_wndUnitBar;    // +0x36C (res 227)
    CStatusBar m_wndStatusBar;// +0x438
    CToolBar m_wndToolBar;    // +0x4B4 (res 128)
};

// MDI child frame window (CRuntimeClass 4689e0, vtable 468d60)
class CChildFrame : public CMDIChildWnd {
    DECLARE_DYNCREATE(CChildFrame)
public:
    CChildFrame() = default; // editor: 404470
    virtual ~CChildFrame(); // editor: 404510

    virtual BOOL PreCreateWindow(CREATESTRUCT& cs) override; // editor: 404520
    virtual BOOL Create(LPCTSTR lpszClassName, LPCTSTR lpszWindowName, DWORD dwStyle,
                        const RECT& rect, CMDIFrameWnd* pParentWnd,
                        CCreateContext* pContext) override; // editor: 404530

protected:
    void SelectMainTool(uint32_t tool_id, CDialogBar* show_bar, bool show_terrain_bar);
    void SelectTerrainBrush(uint32_t brush_id);

    afx_msg void OnSizing(UINT fwSide, LPRECT pRect); // editor: 404630
    afx_msg void OnSize(UINT nType, int cx, int cy); // editor: 404cd0
    afx_msg void OnMDIActivate(BOOL bActivate, CWnd* pActivateWnd, CWnd* pDeactivateWnd); // editor: 404f10

    afx_msg void OnToolTerrain(); // editor: 404700 (8009 / 800a)
    afx_msg void OnToolHeightUp(); // editor: 4047d0 (8007 / 800b)
    afx_msg void OnToolHeightDown(); // editor: 4048a0 (8008 / 800c)
    afx_msg void OnToolTileVar(); // editor: 404d60 (8025 / 8024)
    afx_msg void OnToolObject(); // editor: 404e30 (8028 / 8027)
    afx_msg void OnToolStruct(); // editor: 404f60 (8043 / 8044)
    afx_msg void OnToolBridge(); // editor: 405040 (8049 / 806a)
    afx_msg void OnToolUnit(); // editor: 405110 (804a / 804e)
    afx_msg void OnToolSack(); // editor: 405250 (8053 / 8069)
    afx_msg void OnToolEffect(); // editor: 405320 (8052 / 8068)
    afx_msg void OnToolMusic(); // editor: 4053f0 (8067 / 8065)

    afx_msg void OnTerrainGrass(); // editor: 404970 (8013)
    afx_msg void OnTerrainWater(); // editor: 4049d0 (8014)
    afx_msg void OnTerrainSand(); // editor: 404a30 (8015)
    afx_msg void OnTerrainRock(); // editor: 404a90 (8019)
    afx_msg void OnTerrainDirt(); // editor: 404af0 (8018)
    afx_msg void OnTerrainSwamp(); // editor: 404b50 (801a)
    afx_msg void OnTerrainRoad(); // editor: 404bb0 (8017)
    afx_msg void OnTerrainSnow(); // editor: 404c10 (801e)
    afx_msg void OnTerrainHighRock(); // editor: 404c70 (8020)
    afx_msg void OnTerrainExtra(); // editor: 4051f0 (8054)

    DECLARE_MESSAGE_MAP()
};
