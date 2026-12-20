#include "editor/editor_frames.h"

#include <cstdlib>
#include <shellapi.h>

#include "editor/editor_assets.h"
#include "editor/editor_minimap.h"
#include "editor/editor_state.h"
#include "editor/editor_view.h"

// =========================================================================
// CMainFrame
// =========================================================================

IMPLEMENT_DYNAMIC(CMainFrame, CMDIFrameWnd)

static UINT s_StatusBarIndicators[] = {
    ID_SEPARATOR,
    ID_INDICATOR_CAPS,
    ID_INDICATOR_NUM,
    ID_INDICATOR_SCRL,
    0x66,
    0x67,
};

BEGIN_MESSAGE_MAP(CMainFrame, CMDIFrameWnd)
    ON_UPDATE_COMMAND_UI(0x66, &CMainFrame::OnUpdateDate)
    ON_UPDATE_COMMAND_UI(0x67, &CMainFrame::OnUpdateTime)
    ON_WM_CREATE()
    ON_COMMAND(ID_HELP_FINDER, &CMainFrame::OnHelpTopics)
    ON_COMMAND(ID_CONTEXT_HELP, &CMainFrame::OnHelpMainWindow)
    ON_COMMAND(ID_HELP, &CMainFrame::OnHelpTopics)
    ON_COMMAND(ID_DEFAULT_HELP, &CMainFrame::OnHelpTopics)
    ON_COMMAND(0x802A, &CMainFrame::OnHelpShortcuts)
    ON_COMMAND(0x052C, &CMainFrame::OnDummyCmd)
    ON_COMMAND(0x04D8, &CMainFrame::OnDummyCmd)
    ON_WM_CLOSE()
    ON_COMMAND(0x8061, &CMainFrame::OnToggleTimeOfDay)
END_MESSAGE_MAP()

// editor: 417670
CMainFrame::CMainFrame() {
    this->pane_date = 4;
    this->pane_time = 5;
}

// editor: 4177c0
CMainFrame::~CMainFrame() {
}

