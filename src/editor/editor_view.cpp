#include "editor/editor_view.h"

#include <afxadv.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "editor/editor_assets.h"
#include "editor/editor_dialogs_effects.h"
#include "editor/editor_dialogs_items.h"
#include "editor/editor_dialogs_scripts.h"
#include "editor/editor_dialogs_util.h"
#include "editor/editor_frames.h"
#include "editor/editor_gfx.h"
#include "editor/editor_minimap.h"
#include "editor/editor_state.h"
#include "editor/editor_templates.h"

IMPLEMENT_DYNCREATE(CMapEditorView, CView)

BEGIN_MESSAGE_MAP(CMapEditorView, CView)
    ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CMapEditorView::OnUpdateEditCutCopy)
    ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CMapEditorView::OnUpdateEditCutCopy)
    ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CMapEditorView::OnUpdateEditPaste)
    ON_COMMAND(ID_EDIT_CUT, &CMapEditorView::OnEditCut)
    ON_COMMAND(ID_EDIT_COPY, &CMapEditorView::OnEditCopy)
    ON_COMMAND(ID_EDIT_PASTE, &CMapEditorView::OnEditPaste)
    ON_WM_SIZE()
    ON_COMMAND(0x8010, &CMapEditorView::OnMapProps)
    ON_WM_HSCROLL()
    ON_WM_VSCROLL()
    ON_WM_MOUSEMOVE()
    ON_WM_RBUTTONDOWN()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_RBUTTONUP()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_COMMAND(0x801B, &CMapEditorView::OnToggleGrid)
    ON_COMMAND(ID_EDIT_UNDO, &CMapEditorView::OnEditUndo)
    ON_COMMAND(0x8023, &CMapEditorView::OnToggleRandomTiles)
    ON_COMMAND(0x8029, &CMapEditorView::OnToggleObjectBar)
    ON_COMMAND(0x8045, &CMapEditorView::OnToggleStructBar)
    ON_COMMAND(0x802B, &CMapEditorView::OnRandomizeAllTiles)
    ON_COMMAND(0x8034, &CMapEditorView::OnLowerAllHeights)
    ON_COMMAND(0x8033, &CMapEditorView::OnRaiseAllHeights)
    ON_COMMAND(0x8037, &CMapEditorView::OnToggleSmoothBrush)
    ON_COMMAND(0x802C, &CMapEditorView::OnToggleMiniMap)
    ON_COMMAND(0x803D, &CMapEditorView::OnMiniMapZoom1x)
    ON_COMMAND(0x8040, &CMapEditorView::OnMiniMapZoomHalf)
    ON_COMMAND(0x803F, &CMapEditorView::OnMiniMapZoom2x)
    ON_COMMAND(0x8042, &CMapEditorView::OnEditPlayers)
    ON_COMMAND(0x8047, &CMapEditorView::OnToggleFlattenStruct)
    ON_COMMAND(0x8051, &CMapEditorView::OnRandomizeHeights)
    ON_COMMAND(0x804F, &CMapEditorView::OnToggleUnitBar)
    ON_COMMAND(0x8057, &CMapEditorView::OnMapInfo)
    ON_COMMAND(0x8032, &CMapEditorView::OnToolSelectRect)
    ON_COMMAND(0x805B, &CMapEditorView::OnTogglePasteTiles)
    ON_COMMAND(0x805C, &CMapEditorView::OnTogglePasteHeights)
    ON_COMMAND(0x805D, &CMapEditorView::OnTogglePasteObjects)
    ON_COMMAND(0x805E, &CMapEditorView::OnTogglePasteEmpty)
    ON_COMMAND(0x8060, &CMapEditorView::OnToggleIdLabels)
    ON_COMMAND(0x8062, &CMapEditorView::OnFindById)
    ON_COMMAND(0x8063, &CMapEditorView::OnToggleOccupancy)
    ON_COMMAND(0x8066, &CMapEditorView::OnEditGlobalMusic)
    ON_COMMAND(0x800D, &CMapEditorView::OnMapProps)
    ON_COMMAND(0x801D, &CMapEditorView::OnToggleGrid)
    ON_COMMAND(0x8022, &CMapEditorView::OnToggleRandomTiles)
    ON_COMMAND(0x8036, &CMapEditorView::OnLowerAllHeights)
    ON_COMMAND(0x8035, &CMapEditorView::OnRaiseAllHeights)
    ON_COMMAND(0x8055, &CMapEditorView::OnEditUndo)
    ON_COMMAND(0x802E, &CMapEditorView::OnToolSelectRect)
    ON_COMMAND(0x806B, &CMapEditorView::OnDeleteEntity)
#ifdef A2EDITOR_PATCH
    ON_WM_MOUSEWHEEL()
    ON_WM_KEYDOWN()
#endif
END_MESSAGE_MAP()

// Real context provider used by CGameObject rendering & grid registration
void EditorView_GetContext(CMapEditorView* view, EditorViewContext* out) {
    std::memset(out, 0, sizeof(*out));
    if (view == nullptr) {
        return;
    }
    out->scroll_x = view->scroll_x;
    out->scroll_y = view->scroll_y;
    out->view_tiles_y = view->view_tiles_y;
    out->view_tiles_x = view->view_tiles_x;
    out->grid_units = view->grid_units;
    out->grid_layer3 = view->grid_layer3;
    out->grid_structures = view->grid_structures;
    out->grid_backpacks = view->grid_backpacks;
    out->grid_corpses = view->grid_corpses;
    CMapEditorDoc* doc = view->GetDocument();
    if (doc != nullptr && doc->map_data != nullptr) {
        MapData* map = doc->map_data;
        out->map_width = map->width;
        out->map_tiles = map->tiles;
        out->map_heights = map->heights;
        out->sun_angle = map->sun_angle;
    }
}

static uint16_t TerrainBrushToTileId(uint32_t brush_id) {
    switch (brush_id) {
    case 0x8014:
        return 0x14;
    case 0x8015:
        return 0x91;
    case 0x8017:
        return 0x51;
    case 0x8018:
        return 0x191;
    case 0x8019:
        return 0x111;
    case 0x801A:
        return 0xD1;
    case 0x801E:
        return 0x1D1;
    case 0x8020:
        return 0x211;
    case 0x8054:
        return 0x311;
    default:
        return 0x11;
    }
}

static CGameObject* LookupObjectByKey(MapData* map, uint32_t key) {
    CGameObject* obj = nullptr;
    if (map != nullptr && map->objects_by_id.Lookup(static_cast<uint16_t>(key), obj)) {
        return obj;
    }
    return nullptr;
}

static void SaveUndoSnapshot(CMapEditorDoc* doc) {
    if (doc->undo_map_data != nullptr) {
        delete doc->undo_map_data;
        doc->undo_map_data = nullptr;
    }
    if (doc->map_data != nullptr) {
        doc->undo_map_data = new MapData(*doc->map_data);
    }
}

