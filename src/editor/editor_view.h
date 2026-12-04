#pragma once

#include <afxwin.h>
#include <afxtempl.h>
#include <ddraw.h>
#include <cstdint>
#ifdef A2EDITOR_PATCH
#include <vector>
#endif

#include "editor/editor_doc.h"
#include "editor/editor_objects.h"

// Main MDI map canvas view (CRuntimeClass 46a188, vtable 46a688)
class CMapEditorView : public CView {
    DECLARE_DYNCREATE(CMapEditorView)
public:
    CMapEditorView(); // editor: 419fa0
    virtual ~CMapEditorView(); // editor: 41a180

    CMapEditorDoc* GetDocument() const {
        return reinterpret_cast<CMapEditorDoc*>(this->m_pDocument);
    }

    virtual BOOL Create(LPCTSTR lpszClassName, LPCTSTR lpszWindowName, DWORD dwStyle,
                        const RECT& rect, CWnd* pParentWnd, UINT nID,
                        CCreateContext* pContext = nullptr) override; // editor: 41bf70
    virtual void OnDraw(CDC* pDC) override; // editor: 41bb00
    virtual void OnInitialUpdate() override; // editor: 41c460
    virtual void OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView) override; // editor: 41fc80
    virtual void OnUpdate(CView* pSender, LPARAM lHint, CObject* pHint) override; // editor: 41ff10

    void ComputeTileHeights(); // editor: 41a2e0
    void DrawTerrain(); // editor: 41a470
    void RegisterEntitiesOnGrid(); // editor: 41ae30
    void DrawEntities(); // editor: 41af50

    int32_t HitTestTileY(int32_t px, int32_t py); // editor: 41c480
    void SerializeSelection(CArchive& ar, int32_t is_cut); // editor: 420190

protected:
    afx_msg void OnUpdateEditCutCopy(CCmdUI* pCmdUI); // editor: 41ff40 (e122, e123)
    afx_msg void OnUpdateEditPaste(CCmdUI* pCmdUI); // editor: 41ff70 (e125)
    afx_msg void OnEditCut(); // editor: 41ff90 (e122)
    afx_msg void OnEditCopy(); // editor: 420080 (e123)
    afx_msg void OnEditPaste(); // editor: 420170 (e125)
    afx_msg void OnSize(UINT nType, int cx, int cy); // editor: 41bc50
    afx_msg void OnMapProps(); // editor: 41c100 (8010, 800d)
    afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar); // editor: 41c220
    afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar); // editor: 41c340
    afx_msg void OnMouseMove(UINT nFlags, CPoint point); // editor: 41c580
    afx_msg void OnRButtonDown(UINT nFlags, CPoint point); // editor: 41cf00
    afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point); // editor: 41d090
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point); // editor: 41d0a0
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point); // editor: 41e090
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point); // editor: 41e450
    afx_msg void OnToggleGrid(); // editor: 41f9a0 (801b, 801d)
    afx_msg void OnEditUndo(); // editor: 41fa50 (e12b, 8055)
    afx_msg void OnToggleRandomTiles(); // editor: 41fbe0 (8023, 8022)
    afx_msg void OnToggleObjectBar(); // editor: 41fdb0 (8029)
    afx_msg void OnToggleStructBar(); // editor: 41fe00 (8045)
    afx_msg void OnRandomizeAllTiles(); // editor: 41fe70 (802b)
    afx_msg void OnLowerAllHeights(); // editor: 4205b0 (8034, 8036)
    afx_msg void OnRaiseAllHeights(); // editor: 420670 (8033, 8035)
    afx_msg void OnToggleSmoothBrush(); // editor: 420730 (8037)
    afx_msg void OnToggleMiniMap(); // editor: 420790 (802c)
    afx_msg void OnMiniMapZoom1x(); // editor: 420930 (803d)
    afx_msg void OnMiniMapZoomHalf(); // editor: 4209d0 (8040)
    afx_msg void OnMiniMapZoom2x(); // editor: 420a70 (803f)
    afx_msg void OnEditPlayers(); // editor: 420b10 (8042)
    afx_msg void OnToggleFlattenStruct(); // editor: 420db0 (8047)
    afx_msg void OnRandomizeHeights(); // editor: 420e10 (8051)
    afx_msg void OnToggleUnitBar(); // editor: 420f40 (804f)
    afx_msg void OnMapInfo(); // editor: 420fc0 (8057)
    afx_msg void OnToolSelectRect(); // editor: 4213b0 (8032, 802e)
    afx_msg void OnTogglePasteTiles(); // editor: 4213e0 (805b)
    afx_msg void OnTogglePasteHeights(); // editor: 421440 (805c)
    afx_msg void OnTogglePasteObjects(); // editor: 4214a0 (805d)
    afx_msg void OnTogglePasteEmpty(); // editor: 421500 (805e)
    afx_msg void OnToggleIdLabels(); // editor: 421560 (8060)
    afx_msg void OnFindById(); // editor: 4215e0 (8062)
    afx_msg void OnToggleOccupancy(); // editor: 421750 (8063)
    afx_msg void OnEditGlobalMusic(); // editor: 4217d0 (8066)
    afx_msg void OnDeleteEntity(); // editor: 421890 (806b)
#ifdef A2EDITOR_PATCH
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
    afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
#endif

    DECLARE_MESSAGE_MAP()

public:
    IDirectDrawSurface* back_surface;      // +0x40
    IDirectDrawSurface* primary_surface;   // +0x44
    IDirectDraw* ddraw;                    // +0x48
    IDirectDrawClipper* clipper;           // +0x4C
    UINT clipboard_fmt;                    // +0x50
    int32_t scroll_x;                      // +0x54
    int32_t scroll_y;                      // +0x58
    int32_t view_tiles_y;                  // +0x5C
    int32_t view_tiles_x;                  // +0x60
    int32_t brush_radius;                  // +0x64
    int32_t show_grid;                     // +0x68
    int32_t show_selection;                // +0x6C
    int32_t sel_x1;                        // +0x70
    int32_t sel_y1;                        // +0x74
    int32_t sel_x2;                        // +0x78
    int32_t sel_y2;                        // +0x7C
    int32_t* screen_y_grid;                // +0x80
    int32_t* tile_min_y;                   // +0x84
    int32_t* tile_max_y;                   // +0x88
    int32_t* tile_heights;                 // +0x8C
    int32_t screen_y_bytes;                // +0x90
    int32_t grid_bytes;                    // +0x94
    CGameObject** grid_units;              // +0x98
    CGameObject** grid_layer3;             // +0x9C
    CGameObject** grid_structures;         // +0xA0
    CGameObject** grid_backpacks;          // +0xA4
    CGameObject** grid_corpses;            // +0xA8
    CArray<RECT> hit_rects;                // +0xAC
    CWordArray hit_ids;                    // +0xC0
    int32_t hit_count;                     // +0xD4
#ifdef A2EDITOR_PATCH
    std::vector<uint16_t> sw_backbuf;
    int32_t sw_buf_w;
    int32_t sw_buf_h;
#endif
};