// editor: 417890
int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CMDIFrameWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    if (!this->m_wndToolBar.Create(this) || !this->m_wndToolBar.LoadToolBar(128)) {
        return -1;
    }
    if (!this->m_wndToolsBar.Create(this) || !this->m_wndToolsBar.LoadToolBar(132)) {
        return -1;
    }
    if (!this->m_wndTerrainBar.Create(this) || !this->m_wndTerrainBar.LoadToolBar(147)) {
        return -1;
    }
    if (!this->m_wndStatusBar.Create(this) ||
        !this->m_wndStatusBar.SetIndicators(s_StatusBarIndicators, 4)) {
        return -1;
    }

    this->m_wndToolBar.SetBarStyle(this->m_wndToolBar.GetBarStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    this->m_wndToolsBar.SetBarStyle(this->m_wndToolsBar.GetBarStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    this->m_wndTerrainBar.SetBarStyle(this->m_wndTerrainBar.GetBarStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);

    this->m_wndToolBar.EnableDocking(CBRS_ALIGN_ANY);
    this->m_wndToolsBar.EnableDocking(CBRS_ALIGN_ANY);
    this->m_wndTerrainBar.EnableDocking(CBRS_ALIGN_ANY);
    this->EnableDocking(CBRS_ALIGN_ANY);

    this->DockControlBar(&this->m_wndToolBar, AFX_IDW_DOCKBAR_TOP);
    this->DockControlBar(&this->m_wndToolsBar, AFX_IDW_DOCKBAR_LEFT);
    this->DockControlBar(&this->m_wndTerrainBar, AFX_IDW_DOCKBAR_RIGHT);

    this->pane_date = 4;
    this->pane_time = 5;
    ::SetTimer(this->m_wndStatusBar.m_hWnd, 0x1000, 1000, nullptr);
    if (!this->m_wndStatusBar.SetIndicators(s_StatusBarIndicators, 6)) {
        return -1;
    }

    if (!this->m_wndObjectBar.Create(this, 185, CBRS_RIGHT | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_HIDE_INPLACE, 185)) {
        return -1;
    }
    this->m_wndObjectBar.EnableDocking(CBRS_ALIGN_LEFT | CBRS_ALIGN_RIGHT);
    this->DockControlBar(&this->m_wndObjectBar);
    this->ShowControlBar(&this->m_wndObjectBar, FALSE, FALSE);

    if (!this->m_wndStructBar.Create(this, 226, CBRS_RIGHT | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_HIDE_INPLACE, 226)) {
        return -1;
    }
    this->m_wndStructBar.EnableDocking(CBRS_ALIGN_LEFT | CBRS_ALIGN_RIGHT);
    this->DockControlBar(&this->m_wndStructBar);
    this->ShowControlBar(&this->m_wndStructBar, FALSE, FALSE);

    if (!this->m_wndUnitBar.Create(this, 227, CBRS_RIGHT | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_HIDE_INPLACE, 227)) {
        return -1;
    }
    this->m_wndUnitBar.EnableDocking(CBRS_ALIGN_LEFT | CBRS_ALIGN_RIGHT);
    this->DockControlBar(&this->m_wndUnitBar);
    this->ShowControlBar(&this->m_wndUnitBar, FALSE, FALSE);

    return 0;
}

// editor: 417b80
void CMainFrame::OnHelpMainWindow() {
    char path[256];
    ::_fullpath(path, ".\\Help\\main_window.htm", sizeof(path));
    ::ShellExecuteA(nullptr, "open", path, "", ".\\", SW_SHOW);
}

// editor: 417bd0
void CMainFrame::OnHelpTopics() {
    char path[256];
    ::_fullpath(path, ".\\Help\\topics.htm", sizeof(path));
    ::ShellExecuteA(nullptr, "open", path, "", ".\\", SW_SHOW);
}

// editor: 417c20
void CMainFrame::OnUpdateDate(CCmdUI* pCmdUI) {
    CTime now = CTime::GetCurrentTime();
    CString str_date = now.Format("%A, %d, %B %y ");

    HFONT font = reinterpret_cast<HFONT>(::SendMessageA(this->m_wndStatusBar.m_hWnd, WM_GETFONT, 0, 0));
    CClientDC dc(nullptr);
    HGDIOBJ old_font = nullptr;
    if (font != nullptr) {
        old_font = ::SelectObject(dc.m_hDC, font);
    }
    SIZE sz = {};
    ::GetTextExtentPoint32A(dc.m_hDC, str_date, str_date.GetLength(), &sz);
    if (old_font != nullptr) {
        ::SelectObject(dc.m_hDC, old_font);
    }

    UINT id = 0;
    UINT style = 0;
    int width = 0;
    this->m_wndStatusBar.GetPaneInfo(this->pane_date, id, style, width);
    this->m_wndStatusBar.SetPaneInfo(this->pane_date, id, style, sz.cx);
    pCmdUI->SetText(str_date);
    pCmdUI->Enable(TRUE);
}

// editor: 417d50
void CMainFrame::OnUpdateTime(CCmdUI* pCmdUI) {
    CTime now = CTime::GetCurrentTime();
    CString str_time = now.Format("%X");

    HFONT font = reinterpret_cast<HFONT>(::SendMessageA(this->m_wndStatusBar.m_hWnd, WM_GETFONT, 0, 0));
    CClientDC dc(nullptr);
    HGDIOBJ old_font = nullptr;
    if (font != nullptr) {
        old_font = ::SelectObject(dc.m_hDC, font);
    }
    SIZE sz = {};
    ::GetTextExtentPoint32A(dc.m_hDC, str_time, str_time.GetLength(), &sz);
    if (old_font != nullptr) {
        ::SelectObject(dc.m_hDC, old_font);
    }

    UINT id = 0;
    UINT style = 0;
    int width = 0;
    this->m_wndStatusBar.GetPaneInfo(this->pane_time, id, style, width);
    this->m_wndStatusBar.SetPaneInfo(this->pane_time, id, style, sz.cx);
    pCmdUI->SetText(str_time);
    pCmdUI->Enable(TRUE);
}

// editor: 417e80
void CMainFrame::OnHelpShortcuts() {
    char path[256];
    ::_fullpath(path, ".\\Help\\shortcuts.htm", sizeof(path));
    ::ShellExecuteA(nullptr, "open", path, "", ".\\", SW_SHOW);
}

// editor: 417ed0
void CMainFrame::OnClose() {
    CMDIFrameWnd::OnClose();
}

// editor: 417ee0
void CMainFrame::OnToggleTimeOfDay() {
    CMenu* menu = this->GetMenu();
    if (menu != nullptr) {
        ::CheckMenuItem(menu->m_hMenu, 0x8061, g_ShowTimeOfDay == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_ShowTimeOfDay = (g_ShowTimeOfDay == 0) ? 1 : 0;

    CMapEditorDoc* doc = nullptr;
    CMDIChildWnd* child = this->MDIGetActive();
    if (child != nullptr) {
        CView* view = child->GetActiveView();
        if (view != nullptr && view->IsKindOf(RUNTIME_CLASS(CMapEditorView))) {
            doc = static_cast<CMapEditorView*>(view)->GetDocument();
        }
    }

    int32_t minutes = (g_ShowTimeOfDay != 0 && doc != nullptr && doc->map_data != nullptr)
        ? doc->map_data->time_in_minutes
        : 720;
    UpdateTimeOfDay(minutes);
    ReloadAllPalettes();
    if (doc != nullptr && doc->map_data != nullptr) {
        doc->map_data->RecalcLighting(0, 0, 0, 0);
        doc->map_data->CopyLightToDyn();
        g_MiniMapWnd.RebuildMiniMap();
        doc->UpdateAllViews(nullptr, 0, nullptr);
    }
}

// editor: 40ae00
void CMainFrame::OnDummyCmd() {
}

// =========================================================================
// CChildFrame
// =========================================================================

IMPLEMENT_DYNCREATE(CChildFrame, CMDIChildWnd)

BEGIN_MESSAGE_MAP(CChildFrame, CMDIChildWnd)
    ON_WM_SIZING()
    ON_COMMAND(0x8009, &CChildFrame::OnToolTerrain)
    ON_COMMAND(0x8007, &CChildFrame::OnToolHeightUp)
    ON_COMMAND(0x8008, &CChildFrame::OnToolHeightDown)
    ON_COMMAND(0x8013, &CChildFrame::OnTerrainGrass)
    ON_COMMAND(0x8014, &CChildFrame::OnTerrainWater)
    ON_COMMAND(0x8015, &CChildFrame::OnTerrainSand)
    ON_COMMAND(0x8019, &CChildFrame::OnTerrainRock)
    ON_COMMAND(0x8018, &CChildFrame::OnTerrainDirt)
    ON_COMMAND(0x801A, &CChildFrame::OnTerrainSwamp)
    ON_COMMAND(0x8017, &CChildFrame::OnTerrainRoad)
    ON_COMMAND(0x801E, &CChildFrame::OnTerrainSnow)
    ON_COMMAND(0x8020, &CChildFrame::OnTerrainHighRock)
    ON_WM_SIZE()
    ON_COMMAND(0x8025, &CChildFrame::OnToolTileVar)
    ON_COMMAND(0x8028, &CChildFrame::OnToolObject)
    ON_WM_MDIACTIVATE()
    ON_COMMAND(0x8043, &CChildFrame::OnToolStruct)
    ON_COMMAND(0x8049, &CChildFrame::OnToolBridge)
    ON_COMMAND(0x804A, &CChildFrame::OnToolUnit)
    ON_COMMAND(0x8054, &CChildFrame::OnTerrainExtra)
    ON_COMMAND(0x8053, &CChildFrame::OnToolSack)
    ON_COMMAND(0x8052, &CChildFrame::OnToolEffect)
    ON_COMMAND(0x8067, &CChildFrame::OnToolMusic)
    ON_COMMAND(0x800A, &CChildFrame::OnToolTerrain)
    ON_COMMAND(0x800B, &CChildFrame::OnToolHeightUp)
    ON_COMMAND(0x800C, &CChildFrame::OnToolHeightDown)
    ON_COMMAND(0x8024, &CChildFrame::OnToolTileVar)
    ON_COMMAND(0x8027, &CChildFrame::OnToolObject)
    ON_COMMAND(0x8044, &CChildFrame::OnToolStruct)
    ON_COMMAND(0x804E, &CChildFrame::OnToolUnit)
    ON_COMMAND(0x8068, &CChildFrame::OnToolEffect)
    ON_COMMAND(0x8069, &CChildFrame::OnToolSack)
    ON_COMMAND(0x806A, &CChildFrame::OnToolBridge)
    ON_COMMAND(0x8065, &CChildFrame::OnToolMusic)
END_MESSAGE_MAP()

// editor: 404510
CChildFrame::~CChildFrame() {
}

// editor: 404520
BOOL CChildFrame::PreCreateWindow(CREATESTRUCT& cs) {
    return CMDIChildWnd::PreCreateWindow(cs);
}

// editor: 404530
BOOL CChildFrame::Create(LPCTSTR /*lpszClassName*/, LPCTSTR lpszWindowName, DWORD dwStyle,
                         const RECT& /*rect*/, CMDIFrameWnd* pParentWnd,
                         CCreateContext* pContext) {
    RECT init_rc = { 0, 0, 0x180, 0x180 };
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    LPCTSTR cls = AfxRegisterWndClass(CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, nullptr, nullptr, nullptr);

    if (main_frame != nullptr) {
        ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, g_ActiveTool, 1);
        if (g_RandomTiles != 0) {
            ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, 0x8022, 1);
        }
        if (g_ActiveTool == 0x8009) {
            ::SendMessageA(main_frame->m_wndTerrainBar.m_hWnd, TB_PRESSBUTTON, g_ActiveTerrainTile, 1);
        } else {
            main_frame->ShowControlBar(&main_frame->m_wndTerrainBar, FALSE, FALSE);
        }
    }

    return CMDIChildWnd::Create(cls, lpszWindowName, dwStyle, init_rc, pParentWnd, pContext);
}

// editor: 404630
void CChildFrame::OnSizing(UINT fwSide, LPRECT pRect) {
    CMapEditorView* view = static_cast<CMapEditorView*>(this->GetActiveView());
    if (view != nullptr && view->GetDocument() != nullptr && view->GetDocument()->map_data != nullptr) {
        MapData* map = view->GetDocument()->map_data;
        RECT wnd_rc = {};
        ::GetWindowRect(this->m_hWnd, &wnd_rc);

        int32_t max_w = ((g_ViewClientRect.left - g_ViewClientRect.right) - wnd_rc.left) + wnd_rc.right +
                        (map->width - 16) * 32;
        int32_t cur_w = pRect->right - pRect->left;
        if (cur_w > max_w) {
            cur_w = max_w;
        }

        int32_t max_h = (map->height - 16) * 32 +
                        ((g_ViewClientRect.top - g_ViewClientRect.bottom) - wnd_rc.top) + wnd_rc.bottom;
        int32_t cur_h = pRect->bottom - pRect->top;
        if (cur_h > max_h) {
            cur_h = max_h;
        }

        pRect->right = pRect->left + cur_w;
        pRect->bottom = pRect->top + cur_h;
    }

    CMDIChildWnd::OnSizing(fwSide, pRect);
    ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

// editor: 404cd0
void CChildFrame::OnSize(UINT nType, int cx, int cy) {
    CMapEditorView* view = static_cast<CMapEditorView*>(this->GetActiveView());
    if (view != nullptr && nType == SIZE_MAXIMIZED &&
        view->GetDocument() != nullptr && view->GetDocument()->map_data != nullptr) {
        RECT wnd_rc = {};
        ::GetWindowRect(this->m_hWnd, &wnd_rc);
        MapData* map = view->GetDocument()->map_data;
        if ((map->width - 16) * 32 < cx) {
            nType = SIZE_RESTORED;
        }
        if ((map->height - 16) * 32 < cy) {
            nType = SIZE_RESTORED;
        }
    }
    CMDIChildWnd::OnSize(nType, cx, cy);
    ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

// editor: 404f10
void CChildFrame::OnMDIActivate(BOOL bActivate, CWnd* pActivateWnd, CWnd* pDeactivateWnd) {
    CMDIChildWnd::OnMDIActivate(bActivate, pActivateWnd, pDeactivateWnd);
    if (bActivate != FALSE) {
        CMapEditorView* view = static_cast<CMapEditorView*>(this->GetActiveView());
        if (view != nullptr && view->GetDocument() != nullptr) {
            g_MiniMapWnd.ResizeForMap(view->GetDocument()->map_data);
            ::RedrawWindow(view->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        }
    }
}

void CChildFrame::SelectMainTool(uint32_t tool_id, CDialogBar* show_bar, bool show_terrain_bar) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame == nullptr) {
        return;
    }
    uint32_t prev = g_ActiveTool;
    main_frame->ShowControlBar(&main_frame->m_wndObjectBar, show_bar == &main_frame->m_wndObjectBar, FALSE);
    main_frame->ShowControlBar(&main_frame->m_wndStructBar, show_bar == &main_frame->m_wndStructBar, FALSE);
    main_frame->ShowControlBar(&main_frame->m_wndUnitBar, show_bar == &main_frame->m_wndUnitBar, FALSE);
    ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, prev, 0);
    ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, tool_id, 1);
    main_frame->ShowControlBar(&main_frame->m_wndTerrainBar, show_terrain_bar ? TRUE : FALSE, FALSE);
    if (show_terrain_bar) {
        ::SendMessageA(main_frame->m_wndTerrainBar.m_hWnd, TB_PRESSBUTTON, g_ActiveTerrainTile, 1);
    }
    g_ActiveTool = tool_id;
}