static void ShowUnitBarForMap(MapData* map) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame == nullptr) {
        return;
    }
    main_frame->m_wndUnitBar.players_ptr = &map->players;
    main_frame->m_wndUnitBar.checks_ptr = &map->checks;
    main_frame->m_wndUnitBar.groups_ptr = &map->groups;
    main_frame->ShowControlBar(&main_frame->m_wndUnitBar, TRUE, FALSE);
    main_frame->m_wndUnitBar.UpdateData(FALSE);
    ::RedrawWindow(main_frame->m_wndUnitBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

static void ShowStructBarForMap(MapData* map) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame == nullptr) {
        return;
    }
    main_frame->m_wndStructBar.players_ptr = &map->players;
    main_frame->m_wndStructBar.checks_ptr = &map->checks;
    main_frame->ShowControlBar(&main_frame->m_wndStructBar, TRUE, FALSE);
    main_frame->m_wndStructBar.UpdateData(FALSE);
    ::RedrawWindow(main_frame->m_wndStructBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

// editor: 419fa0
CMapEditorView::CMapEditorView() {
    this->back_surface = nullptr;
    this->primary_surface = nullptr;
    this->ddraw = nullptr;
    this->clipper = nullptr;
    this->sel_x1 = 0;
    this->sel_y1 = 0;
    this->view_tiles_x = 1;
    this->view_tiles_y = 1;
    this->grid_bytes = 5;
    this->sel_x2 = 0;
    this->screen_y_bytes = 12;
    this->brush_radius = 0;
    this->show_grid = 1;
    this->sel_y2 = 0;
    this->scroll_x = 8;
    this->scroll_y = 8;
    this->show_selection = 1;
    this->hit_count = 0;

    this->screen_y_grid = new int32_t[12];
    this->tile_min_y = new int32_t[this->grid_bytes];
    this->tile_max_y = new int32_t[this->grid_bytes];
    this->tile_heights = new int32_t[(this->view_tiles_x + 2) * (this->view_tiles_y + 6)];

    this->grid_units = static_cast<CGameObject**>(std::malloc(this->grid_bytes * sizeof(CGameObject*)));
    this->grid_layer3 = static_cast<CGameObject**>(std::malloc(this->grid_bytes * sizeof(CGameObject*)));
    this->grid_structures = static_cast<CGameObject**>(std::malloc(this->grid_bytes * sizeof(CGameObject*)));
    this->grid_backpacks = static_cast<CGameObject**>(std::malloc(this->grid_bytes * sizeof(CGameObject*)));
    this->grid_corpses = static_cast<CGameObject**>(std::malloc(this->grid_bytes * sizeof(CGameObject*)));

    this->grid_bytes *= 4;
    this->screen_y_bytes *= 4;
    this->clipboard_fmt = ::RegisterClipboardFormatA("CMapClip");
#ifdef A2EDITOR_PATCH
    this->sw_buf_w = 0;
    this->sw_buf_h = 0;
#endif
}

// editor: 41a180
CMapEditorView::~CMapEditorView() {
    delete[] this->screen_y_grid;
    delete[] this->tile_min_y;
    delete[] this->tile_max_y;
    delete[] this->tile_heights;
    std::free(this->grid_units);
    std::free(this->grid_layer3);
    std::free(this->grid_structures);
    std::free(this->grid_backpacks);
    std::free(this->grid_corpses);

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

// editor: 41a2e0
void CMapEditorView::ComputeTileHeights() {
    MapData* map = this->GetDocument()->map_data;
    int32_t mw = map->width;
    const int8_t* heights = map->heights;

    for (int32_t ty = 0; ty <= this->view_tiles_y + 4; ++ty) {
        for (int32_t tx = 0; tx <= this->view_tiles_x; ++tx) {
            int32_t map_idx = (ty + this->scroll_y) * mw + (this->scroll_x + tx);
            this->screen_y_grid[(this->view_tiles_x + 1) * ty + tx] = ty * 32 - static_cast<int32_t>(heights[map_idx]);
        }
    }

    for (int32_t ty = 0; ty < this->view_tiles_y + 4; ++ty) {
        for (int32_t tx = 0; tx < this->view_tiles_x; ++tx) {
            int32_t v_idx = (this->view_tiles_x + 1) * ty + tx;
            int32_t cell_idx = this->view_tiles_x * ty + tx;
            int32_t tl = this->screen_y_grid[v_idx];
            int32_t tr = this->screen_y_grid[v_idx + 1];
            this->tile_min_y[cell_idx] = (tl < tr) ? tl : tr;

            int32_t bl = this->screen_y_grid[v_idx + this->view_tiles_x + 1];
            int32_t br = this->screen_y_grid[v_idx + this->view_tiles_x + 2];
            this->tile_max_y[cell_idx] = (bl > br) ? bl : br;
        }
    }

    int32_t stride = this->view_tiles_x + 2;
    for (int32_t ty = 0; ty < this->view_tiles_y + 6; ++ty) {
        for (int32_t tx = 0; tx < stride; ++tx) {
            int32_t map_idx = (ty - 1 + this->scroll_y) * mw + (this->scroll_x - 1 + tx);
            int32_t sum = static_cast<int32_t>(heights[map_idx]) +
                          static_cast<int32_t>(heights[map_idx + 1]) +
                          static_cast<int32_t>(heights[map_idx + mw]) +
                          static_cast<int32_t>(heights[map_idx + mw + 1]);
            this->tile_heights[stride * ty + tx] = sum / 4;
        }
    }
}

// editor: 41a470
void CMapEditorView::DrawTerrain() {
    MapData* map = this->GetDocument()->map_data;
    const uint8_t* dyn_light = map->dyn_light_map;
    const uint16_t* tiles = map->tiles;
    int32_t mw = map->width;

    for (int32_t ty = 0; ty < this->view_tiles_y + 4; ++ty) {
        for (int32_t tx = this->view_tiles_x - 1; tx >= 0; --tx) {
            int32_t mx = tx + this->scroll_x;
            int32_t my = ty + this->scroll_y;
            int32_t row_w = this->view_tiles_x + 1;
            int32_t y_tl = this->screen_y_grid[row_w * ty + tx];
            int32_t y_tr = this->screen_y_grid[row_w * ty + tx + 1];
            int32_t y_bl = this->screen_y_grid[row_w * (ty + 1) + tx];
            int32_t y_br = this->screen_y_grid[row_w * (ty + 1) + tx + 1];

            int32_t map_idx = my * mw + mx;
            uint16_t tile = tiles[map_idx];
            bool highlight_pass = ((tile & 0x2000) != 0) && (this->show_selection != 0);
            bool highlight_occ = ((tile & 0x4000) != 0) && (g_ShowOccupancy != 0);

            uint32_t tileset = (tile & 0x1FFFU) >> 6;
            if (tileset > 7 && tileset < 12) {
                tileset = (tileset & 3) + 8;
            }
            CBmp256* tile_bmp = g_TerrainTiles[tileset][(tile & 0x1FFFU) >> 4 & 3];
            const uint8_t* tile_pix = reinterpret_cast<const uint8_t*>(tile_bmp->GetData()) + (tile & 0xFU) * 1024;
            const uint16_t* tile_pal = g_TerrainPalettes[tileset]->colors;

            int32_t x0 = tx * 32;
            int32_t x1 = (tx + 1) * 32;
            bool is_flat = (y_tl == y_tr) && (y_bl == y_br) && (y_tl + 32 == y_bl);

            if (highlight_pass) {
                int32_t lit = map->darkness + (highlight_occ ? 0x20 : 0x18);
                if (is_flat) {
                    DrawFlatTile(x0, y_tl, lit, lit, lit, lit, tile_pix, tile_pal);
                } else {
                    DrawSlopeTile(x0, x1, y_tl, y_tr, y_bl, y_br, lit, lit, lit, lit, tile_pix, tile_pal);
                }
            } else {
                int32_t base_lit = map->darkness + (highlight_occ ? 0x10 : 0);
                int32_t l_tl = static_cast<int32_t>(dyn_light[map_idx]) + base_lit;
                int32_t l_tr = static_cast<int32_t>(dyn_light[map_idx + 1]) + base_lit;
                int32_t l_bl = static_cast<int32_t>(dyn_light[map_idx + mw]) + base_lit;
                int32_t l_br = static_cast<int32_t>(dyn_light[map_idx + mw + 1]) + base_lit;
                if (is_flat) {
                    DrawFlatTile(x0, y_tl, l_tl, l_tr, l_bl, l_br, tile_pix, tile_pal);
                } else {
                    DrawSlopeTile(x0, x1, y_tl, y_tr, y_bl, y_br, l_tl, l_tr, l_bl, l_br, tile_pix, tile_pal);
                }
            }

            if (this->show_grid != 0) {
                uint16_t grid_col = MakeRgb16(120, 0, 0);
                DrawLine16(x0, y_tl, x1, y_tr, grid_col);
                DrawLine16(x0, y_tl, x0, y_bl, grid_col);
            }

            if (mx == this->sel_x1 && my == this->sel_y1) {
                uint16_t white = MakeRgb16(255, 255, 255);
                DrawLine16(x0, y_tl, x1, y_tr, white);
                DrawLine16(x0, y_tl, x0, y_bl, white);
            }
            if (mx == this->sel_x2 && my == this->sel_y2) {
                uint16_t white = MakeRgb16(255, 255, 255);
                DrawLine16(x0, y_bl - 1, x1, y_br - 1, white);
                DrawLine16(x1, y_tr, x1, y_br, white);
            }

            for (int32_t i = 0; i < map->effects.GetSize(); ++i) {
                EffectData* eff = map->effects[i];
                if (eff->x == mx && eff->y == my) {
                    uint16_t col = 0;
                    bool draw_x = true;
                    switch (eff->type) {
                    case 0:
                    case 1:
                    case 2:
                    case 3:
                        col = MakeRgb16(200, 0, 200);
                        break;
                    case 4:
                        col = MakeRgb16(0, 0, 200);
                        break;
                    case 8:
                        col = MakeRgb16(0, 200, 200);
                        break;
                    default:
                        draw_x = false;
                        break;
                    }
                    if (draw_x) {
                        DrawLine16(x0, y_tl, x1, y_bl, col);
                        DrawLine16(x0, y_br, x1, y_tr, col);
                    }
                }
            }

            for (int32_t i = 0; i < map->music.GetSize(); ++i) {
                MusicData* mus = map->music[i];
                if (mus->data[0] == mx && mus->data[1] == my) {
                    uint16_t col = MakeRgb16(0, 100, 200);
                    DrawLine16(x0, y_tl, x1, y_bl, col);
                    DrawLine16(x0, y_br, x1, y_tr, col);
                }
            }
        }
    }
}

// editor: 41ae30
void CMapEditorView::RegisterEntitiesOnGrid() {
    std::memset(this->grid_units, 0, this->grid_bytes);
    std::memset(this->grid_layer3, 0, this->grid_bytes);
    std::memset(this->grid_structures, 0, this->grid_bytes);
    std::memset(this->grid_backpacks, 0, this->grid_bytes);
    std::memset(this->grid_corpses, 0, this->grid_bytes);

    MapData* map = this->GetDocument()->map_data;
    POSITION pos = map->objects_by_id.GetStartPosition();
    while (pos != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        map->objects_by_id.GetNextAssoc(pos, key, obj);
        obj->view = this;
        obj->UpdateScreenCoords();
        obj->RegisterOnView();
    }
}

// editor: 41af50
void CMapEditorView::DrawEntities() {
    MapData* map = this->GetDocument()->map_data;
    const uint8_t* objects = map->objects;
    int32_t mw = map->width;
    this->hit_count = 0;

    // Pass 1: structure shadows
    for (int32_t ty = -1; ty < this->view_tiles_y + 5; ++ty) {
        for (int32_t tx = this->view_tiles_x; tx >= -1; --tx) {
            if (ty >= 0 && ty < this->view_tiles_y + 4 && tx >= 0 && tx < this->view_tiles_x) {
                CGameObject* st = this->grid_structures[this->view_tiles_x * ty + tx];
                if (st != nullptr) {
                    int32_t h = this->tile_heights[(this->view_tiles_x + 2) * (ty + 1) + tx + 1];
                    st->DrawShadow(tx, ty, h);
                }
            }
        }
    }

    // Pass 2: corpses, backpacks, structures, units, and map objects
    int32_t light_level = static_cast<uint8_t>(map->darkness) >> 2;
    for (int32_t ty = -1; ty < this->view_tiles_y + 5; ++ty) {
        for (int32_t tx = this->view_tiles_x; tx >= -1; --tx) {
            int32_t px = tx * 32;
            int32_t py = ty * 32;
            int32_t map_cell = (this->scroll_y + ty) * mw + this->scroll_x + tx;

            if (ty >= 0 && ty < this->view_tiles_y + 4 && tx >= 0 && tx < this->view_tiles_x) {
                int32_t cell = this->view_tiles_x * ty + tx;
                CGameObject* corpse = this->grid_corpses[cell];
                CGameObject* pack = this->grid_backpacks[cell];
                CGameObject* unit = this->grid_units[cell];
                CGameObject* air = this->grid_layer3[cell];
                CGameObject* st = this->grid_structures[cell];

                if (corpse != nullptr) {
                    corpse->DrawShadow(tx, ty, light_level);
                    corpse->Draw(tx, ty, light_level);
                }
                if (pack != nullptr) {
                    pack->DrawShadow(tx, ty, light_level);
                    pack->Draw(tx, ty, light_level);
                }
                if (st != nullptr) {
                    st->Draw(tx, ty, light_level);
                }
                if (unit != nullptr) {
                    UnitInfo* uinfo = g_UnitInfos[unit->type_id];
                    RECT rc = { uinfo->selection_x1, uinfo->selection_y1, uinfo->selection_x2, uinfo->selection_y2 };
                    ::OffsetRect(&rc,
                                 unit->screen_center_x - uinfo->center_x,
                                 unit->screen_center_y - uinfo->center_y - unit->altitude - unit->z);
                    this->hit_rects.SetAtGrow(this->hit_count, rc);
                    this->hit_ids.SetAtGrow(this->hit_count, unit->id);
                    this->hit_count++;
                    unit->DrawShadow(tx, ty, light_level);
                    unit->Draw(tx, ty, light_level);
                }
                if (air != nullptr) {
                    UnitInfo* uinfo = g_UnitInfos[air->type_id];
                    RECT rc = { uinfo->selection_x1, uinfo->selection_y1, uinfo->selection_x2, uinfo->selection_y2 };
                    ::OffsetRect(&rc,
                                 air->screen_center_x - uinfo->center_x,
                                 air->screen_center_y - uinfo->center_y - air->altitude - air->z);
                    this->hit_rects.SetAtGrow(this->hit_count, rc);
                    this->hit_ids.SetAtGrow(this->hit_count, air->id);
                    this->hit_count++;
                    air->DrawShadow(tx, ty, light_level);
                    air->Draw(tx, ty, light_level);
                }
            }

            uint8_t obj_val = objects[map_cell];
            if (obj_val != 0) {
                double sun_rad = static_cast<double>(map->sun_angle) * 0.017453292519943295;
                int32_t shadow_skew = static_cast<int32_t>(std::tan(sun_rad) * 256.0);
                int32_t base_h = this->tile_heights[(this->view_tiles_x + 2) * (ty + 1) + tx + 1];

                ObjectInfo* oinfo = g_ObjectInfos[static_cast<int32_t>(obj_val) - 1];
                int32_t file_idx = oinfo->file_idx;
                int32_t frame = oinfo->sprite_idx;
                int32_t anim_len = oinfo->anim_length;

                ObjectSpriteFile* osf = g_ObjectSpriteFiles[file_idx];
                if (osf->loaded == 0) {
                    osf->Load();
                }

                int32_t sh_h = osf->sprites->GetHeight(frame);
                int32_t sh_off_x = static_cast<int32_t>(
                    static_cast<double>((sh_h / 2) + (oinfo->height / 2 - oinfo->center_y)) * std::tan(sun_rad));

                int32_t w0 = osf->sprites->GetWidth(0);
                int32_t h0 = osf->sprites->GetHeight(0);
                int32_t sh_x = px - (w0 / 2 + (oinfo->center_x - oinfo->width / 2)) - sh_off_x + 16;
                int32_t sh_y = py + (oinfo->height / 2 - oinfo->center_y - h0 / 2) - base_h + 16;

                osf->sprites->DrawShadowed(sh_x, sh_y, anim_len != 0 ? 0 : frame, 4, shadow_skew, 0);

                if (g_DrawOverlay != 0) {
                    int32_t wb0 = osf->spritesb->GetWidth(0);
                    int32_t hb0 = osf->spritesb->GetHeight(0);
                    int32_t sh_xb = px - (wb0 / 2 + (oinfo->center_x - oinfo->width / 2)) - sh_off_x + 16;
                    int32_t sh_yb = py + (oinfo->height / 2 - oinfo->center_y - hb0 / 2) - base_h + 16;
                    osf->spritesb->DrawShadowed(sh_xb, sh_yb, anim_len != 0 ? 0 : frame, 2, shadow_skew, 0);
                }

                int32_t wf = osf->sprites->GetWidth(frame);
                int32_t hf = osf->sprites->GetHeight(frame);
                int32_t dx = px - (wf / 2 + (oinfo->center_x - oinfo->width / 2)) + 16;
                int32_t dy = py + (oinfo->height / 2 - oinfo->center_y - hf / 2) - base_h + 16;
                osf->sprites->DrawWithPalette(dx, dy, frame, light_level, &osf->sprites->palette, 0);

                if (g_DrawOverlay != 0) {
                    int32_t wbf = osf->spritesb->GetWidth(frame);
                    int32_t hbf = osf->spritesb->GetHeight(frame);
                    int32_t dxb = px - (wbf / 2 + (oinfo->center_x - oinfo->width / 2)) + 16;
                    int32_t dyb = py + (oinfo->height / 2 - oinfo->center_y - hbf / 2) - base_h + 16;
                    osf->spritesb->DrawBrightened(dxb, dyb, frame, 8, 0);
                    int32_t blend_lvl = (light_level > 8) ? light_level : 8;
                    osf->spritesb->DrawWithPaletteBlend(dxb, dyb, frame, blend_lvl, &osf->sprites->palette, 0);
                }
            }
        }
    }

    // Pass 3: selection boxes & ID labels
    for (int32_t ty = 0; ty < this->view_tiles_y + 4; ++ty) {
        for (int32_t tx = this->view_tiles_x - 1; tx >= 0; --tx) {
            int32_t cell = this->view_tiles_x * ty + tx;
            int32_t h = this->tile_heights[(this->view_tiles_x + 2) * (ty + 1) + tx + 1];
            CGameObject* st = this->grid_structures[cell];
            CGameObject* unit = this->grid_units[cell];
            CGameObject* air = this->grid_layer3[cell];

            if (st != nullptr) {
                if (st->field_7e != 0) {
                    st->DrawSelection(tx, ty, h);
                }
                if (g_ShowIdLabels != 0) {
                    st->DrawIdLabel(0, 0);
                }
            }
            if (unit != nullptr) {
                if (unit->field_7e != 0) {
                    unit->DrawSelection(tx, ty, h);
                }
                if (g_ShowIdLabels != 0) {
                    unit->DrawIdLabel(0, 0);
                }
            }
            if (air != nullptr) {
                if (air->field_7e != 0) {
                    air->DrawSelection(tx, ty, h);
                }
                if (g_ShowIdLabels != 0) {
                    air->DrawIdLabel(0, 0);
                }
            }
        }
    }
}

// editor: 41bb00
void CMapEditorView::OnDraw(CDC* pDC) {
#ifdef A2EDITOR_PATCH
    CMapEditorDoc* doc = this->GetDocument();
    if (doc == nullptr || doc->map_data == nullptr) {
        return;
    }

    ::GetClientRect(this->m_hWnd, &g_ViewClientRect);
    int32_t client_w = g_ViewClientRect.right - g_ViewClientRect.left;
    int32_t client_h = g_ViewClientRect.bottom - g_ViewClientRect.top;
    if (client_w <= 0 || client_h <= 0) {
        return;
    }

    // Reserve +32px right margin so DrawFlatTile/DrawSlopeTile render the rightmost
    // partial tile cleanly without clipping it off or overflowing the row buffer.
    int32_t buf_w = client_w + 32;
    int32_t buf_h = client_h;
    if (this->sw_buf_w != buf_w || this->sw_buf_h != buf_h) {
        this->sw_buf_w = buf_w;
        this->sw_buf_h = buf_h;
        this->sw_backbuf.resize(static_cast<size_t>(buf_w) * static_cast<size_t>(buf_h));
    }
    std::memset(this->sw_backbuf.data(), 0, this->sw_backbuf.size() * sizeof(uint16_t));

    std::memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
    g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
    g_selDrawBitmap.dwWidth = static_cast<DWORD>(buf_w);
    g_selDrawBitmap.dwHeight = static_cast<DWORD>(buf_h);
    g_selDrawBitmap.lPitch = buf_w * 2;
    g_selDrawBitmap.lpSurface = this->sw_backbuf.data();

    SetClipRect(0, 0, buf_w, buf_h);

    this->ComputeTileHeights();
    this->RegisterEntitiesOnGrid();
    this->DrawTerrain();
    this->DrawEntities();

    RECT clip_rc = {};
    pDC->GetClipBox(&clip_rc);
    if (clip_rc.right <= clip_rc.left || clip_rc.bottom <= clip_rc.top) {
        clip_rc = g_ViewClientRect;
    }
    PresentRgb565ToDC(pDC->m_hDC, this->sw_backbuf.data(), buf_w, client_w, client_h, clip_rc);

    if (g_ShowMiniMap != 0 && g_MiniMapWnd.m_hWnd != nullptr) {
        ::RedrawWindow(g_MiniMapWnd.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
#else
    if (this->back_surface == nullptr || this->primary_surface == nullptr) {
        return;
    }

    std::memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
    g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);

    MapData* map = this->GetDocument()->map_data;
    int32_t max_w = (map->width - 16) * 32;
    int32_t max_h = (map->height - 16) * 32;

    this->back_surface->Lock(nullptr, &g_selDrawBitmap, DDLOCK_WAIT, nullptr);
    this->ComputeTileHeights();
    this->RegisterEntitiesOnGrid();
    this->DrawTerrain();
    this->DrawEntities();
    this->back_surface->Unlock(g_selDrawBitmap.lpSurface);

    ::GetClientRect(this->m_hWnd, &g_ViewClientRect);

    RECT clip_rc = {};
    pDC->GetClipBox(&clip_rc);
    if (clip_rc.right > max_w) {
        clip_rc.right = max_w;
    }
    if (clip_rc.bottom > max_h) {
        clip_rc.bottom = max_h;
    }
    SetClipRect(0, 0, clip_rc.right + 32, clip_rc.bottom);

    RECT src_rc = clip_rc;
    RECT dst_rc = clip_rc;
    this->ClientToScreen(&dst_rc);
    this->primary_surface->Blt(&dst_rc, this->back_surface, &src_rc, DDBLT_WAIT, nullptr);
    if (this->primary_surface->IsLost() == DDERR_SURFACELOST) {
        this->primary_surface->Restore();
    }

    if (g_ShowMiniMap != 0 && g_MiniMapWnd.m_hWnd != nullptr) {
        ::RedrawWindow(g_MiniMapWnd.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
#endif
}

// editor: 41bc50
void CMapEditorView::OnSize(UINT nType, int cx, int cy) {
    int32_t tiles_x = cx / 32;
    if ((cx % 32) != 0) {
        tiles_x++;
    }
    if (tiles_x == 0) {
        tiles_x = 1;
    }

    int32_t tiles_y = cy / 32;
    if ((cy % 32) != 0) {
        tiles_y++;
    }
    if (tiles_y == 0) {
        tiles_y = 1;
    }

    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = (doc != nullptr) ? doc->map_data : nullptr;
    if (map != nullptr) {
        int32_t vis_w = map->width - 16;
        int32_t vis_h = map->height - 16;

        if (tiles_x < (vis_w - this->scroll_x) + 8) {
            this->ShowScrollBar(SB_HORZ, TRUE);
            this->SetScrollRange(SB_HORZ, 0, vis_w - tiles_x, FALSE);
            this->SetScrollPos(SB_HORZ, this->scroll_x - 8, TRUE);
            vis_w = tiles_x;
        } else if (tiles_x < vis_w) {
            this->scroll_x = (vis_w - tiles_x) + 8;
            this->SetScrollRange(SB_HORZ, 0, vis_w - tiles_x, FALSE);
            this->SetScrollPos(SB_HORZ, this->scroll_x - 8, TRUE);
            vis_w = tiles_x;
        } else {
            this->ShowScrollBar(SB_HORZ, FALSE);
            this->scroll_x = 8;
        }

        if (tiles_y < (vis_h - this->scroll_y) + 8) {
            this->ShowScrollBar(SB_VERT, TRUE);
            this->SetScrollRange(SB_VERT, 0, vis_h - tiles_y, FALSE);
            this->SetScrollPos(SB_VERT, this->scroll_y - 8, TRUE);
            vis_h = tiles_y;
        } else if (tiles_y < vis_h) {
            this->scroll_y = (vis_h - tiles_y) + 8;
            this->SetScrollRange(SB_VERT, 0, vis_h - tiles_y, FALSE);
            this->SetScrollPos(SB_VERT, this->scroll_y - 8, TRUE);
            vis_h = tiles_y;
        } else {
            this->ShowScrollBar(SB_VERT, FALSE);
            this->scroll_y = 8;
        }

        this->view_tiles_y = vis_h;
        this->view_tiles_x = vis_w;
        int32_t cell_count = (vis_h + 4) * vis_w;
        int32_t vert_count = (vis_h + 5) * (vis_w + 1);

        delete[] this->screen_y_grid;
        this->screen_y_grid = new int32_t[vert_count];
        delete[] this->tile_min_y;
        this->tile_min_y = new int32_t[cell_count];
        delete[] this->tile_max_y;
        this->tile_max_y = new int32_t[cell_count];
        delete[] this->tile_heights;
        this->tile_heights = new int32_t[(this->view_tiles_y + 6) * (this->view_tiles_x + 2)];

        std::free(this->grid_units);
        this->grid_units = static_cast<CGameObject**>(std::malloc(cell_count * sizeof(CGameObject*)));
        std::free(this->grid_layer3);
        this->grid_layer3 = static_cast<CGameObject**>(std::malloc(cell_count * sizeof(CGameObject*)));
        std::free(this->grid_structures);
        this->grid_structures = static_cast<CGameObject**>(std::malloc(cell_count * sizeof(CGameObject*)));
        std::free(this->grid_backpacks);
        this->grid_backpacks = static_cast<CGameObject**>(std::malloc(cell_count * sizeof(CGameObject*)));
        std::free(this->grid_corpses);
        this->grid_corpses = static_cast<CGameObject**>(std::malloc(cell_count * sizeof(CGameObject*)));

        this->grid_bytes = cell_count * 4;
        this->screen_y_bytes = vert_count * 4;
        ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }

    CView::OnSize(nType, cx, cy);
}

// editor: 41bf70
BOOL CMapEditorView::Create(LPCTSTR /*lpszClassName*/, LPCTSTR lpszWindowName, DWORD dwStyle,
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
        SetClipRect(0, 0, 512, 512);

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

#ifdef A2EDITOR_PATCH
BOOL CMapEditorView::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt) {
    CMapEditorDoc* doc = this->GetDocument();
    if (doc == nullptr || doc->map_data == nullptr || zDelta == 0) {
        return CView::OnMouseWheel(nFlags, zDelta, pt);
    }

    int32_t step = -(static_cast<int32_t>(zDelta) / WHEEL_DELTA) * 3;
    if (step == 0) {
        step = (zDelta > 0) ? -1 : 1;
    }

    MapData* map = doc->map_data;
    int32_t vis_w = map->width - 16;
    int32_t vis_h = map->height - 16;
    bool moved = false;

    if ((nFlags & MK_SHIFT) != 0) {
        int32_t max_pos = (std::max)(vis_w - this->view_tiles_x, 0);
        int32_t cur = this->scroll_x - 8;
        int32_t next = (std::max)(0, (std::min)(cur + step, max_pos));
        if (next != cur) {
            this->scroll_x = next + 8;
            this->SetScrollPos(SB_HORZ, next, TRUE);
            moved = true;
        }
    } else {
        int32_t max_pos = (std::max)(vis_h - this->view_tiles_y, 0);
        int32_t cur = this->scroll_y - 8;
        int32_t next = (std::max)(0, (std::min)(cur + step, max_pos));
        if (next != cur) {
            this->scroll_y = next + 8;
            this->SetScrollPos(SB_VERT, next, TRUE);
            moved = true;
        }
    }

    if (moved) {
        ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        if (g_ShowMiniMap != 0 && g_MiniMapWnd.m_hWnd != nullptr) {
            g_MiniMapWnd.Redraw();
        }
    }
    return TRUE;
}

void CMapEditorView::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags) {
    if (nChar == 'R' &&
        (::GetKeyState(VK_CONTROL) & 0x8000) == 0 &&
        (::GetKeyState(VK_SHIFT) & 0x8000) == 0 &&
        (::GetKeyState(VK_MENU) & 0x8000) == 0) {
        CMapEditorDoc* doc = this->GetDocument();
        MapData* map = (doc != nullptr) ? doc->map_data : nullptr;
        if (map != nullptr) {
            CPoint pt;
            ::GetCursorPos(&pt);
            this->ScreenToClient(&pt);
            CRect client_rc;
            this->GetClientRect(&client_rc);
            if (client_rc.PtInRect(pt)) {
                CGameObject* target = nullptr;
                int32_t tx = (pt.x / 32) + this->scroll_x;
                int32_t ty = this->HitTestTileY(pt.x, pt.y) + this->scroll_y;
                uint32_t key = map->FindObjectAtTile(tx, ty);
                if (key != 0) {
                    CGameObject* obj = LookupObjectByKey(map, key);
                    if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                        target = obj;
                    }
                }
                if (target == nullptr) {
                    for (int32_t i = this->hit_count - 1; i >= 0; --i) {
                        if (::PtInRect(&this->hit_rects[i], pt)) {
                            CGameObject* obj = LookupObjectByKey(map, this->hit_ids[i]);
                            if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                                target = obj;
                                break;
                            }
                        }
                    }
                }
                if (target != nullptr) {
                    SaveUndoSnapshot(doc);
                    int32_t step = 1;
                    if (target->type_id >= 0 && target->type_id < g_UnitInfos.GetSize() &&
                        g_UnitInfos[target->type_id] != nullptr &&
                        g_UnitInfos[target->type_id]->idle_phases != 0) {
                        step = 2;
                    }
                    target->angle = (target->angle + step) & 15;
                    doc->SetModifiedFlag(TRUE);
                    doc->UpdateAllViews(nullptr, 0, nullptr);
                    return;
                }
            }
        }
    }
    CView::OnKeyDown(nChar, nRepCnt, nFlags);
}
#endif

// editor: 41c100
void CMapEditorView::OnMapProps() {
    CMapEditorDoc* doc = this->GetDocument();
    CMapPropsDlg dlg;
    dlg.LoadFromMap(doc->map_data);
    if (dlg.DoModal() == IDOK) {
        if (g_ShowTimeOfDay == 0) {
            doc->map_data->RecalcLighting(0, 0, 0, 0);
        } else {
            UpdateTimeOfDay(doc->map_data->time_in_minutes);
            doc->map_data->RecalcLighting(0, 0, 0, 0);
            ReloadAllPalettes();
        }
        doc->SetModifiedFlag(TRUE);
    }
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 41c220
void CMapEditorView::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar) {
    bool moved = false;
    int min_pos = 0;
    int max_pos = 0;
    this->GetScrollRange(SB_HORZ, &min_pos, &max_pos);
    int cur = this->GetScrollPos(SB_HORZ);

    switch (nSBCode) {
    case SB_LINELEFT:
        if (this->scroll_x >= 9) {
            cur--;
            this->scroll_x--;
            moved = true;
        }
        break;
    case SB_LINERIGHT:
        if (cur < max_pos) {
            cur++;
            this->scroll_x++;
            moved = true;
        }
        break;
    case SB_PAGELEFT:
        if (this->scroll_x > this->view_tiles_x + 6) {
            cur += 2 - this->view_tiles_x;
            this->scroll_x = this->scroll_x - this->view_tiles_x + 2;
        } else {
            cur = 0;
            this->scroll_x = 8;
        }
        moved = true;
        break;
    case SB_PAGERIGHT:
        if (cur < (max_pos - this->view_tiles_x) + 2) {
            cur += this->view_tiles_x - 2;
            this->scroll_x += this->view_tiles_x - 2;
        } else {
            this->scroll_x = max_pos + 8;
            cur = max_pos;
        }
        moved = true;
        break;
    case SB_THUMBPOSITION:
    case SB_THUMBTRACK:
        this->scroll_x = static_cast<int32_t>(nPos) + 8;
        cur = static_cast<int>(nPos);
        moved = true;
        break;
    default:
        break;
    }

    CView::OnHScroll(nSBCode, nPos, pScrollBar);
    if (moved) {
        this->SetScrollPos(SB_HORZ, cur, TRUE);
        ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
}

// editor: 41c340
void CMapEditorView::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar) {
    bool moved = false;
    int min_pos = 0;
    int max_pos = 0;
    this->GetScrollRange(SB_VERT, &min_pos, &max_pos);
    int cur = this->GetScrollPos(SB_VERT);

    switch (nSBCode) {
    case SB_LINEUP:
        if (this->scroll_y >= 9) {
            cur--;
            this->scroll_y--;
            moved = true;
        }
        break;
    case SB_LINEDOWN:
        if (cur < max_pos) {
            cur++;
            this->scroll_y++;
            moved = true;
        }
        break;
    case SB_PAGEUP:
        if (this->scroll_y > this->view_tiles_y + 6) {
            cur += 2 - this->view_tiles_y;
            this->scroll_y = this->scroll_y - this->view_tiles_y + 2;
        } else {
            cur = 0;
            this->scroll_y = 8;
        }
        moved = true;
        break;
    case SB_PAGEDOWN:
        if (cur < (max_pos - this->view_tiles_y) + 2) {
            cur += this->view_tiles_y - 2;
            this->scroll_y += this->view_tiles_y - 2;
        } else {
            this->scroll_y = max_pos + 8;
            cur = max_pos;
        }
        moved = true;
        break;
    case SB_THUMBPOSITION:
    case SB_THUMBTRACK:
        this->scroll_y = static_cast<int32_t>(nPos) + 8;
        cur = static_cast<int>(nPos);
        moved = true;
        break;
    default:
        break;
    }

    CView::OnVScroll(nSBCode, nPos, pScrollBar);
    if (moved) {
        this->SetScrollPos(SB_VERT, cur, TRUE);
        ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
}

// editor: 41c460
void CMapEditorView::OnInitialUpdate() {
    CView::OnInitialUpdate();
    this->OnSize(0, 0x180, 0x180);
}

// editor: 41c480
int32_t CMapEditorView::HitTestTileY(int32_t px, int32_t py) {
    int32_t max_rows = this->view_tiles_y + 4;
    int32_t col = px >> 5;
    int32_t sub_x = px & 0x1F;
    int32_t row_w = this->view_tiles_x + 1;

#ifdef A2EDITOR_PATCH
    if (col < 0 || col >= this->view_tiles_x || this->view_tiles_y <= 0) {
        return (std::max)(0, (std::min)(py >> 5, (std::max)(this->view_tiles_y - 1, 0)));
    }
#endif

    for (int32_t row = 0; row < max_rows; ++row) {
        int32_t cell = row * this->view_tiles_x + col;
        if (this->tile_min_y[cell] <= py && py <= this->tile_max_y[cell]) {
            int32_t v0 = row * row_w + col;
            int32_t v1 = (row + 1) * row_w + col;
            int32_t top_y = ((this->screen_y_grid[v0 + 1] - this->screen_y_grid[v0]) * sub_x) / 32 + this->screen_y_grid[v0];
            int32_t bot_y = ((this->screen_y_grid[v1 + 1] - this->screen_y_grid[v1]) * sub_x) / 32 + this->screen_y_grid[v1];
            if (top_y <= py && py <= bot_y) {
                return row;
            }
        }
    }
#ifdef A2EDITOR_PATCH
    return (std::max)(0, (std::min)(py >> 5, (std::max)(this->view_tiles_y - 1, 0)));
#else
    return py;
#endif
}

// editor: 41c580
void CMapEditorView::OnMouseMove(UINT nFlags, CPoint point) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    g_LastMouseX = point.x;
    g_LastMouseY = point.y;

    HCURSOR cursor = nullptr;
    switch (g_ActiveTool) {
    case 0x8007:
        cursor = g_CursorHeightUp;
        break;
    case 0x8008:
        cursor = g_CursorHeightDown;
        break;
    case 0x8009:
        cursor = g_CursorTerrain;
        break;
    case 0x8025:
        cursor = g_CursorTileVar;
        break;
    case 0x8028:
        cursor = g_CursorObject;
        break;
    case 0x8032:
        cursor = g_CursorSelect;
        break;
    case 0x8043:
        cursor = g_CursorStruct;
        break;
    case 0x8049:
        cursor = g_CursorBridge;
        break;
    case 0x804A:
        cursor = g_CursorUnit;
        break;
    case 0x8052:
        cursor = g_CursorEffect;
        break;
    case 0x8053:
        cursor = g_CursorSack;
        break;
    case 0x8067:
        cursor = g_CursorMusic;
        break;
    case 0xE125:
        cursor = g_CursorMiniMap;
        break;
    default:
        break;
    }
    if (cursor != nullptr) {
        ::SetCursor(cursor);
    }

    int32_t tx = (point.x / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(point.x, point.y) + this->scroll_y;
    uint32_t hit_id = map->FindObjectAtTile(tx, ty);

    char status_buf[256];
    if (hit_id == 0) {
        std::sprintf(status_buf, "    x = %d, y = %d                  ", tx, ty);
    } else {
        std::sprintf(status_buf, "    x = %d, y = %d, ID = %d         ", tx, ty, hit_id);
    }
    if (main_frame != nullptr) {
        main_frame->m_wndStatusBar.SetPaneText(0, status_buf, TRUE);
    }

    if (g_MouseDownButton != 0) {
        if (nFlags == MK_RBUTTON) {
            if (g_ActiveTool == 0x8008) {
                int8_t h = map->GetHeight(g_LastTileX, g_LastTileY);
                doc->SetModifiedFlag(TRUE);
                map->SetHeight(tx, ty, h);
                g_BrushRadius = 2;
                map->SmoothHeights(tx, ty);
                if (g_FlattenUnderStruct != 0) {
                    map->FlattenStructuresNear(tx, ty);
                }
                map->RecalcLighting(tx - 2, ty - 6, tx + 2, ty + 6);
                map->CopyLightToDyn();
                doc->UpdateAllViews(nullptr, 0, nullptr);
                g_DragHeightActive = 0;
            } else if (g_ActiveTool == 0x8009) {
                if (g_DragTerrainFirst != 0 || tx != g_LastTileX || ty != g_LastTileY) {
                    uint16_t cur_tile = map->GetTile(tx, ty);
                    uint16_t new_tile = ((cur_tile & 0x2000) == 0) ? static_cast<uint16_t>(cur_tile | 0x2000)
                                                                   : static_cast<uint16_t>(cur_tile & 0xDFFF);
                    map->SetTile(tx, ty, new_tile);
                    doc->SetModifiedFlag(TRUE);
                    doc->UpdateAllViews(nullptr, 0, nullptr);
                    g_DragTerrainFirst = 0;
                    g_LastTileX = tx;
                    g_LastTileY = ty;
                }
            } else if (g_ActiveTool == 0x8049 && g_DragTerrainFirst != 0 && g_ActiveBridge != nullptr) {
                int32_t bw = tx - (g_ActiveBridge->x / 256) + 1;
                int32_t bh = ty - (g_ActiveBridge->y / 256) + 1;
                if (bw < 2) {
                    bw = 2;
                }
                if (bh < 2) {
                    bh = 2;
                }
                g_ActiveBridge->SetBridgeSize(bw, bh);
                doc->UpdateAllViews(nullptr, 0, nullptr);
            }
        } else if (nFlags == MK_LBUTTON) {
            g_DragHeightActive = 0;
            bool need_update = false;

            switch (g_ActiveTool) {
            case 0x8007:
                if (tx != g_LastTileX || ty != g_LastTileY) {
                    map->CycleTileVariant(tx, ty);
                    doc->SetModifiedFlag(TRUE);
                    need_update = true;
                }
                break;
            case 0x8008: {
                std::memcpy(map->heights, doc->undo_map_data->heights,
                            static_cast<size_t>(map->width) * static_cast<size_t>(map->height));
                int32_t dy = g_MouseDownY - point.y;
                int32_t base_h = static_cast<int32_t>(map->GetHeight(g_LastTileX, g_LastTileY));
                int32_t nh = base_h + dy;
                int8_t clamped_h = (nh >= 128) ? 127 : ((nh < 0) ? 0 : static_cast<int8_t>(nh));
                doc->SetModifiedFlag(TRUE);
                map->SetHeight(g_LastTileX, g_LastTileY, clamped_h);
                int32_t rad = std::abs(g_MouseDownX - point.x) / 32;
                if (rad < 1) {
                    rad = 1;
                }
                g_BrushRadius = rad;
                if (g_BrushRadius > g_MaxDragRadius) {
                    g_MaxDragRadius = g_BrushRadius;
                }
                map->SmoothHeights(g_LastTileX, g_LastTileY);
                if (g_FlattenUnderStruct != 0) {
                    map->FlattenStructuresNear(g_LastTileX, g_LastTileY);
                }
                if (dy != 0) {
                    map->RecalcLighting(g_LastTileX - g_MaxDragRadius - 1, g_LastTileY - g_MaxDragRadius - 4,
                                        g_LastTileX + g_MaxDragRadius + 1, g_LastTileY + g_MaxDragRadius + 4);
                    g_MaxDragRadius = g_BrushRadius;
                    map->CopyLightToDyn();
                    need_update = true;
                }
                break;
            }
            case 0x8009:
                if (tx != g_LastTileX || ty != g_LastTileY) {
                    map->SetTile(tx, ty, TerrainBrushToTileId(g_ActiveTerrainTile));
                    doc->SetModifiedFlag(TRUE);
                    map->AutoTile(tx, ty);
                    need_update = true;
                }
                break;
            case 0x8025:
                if (tx != g_LastTileX || ty != g_LastTileY) {
                    map->ApplyRoadPattern(tx, ty);
                    doc->SetModifiedFlag(TRUE);
                    need_update = true;
                }
                break;
            case 0x8028:
                if (g_DragTerrainFirst != 0 && (tx != g_LastTileX || ty != g_LastTileY)) {
                    map->SetObject(tx, ty, g_SelectedObjectId);
                    doc->SetModifiedFlag(TRUE);
                    need_update = true;
                }
                break;
            case 0x8043:
                if (g_DraggedObjKey != 0) {
                    CGameObject* obj = LookupObjectByKey(map, g_DraggedObjKey);
                    if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                        int32_t nx = (tx - g_DragOffsetX) * 256 + 128;
                        int32_t ny = (ty - g_DragOffsetY) * 256 + 128;
                        if (obj->x != nx || obj->y != ny) {
                            g_DraggedObjMoved = 1;
                            obj->x = nx;
                            obj->y = ny;
                            obj->draw_x = nx;
                            obj->draw_y = ny;
                            map->UpdateOccupancyFlags(1);
                            doc->SetModifiedFlag(TRUE);
                            need_update = true;
                        }
                    }
                }
                break;
            case 0x8049:
                if (g_DragTerrainFirst != 0 && g_ActiveBridge != nullptr) {
                    int32_t bw = ((point.x - g_MouseDownX) / 32) + 1;
                    int32_t bh = ((point.y - g_MouseDownY) / 32) + 1;
                    if (bw < 2) {
                        bw = 2;
                    }
                    if (bh < 2) {
                        bh = 2;
                    }
                    g_ActiveBridge->SetBridgeSize(bw, bh);
                    need_update = true;
                }
                break;
            case 0x804A:
                if (g_DraggedObjKey != 0) {
                    CGameObject* obj = LookupObjectByKey(map, g_DraggedObjKey);
                    if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                        int32_t nx = tx * 256 + 128;
                        int32_t ny = ty * 256 + 128;
                        if (obj->x != nx || obj->y != ny) {
                            g_DraggedObjMoved = 1;
                            obj->x = nx;
                            obj->y = ny;
                            obj->draw_x = nx;
                            obj->draw_y = ny;
                            map->UpdateOccupancyFlags(1);
                            doc->SetModifiedFlag(TRUE);
                            need_update = true;
                        }
                    }
                }
                break;
            default:
                break;
            }

            if (need_update) {
                doc->UpdateAllViews(nullptr, 0, nullptr);
            }
        }
    }

    CView::OnMouseMove(nFlags, point);
}

// editor: 41cf00
void CMapEditorView::OnRButtonDown(UINT nFlags, CPoint point) {
    CMapEditorDoc* doc = this->GetDocument();
    SaveUndoSnapshot(doc);

    g_MouseDownButton = 1;
    int32_t tx = (point.x / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(point.x, point.y) + this->scroll_y;
    g_LastTileX = tx;
    g_LastTileY = ty;
    g_DragTerrainFirst = 1;
    g_MouseDownX = point.x;
    g_MouseDownY = point.y;

    if (g_ActiveTool == 0x8049) {
        g_ActiveBridge = nullptr;
        uint32_t key = doc->map_data->FindObjectAtTile(tx, ty);
        if (key != 0) {
            CGameObject* obj = LookupObjectByKey(doc->map_data, key);
            if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CBridge))) {
                g_ActiveBridge = static_cast<CBridge*>(obj);
            }
        }
    }

    g_DragTerrainFirst = 1;
    CView::OnRButtonDown(nFlags, point);
}

