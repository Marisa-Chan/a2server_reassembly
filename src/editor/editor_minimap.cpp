#include "editor/editor_minimap.h"

#ifdef A2EDITOR_PATCH
#include <algorithm>
#endif
#include <cstring>

#include "editor/editor_assets.h"
#include "editor/editor_frames.h"
#include "editor/editor_objects.h"
#include "editor/editor_state.h"
#include "editor/editor_view.h"

CMiniMapWnd g_MiniMapWnd; // editor: 4a37e0

BEGIN_MESSAGE_MAP(CMiniMapWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_CLOSE()
    ON_WM_MOVE()
    ON_WM_LBUTTONDOWN()
END_MESSAGE_MAP()

static CMapEditorView* GetActiveEditorView() {
    CMDIFrameWnd* main_frame = static_cast<CMDIFrameWnd*>(AfxGetMainWnd());
    if (main_frame == nullptr) {
        return nullptr;
    }
    CMDIChildWnd* child = main_frame->MDIGetActive();
    if (child == nullptr) {
        return nullptr;
    }
    return static_cast<CMapEditorView*>(child->GetActiveView());
}

// editor: 42b680
CMiniMapWnd::CMiniMapWnd() {
    this->minimap_bmp = nullptr;
    this->field_40 = 0;
    this->zoom = 0;
    this->back_surface = nullptr;
    this->primary_surface = nullptr;
    this->ddraw = nullptr;
    this->clipper = nullptr;
#ifdef A2EDITOR_PATCH
    this->sw_buf_w = 0;
    this->sw_buf_h = 0;
#endif
}

// editor: 42b6d0
CMiniMapWnd::~CMiniMapWnd() {
    if (this->minimap_bmp != nullptr) {
        delete this->minimap_bmp;
        this->minimap_bmp = nullptr;
    }
    if (this->clipper != nullptr) {
        while (this->clipper->Release() != 0) {
        }
        this->clipper = nullptr;
    }
    if (this->back_surface != nullptr) {
        while (this->back_surface->Release() != 0) {
        }
        this->back_surface = nullptr;
    }
    if (this->primary_surface != nullptr) {
        while (this->primary_surface->Release() != 0) {
        }
        this->primary_surface = nullptr;
    }
    if (this->ddraw != nullptr) {
        while (this->ddraw->Release() != 0) {
        }
        this->ddraw = nullptr;
    }
}

// editor: 42b7b0
void CMiniMapWnd::OnPaint() {
    CPaintDC dc(this);
    GetActiveEditorView();
    this->RebuildMiniMap();
    this->Redraw();
    ::BringWindowToTop(this->m_hWnd);
}

// editor: 42b840
BOOL CMiniMapWnd::Create(LPCTSTR /*lpszClassName*/, LPCTSTR lpszWindowName, DWORD dwStyle,
                         const RECT& rect, CWnd* pParentWnd, UINT nID,
                         CCreateContext* pContext) {
    LPCTSTR cls = AfxRegisterWndClass(CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, nullptr, nullptr, nullptr);
    BOOL ok = CWnd::Create(cls, lpszWindowName, dwStyle, rect, pParentWnd, nID, pContext);

#ifndef A2EDITOR_PATCH
    DirectDrawCreate(nullptr, &this->ddraw, nullptr);
    if (this->ddraw != nullptr) {
        this->ddraw->SetCooperativeLevel(this->m_hWnd, DDSCL_NORMAL | DDSCL_NOWINDOWCHANGES);

        std::memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
        g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
        g_selDrawBitmap.dwFlags = DDSD_CAPS;
        g_selDrawBitmap.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
        g_selDrawBitmap.dwBackBufferCount = 0;
        this->ddraw->CreateSurface(&g_selDrawBitmap, &this->primary_surface, nullptr);

        this->ddraw->CreateClipper(0, &this->clipper, nullptr);
        if (this->clipper != nullptr) {
            this->clipper->SetHWnd(0, this->m_hWnd);
            if (this->primary_surface != nullptr) {
                this->primary_surface->SetClipper(this->clipper);
            }
        }

        this->ddraw->GetDisplayMode(&g_selDrawBitmap);
        DWORD disp_w = g_selDrawBitmap.dwWidth;
        DWORD disp_h = g_selDrawBitmap.dwHeight;
        SetClipRect(0, 0, 1024, 1024);

        std::memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
        g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
        g_selDrawBitmap.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;
        g_selDrawBitmap.dwWidth = disp_w;
        g_selDrawBitmap.dwHeight = disp_h;
        g_selDrawBitmap.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
        this->ddraw->CreateSurface(&g_selDrawBitmap, &this->back_surface, nullptr);
    }
#endif

    return ok;
}

// editor: 42b9d0
void CMiniMapWnd::RebuildMiniMap() {
    if (this->minimap_bmp != nullptr) {
        delete this->minimap_bmp;
        this->minimap_bmp = nullptr;
    }

    CMapEditorView* view = GetActiveEditorView();
    if (view == nullptr || view->GetDocument() == nullptr || view->GetDocument()->map_data == nullptr) {
        this->minimap_bmp = nullptr;
        return;
    }

    MapData* map = view->GetDocument()->map_data;
    int32_t vis_w = map->width - 16;
    int32_t vis_h = map->height - 16;

    CBmp64k* tmp_bmp = new CBmp64k(vis_w, vis_h);
    uint16_t* tmp_pixels = reinterpret_cast<uint16_t*>(tmp_bmp->GetData());

    uint16_t quarter_mask = MakeRgb16(0x3F, 0x3F, 0x3F);

    uint16_t* map_tiles = map->tiles;
    uint16_t* data_pixels = reinterpret_cast<uint16_t*>(g_MiniMapDataBmp->GetData());
    int32_t data_h = g_MiniMapDataBmp->GetHeight(0);
    int32_t data_w = g_MiniMapDataBmp->GetWidth(0);
    int32_t tmp_w = tmp_bmp->GetWidth(0);

    for (int32_t ty = 8; ty < map->height - 8; ++ty) {
        for (int32_t tx = 8; tx < map->width - 8; ++tx) {
            uint16_t tile = map_tiles[ty * map->width + tx];
            int32_t sy = (data_h - (tile & 0xF)) - 1;
            int32_t sx = (tile & 0x1FFF) >> 4;
            tmp_pixels[(ty - 8) * tmp_w + (tx - 8)] = data_pixels[sy * data_w + sx];
        }
    }

    POSITION pos = map->objects_by_id.GetStartPosition();
    for (int32_t i = 0; i < map->objects_by_id.GetCount(); ++i) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        map->objects_by_id.GetNextAssoc(pos, key, obj);
        int32_t ox = (obj->x / 256) - 8;
        int32_t oy = (obj->y / 256) - 8;

        if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
            StructureInfo* sinfo = g_StructureInfos[obj->type_id];
            for (int32_t sx = ox; sx < ox + sinfo->tile_width; ++sx) {
                if (sx >= vis_w) {
                    break;
                }
                for (int32_t sy = oy; sy < oy + sinfo->tile_height; ++sy) {
                    if (sy >= vis_h) {
                        break;
                    }
                    uint16_t col = g_PlayerPalettes[obj->player->color_idx]->colors[0x8A4];
                    tmp_pixels[sy * tmp_w + sx] = col;
                }
            }
        }
        if (obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
            if (ox < vis_w && oy < vis_h) {
                uint16_t col = g_PlayerPalettes[obj->player->color_idx]->colors[0x8A4];
                tmp_pixels[oy * tmp_w + ox] = col;
            }
        }
    }

    int32_t out_w = 0;
    int32_t out_h = 0;
    if (this->zoom < 0) {
        out_w = vis_w >> 1;
        out_h = vis_h >> 1;
    } else {
        out_w = vis_w << (this->zoom & 31);
        out_h = vis_h << (this->zoom & 31);
    }

    this->minimap_bmp = new CBmp64k(out_w, out_h);
    uint16_t* out_pixels = reinterpret_cast<uint16_t*>(this->minimap_bmp->GetData());

    if (this->zoom < 0) {
        uint16_t* dst_row = out_pixels;
        const uint16_t* row0 = tmp_pixels + (out_h * 2 - 2) * (out_w * 2);
        const uint16_t* row1 = tmp_pixels + (out_h * 2 - 1) * (out_w * 2);
        for (int32_t y = 0; y < out_h; ++y) {
            const uint16_t* p0 = row0;
            const uint16_t* p1 = row1;
            for (int32_t x = 0; x < out_w; ++x) {
                dst_row[x] = static_cast<uint16_t>(
                    ((p1[1] >> 2) & quarter_mask) +
                    ((p0[1] >> 2) & quarter_mask) +
                    ((p0[0] >> 2) & quarter_mask) +
                    ((p1[0] >> 2) & quarter_mask));
                p0 += 2;
                p1 += 2;
            }
            dst_row += out_w;
            row0 -= out_w * 4;
            row1 -= out_w * 4;
        }
    } else {
        int32_t tmp_h = tmp_bmp->GetHeight(0);
        for (int32_t y = 0; y < out_h; ++y) {
            int32_t src_y = (tmp_h - 1) - (y >> (this->zoom & 31));
            for (int32_t x = 0; x < out_w; ++x) {
                int32_t src_x = x >> (this->zoom & 31);
                out_pixels[y * out_w + x] = tmp_pixels[src_y * tmp_w + src_x];
            }
        }
    }

    int32_t step = 1;
    int32_t shift = this->zoom;
    if (shift < 0) {
        step = 2;
        shift = 0;
    }
    int32_t scale = 1 << (shift & 31);
    const uint8_t* lightmap = map->dyn_light_map;
    int32_t bmp_h = this->minimap_bmp->GetHeight(0);
    int32_t bmp_w = this->minimap_bmp->GetWidth(0);

    int32_t out_x = 0;
    for (int32_t tx = 8; tx < map->width - 8; tx += step, out_x += scale) {
        int32_t out_y = 0;
        for (int32_t ty = 8; ty < map->height - 8; ty += step, out_y += scale) {
            int32_t idx = ty * map->width + tx;
            int32_t pix_idx = (bmp_h - out_y - 1) * bmp_w + out_x;

            uint32_t avg_light = (static_cast<uint32_t>(lightmap[idx]) +
                                  static_cast<uint32_t>(lightmap[idx + 1]) +
                                  static_cast<uint32_t>(lightmap[idx + map->width]) +
                                  static_cast<uint32_t>(lightmap[idx + map->width + 1])) >> 2;
            uint32_t shade = (0x40U - avg_light) & 0xFFFFU;
            uint16_t px = out_pixels[pix_idx];

            uint32_t r = ((((px >> g_RBitShift) & ((1U << g_RBits) - 1U)) * shade) >> 5) << (8 - g_RBits);
            if (r > 0xFF) {
                r = 0xFF;
            }
            uint32_t g = ((((px >> g_GBitShift) & ((1U << g_GBits) - 1U)) * shade) >> 5) << (8 - g_GBits);
            if (g > 0xFF) {
                g = 0xFF;
            }
            uint32_t b = ((((px >> g_BBitShift) & ((1U << g_BBits) - 1U)) * shade) >> 5) << (8 - g_BBits);
            if (b > 0xFF) {
                b = 0xFF;
            }
            uint16_t shaded = MakeRgb16(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));

            for (int32_t dx = 0; dx < scale; ++dx) {
                for (int32_t dy = 0; dy < scale; ++dy) {
                    out_pixels[pix_idx + dx - dy * bmp_w] = shaded;
                }
            }
        }
    }

    delete tmp_bmp;
}