void CChildFrame::SelectTerrainBrush(uint32_t brush_id) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame == nullptr) {
        return;
    }
    uint32_t prev = g_ActiveTerrainTile;
    ::SendMessageA(main_frame->m_wndTerrainBar.m_hWnd, TB_PRESSBUTTON, prev, 0);
    ::SendMessageA(main_frame->m_wndTerrainBar.m_hWnd, TB_PRESSBUTTON, brush_id, 1);
    g_ActiveTerrainTile = brush_id;
}

// editor: 404700
void CChildFrame::OnToolTerrain() {
    this->SelectMainTool(0x8009, nullptr, true);
}

// editor: 4047d0
void CChildFrame::OnToolHeightUp() {
    this->SelectMainTool(0x8007, nullptr, false);
}

// editor: 4048a0
void CChildFrame::OnToolHeightDown() {
    this->SelectMainTool(0x8008, nullptr, false);
}

// editor: 404d60
void CChildFrame::OnToolTileVar() {
    this->SelectMainTool(0x8025, nullptr, false);
}

// editor: 404e30
void CChildFrame::OnToolObject() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    this->SelectMainTool(0x8028, main_frame != nullptr ? &main_frame->m_wndObjectBar : nullptr, false);
}

// editor: 404f60
void CChildFrame::OnToolStruct() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    this->SelectMainTool(0x8043, main_frame != nullptr ? &main_frame->m_wndStructBar : nullptr, false);
}