// editor: 41d090
void CMapEditorView::OnLButtonDblClk(UINT nFlags, CPoint point) {
    CView::OnLButtonDblClk(nFlags, point);
}

// editor: 41d0a0
void CMapEditorView::OnRButtonUp(UINT nFlags, CPoint point) {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    g_MouseDownButton = 0;
    g_DragHeightActive = 0;

    int32_t tx = (point.x / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(point.x, point.y) + this->scroll_y;

    if (g_ActiveTool == 0x804A) {
        uint32_t key = map->FindObjectAtTile(tx, ty);
        if (key == 0) {
            if (g_CurrentUnitTemplate != nullptr && g_MonsterTemplates.GetSize() > 0) {
                MonsterTemplate* mt = g_MonsterTemplates[0];
                g_CurrentUnitTemplate->angle = 0;
                g_CurrentUnitTemplate->field_170 = mt->server_id;
                g_CurrentUnitTemplate->type_id = mt->type_id;
                g_CurrentUnitTemplate->face = mt->face;
                g_CurrentUnitTemplate->hp = -1;
                g_CurrentUnitTemplate->max_hp = -1;
                g_CurrentUnitTemplate->field_192 = mt->vision;
                g_CurrentUnitTemplate->player = nullptr;
                g_CurrentUnitTemplate->group_id = 0;
                g_CurrentUnitTemplate->field_e2 = -1;
                g_CurrentUnitTemplate->unit_flags = 0;
                g_CurrentUnitTemplate->field_16c = 0;
                g_CurrentUnitTemplate->id = static_cast<uint16_t>(map->FindFreeId());
                ShowUnitBarForMap(map);
            }
        } else {
            CGameObject* obj = LookupObjectByKey(map, key);
            if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                delete g_CurrentUnitTemplate;
                g_CurrentUnitTemplate = new CUnit(*static_cast<CUnit*>(obj));
                if (g_CurrentUnitTemplate->field_170 == 0) {
                    if (g_CurrentUnitTemplate->type_id < 0x40) {
                        g_CurrentUnitTemplate->unit_flags |= 0x10;
                        int32_t idx = 0;
                        for (; idx < g_HumanTemplates.GetSize(); ++idx) {
                            if (g_HumanTemplates[idx]->type_id == g_CurrentUnitTemplate->type_id &&
                                g_HumanTemplates[idx]->server_id >= 100) {
                                break;
                            }
                        }
                        if (idx < g_HumanTemplates.GetSize() &&
                            g_HumanTemplates[idx]->type_id == g_CurrentUnitTemplate->type_id) {
                            g_CurrentUnitTemplate->field_170 = g_HumanTemplates[idx]->server_id;
                        } else if (g_HumanTemplates.GetSize() > 0) {
                            g_CurrentUnitTemplate->field_170 = g_HumanTemplates[0]->server_id;
                        }
                    } else {
                        g_CurrentUnitTemplate->unit_flags = 0;
                        int32_t idx = 0;
                        for (; idx < g_MonsterTemplates.GetSize(); ++idx) {
                            if (g_MonsterTemplates[idx]->type_id == g_CurrentUnitTemplate->type_id &&
                                g_MonsterTemplates[idx]->server_id >= 100) {
                                break;
                            }
                        }
                        if (idx < g_MonsterTemplates.GetSize() &&
                            g_MonsterTemplates[idx]->type_id == g_CurrentUnitTemplate->type_id) {
                            g_CurrentUnitTemplate->field_170 = g_MonsterTemplates[idx]->server_id;
                        } else if (g_MonsterTemplates.GetSize() > 0) {
                            g_CurrentUnitTemplate->field_170 = g_MonsterTemplates[0]->server_id;
                        }
                    }
                }
                ShowUnitBarForMap(map);
                g_MiniMapWnd.RebuildMiniMap();
                doc->UpdateAllViews(nullptr, 0, nullptr);
            }
        }
        g_MouseDownButton = 0;
        g_DragTerrainFirst = 0;
    } else if (g_ActiveTool == 0x8052) {
        uint32_t key = map->FindObjectAtTile(tx, ty);
        if (key != 0) {
            CGameObject* obj = LookupObjectByKey(map, key);
            if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                CSackPropsDlg dlg;
                if (obj->field_e2 == -1) {
                    SackData* sack = new SackData();
                    sack->owner_id = obj->id;
                    dlg.sack_ptr = sack;
                    dlg.effects_ptr = &map->effects;
                    if (dlg.DoModal() == IDOK) {
                        int32_t idx = map->sacks.Add(sack);
                        obj->field_e2 = idx;
                    } else {
                        delete sack;
                    }
                } else {
                    dlg.effects_ptr = &map->effects;
                    dlg.sack_ptr = map->sacks[obj->field_e2];
                    dlg.DoModal();
                }
                doc->SetModifiedFlag(TRUE);
            }
        }
    } else if (g_ActiveTool == 0x8053) {
        uint32_t key = map->FindObjectAtTile(tx, ty);
        CGameObject* obj = (key != 0) ? LookupObjectByKey(map, key) : nullptr;
        if (obj != nullptr) {
            if (obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                CUnitEffectDlg dlg;
                dlg.owner_id = obj->id;
                dlg.effects_ptr = &map->effects;
                dlg.tile_x = static_cast<uint32_t>(tx);
                dlg.tile_y = ty;
                dlg.DoModal();
            }
            if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                CStructEffectDlg dlg;
                dlg.owner_id = obj->id;
                dlg.effects_ptr = &map->effects;
                dlg.tile_x = static_cast<uint32_t>(tx);
                dlg.tile_y = ty;
                dlg.DoModal();
            }
        } else {
            CTileEffectDlg dlg;
            dlg.effects_ptr = &map->effects;
            dlg.owner_id = 0;
            dlg.tile_x = static_cast<uint32_t>(tx);
            dlg.tile_y = ty;
            dlg.DoModal();
        }
        doc->SetModifiedFlag(TRUE);
        doc->UpdateAllViews(nullptr, 0, nullptr);
    } else if (g_ActiveTool == 0xE125) {
        g_ActiveTool = g_PrevActiveTool;
    } else {
        switch (g_ActiveTool) {
        case 0x8009:
            if (g_DragTerrainFirst != 0) {
                uint16_t tile = map->GetTile(tx, ty);
                uint16_t ntile = ((tile & 0x2000) == 0) ? static_cast<uint16_t>(tile | 0x2000)
                                                        : static_cast<uint16_t>(tile & 0xDFFF);
                map->SetTile(tx, ty, ntile);
                doc->SetModifiedFlag(TRUE);
                doc->UpdateAllViews(nullptr, 0, nullptr);
                g_DragTerrainFirst = 0;
            }
            break;
        case 0x8028: {
            uint8_t picked = map->GetObject(g_LastTileX, g_LastTileY);
            if (picked != 0) {
                g_SelectedObjectId = picked;
            }
            CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
            if (main_frame != nullptr) {
                main_frame->ShowControlBar(&main_frame->m_wndObjectBar, TRUE, FALSE);
                ::RedrawWindow(main_frame->m_wndObjectBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
                main_frame->m_wndObjectBar.UpdateData(FALSE);
            }
            g_MouseDownButton = 0;
            g_DragTerrainFirst = 0;
            break;
        }
        case 0x8032:
            if (this->sel_y1 == 0) {
                g_ActiveTool = g_PrevActiveTool;
            } else {
                this->sel_x1 = 0;
                this->sel_y1 = 0;
                this->sel_x2 = 0;
                this->sel_y2 = 0;
                doc->UpdateAllViews(nullptr, 0, nullptr);
            }
            break;
        case 0x8043: {
            uint32_t key = map->FindObjectAtTile(tx, ty);
            if (key == 0) {
                g_CurrentStructTemplate.Init(0xFFFF, 1, 0, 0, 0, 0, 0, 0, 100);
                ShowStructBarForMap(map);
            } else {
                CGameObject* obj = LookupObjectByKey(map, key);
                if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                    CStructure* st = static_cast<CStructure*>(obj);
                    g_CurrentStructTemplate.x = st->x;
                    g_CurrentStructTemplate.y = st->y;
                    g_CurrentStructTemplate.id = st->id;
                    g_CurrentStructTemplate.type_id = st->type_id;
                    g_CurrentStructTemplate.player = st->player;
                    g_CurrentStructTemplate.hp = st->hp;

                    if (st->IsInn() != 0) {
                        for (int32_t i = 0; i < map->inns.GetSize(); ++i) {
                            if (map->inns[i]->struct_id == key) {
                                g_DefaultInn = *map->inns[i];
                            }
                        }
                    }
                    if (st->IsShop() != 0) {
                        for (int32_t i = 0; i < map->shops.GetSize(); ++i) {
                            if (map->shops[i]->struct_id == key) {
                                g_DefaultShop = *map->shops[i];
                            }
                        }
                    }
                    if (st->IsPointer() != 0) {
                        for (int32_t i = 0; i < map->pointers.GetSize(); ++i) {
                            if (map->pointers[i]->struct_id == key) {
                                g_DefaultPointer = *map->pointers[i];
                            }
                        }
                    }

                    ShowStructBarForMap(map);
                    g_MiniMapWnd.RebuildMiniMap();
                    map->UpdateOccupancyFlags(1);
                    doc->SetModifiedFlag(TRUE);
                    doc->UpdateAllViews(nullptr, 0, nullptr);
                }
            }
            g_MouseDownButton = 0;
            g_DragTerrainFirst = 0;
            break;
        }
        default:
            break;
        }
    }

    CView::OnRButtonUp(nFlags, point);
}