// editor: 42c2c0
void CMiniMapWnd::Redraw() {
#ifdef A2EDITOR_PATCH
    if (this->m_hWnd == nullptr) {
        return;
    }

    RECT client_rc = {};
    ::GetClientRect(this->m_hWnd, &client_rc);
    int32_t client_w = client_rc.right - client_rc.left;
    int32_t client_h = client_rc.bottom - client_rc.top;
    if (client_w <= 0 || client_h <= 0) {
        return;
    }

    int32_t buf_w = (std::max)(client_w, 256);
    int32_t buf_h = (std::max)(client_h, 256);
    if (this->sw_buf_w != buf_w || this->sw_buf_h != buf_h) {
        this->sw_buf_w = buf_w;
        this->sw_buf_h = buf_h;
        this->sw_backbuf.resize(static_cast<size_t>(buf_w) * static_cast<size_t>(buf_h));
    }
    std::memset(this->sw_backbuf.data(), 0, this->sw_backbuf.size() * sizeof(uint16_t));

    DDSURFACEDESC saved_surf = g_selDrawBitmap;
    CRect saved_clip = g_clipRect;

    std::memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
    g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
    g_selDrawBitmap.dwWidth = static_cast<DWORD>(buf_w);
    g_selDrawBitmap.dwHeight = static_cast<DWORD>(buf_h);
    g_selDrawBitmap.lPitch = buf_w * 2;
    g_selDrawBitmap.lpSurface = this->sw_backbuf.data();
    SetClipRect(0, 0, buf_w, buf_h);

    CMapEditorView* view = GetActiveEditorView();
    if (view == nullptr) {
        FillRect16(0, 0, buf_w, buf_h, MakeRgb16(0, 0, 0));
    } else {
        if (this->minimap_bmp == nullptr) {
            FillRect16(0, 0, buf_w, buf_h, MakeRgb16(0, 0, 0));
        } else {
            this->minimap_bmp->Draw(0, 0, 0, 0, 0);
        }

        int32_t mul = 1;
        int32_t div = 1;
        if (this->zoom == -1) {
            div = 2;
        } else if (this->zoom == 1) {
            mul = 2;
        } else if (this->zoom == 2) {
            mul = 4;
        }

        DrawRectOutline16(
            ((view->scroll_x - 8) * mul) / div,
            ((view->scroll_y - 8) * mul) / div,
            ((view->scroll_x + view->view_tiles_x - 9) * mul) / div,
            ((view->scroll_y + view->view_tiles_y - 9) * mul) / div,
            MakeRgb16(0xFF, 0xFF, 0xFF));
    }

    g_selDrawBitmap = saved_surf;
    g_clipRect = saved_clip;

    CClientDC dc(this);
    PresentRgb565ToDC(dc.m_hDC, this->sw_backbuf.data(), buf_w, client_w, client_h, client_rc);
#else
    if (this->back_surface == nullptr || this->primary_surface == nullptr) {
        return;
    }

    this->back_surface->Lock(nullptr, &g_selDrawBitmap, DDLOCK_WAIT, nullptr);

    CMapEditorView* view = GetActiveEditorView();
    if (view == nullptr) {
        FillRect16(0, 0, 256, 256, MakeRgb16(0, 0, 0));
    } else {
        if (this->minimap_bmp == nullptr) {
            FillRect16(0, 0, 256, 256, MakeRgb16(0, 0, 0));
        } else {
            this->minimap_bmp->Draw(0, 0, 0, 0, 0);
        }

        int32_t mul = 1;
        int32_t div = 1;
        if (this->zoom == -1) {
            div = 2;
        } else if (this->zoom == 1) {
            mul = 2;
        } else if (this->zoom == 2) {
            mul = 4;
        }

        DrawRectOutline16(
            ((view->scroll_x - 8) * mul) / div,
            ((view->scroll_y - 8) * mul) / div,
            ((view->scroll_x + view->view_tiles_x - 9) * mul) / div,
            ((view->scroll_y + view->view_tiles_y - 9) * mul) / div,
            MakeRgb16(0xFF, 0xFF, 0xFF));
    }

    this->back_surface->Unlock(g_selDrawBitmap.lpSurface);

    RECT dst_rect = {};
    ::GetClientRect(this->m_hWnd, &dst_rect);
    RECT src_rect = dst_rect;
    this->ClientToScreen(&dst_rect);
    this->primary_surface->Blt(&dst_rect, this->back_surface, &src_rect, DDBLT_WAIT, nullptr);
    if (this->primary_surface->IsLost() == DDERR_SURFACELOST) {
        this->primary_surface->Restore();
    }
#endif
}