// editor: 405040
void CChildFrame::OnToolBridge() {
    this->SelectMainTool(0x8049, nullptr, false);
}

// editor: 405110
void CChildFrame::OnToolUnit() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    this->SelectMainTool(0x804A, main_frame != nullptr ? &main_frame->m_wndUnitBar : nullptr, false);
}

// editor: 405250
void CChildFrame::OnToolSack() {
    this->SelectMainTool(0x8053, nullptr, false);
}

// editor: 405320
void CChildFrame::OnToolEffect() {
    this->SelectMainTool(0x8052, nullptr, false);
}

// editor: 4053f0
void CChildFrame::OnToolMusic() {
    this->SelectMainTool(0x8067, nullptr, false);
}

// editor: 404970
void CChildFrame::OnTerrainGrass() {
    this->SelectTerrainBrush(0x8013);
}

// editor: 4049d0
void CChildFrame::OnTerrainWater() {
    this->SelectTerrainBrush(0x8014);
}

// editor: 404a30
void CChildFrame::OnTerrainSand() {
    this->SelectTerrainBrush(0x8015);
}

// editor: 404a90
void CChildFrame::OnTerrainRock() {
    this->SelectTerrainBrush(0x8019);
}

// editor: 404af0
void CChildFrame::OnTerrainDirt() {
    this->SelectTerrainBrush(0x8018);
}

// editor: 404b50
void CChildFrame::OnTerrainSwamp() {
    this->SelectTerrainBrush(0x801A);
}

// editor: 404bb0
void CChildFrame::OnTerrainRoad() {
    this->SelectTerrainBrush(0x8017);
}

// editor: 404c10
void CChildFrame::OnTerrainSnow() {
    this->SelectTerrainBrush(0x801E);
}

// editor: 404c70
void CChildFrame::OnTerrainHighRock() {
    this->SelectTerrainBrush(0x8020);
}

// editor: 4051f0
void CChildFrame::OnTerrainExtra() {
    this->SelectTerrainBrush(0x8054);
}