// editor: 41e090
void CMapEditorView::OnLButtonDown(UINT nFlags, CPoint point) {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    SaveUndoSnapshot(doc);

    g_MouseDownButton = 1;
    int32_t tx = (point.x / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(point.x, point.y) + this->scroll_y;
    g_LastTileX = tx;
    g_LastTileY = ty;

    switch (g_ActiveTool) {
    case 0x8008:
        g_MouseDownX = point.x;
        g_MouseDownY = point.y;
        break;
    case 0x8009:
        if ((nFlags & MK_SHIFT) == 0) {
            map->SetTile(tx, ty, TerrainBrushToTileId(g_ActiveTerrainTile));
            doc->SetModifiedFlag(TRUE);
            map->AutoTile(tx, ty);
            doc->UpdateAllViews(nullptr, 0, nullptr);
        }
        break;
    case 0x8043:
        g_DragTerrainFirst = 1;
        g_DraggedObjKey = map->FindObjectAtTile(tx, ty);
        if (g_DraggedObjKey != 0) {
            CGameObject* obj = LookupObjectByKey(map, g_DraggedObjKey);
            if (obj != nullptr) {
                g_DragOffsetX = tx - (obj->x / 256);
                g_DragOffsetY = ty - (obj->y / 256);
            }
        }
        break;
    case 0x8049:
        if ((nFlags & MK_SHIFT) == 0) {
            g_MouseDownX = point.x;
            g_MouseDownY = point.y;
            g_ActiveBridge = map->AddBridge(tx, ty, 100, map->light_dirty, 2, 3, 33);
            doc->SetModifiedFlag(TRUE);
            doc->UpdateAllViews(nullptr, 0, nullptr);
        }
        g_DragTerrainFirst = 1;
        break;
    case 0x8028:
    case 0x8053:
        g_DragTerrainFirst = 1;
        break;
    case 0x804A:
        g_DragTerrainFirst = 1;
        g_DraggedObjKey = map->FindObjectAtTile(tx, ty);
        break;
    default:
        break;
    }

    CView::OnLButtonDown(nFlags, point);
}

// editor: 41e450
void CMapEditorView::OnLButtonUp(UINT nFlags, CPoint point) {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    g_MouseDownButton = 0;
    g_DragHeightActive = 0;

    int32_t tx = (point.x / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(point.x, point.y) + this->scroll_y;
    int32_t last_tx = g_LastTileX;
    int32_t last_ty = g_LastTileY;

    if (g_ActiveTool > 0x8043) {
        if (g_ActiveTool < 0x8054) {
            if (g_ActiveTool == 0x8053) {
                if (g_DragTerrainFirst != 0) {
                    CTriggersDlg dlg;
                    dlg.map_ptr = map;
                    dlg.instances_ptr = &map->instances;
                    dlg.checks_ptr = &map->checks;
                    dlg.triggers_ptr = &map->triggers;
                    dlg.tile_x = static_cast<uint32_t>(tx);
                    dlg.tile_y = ty;

                    uint32_t key = map->FindObjectAtTile(tx, ty);
                    CGameObject* obj = (key != 0) ? LookupObjectByKey(map, key) : nullptr;
                    if (obj != nullptr) {
                        dlg.group_id = obj->group_id;
                        dlg.obj_id = obj->id;
                    } else {
                        dlg.obj_id = 0;
                        dlg.group_id = 0;
                    }
                    if (dlg.DoModal() == IDOK) {
                        doc->SetModifiedFlag(TRUE);
                        g_DragTerrainFirst = 0;
                    }
                }
            } else if (g_ActiveTool == 0x8049) {
                if ((nFlags & MK_SHIFT) != 0) {
                    map->RemoveStructureAt(tx, ty);
                }
                doc->SetModifiedFlag(TRUE);
                doc->UpdateAllViews(nullptr, 0, nullptr);
                g_DragTerrainFirst = 0;
            } else if (g_ActiveTool == 0x804A) {
                if (g_DragTerrainFirst != 0 && g_DraggedObjMoved == 0) {
                    if ((nFlags & MK_SHIFT) == 0) {
                        uint32_t key = map->FindObjectAtTile(last_tx, last_ty);
                        CGameObject* existing = (key != 0) ? LookupObjectByKey(map, key) : nullptr;
                        if (existing != nullptr && existing->IsKindOf(RUNTIME_CLASS(CUnit))) {
                            g_CurrentUnitTemplate->x = existing->x;
                            g_CurrentUnitTemplate->y = existing->y;
                            g_CurrentUnitTemplate->id = existing->id;
                            g_CurrentUnitTemplate->field_e2 = existing->field_e2;
                            map->RemoveUnitAt(last_tx, last_ty);
                            map->AddUnitFromLoad(g_CurrentUnitTemplate);
                            g_CurrentUnitTemplate = new CUnit(*g_CurrentUnitTemplate);
                        } else {
                            // Empty tile or backpack -> place new unit
                            g_CurrentUnitTemplate->x = last_tx * 256 + 128;
                            g_CurrentUnitTemplate->y = last_ty * 256 + 128;
                            if (map->max_group_id < static_cast<uint32_t>(g_CurrentUnitTemplate->group_id)) {
                                map->max_group_id = static_cast<uint32_t>(g_CurrentUnitTemplate->group_id);
                            }
                            if (g_RandomUnitAngle != 0) {
                                g_CurrentUnitTemplate->angle = (std::rand() * 15) / 0x7FFF;
                            }
                            g_CurrentUnitTemplate->id = static_cast<uint16_t>(map->FindFreeId());
                            if (g_CurrentUnitTemplate->field_e2 != -1) {
                                SackData* cloned_sack = new SackData(*map->sacks[g_CurrentUnitTemplate->field_e2]);
                                int32_t new_sack_idx = map->sacks.Add(cloned_sack);
                                g_CurrentUnitTemplate->field_e2 = new_sack_idx;
                                for (int32_t ei = 0; ei < cloned_sack->effect_indices.GetSize(); ++ei) {
                                    uint32_t eff_1based = cloned_sack->effect_indices[ei];
                                    if (eff_1based != 0) {
                                        EffectData* cloned_eff = new EffectData(*map->effects[eff_1based - 1]);
                                        int32_t new_eff_idx = map->effects.Add(cloned_eff);
                                        cloned_sack->effect_indices[ei] = static_cast<uint32_t>(new_eff_idx + 1);
                                    }
                                }
                                cloned_sack->owner_id = g_CurrentUnitTemplate->id;
                            }
                            map->AddUnit(g_CurrentUnitTemplate);
                            g_MiniMapWnd.RebuildMiniMap();
                        }
                    } else {
                        map->RemoveUnitAt(last_tx, last_ty);
                    }
                    doc->SetModifiedFlag(TRUE);
                    doc->UpdateAllViews(nullptr, 0, nullptr);
                    g_DragTerrainFirst = 0;
                }
                g_DraggedObjMoved = 0;
            } else if (g_ActiveTool == 0x8052) {
                if ((nFlags & MK_SHIFT) == 0) {
                    uint32_t key = map->FindObjectAtTile(tx, ty);
                    if (key == 0) {
                        SackData* sack = new SackData();
                        CSackPropsDlg dlg;
                        dlg.sack_ptr = sack;
                        dlg.effects_ptr = &map->effects;
                        if (dlg.DoModal() == IDOK && sack->item_ids.GetSize() > 0) {
                            uint32_t new_id = map->FindFreeId();
                            map->AddBackpack(static_cast<uint16_t>(new_id), tx, ty, sack);
                            doc->SetModifiedFlag(TRUE);
                            doc->UpdateAllViews(nullptr, 0, nullptr);
                        } else {
                            delete sack;
                        }
                    } else {
                        CGameObject* obj = LookupObjectByKey(map, key);
                        if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CBackPack))) {
                            CSackPropsDlg dlg;
                            dlg.effects_ptr = &map->effects;
                            dlg.sack_ptr = map->sacks[obj->field_e2];
                            dlg.DoModal();
                        }
                    }
                    g_DragTerrainFirst = 0;
                } else {
                    map->RemoveBackpackAt(tx, ty);
                    doc->SetModifiedFlag(TRUE);
                    doc->UpdateAllViews(nullptr, 0, nullptr);
                    g_DragTerrainFirst = 0;
                }
            }
        } else if (g_ActiveTool == 0x8067) {
            if ((nFlags & MK_SHIFT) == 0) {
                int32_t found = map->music.GetSize();
                for (int32_t i = 0; i < map->music.GetSize(); ++i) {
                    if (map->music[i]->data[0] == last_tx && map->music[i]->data[1] == last_ty) {
                        found = i;
                    }
                }
                CMusicDlg dlg;
                if (found == map->music.GetSize()) {
                    dlg.music_data[0] = last_tx;
                    dlg.music_data[1] = last_ty;
                    dlg.music_data[2] = 4;
                    dlg.music_data[3] = -1;
                    dlg.music_data[4] = -1;
                    dlg.music_data[5] = -1;
                    dlg.music_data[6] = -1;
                } else {
                    std::memcpy(dlg.music_data, map->music[found], sizeof(MusicData));
                }
                if (dlg.DoModal() == IDOK) {
                    if (found == map->music.GetSize()) {
                        MusicData* entry = new MusicData();
                        std::memcpy(entry, dlg.music_data, sizeof(MusicData));
                        map->music.Add(entry);
                    } else {
                        std::memcpy(map->music[found], dlg.music_data, sizeof(MusicData));
                    }
                    doc->SetModifiedFlag(TRUE);
                }
            } else {
                for (int32_t i = 0; i < map->music.GetSize(); ++i) {
                    if (map->music[i]->data[0] == last_tx && map->music[i]->data[1] == last_ty) {
                        map->music.RemoveAt(i);
                        doc->SetModifiedFlag(TRUE);
                        --i;
                    }
                }
            }
            doc->UpdateAllViews(nullptr, 0, nullptr);
        } else if (g_ActiveTool == 0xE125) {
            g_ActiveTool = g_PrevActiveTool;
            if (!::OpenClipboard(this->m_hWnd)) {
                AfxMessageBox("Cannot open the Clipboard");
                g_DragTerrainFirst = 0;
            } else {
                HANDLE hmem = ::GetClipboardData(this->clipboard_fmt);
                if (hmem == nullptr) {
                    AfxMessageBox("Unable to get Clipboard data");
                    ::CloseClipboard();
                    g_DragTerrainFirst = 0;
                } else {
                    CSharedFile sf(GMEM_MOVEABLE | GMEM_DDESHARE, 4096);
                    sf.SetHandle(hmem, FALSE);
                    CArchive ar(&sf, CArchive::load);
                    this->SerializeSelection(ar, 0);
                    ar.Close();
                    sf.Detach();
                    ::CloseClipboard();
                    g_DragTerrainFirst = 0;
                }
            }
        }
    } else if (g_ActiveTool == 0x8043) {
        if (g_DragTerrainFirst != 0 && g_DraggedObjMoved == 0) {
            CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
            StructureInfo* sinfo = g_StructureInfos[g_CurrentStructTemplate.type_id];
            bool area_free = true;
            uint32_t blocker_id = 0;
            for (int32_t sx = tx; sx <= tx + sinfo->tile_width && area_free; ++sx) {
                for (int32_t sy = ty; sy <= ty + sinfo->tile_height && area_free; ++sy) {
                    uint32_t found = map->FindObjectAtTile(sx, sy);
                    if (found != 0) {
                        area_free = false;
                        blocker_id = found;
                    }
                }
            }

            if (area_free) {
                g_CurrentStructTemplate.x = last_tx * 256 + 128;
                g_CurrentStructTemplate.y = last_ty * 256 + 128;
                if (main_frame != nullptr) {
                    g_CurrentStructTemplate.hp = static_cast<int16_t>(main_frame->m_wndStructBar.selected_flags_102);
                }
                g_CurrentStructTemplate.id = 0xFFFF;
                if (g_CurrentStructTemplate.player == nullptr && map->light_dirty > 0 &&
                    map->light_dirty <= map->players.GetSize()) {
                    g_CurrentStructTemplate.player = map->players[map->light_dirty - 1];
                }
                map->AddStructureFromTemplate(g_CurrentStructTemplate);
                g_MiniMapWnd.RebuildMiniMap();
            } else if ((nFlags & MK_SHIFT) == 0) {
                if (g_CurrentStructTemplate.id != static_cast<uint16_t>(blocker_id)) {
                    g_CurrentStructTemplate.x = last_tx * 256 + 128;
                    g_CurrentStructTemplate.y = last_ty * 256 + 128;
                }
                g_CurrentStructTemplate.id = static_cast<uint16_t>(blocker_id);
                if (main_frame != nullptr) {
                    g_CurrentStructTemplate.hp = static_cast<int16_t>(main_frame->m_wndStructBar.selected_flags_102);
                }
                map->RemoveStructureAt(tx, ty);
                map->AddStructureFromTemplate(g_CurrentStructTemplate);
            } else {
                map->RemoveStructureAt(tx, ty);
            }
            doc->SetModifiedFlag(TRUE);
            doc->UpdateAllViews(nullptr, 0, nullptr);
            g_DragTerrainFirst = 0;
        }
        g_DraggedObjMoved = 0;
    } else {
        switch (g_ActiveTool) {
        case 0x8007:
            map->CycleTileVariant(tx, ty);
            doc->SetModifiedFlag(TRUE);
            doc->UpdateAllViews(nullptr, 0, nullptr);
            break;
        case 0x8008:
            map->UpdateOccupancyFlags(1);
            doc->UpdateAllViews(nullptr, 0, nullptr);
            break;
        case 0x8009:
            if ((nFlags & MK_SHIFT) != 0) {
                uint32_t obj_id = map->FindObjectAtTile(tx, ty);
                uint8_t obj = map->GetObject(tx, ty);
                int8_t alt = map->GetHeight(tx, ty);
                uint16_t tile = map->GetTile(tx, ty);
                char msg[256];
                std::sprintf(msg, "Tile ID = %0x, Altitude = %d\nObject ID = %d, Structure/Unit ID = %d",
                             static_cast<unsigned int>(tile), static_cast<int>(alt),
                             static_cast<int>(obj), static_cast<int>(obj_id));
                AfxMessageBox(msg, MB_ICONINFORMATION, 0);
                g_DragHeightActive = 1;
            }
            break;
        case 0x8025:
            map->ApplyRoadPattern(tx, ty);
            doc->SetModifiedFlag(TRUE);
            doc->UpdateAllViews(nullptr, 0, nullptr);
            break;
        case 0x8028:
            if (g_DragTerrainFirst != 0) {
                uint8_t obj_id = ((nFlags & MK_SHIFT) != 0) ? 0 : g_SelectedObjectId;
                map->SetObject(tx, ty, obj_id);
                doc->SetModifiedFlag(TRUE);
                doc->UpdateAllViews(nullptr, 0, nullptr);
                g_DragTerrainFirst = 0;
            }
            break;
        case 0x8032:
            if (this->sel_y1 == 0) {
                this->sel_x1 = last_tx;
                this->sel_y1 = last_ty;
            } else {
                this->sel_x2 = last_tx;
                this->sel_y2 = last_ty;
                g_ActiveTool = g_PrevActiveTool;
                if (this->sel_y2 < this->sel_y1) {
                    std::swap(this->sel_y1, this->sel_y2);
                }
                if (this->sel_x2 < this->sel_x1) {
                    std::swap(this->sel_x1, this->sel_x2);
                }
            }
            doc->UpdateAllViews(nullptr, 0, nullptr);
            g_DragTerrainFirst = 0;
            break;
        default:
            break;
        }
    }

    CView::OnLButtonUp(nFlags, point);
}

