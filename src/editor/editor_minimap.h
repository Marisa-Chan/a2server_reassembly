#pragma once

#include <afxwin.h>
#include <ddraw.h>
#include <cstdint>
#ifdef A2EDITOR_PATCH
#include <vector>
#endif

#include "editor/editor_gfx.h"
#include "editor/editor_mapdata.h"

// Floating minimap window (vtable 46a9c0, global instance at 4a37e0)
class CMiniMapWnd : public CWnd {
public:
    CMiniMapWnd(); // editor: 42b680
    virtual ~CMiniMapWnd(); // editor: 42b6d0

    virtual BOOL Create(LPCTSTR lpszClassName, LPCTSTR lpszWindowName, DWORD dwStyle,
                        const RECT& rect, CWnd* pParentWnd, UINT nID,
                        CCreateContext* pContext = nullptr) override; // editor: 42b840
    virtual void Redraw(); // editor: 42c2c0 (vtable +0xB8)

    void RebuildMiniMap(); // editor: 42b9d0
    void ResizeForMap(MapData* map); // editor: 42c8f0

protected:
    afx_msg void OnPaint(); // editor: 42b7b0
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point); // editor: 42c550
    afx_msg void OnMouseMove(UINT nFlags, CPoint point); // editor: 42c6c0
    afx_msg void OnClose(); // editor: 42c830
    afx_msg void OnMove(int x, int y); // editor: 42c880
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point); // editor: 42c8d0

    DECLARE_MESSAGE_MAP()

public:
    CBmp64k* minimap_bmp;                  // +0x3C
    int32_t field_40;                      // +0x40
    int32_t zoom;                          // +0x44 (-1, 0, 1, 2)
    IDirectDrawSurface* back_surface;      // +0x48
    IDirectDrawSurface* primary_surface;   // +0x4C
    IDirectDraw* ddraw;                    // +0x50
    IDirectDrawClipper* clipper;           // +0x54
#ifdef A2EDITOR_PATCH
    std::vector<uint16_t> sw_backbuf;
    int32_t sw_buf_w;
    int32_t sw_buf_h;
#endif
};

extern CMiniMapWnd g_MiniMapWnd; // editor: 4a37e0