// editor: 42c550
void CMiniMapWnd::OnLButtonUp(UINT nFlags, CPoint point) {
    CMapEditorView* view = GetActiveEditorView();
    if (view != nullptr && g_MiniMapDragging != 0) {
        int32_t mul = 1;
        int32_t div = 1;
        if (this->zoom == -1) {
            div = 2;
        } else if (this->zoom == 1) {
            mul = 2;
        } else if (this->zoom == 2) {
            mul = 4;
        }

        int32_t sx = (point.x * div) / mul - (((view->view_tiles_x * div) / mul) / 2) * mul;
        int32_t sy = (point.y * div) / mul - (((view->view_tiles_y * div) / mul) / 2) * mul;
        if (sx < 0) {
            sx = 0;
        }
        if (sy < 0) {
            sy = 0;
        }
        MapData* map = view->GetDocument()->map_data;
        if (sx + view->view_tiles_x > map->width - 16) {
            sx = map->width - view->view_tiles_x - 16;
        }
        if (sy + view->view_tiles_y > map->height - 16) {
            sy = map->height - view->view_tiles_y - 16;
        }
        view->scroll_y = sy + 8;
        view->scroll_x = sx + 8;
        view->SetScrollPos(SB_HORZ, sx, TRUE);
        view->SetScrollPos(SB_VERT, sy, TRUE);
        this->Redraw();
        ::RedrawWindow(view->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        ::RedrawWindow(view->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
    g_MiniMapDragging = 0;
    CWnd::OnLButtonUp(nFlags, point);
}

// editor: 42c6c0
void CMiniMapWnd::OnMouseMove(UINT nFlags, CPoint point) {
    ::SetCursor(g_CursorMiniMap);
    if (nFlags == MK_LBUTTON && g_MiniMapDragging != 0) {
        CMapEditorView* view = GetActiveEditorView();
        if (view != nullptr) {
            int32_t mul = 1;
            int32_t div = 1;
            if (this->zoom == -1) {
                div = 2;
            } else if (this->zoom == 1) {
                mul = 2;
            } else if (this->zoom == 2) {
                mul = 4;
            }

            int32_t sx = (point.x * div) / mul - (((view->view_tiles_x * div) / mul) / 2) * mul;
            int32_t sy = (point.y * div) / mul - (((view->view_tiles_y * div) / mul) / 2) * mul;
            if (sx < 0) {
                sx = 0;
            }
            if (sy < 0) {
                sy = 0;
            }
            MapData* map = view->GetDocument()->map_data;
            if (sx + view->view_tiles_x > map->width - 16) {
                sx = map->width - view->view_tiles_x - 16;
            }
            if (sy + view->view_tiles_y > map->height - 16) {
                sy = map->height - view->view_tiles_y - 16;
            }
            view->scroll_y = sy + 8;
            view->scroll_x = sx + 8;
            view->SetScrollPos(SB_HORZ, sx, TRUE);
            view->SetScrollPos(SB_VERT, sy, TRUE);
            this->Redraw();
            ::RedrawWindow(view->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        }
    }
    CWnd::OnMouseMove(nFlags, point);
}

// editor: 42c830
void CMiniMapWnd::OnClose() {
    CWnd* main_wnd = AfxGetMainWnd();
    if (main_wnd != nullptr) {
        CMenu* menu = main_wnd->GetMenu();
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x802C, MF_UNCHECKED);
        }
    }
    g_ShowMiniMap = 0;
    CWnd::OnClose();
}

// editor: 42c880
void CMiniMapWnd::OnMove(int x, int y) {
    CWnd::OnMove(x, y);
    CMapEditorView* view = GetActiveEditorView();
    if (view != nullptr) {
        ::RedrawWindow(view->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
}

// editor: 42c8d0
void CMiniMapWnd::OnLButtonDown(UINT nFlags, CPoint point) {
    g_MiniMapDragging = 1;
    CWnd::OnLButtonDown(nFlags, point);
}

// editor: 42c8f0
void CMiniMapWnd::ResizeForMap(MapData* map) {
    CWnd* main_wnd = AfxGetMainWnd();
    if (g_ShowMiniMap != 0 && map != nullptr && this->m_hWnd != nullptr) {
        CRect cur_rc;
        ::GetWindowRect(this->m_hWnd, &cur_rc);
        if (main_wnd != nullptr) {
            main_wnd->ScreenToClient(&cur_rc);
        }

        CRect target_rc(0, 0, 0, 0);
        if (this->zoom < 0) {
            target_rc.right = (map->width - 16) >> ((this->zoom + 2) & 31);
            target_rc.bottom = (map->height - 16) >> ((this->zoom + 2) & 31);
        } else {
            target_rc.right = (map->width - 16) << (this->zoom & 31);
            target_rc.bottom = (map->height - 16) << (this->zoom & 31);
        }

        this->CalcWindowRect(&target_rc, CWnd::adjustBorder);
        if (target_rc.Width() != cur_rc.Width() || target_rc.Height() != cur_rc.Height()) {
            this->MoveWindow(cur_rc.left, cur_rc.top, target_rc.Width(), target_rc.Height(), TRUE);
        }
        this->RebuildMiniMap();
        this->Redraw();
    }
}