// editor: 41f9a0
void CMapEditorView::OnToggleGrid() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        CMenu* menu = main_frame->GetMenu();
        bool enable = (this->show_grid == 0);
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x801B, enable ? MF_CHECKED : MF_UNCHECKED);
        }
        ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, 0x801D, enable ? 1 : 0);
    }
    this->show_grid = (this->show_grid == 0) ? 1 : 0;
    ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

// editor: 41fa50
void CMapEditorView::OnEditUndo() {
    CMapEditorDoc* doc = this->GetDocument();
    if (doc->undo_map_data == nullptr) {
        return;
    }

    MapData* saved = new MapData(*doc->map_data);
    delete doc->map_data;
    doc->map_data = new MapData(*doc->undo_map_data);
    delete doc->undo_map_data;
    doc->undo_map_data = new MapData(*saved);
    delete saved;

    g_DragHeightActive = 0;
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        main_frame->m_wndUnitBar.players_ptr = &doc->map_data->players;
        ::RedrawWindow(main_frame->m_wndUnitBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        main_frame->m_wndStructBar.players_ptr = &doc->map_data->players;
        ::RedrawWindow(main_frame->m_wndStructBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
    doc->map_data->RecalcLighting(0, 0, 0, 0);
    doc->map_data->CopyLightToDyn();
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 41fbe0
void CMapEditorView::OnToggleRandomTiles() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    bool enable = (g_RandomTiles == 0);
    if (main_frame != nullptr) {
        CMenu* menu = main_frame->GetMenu();
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x8023, enable ? MF_CHECKED : MF_UNCHECKED);
        }
        ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, 0x8022, enable ? 1 : 0);
    }
    g_RandomTiles = enable ? 1 : 0;
}

// editor: 41fc80
void CMapEditorView::OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView) {
    CMapEditorDoc* doc = this->GetDocument();
    CView::OnActivateView(bActivate, pActivateView, pDeactiveView);

    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (bActivate != FALSE && main_frame != nullptr) {
        CMenu* menu = main_frame->GetMenu();
        bool grid_on = (this->show_grid != 0);
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x801B, grid_on ? MF_CHECKED : MF_UNCHECKED);
        }
        ::SendMessageA(main_frame->m_wndToolsBar.m_hWnd, TB_PRESSBUTTON, 0x801D, grid_on ? 1 : 0);

        if (doc != nullptr && doc->map_data != nullptr) {
            if (g_ShowTimeOfDay != 0) {
                UpdateTimeOfDay(doc->map_data->time_in_minutes);
                doc->map_data->RecalcLighting(0, 0, 0, 0);
                ReloadAllPalettes();
            }
            main_frame->m_wndStructBar.players_ptr = &doc->map_data->players;
            main_frame->m_wndStructBar.checks_ptr = &doc->map_data->checks;
            main_frame->m_wndUnitBar.players_ptr = &doc->map_data->players;
            main_frame->m_wndUnitBar.checks_ptr = &doc->map_data->checks;
            main_frame->m_wndUnitBar.groups_ptr = &doc->map_data->groups;
        }
    }

    ::RedrawWindow(this->m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

// editor: 41fdb0
void CMapEditorView::OnToggleObjectBar() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        main_frame->ShowControlBar(&main_frame->m_wndObjectBar, TRUE, FALSE);
        ::RedrawWindow(main_frame->m_wndObjectBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        main_frame->m_wndObjectBar.UpdateData(FALSE);
    }
}

// editor: 41fe00
void CMapEditorView::OnToggleStructBar() {
    CMapEditorDoc* doc = this->GetDocument();
    ShowStructBarForMap(doc->map_data);
}

// editor: 41fe70
void CMapEditorView::OnRandomizeAllTiles() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    if (g_DragHeightActive == 0 && doc->undo_map_data != nullptr) {
        std::memcpy(doc->undo_map_data->heights, map->heights,
                    static_cast<size_t>(map->width) * static_cast<size_t>(map->height));
        g_DragHeightActive = 1;
    }

    int32_t saved_random = g_RandomTiles;
    g_RandomTiles = 1;
    for (int32_t x = 0; x < map->width; ++x) {
        for (int32_t y = 0; y < map->height; ++y) {
            map->CycleTileVariant(x, y);
        }
    }
    g_RandomTiles = saved_random;
    doc->SetModifiedFlag(TRUE);
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 41ff10
void CMapEditorView::OnUpdate(CView* pSender, LPARAM lHint, CObject* pHint) {
    CView::OnUpdate(pSender, lHint, pHint);
    if (g_ShowMiniMap != 0) {
        g_MiniMapWnd.RebuildMiniMap();
        g_MiniMapWnd.Redraw();
    }
}

// editor: 41ff40
void CMapEditorView::OnUpdateEditCutCopy(CCmdUI* pCmdUI) {
    RECT rc = { this->sel_x1, this->sel_y1, this->sel_x2, this->sel_y2 };
    pCmdUI->Enable(::IsRectEmpty(&rc) == FALSE);
}

// editor: 41ff70
void CMapEditorView::OnUpdateEditPaste(CCmdUI* pCmdUI) {
    pCmdUI->Enable(::IsClipboardFormatAvailable(this->clipboard_fmt));
}

// editor: 41ff90
void CMapEditorView::OnEditCut() {
    CSharedFile sf(GMEM_MOVEABLE | GMEM_DDESHARE, 4096);
    CArchive ar(&sf, CArchive::store);
    this->SerializeSelection(ar, 1);
    ar.Close();
    HANDLE hmem = sf.Detach();
    if (!::OpenClipboard(this->m_hWnd)) {
        AfxMessageBox("Cannot open the Clipboard");
    } else {
        ::SetClipboardData(this->clipboard_fmt, hmem);
        ::CloseClipboard();
    }
}

// editor: 420080
void CMapEditorView::OnEditCopy() {
    CSharedFile sf(GMEM_MOVEABLE | GMEM_DDESHARE, 4096);
    CArchive ar(&sf, CArchive::store);
    this->SerializeSelection(ar, 0);
    ar.Close();
    HANDLE hmem = sf.Detach();
    if (!::OpenClipboard(this->m_hWnd)) {
        AfxMessageBox("Cannot open the Clipboard");
    } else {
        ::SetClipboardData(this->clipboard_fmt, hmem);
        ::CloseClipboard();
    }
}

// editor: 420170
void CMapEditorView::OnEditPaste() {
    g_PrevActiveTool = g_ActiveTool;
    g_ActiveTool = 0xE125;
}

// editor: 420190
void CMapEditorView::SerializeSelection(CArchive& ar, int32_t is_cut) {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    if (ar.IsLoading()) {
        int32_t rect[4] = {};
        ar.Read(rect, sizeof(rect));
        this->sel_x1 = rect[0];
        this->sel_y1 = rect[1];
        this->sel_x2 = rect[2];
        this->sel_y2 = rect[3];

        size_t count = static_cast<size_t>((this->sel_y2 - this->sel_y1 + 1) * (this->sel_x2 - this->sel_x1 + 1));
        uint16_t* tile_buf = new uint16_t[count];
        int8_t* height_buf = new int8_t[count];
        uint8_t* obj_buf = new uint8_t[count];

        ar.Read(tile_buf, static_cast<UINT>(count * sizeof(uint16_t)));
        ar.Read(height_buf, static_cast<UINT>(count));
        ar.Read(obj_buf, static_cast<UINT>(count));

        int32_t idx = 0;
        int32_t w = this->sel_x2 - this->sel_x1;
        int32_t h = this->sel_y2 - this->sel_y1;
        for (int32_t dx = 0; dx <= w; ++dx) {
            for (int32_t dy = 0; dy <= h; ++dy) {
                int32_t x = g_LastTileX + dx;
                int32_t y = g_LastTileY + dy;
                if (g_PasteTiles != 0) {
                    map->SetTile(x, y, tile_buf[idx]);
                }
                if (g_PasteHeights != 0) {
                    map->SetHeight(x, y, height_buf[idx]);
                }
                if (g_PasteObjects != 0 && (g_PasteEmptyObjects != 0 || obj_buf[idx] != 0)) {
                    map->SetObject(x, y, obj_buf[idx]);
                }
                idx++;
            }
        }

        delete[] obj_buf;
        delete[] height_buf;
        delete[] tile_buf;
    } else {
        size_t count = static_cast<size_t>((this->sel_y2 - this->sel_y1 + 1) * (this->sel_x2 - this->sel_x1 + 1));
        uint16_t* tile_buf = new uint16_t[count];
        int8_t* height_buf = new int8_t[count];
        uint8_t* obj_buf = new uint8_t[count];

        int32_t idx = 0;
        for (int32_t x = this->sel_x1; x <= this->sel_x2; ++x) {
            for (int32_t y = this->sel_y1; y <= this->sel_y2; ++y) {
                tile_buf[idx] = map->GetTile(x, y);
                height_buf[idx] = map->GetHeight(x, y);
                obj_buf[idx] = map->GetObject(x, y);
                idx++;
            }
        }

        int32_t rect[4] = { this->sel_x1, this->sel_y1, this->sel_x2, this->sel_y2 };
        ar.Write(rect, sizeof(rect));
        ar.Write(tile_buf, static_cast<UINT>(count * sizeof(uint16_t)));
        ar.Write(height_buf, static_cast<UINT>(count));
        ar.Write(obj_buf, static_cast<UINT>(count));

        delete[] obj_buf;
        delete[] height_buf;
        delete[] tile_buf;

        g_LastTileX = this->sel_x1;
        g_LastTileY = this->sel_y1;
    }

    doc->Serialize(ar);

    if (is_cut != 0) {
        uint16_t def_tile = map->GetTile(0, 0);
        int8_t def_h = map->GetHeight(0, 0);
        for (int32_t x = this->sel_x1; x <= this->sel_x2; ++x) {
            for (int32_t y = this->sel_y1; y <= this->sel_y2; ++y) {
                map->SetTile(x, y, def_tile);
                map->SetHeight(x, y, def_h);
                map->SetObject(x, y, 0);
            }
        }
        doc->SetModifiedFlag(TRUE);
    }

    if (ar.IsLoading() || is_cut != 0) {
        map->RecalcLighting(g_LastTileX, g_LastTileY,
                            (this->sel_x2 - this->sel_x1) + 1 + g_LastTileX,
                            (this->sel_y2 - this->sel_y1) + 1 + g_LastTileY);
        map->CopyLightToDyn();
        doc->UpdateAllViews(nullptr, 0, nullptr);
        doc->SetModifiedFlag(TRUE);
    }
}

// editor: 4205b0
void CMapEditorView::OnLowerAllHeights() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    if (g_DragHeightActive == 0 && doc->undo_map_data != nullptr) {
        std::memcpy(doc->undo_map_data->heights, map->heights,
                    static_cast<size_t>(map->width) * static_cast<size_t>(map->height));
        g_DragHeightActive = 1;
    }

    for (int32_t x = 0; x < map->width; ++x) {
        for (int32_t y = 0; y < map->height; ++y) {
            int8_t h = map->GetHeight(x, y);
            int8_t nh = (h < 11) ? 0 : static_cast<int8_t>(h - 10);
            map->SetHeight(x, y, nh);
        }
    }
    map->RecalcLighting(0, 0, 0, 0);
    map->CopyLightToDyn();
    doc->SetModifiedFlag(TRUE);
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 420670
void CMapEditorView::OnRaiseAllHeights() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    if (g_DragHeightActive == 0 && doc->undo_map_data != nullptr) {
        std::memcpy(doc->undo_map_data->heights, map->heights,
                    static_cast<size_t>(map->width) * static_cast<size_t>(map->height));
        g_DragHeightActive = 1;
    }

    for (int32_t x = 0; x < map->width; ++x) {
        for (int32_t y = 0; y < map->height; ++y) {
            int8_t h = map->GetHeight(x, y);
            int8_t nh = (h < 117) ? static_cast<int8_t>(h + 10) : 127;
            map->SetHeight(x, y, nh);
        }
    }
    map->RecalcLighting(0, 0, 0, 0);
    map->CopyLightToDyn();
    doc->SetModifiedFlag(TRUE);
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 420730
void CMapEditorView::OnToggleSmoothBrush() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        CMenu* menu = main_frame->GetMenu();
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x8037, g_SmoothBrush == 0 ? MF_CHECKED : MF_UNCHECKED);
        }
    }
    g_SmoothBrush = (g_SmoothBrush == 0) ? 1 : 0;
}

// editor: 420790
void CMapEditorView::OnToggleMiniMap() {
    CMapEditorDoc* doc = this->GetDocument();
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    CMenu* menu = (main_frame != nullptr) ? main_frame->GetMenu() : nullptr;

    if (g_ShowMiniMap == 0) {
        CRect calc_rc(0, 0, 128, 128);
        CRect frame_rc;
        ::GetClientRect(main_frame->m_hWnd, &frame_rc);
        frame_rc.bottom = frame_rc.top + 0x9E;
        frame_rc.left = frame_rc.right - 0x88;

        g_MiniMapWnd.Create(nullptr, "MiniMap", WS_CHILD | WS_VISIBLE | WS_CAPTION | WS_SYSMENU | WS_CLIPSIBLINGS,
                            frame_rc, main_frame, 0, nullptr);
        g_MiniMapWnd.CalcWindowRect(&calc_rc, CWnd::adjustBorder);
        g_MiniMapWnd.DestroyWindow();

        calc_rc.left = calc_rc.left - 48 + (frame_rc.right - calc_rc.right);
        calc_rc.bottom = calc_rc.bottom + 32 + (frame_rc.top - calc_rc.top);
        calc_rc.top = frame_rc.top + 32;
        calc_rc.right = frame_rc.right - 48;

        g_MiniMapWnd.Create(nullptr, "MiniMap", WS_CHILD | WS_VISIBLE | WS_CAPTION | WS_SYSMENU | WS_CLIPSIBLINGS,
                            calc_rc, main_frame, 0, nullptr);
        g_MiniMapWnd.ShowWindow(SW_SHOWNORMAL);
        g_MiniMapWnd.ResizeForMap(doc->map_data);
        ::UpdateWindow(g_MiniMapWnd.m_hWnd);
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x802C, MF_CHECKED);
        }
        g_ShowMiniMap = 1;
    } else {
        g_MiniMapWnd.DestroyWindow();
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x802C, MF_UNCHECKED);
        }
        g_ShowMiniMap = 0;
    }
}

static void SetMiniMapZoom(CMapEditorDoc* doc, int32_t new_zoom, UINT new_menu_id) {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    CMenu* menu = (main_frame != nullptr) ? main_frame->GetMenu() : nullptr;

    if (menu != nullptr) {
        if (g_MiniMapWnd.zoom == -1) {
            ::CheckMenuItem(menu->m_hMenu, 0x8040, MF_UNCHECKED);
        } else if (g_MiniMapWnd.zoom == 0) {
            ::CheckMenuItem(menu->m_hMenu, 0x803D, MF_UNCHECKED);
        } else if (g_MiniMapWnd.zoom == 1) {
            ::CheckMenuItem(menu->m_hMenu, 0x803F, MF_UNCHECKED);
        }
    }

    if (g_MiniMapWnd.zoom != new_zoom) {
        g_MiniMapWnd.zoom = new_zoom;
        g_MiniMapWnd.ResizeForMap(doc->map_data);
    }

    if (menu != nullptr) {
        ::CheckMenuItem(menu->m_hMenu, new_menu_id, MF_CHECKED);
    }
}

// editor: 420930
void CMapEditorView::OnMiniMapZoom1x() {
    SetMiniMapZoom(this->GetDocument(), 0, 0x803D);
}

// editor: 4209d0
void CMapEditorView::OnMiniMapZoomHalf() {
    SetMiniMapZoom(this->GetDocument(), -1, 0x8040);
}

// editor: 420a70
void CMapEditorView::OnMiniMapZoom2x() {
    SetMiniMapZoom(this->GetDocument(), 1, 0x803F);
}

// editor: 420b10
void CMapEditorView::OnEditPlayers() {
    CMapEditorDoc* doc = this->GetDocument();
    CPlayersDlg dlg;
    dlg.players_ptr = &doc->map_data->players;
    dlg.active_player_idx = doc->map_data->light_dirty - 1;

    MapData* backup = new MapData(*doc->map_data);
    if (dlg.DoModal() == IDOK) {
        doc->map_data->light_dirty = dlg.active_player_idx + 1;
        delete backup;
    } else {
        delete doc->map_data;
        doc->map_data = new MapData(*backup);
        delete backup;
        doc->SetModifiedFlag(TRUE);
    }

    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        main_frame->m_wndUnitBar.players_ptr = &doc->map_data->players;
        ::RedrawWindow(main_frame->m_wndUnitBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
        main_frame->m_wndStructBar.players_ptr = &doc->map_data->players;
        ::RedrawWindow(main_frame->m_wndStructBar.m_hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    }
}

// editor: 420db0
void CMapEditorView::OnToggleFlattenStruct() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr) {
        CMenu* menu = main_frame->GetMenu();
        if (menu != nullptr) {
            ::CheckMenuItem(menu->m_hMenu, 0x8047, g_FlattenUnderStruct == 0 ? MF_CHECKED : MF_UNCHECKED);
        }
    }
    g_FlattenUnderStruct = (g_FlattenUnderStruct == 0) ? 1 : 0;
}

// editor: 420e10
void CMapEditorView::OnRandomizeHeights() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;

    if (g_DragHeightActive == 0 && doc->undo_map_data != nullptr) {
        std::memcpy(doc->undo_map_data->tiles, map->tiles,
                    static_cast<size_t>(map->width) * static_cast<size_t>(map->height));
        g_DragHeightActive = 1;
    }

    int32_t saved_radius = g_BrushRadius;
    int32_t saved_smooth = g_SmoothBrush;
    g_SmoothBrush = 0;
    g_BrushRadius = 1;

    for (int32_t x = 8; x < map->width - 8; ++x) {
        for (int32_t y = 8; y < map->height - 8; ++y) {
            int32_t delta = (std::rand() / 0xAAA) - 6;
            int8_t* hptr = &map->heights[map->width * y + x];
            int32_t nh = static_cast<int32_t>(*hptr) + delta;
            if (nh > 0 && nh < 127) {
                *hptr = static_cast<int8_t>(nh);
                map->SmoothHeights(x, y);
            }
        }
    }

    g_SmoothBrush = saved_smooth;
    g_BrushRadius = saved_radius;
    doc->SetModifiedFlag(TRUE);
    map->RecalcLighting(0, 0, 0, 0);
    map->CopyLightToDyn();
    doc->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 420f40
void CMapEditorView::OnToggleUnitBar() {
    ShowUnitBarForMap(this->GetDocument()->map_data);
}

// editor: 420fc0
void CMapEditorView::OnMapInfo() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    map->level = 1;

    int32_t visited = 0;
    uint16_t key = 1;
    int32_t unit_lvl = 1;
    while (visited < map->objects_by_id.GetCount()) {
        CGameObject* obj = nullptr;
        if (map->objects_by_id.Lookup(key, obj)) {
            visited++;
            if (obj->IsKindOf(RUNTIME_CLASS(CUnit)) && obj->player != nullptr &&
                obj->player->diplomacy.GetSize() > 0 && obj->player->diplomacy[0] == 1) {
                CUnit* unit = static_cast<CUnit*>(obj);
                if ((unit->unit_flags & 0x10) == 0) {
                    for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); ++i) {
                        if (g_MonsterTemplates[i]->server_id == unit->field_170) {
                            CString last = g_MonsterTemplates[i]->name.Right(1);
                            char ch = last.IsEmpty() ? '\0' : last[0];
                            if (ch < '1' || ch > '5') {
                                unit_lvl = 1;
                            } else {
                                unit_lvl = ch - '0';
                            }
                        }
                    }
                } else {
                    for (int32_t i = 0; i < g_HumanTemplates.GetSize(); ++i) {
                        HumanTemplate* ht = g_HumanTemplates[i];
                        if (ht->server_id == unit->field_170) {
                            int32_t max_skill = ht->skills[0];
                            for (int32_t s = 1; s < 5; ++s) {
                                if (ht->skills[s] > max_skill) {
                                    max_skill = ht->skills[s];
                                }
                            }
                            unit_lvl = max_skill / 20;
                        }
                    }
                }
                if (unit_lvl > map->level) {
                    map->level = unit_lvl;
                }
            }
        }
        key++;
    }

    if (map->level > 1) {
        map->level--;
    }

    CMapInfoDlg dlg;
    dlg.map_name = map->map_name;
    dlg.author = map->author;
    dlg.level = map->level;
    dlg.rec_players = map->rec_players;
    if (dlg.DoModal() == IDOK) {
        std::strcpy(map->map_name, dlg.map_name);
        std::strcpy(map->author, dlg.author);
        map->rec_players = dlg.rec_players;
        doc->SetModifiedFlag(TRUE);
    }
}

// editor: 4213b0
void CMapEditorView::OnToolSelectRect() {
    g_PrevActiveTool = g_ActiveTool;
    g_ActiveTool = 0x8032;
    this->sel_x1 = 0;
    this->sel_y1 = 0;
    this->sel_x2 = 0;
    this->sel_y2 = 0;
}

// editor: 4213e0
void CMapEditorView::OnTogglePasteTiles() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x805B, g_PasteTiles == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_PasteTiles = (g_PasteTiles == 0) ? 1 : 0;
}

// editor: 421440
void CMapEditorView::OnTogglePasteHeights() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x805C, g_PasteHeights == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_PasteHeights = (g_PasteHeights == 0) ? 1 : 0;
}

// editor: 4214a0
void CMapEditorView::OnTogglePasteObjects() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x805D, g_PasteObjects == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_PasteObjects = (g_PasteObjects == 0) ? 1 : 0;
}

// editor: 421500
void CMapEditorView::OnTogglePasteEmpty() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x805E, g_PasteEmptyObjects == 0 ? MF_UNCHECKED : MF_CHECKED);
    }
    g_PasteEmptyObjects = (g_PasteEmptyObjects == 0) ? 1 : 0;
}

// editor: 421560
void CMapEditorView::OnToggleIdLabels() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x8060, g_ShowIdLabels == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_ShowIdLabels = (g_ShowIdLabels == 0) ? 1 : 0;
    this->GetDocument()->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 4215e0
void CMapEditorView::OnFindById() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    CFindIdDlg dlg;
    if (dlg.DoModal() == IDOK) {
        CGameObject* obj = map->FindObjectById(dlg.target_id);
        if (obj != nullptr) {
            this->scroll_x = (obj->x / 256) - (this->view_tiles_x / 2);
            this->scroll_y = (obj->y / 256) - (this->view_tiles_y / 2);
            if (this->scroll_x < 8) {
                this->scroll_x = 8;
            }
            if (this->scroll_y < 8) {
                this->scroll_y = 8;
            }
            if (this->scroll_x + this->view_tiles_x > map->width - 8) {
                this->scroll_x = map->width - this->view_tiles_x - 8;
            }
            if (this->scroll_y + this->view_tiles_y > map->height - 8) {
                this->scroll_y = map->height - this->view_tiles_y - 8;
            }
            this->SetScrollPos(SB_HORZ, this->scroll_x - 8, TRUE);
            this->SetScrollPos(SB_VERT, this->scroll_y - 8, TRUE);
            doc->UpdateAllViews(nullptr, 0, nullptr);
        }
    }
}

// editor: 421750
void CMapEditorView::OnToggleOccupancy() {
    CMainFrame* main_frame = static_cast<CMainFrame*>(AfxGetMainWnd());
    if (main_frame != nullptr && main_frame->GetMenu() != nullptr) {
        ::CheckMenuItem(main_frame->GetMenu()->m_hMenu, 0x8063, g_ShowOccupancy == 0 ? MF_CHECKED : MF_UNCHECKED);
    }
    g_ShowOccupancy = (g_ShowOccupancy == 0) ? 1 : 0;
    this->GetDocument()->UpdateAllViews(nullptr, 0, nullptr);
}

// editor: 4217d0
void CMapEditorView::OnEditGlobalMusic() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    CMusicDlg dlg;
    std::memcpy(dlg.music_data, map->global_music, sizeof(map->global_music));
    if (dlg.DoModal() == IDOK) {
        std::memcpy(map->global_music, dlg.music_data, sizeof(map->global_music));
        doc->SetModifiedFlag(TRUE);
    }
}

// editor: 421890
void CMapEditorView::OnDeleteEntity() {
    CMapEditorDoc* doc = this->GetDocument();
    MapData* map = doc->map_data;
    SaveUndoSnapshot(doc);

    int32_t tx = (g_LastMouseX / 32) + this->scroll_x;
    int32_t ty = this->HitTestTileY(g_LastMouseX, g_LastMouseY) + this->scroll_y;
    uint32_t key = map->FindObjectAtTile(tx, ty);
    if (key != 0) {
        SaveUndoSnapshot(doc);
        CGameObject* obj = LookupObjectByKey(map, key);
        if (obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
            map->RemoveStructureAt(tx, ty);
        } else {
            map->RemoveUnitAt(tx, ty);
        }
        doc->SetModifiedFlag(TRUE);
        doc->UpdateAllViews(nullptr, 0, nullptr);
    }
}
