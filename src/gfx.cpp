#include <algorithm>
#include <inttypes.h>
#include <stdio.h>
#include "game_app.h"
#include "gfx.h"
#include "gfx_presenter.h"
#include "gfx_simd.h"
#include "gfx_sprite_gl3.h"
#include "gfx_render_pipeline.h"
#include "gfx_terrain_gl3.h"
#include "2darray.h"
#ifdef A2CLIENT
#include <vector>
#include "core/fs_util.h"
#include "patch/build_version.h"
#include "patch/client_config.h"
#include "patch/crash_filter.h"
#include "patch/hat_client.h"
#include "patch/tangar_log.h"
#include "lib/lodepng.h"
#endif
#include "ingame.h"
#include "util.h"
#include "file.h"
#include "main_window.h"
#include "sdl_platform.h"
#include <windows.h>
#include <atomic>
#include <chrono>



uint32_t LockPrimarySurface();
uint32_t UnlockPrimarySurface();

int32_t gfx_bits = 32; //65fb74

// rawgl3: GPU-путь для world-space текста (см. gfx.h). По умолчанию выключен.

// Lock counters for internal software surfaces.
int32_t g_ddsurf_lock = 0; //659bfc
int32_t g_ddsurf_lock2 = 0; //659bf4
int32_t g_ddsurf_lock3 = 0; //659bf8

static IGfxPresenter* g_active_presenter = nullptr;

bool GfxUsesComposeBuffer() {
    return g_active_presenter == nullptr || g_active_presenter->RequiresComposeBuffer();
}

// GPU video overlay descriptor (see gfx_presenter.h). Written by
// SmackerPlayer::RenderFrame, read by OpenGL3Presenter::Present.
GpuVideoOverlay g_gpu_video_overlay;

Rect g_DisplaySize;
static Vector2D<uint16_t> g_compose_buf;
static Vector2D<uint16_t> g_surf1_buf;
static bool g_presenter_active = false;
static bool g_presenter_was_focused = false;
static bool g_compose_buf_valid = false;
static std::atomic<bool> g_frame_dirty{false};
static std::atomic<bool> g_cursor_dirty{false};
// Dirty rectangles flushed to the primary surface during the current frame (screen coords).
// Accumulated by gfxFlushRect() and consumed by PresentFrameIfDirty() so only the changed
// region is copied into the compose buffer.
static Rect g_dirty_rect(0, 0, 0, 0);
static std::mutex g_dirty_mutex;
// True until the compose buffer has received one full frame (it starts zeroed).
static std::atomic<bool> g_first_present{true};
// Previous-frame overlay rects, used to erase old overlay positions when copying
// only the dirty region into the compose buffer without blowing up dirty_rect on idle frames.
static Rect g_last_cursor_rect(0, 0, 0, 0);
static bool g_had_cursor = false;
static Rect g_last_hint_rect(0, 0, 0, 0);
static std::string g_last_hint_text;
static bool g_had_hint = false;
static Rect g_last_sel_rect(0, 0, 0, 0);
static bool g_had_sel = false;
#ifdef A2CLIENT
static bool g_ver_drawn = false;
static Rect g_cached_ver_rect(0, 0, 0, 0);
static const CGameFont* g_cached_ver_font = nullptr;
static const char* g_cached_ver_str = nullptr;
static int32_t g_cached_ver_screen_w = 0;
static int32_t g_cached_ver_screen_h = 0;

static Rect GetCachedBuildVersionRect() {
    if (g_font2 == nullptr || g_BuildVersion == nullptr || g_BuildVersion[0] == '\0') {
        return Rect(0, 0, 0, 0);
    }
    if (g_cached_ver_font != g_font2 ||
        g_cached_ver_str != g_BuildVersion ||
        g_cached_ver_screen_w != g_ScreenSize.right ||
        g_cached_ver_screen_h != g_ScreenSize.bottom) {
        const int32_t ver_x = (std::max)(4, static_cast<int32_t>(g_ScreenSize.right) - 296);
        const int32_t ver_y = 2;
        const int32_t ver_w = g_font2->GetStrWidth(g_BuildVersion) + 6;
        const int32_t ver_h = g_font2->GetHeight() + 6;
        Rect candidate(ver_x, ver_y, ver_x + ver_w, ver_y + ver_h);
        g_cached_ver_rect.IntersectRect(&candidate, &g_ScreenSize);
        g_cached_ver_font = g_font2;
        g_cached_ver_str = g_BuildVersion;
        g_cached_ver_screen_w = g_ScreenSize.right;
        g_cached_ver_screen_h = g_ScreenSize.bottom;
    }
    return g_cached_ver_rect;
}

// В GPU-режиме презентер выводит terrain FBO + GUI FBO и не использует
// compose-буфер, поэтому версия сборки (в CPU-пути рисуемая в ComposePresentBuffer)
// должна быть добавлена поверх GUI-слоя.
static void DrawBuildVersionGpuOverlay() {
    if (!GfxGpuRenderingEnabled()) {
        return;
    }
    if (g_font2 == nullptr || g_BuildVersion == nullptr || g_BuildVersion[0] == '\0') {
        return;
    }
    const int32_t ver_x = (std::max)(4, static_cast<int32_t>(g_ScreenSize.right) - 296);
    const int32_t ver_y = 2;
    Rect saved_clip;
    GetClipRect(&saved_clip);
    Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
    SetClipRect(full_clip);
    {
        RenderScope scope(RenderLayer::Gui);
        g_font2->DrawTextWithShadow(ver_x, ver_y, g_BuildVersion, CGameFont::ALIGN_LEFT_TOP, clrsh_DullGold, 1);
    }
    SetClipRect(saved_clip);
}
#endif

static bool RectIntersects(const Rect& a, const Rect& b) {
    if (a.IsRectEmpty() || b.IsRectEmpty()) {
        return false;
    }
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

// Unions `src` into `dst` (screen-coordinate rects). Empty rects are no-ops.
static void UnionDirtyRect(Rect& dst, const Rect& src) {
    if (src.IsRectEmpty()) {
        return;
    }
    if (dst.IsRectEmpty()) {
        dst = src;
        return;
    }
    dst.left = (std::min)(dst.left, src.left);
    dst.top = (std::min)(dst.top, src.top);
    dst.right = (std::max)(dst.right, src.right);
    dst.bottom = (std::max)(dst.bottom, src.bottom);
}

// Bounding rectangle of the mouse cursor drawn at `draw_pos`.
static Rect CursorRect(const Point& draw_pos, CSprite256* spr, int32_t frame) {
    Rect r;
    r.SetRectEmpty();
    if (spr != nullptr) {
        const int32_t cw = spr->GetWidth(frame);
        const int32_t ch = spr->GetHeight(frame);
        if (cw > 0 && ch > 0) {
            r = Rect(draw_pos.x, draw_pos.y, draw_pos.x + cw, draw_pos.y + ch);
        }
    }
    return r;
}
static Vector2D<uint16_t> g_surf2_buf;
static Vector2D<uint16_t> g_surf3_buf;
static int32_t g_surf3_w = 0;
static int32_t g_surf3_h = 0;

void MarkFrameDirty() {
    g_frame_dirty.store(true, std::memory_order_release);
}

void MarkCursorDirty() {
    g_cursor_dirty.store(true, std::memory_order_release);
}

bool ShouldRenderFrame() {
#ifdef A2CLIENT
    const uint32_t cap = tangar_cfg::max_fps;
    if (cap == 0) {
        return true;
    }

    using clock = std::chrono::steady_clock;
    static clock::time_point last_frame{};
    const auto interval = std::chrono::microseconds(1000000 / cap);
    const auto now = clock::now();

    if (last_frame.time_since_epoch().count() == 0) {
        last_frame = now;
        return true;
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - last_frame);
    if (elapsed < interval) {
        return false;
    }

    if (elapsed > interval * 2) {
        last_frame = now;
    } else {
        last_frame += interval;
    }
    return true;
#else
    return true;
#endif
}

void StopGfxPresenter() {
    g_presenter_active = false;
    g_presenter_was_focused = false;
    g_compose_buf_valid = false;
    g_had_cursor = false;
    g_last_cursor_rect = Rect(0, 0, 0, 0);
    g_had_hint = false;
    g_last_hint_rect = Rect(0, 0, 0, 0);
    g_last_hint_text.clear();
    g_had_sel = false;
    g_last_sel_rect = Rect(0, 0, 0, 0);
#ifdef A2CLIENT
    g_ver_drawn = false;
#endif
}

static void ComposePresentBuffer(const Rect& dirty, const MouseRenderSnapshot& mouse_snap, bool draw_ver, bool draw_cursor = false) {
    if (dirty == g_ScreenSize) {
        memcpy(g_compose_buf.data(), g_surf1_buf.data(), g_surf1_buf.size() * sizeof(uint16_t));
    } else {
        const int32_t pitch = static_cast<int32_t>(g_ScreenSize.Width()) * 2;
        uint8_t* dst = (uint8_t*)g_compose_buf.data() + dirty.top * pitch + dirty.left * 2;
        const uint8_t* src = (uint8_t*)g_surf1_buf.data() + dirty.top * pitch + dirty.left * 2;
        const int32_t row_bytes = dirty.Width() * 2;
        for (int32_t y = dirty.top; y < dirty.bottom; ++y) {
            memcpy(dst, src, static_cast<size_t>(row_bytes));
            dst += pitch;
            src += pitch;
        }
    }

    const DrawSurfaceDesc prev_surf = g_selDrawBitmap;
    Rect prev_clip;
    GetClipRect(&prev_clip);

    g_selDrawBitmap.lpSurface = g_compose_buf.data();
    g_selDrawBitmap.dwWidth = g_ScreenSize.right;
    g_selDrawBitmap.dwHeight = g_ScreenSize.bottom + 1;
    g_selDrawBitmap.lPitch = g_ScreenSize.right * 2;
    SetClipRect(const_cast<Rect&>(dirty));

#ifdef A2CLIENT
    if (draw_ver && g_font2 != nullptr && g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') {
        Rect ver_rect = GetCachedBuildVersionRect();
        if (!ver_rect.IsRectEmpty()) {
            const int32_t ver_x = (std::max)(4, static_cast<int32_t>(g_ScreenSize.right) - 296);
            const int32_t ver_y = 2;
            Rect saved_clip;
            GetClipRect(&saved_clip);
            Rect clipped_ver;
            clipped_ver.IntersectRect(&ver_rect, &dirty);
            if (!clipped_ver.IsRectEmpty()) {
                SetClipRect(clipped_ver);
                g_font2->DrawTextWithShadow(ver_x, ver_y, g_BuildVersion, CGameFont::ALIGN_LEFT_TOP, clrsh_DullGold, 1);
            }
            SetClipRect(saved_clip);
        }
    }
#else
    (void)draw_ver;
#endif

    if (draw_cursor || mouse_snap.hint_state || mouse_snap.select_frame_state) {
        MouseRenderSnapshot overlay_snap = mouse_snap;
        if (overlay_snap.hint_state && !RectIntersects(dirty, overlay_snap.hint_rect)) {
            overlay_snap.hint_state = false;
        }
        if (overlay_snap.select_frame_state) {
            Rect sel = overlay_snap.select_frame_rect;
            sel.NormalizeRect();
            if (!RectIntersects(dirty, sel)) {
                overlay_snap.select_frame_state = false;
            }
        }
        if (draw_cursor || overlay_snap.hint_state || overlay_snap.select_frame_state) {
            CMousePointer::DrawOverlays(overlay_snap, draw_cursor);
        }
    }

    g_selDrawBitmap = prev_surf;
    SetClipRect(prev_clip);
}

void PresentFrameIfDirty(bool force) {
    if (g_IsServer != 0 || !g_presenter_active || g_active_presenter == nullptr) {
        return;
    }

    MainWindow* mwnd = GetMainWindow();
    if (!g_active_presenter->CanPresent(mwnd)) {
        g_presenter_was_focused = false;
        return;
    }

    using clock = std::chrono::steady_clock;
    static clock::time_point last_present{};
    const auto now = clock::now();

    if (!force) {
#ifdef A2CLIENT
        const uint32_t fps_cap = tangar_cfg::max_fps;
#else
        const uint32_t fps_cap = 60;
#endif
        if (fps_cap > 0 && last_present.time_since_epoch().count() != 0) {
            const auto interval = std::chrono::microseconds(1000000 / fps_cap);
            if (std::chrono::duration_cast<std::chrono::microseconds>(now - last_present) < interval) {
                return;
            }
        }
    }

    const bool needs_compose = g_active_presenter->RequiresComposeBuffer();

    MouseRenderSnapshot mouse_snap;
    const bool anim_changed = g_mousept.SnapshotRenderState(mouse_snap);
    const bool need_software_cursor = mouse_snap.cursor_visible && !mouse_snap.gpu_cursor.visible;
    const bool cursor_dirty = g_cursor_dirty.exchange(false, std::memory_order_acq_rel) || anim_changed;
    const bool frame_dirty = g_frame_dirty.exchange(false, std::memory_order_acq_rel) ||
                             (cursor_dirty && need_software_cursor) ||
                             (g_had_cursor && !need_software_cursor) ||
                             !g_compose_buf_valid || !g_presenter_was_focused || force;
    g_presenter_was_focused = true;

    if (!frame_dirty && !cursor_dirty) {
        return;
    }

    if (needs_compose && (g_surf1_buf.IsNull() || g_compose_buf.size() != g_surf1_buf.size())) {
        return;
    }

#ifdef A2CLIENT
    const uint32_t fps_cap = tangar_cfg::max_fps;
#else
    const uint32_t fps_cap = 60;
#endif
    if (fps_cap > 0) {
        const auto interval = std::chrono::microseconds(1000000 / fps_cap);
        if (last_present.time_since_epoch().count() == 0 ||
            std::chrono::duration_cast<std::chrono::microseconds>(now - last_present) > interval * 2) {
            last_present = now;
        } else {
            last_present += interval;
        }
    } else {
        last_present = now;
    }

    Rect dirty(g_ScreenSize);
    if (frame_dirty) {
        // Build the dirty rectangle: game changes flushed to the primary surface, plus the
        // old and new software cursor positions so a software cursor is correctly erased/drawn,
        // and any overlay rects (hint, select frame, version text) drawn onto the compose buffer.
        dirty = Rect(0, 0, 0, 0);
        {
            std::lock_guard<std::mutex> dlock(g_dirty_mutex);
            dirty = g_dirty_rect;
            g_dirty_rect = Rect(0, 0, 0, 0);
        }

        const Point new_draw_pos(mouse_snap.pos.x - mouse_snap.offset.x,
                                  mouse_snap.pos.y - mouse_snap.offset.y);
        Rect new_cursor_rect;
        new_cursor_rect.SetRectEmpty();
        if (g_had_cursor) {
            UnionDirtyRect(dirty, g_last_cursor_rect);
        }
        if (need_software_cursor) {
            new_cursor_rect = CursorRect(new_draw_pos, mouse_snap.cursor_sprite, mouse_snap.frame);
            UnionDirtyRect(dirty, new_cursor_rect);
        }

        const bool hint_active = mouse_snap.hint_state && !mouse_snap.hint_rect.IsRectEmpty();
        const bool hint_changed = (hint_active != g_had_hint) ||
                                  (hint_active && (mouse_snap.hint_rect != g_last_hint_rect || mouse_snap.hint_text != g_last_hint_text));
        if (hint_changed) {
            if (g_had_hint) {
                UnionDirtyRect(dirty, g_last_hint_rect);
            }
            if (hint_active) {
                UnionDirtyRect(dirty, mouse_snap.hint_rect);
            }
        } else if (hint_active && RectIntersects(dirty, mouse_snap.hint_rect)) {
            UnionDirtyRect(dirty, mouse_snap.hint_rect);
        }

        Rect sel_rect(0, 0, 0, 0);
        bool sel_active = false;
        if (mouse_snap.select_frame_state) {
            sel_rect = mouse_snap.select_frame_rect;
            sel_rect.NormalizeRect();
            sel_active = !sel_rect.IsRectEmpty();
        }
        const bool sel_changed = (sel_active != g_had_sel) || (sel_active && sel_rect != g_last_sel_rect);
        if (sel_changed) {
            if (g_had_sel) {
                UnionDirtyRect(dirty, g_last_sel_rect);
            }
            if (sel_active) {
                UnionDirtyRect(dirty, sel_rect);
            }
        } else if (sel_active && RectIntersects(dirty, sel_rect)) {
            UnionDirtyRect(dirty, sel_rect);
        }

        const bool force_full = g_first_present.exchange(false, std::memory_order_acq_rel) || !g_compose_buf_valid;
        bool draw_ver = false;
#ifdef A2CLIENT
        const Rect ver_rect = GetCachedBuildVersionRect();
        if (!ver_rect.IsRectEmpty()) {
            if (force_full || !g_ver_drawn || RectIntersects(dirty, ver_rect)) {
                UnionDirtyRect(dirty, ver_rect);
                draw_ver = true;
                g_ver_drawn = true;
            }
        }
#endif

        dirty.IntersectRect(&dirty, &g_ScreenSize);
        if (force_full || dirty.IsRectEmpty()) {
            // First frame after compose-buffer creation/resize, or a dirty frame with no
            // specific region: present the whole screen.
            dirty = g_ScreenSize;
#ifdef A2CLIENT
            if (!ver_rect.IsRectEmpty()) {
                draw_ver = true;
                g_ver_drawn = true;
            }
#endif
        }

        // rawgl3 composits GPU layers directly: skip the CPU compose pass
        // (back-surface copy, software cursor, overlays, build version).
        if (needs_compose) {
            ComposePresentBuffer(dirty, mouse_snap, draw_ver, false);
        }
        g_compose_buf_valid = true;
        g_last_cursor_rect = new_cursor_rect;
        g_had_cursor = need_software_cursor;
        g_had_hint = hint_active;
        g_last_hint_rect = hint_active ? mouse_snap.hint_rect : Rect(0, 0, 0, 0);
        if (hint_active) {
            g_last_hint_text = mouse_snap.hint_text;
        } else {
            g_last_hint_text.clear();
        }
        g_had_sel = sel_active;
        g_last_sel_rect = sel_active ? sel_rect : Rect(0, 0, 0, 0);
    }

#ifdef A2CLIENT
    // Перерисовываем версию только когда GUI-FBO был перерисован этим
    // кадром: при cursor-only present она уже лежит в FBO, повторное
    // смешивание alpha-тени накапливало бы затемнение.
    if (frame_dirty) {
        DrawBuildVersionGpuOverlay();
    }
#endif

    // Tip/hint-окошко поверх всего GUI (паритет с CPU: ComposePresentBuffer
    // рисует его последним через DrawOverlays). На GPU GUI-FBO очищается
    // каждый кадр (BeginGuiFrame), поэтому hint рисуется здесь — после всех
    // GUI-элементов (правая панель, side status, char info, миникарта и т.д.),
    // иначе он оказывается под ними. Фон hint'а opaque (SpriteGL3::DrawRect),
    // поэтому повторная отрисовка при cursor-only present безопасна.
    if (GfxGpuRenderingEnabled() && mouse_snap.hint_state) {
        Rect hint_saved_clip;
        GetClipRect(&hint_saved_clip);
        Rect hint_full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(hint_full_clip);
        {
            RenderScope scope(RenderLayer::Gui);
            CMousePointer::DrawHintGPU(mouse_snap);
        }
        SetClipRect(hint_saved_clip);
    }

    const GpuCursorOverlay* gpu_cur = mouse_snap.gpu_cursor.visible ? &mouse_snap.gpu_cursor : nullptr;
    PresentPrimarySurfaceRect(dirty, frame_dirty, gpu_cur);
}


thread_local Rect g_clipRect; //659d08
thread_local DrawSurfaceDesc g_selDrawBitmap; //659c98
Rect g_ScreenSize; //65fb78

uint32_t g_isLowMemory = 0; //660f58

int32_t g_Shadows = 1; //62f880
int32_t g_Animation = 1; //62f884
int32_t g_Lightning = 1; //62f888


uint8_t g_RBits = 5; //62f870
uint8_t g_GBits = 6; //62f874
uint8_t g_BBits = 5; //62f878
uint8_t g_RBitShift = 11; //62f868
uint8_t g_GBitShift = 5; //62f86c
uint8_t g_BBitShift = 0; //660f5c
uint16_t g_RBitMask = 0xf800; //62f85c
uint16_t g_GBitMask = 0x7e0; //62f860
uint16_t g_BBitMask = 0x1f; //62f864


uint16_t clrsh_Black[16]; //65f558
uint16_t clrsh_Oxley[16]; //65f4d8
uint16_t clrsh_GoldenFizz[16]; //65f578
uint16_t clrsh_ScreaminGreen[16]; //65ec70
uint16_t clrsh_Cumin[16]; //65f538
uint16_t clrsh_CreteToRed[16]; //65f5c8
uint16_t clrsh_ScreamGreenToRed[16]; //65f5a8
uint16_t clrsh_InvBarleyCorn[16]; //65e208

uint16_t clrsh_CoralRed[16]; //65f608
uint16_t clrsh_DullGold[16]; //65f4f8
uint16_t clrsh_TechBlack[16]; //65f090
uint16_t clrsh_ShockingBlack[16]; //65e1e8
uint16_t clrsh_CharlieBrown[16]; //65f4b8
uint16_t clrsh_LuxorGold[16]; //65e848
uint16_t* p_clrsh_Black = clrsh_TechBlack; //62e584
uint16_t* p_clrsh_Gold = clrsh_DullGold; //62e58c
uint16_t* p_clrsh_ShockingBlack = clrsh_ShockingBlack; //62e588



CGamePalette* palette_husk = nullptr; //65f628
CGamePalette* palette_paris_daisy = nullptr; //65f52c
CGamePalette* palette_black = nullptr; //65f604
CGamePalette* palette_brown_derby = nullptr; //65f5e8
CGamePalette* palette_tawny_port = nullptr; //65f5a0

uint16_t g_colors_human_pals[16][16]; //65e230
int32_t g_MessageColors; //660f80

static bool g_pixel_tables_ready = false;

LightingParams g_DeltaCLR; //660e28

uint8_t g_GfxTempBuffer[92160]; //642d10
uint16_t g_ColorAddMask; //660f60

uint8_t g_TerrainHelper[128][128]; //659d20

RGBQUAD g_human_pals_data[16][256]; //661118
std::vector<CGamePalette*> g_Human_palettes; //6610c8

Array2D<CBmp256*, 4, 32> g_ter_tiles; //665130

CGamePalette* g_TerPalettes[32] = {}; //661018 terrain tile palettes, filled from g_ter_tiles
CGameBitmap* g_TerDirtBmp = nullptr; //665344 terrain dirt bitmap

CBmp64* g_bmp_t_back = nullptr; //0066512c
CBmp64* g_bmp_crystalr = nullptr; //00665348
CBmp64* g_bmp_crystall = nullptr; //0066534c
CBmp64* g_bmp_headsr = nullptr; //00665350
CBmp64* g_bmp_headsl = nullptr; //00665354
CBmp64* g_bmp_cmdbarr = nullptr; //00665358
CBmp64* g_bmp_cmdbarl = nullptr; //0066535c
CBmp64* g_bmp_cmddnr = nullptr; //00665360
CBmp64* g_bmp_cmdempr = nullptr; //00665364
CBmp64* g_bmp_humanbackl = nullptr; //00665368
CBmp64* g_bmp_humanbackr = nullptr; //0066536c
CBmp64* g_bmp_textbackl = nullptr; //00665370
CBmp64* g_bmp_textbackr = nullptr; //00665374
CBmp64* g_bmp_bookopened = nullptr; //00665378
CBmp64* g_bmp_bookclosed = nullptr; //0066537c
CBmp64* g_bmp_backpackop = nullptr; //00665380
CBmp64* g_bmp_backpackcl = nullptr; //00665384
CBmp64* g_bmp_humanmode = nullptr; //00665388
CBmp64* g_bmp_textmode = nullptr; //0066538c
CBmp64* g_bmp_diskette = nullptr; //00665390
CBmp64* g_bmp_ar1 = nullptr; //00665394
CBmp64* g_bmp_ar2 = nullptr; //00665398
CBmp64* g_bmp_ar3 = nullptr; //0066539c
CBmp64* g_bmp_ar4 = nullptr; //006653a0
CBmp64* g_bmp_spellbook = nullptr; //006653a4
CBmp64* g_bmp_spellback = nullptr; //006653a8
CBmp64* g_bmp_invframe = nullptr; //006653ac
CBmp64* g_bmp_invarrow1 = nullptr; //006653b0
CBmp64* g_bmp_invarrow2 = nullptr; //006653b4
CBmp64* g_bmp_invarrow3 = nullptr; //006653b8
CBmp64* g_bmp_invarrow4 = nullptr; //006653bc
CBmp64* g_bmp_backinv = nullptr; //006653c0
CBmp64* g_bmp_spb1024l = nullptr; //006653c4
CBmp64* g_bmp_spb1024r = nullptr; //006653c8
CBmp64* g_bmp_extra1024l = nullptr; //006653cc
CBmp64* g_bmp_extra1024r = nullptr; //006653d0
CBmp64* g_bmp_inv1024l = nullptr; //006653d4
CBmp64* g_bmp_inv1024r = nullptr; //006653d8
CBmp64* g_bmp_spb800l = nullptr; //006653dc
CBmp64* g_bmp_spb800r = nullptr; //006653e0
CBmp64* g_bmp_extra800l = nullptr; //006653e4
CBmp64* g_bmp_extra800r = nullptr; //006653e8
CSprite256* gfx_interface_lm = nullptr; //006653ec
CSprite256* gfx_scrollbars = nullptr; //006653f0
CSprite256* gfx_radiob = nullptr; //006653f4
CSprite256* g_spr_t_border = nullptr; //006653f8
CSprite256* g_spr_backm = nullptr; //006653fc
CSprite256* g_spr_backf = nullptr; //00665400
CA16* g_ca16_money = nullptr; //00665404
CBmp64* g_bmp_server = nullptr; //00665408
#ifdef A2CLIENT
CA16* g_ca16_yourflag = nullptr; //client: 00630e70
CA16* g_ca16_missionflag = nullptr; //client: 00630e74
#endif
CSprite256* g_spr_backpack = nullptr; //0066540c
CSprite256* g_spr_backpackb = nullptr; //00665410
CBmp64* gfx_ball = nullptr; //00665414
CBmp64* g_bmp_minimapdata = nullptr; //00665418
CBmp256* g_bmp_testiva = nullptr; //0066541c


CGameFont* g_font1 = nullptr; //65e228
CGameFont* g_font2 = nullptr; //65ec68
CGameFont* g_font3 = nullptr; //65f598
CGameFont* g_font4 = nullptr; //65f530



// 454a0c (client: 45864c)
void GetClipRect(Rect* r) {
    *r = g_clipRect;
}

// 4549ba (client: 4585fa)
void SetClipRect(Rect& r) {
    g_clipRect = r;
}

// 4549e5 (client: 458625)
void __cdecl SetClipRect(int32_t l, int32_t t, int32_t r, int32_t b) {
    g_clipRect.left = l;
    g_clipRect.top = t;
    g_clipRect.right = r;
    g_clipRect.bottom = b;
}

// 454a1e (client: 45865e)
void __cdecl FlushRect(int32_t l, int32_t t, int32_t r, int32_t b) {
    Rect rc(l, t, r, b);
    gfxFlushRect(rc);
}


// 4255a6 (client: 4274d4)
void __cdecl Convert24To16(uint8_t* src, uint16_t* dst, int32_t num) {
    for (; num; num--) {
        *dst = (uint16_t)((src[2] >> (8 - g_RBits)) << g_RBitShift) |
            (uint16_t)((src[1] >> (8 - g_GBits)) << g_GBitShift) |
            (uint16_t)((src[0] >> (8 - g_BBits)) << g_BBitShift);

        src += 3;
        dst++;
    }
}

// 425688 (client: 4275b6)
void __cdecl Convert16To24(uint16_t* src, uint8_t* dst, int32_t num) {
    for (; num; num--) {
        uint16_t c = *src;
        dst[0] = (c >> g_BBitShift) << (8 - g_BBits);
        dst[1] = (c >> g_GBitShift) << (8 - g_GBits);
        dst[2] = (c >> g_RBitShift) << (8 - g_RBits);

        src++;
        dst += 3;
    }
}

// 4553db (client: 45901b)
void BlitPaletted(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t* src_data, int32_t src_width, int32_t src_height, const uint16_t *palette) {
    int32_t w = r - l;
    int32_t h = b - t;

    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        l += g_clipRect.left - x;
        x = g_clipRect.left;
    }

    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        t += g_clipRect.top - y;
        y = g_clipRect.top;
    }

    if (x + w >= g_clipRect.right) {
        w = g_clipRect.right - x;
    }

    if (y + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - y;
    }

    if (w <= 0 || h <= 0) {
        return;

    //MMX optimise omitted

    }
    w = l + w;
    h = t + h;

    uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2);
    uint8_t* src = src_data + l + t * src_width;

    while (t < h) {
        for (int32_t n = w - l; n; n--) {
            *dst = palette[*src];
            src++;
            dst++;
        }
        dst = (uint16_t*)((uint8_t*)dst + g_selDrawBitmap.lPitch - (w - l) * 2);
        src = src + src_width - (w - l);
        t++;
    }
}

// 4555f9 (client: 459239)
void BlitFlipPalettedAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t* src_data, int32_t src_width, int32_t src_height, const uint16_t* palette) {
    int32_t w = r - l;
    int32_t h = b - t;

    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        l += g_clipRect.left - x;
        x = g_clipRect.left;
    }

    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        t += g_clipRect.top - y;
        y = g_clipRect.top;
    }

    if (x + w >= g_clipRect.right) {
        w = g_clipRect.right - x;
    }

    if (y + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - y;
    }

    if (w <= 0 || h <= 0) {
        return;
    }

    h = t + h;

    uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2);
    uint8_t* src = src_data + l + (src_height - 1 - t) * src_width;

    while (t < h) {
        for (int32_t n = w; n; n--) {
            *dst += palette[*src];
            src++;
            dst++;
        }
        dst = (uint16_t*)((uint8_t*)dst + g_selDrawBitmap.lPitch - w * 2);
        src = src - src_width - w;
        t++;
    }
}


// 454f6d (client: 458bad)
void Blit16(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t* src_data, int32_t src_width, int32_t src_height) {
    int32_t w = r - l;
    int32_t h = b - t;

#ifdef A2CLIENT
    if (src_data == nullptr || g_selDrawBitmap.lpSurface == nullptr || src_width <= 0 || src_height <= 0) {
        return;
    }
    if (l < 0) {
        x -= l;
        w += l;
        l = 0;
    }
    if (t < 0) {
        y -= t;
        h += t;
        t = 0;
    }
#endif

    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        l += g_clipRect.left - x;
        x = g_clipRect.left;
    }
    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        t += g_clipRect.top - y;
        y = g_clipRect.top;
    }
    if (x + w >= g_clipRect.right) {
        w = g_clipRect.right - x;
    }

    if (y + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - y;
    }

#ifdef A2CLIENT
    if (l >= src_width || t >= src_height) {
        return;
    }
    if (l + w > src_width) {
        w = src_width - l;
    }
    if (t + h > src_height) {
        h = src_height - t;
    }
#endif

    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2;
    uint8_t* src = src_data + (((src_height - 1) - t) * src_width + l) * 2;
    for (int32_t yy = t; yy < t + h; yy++) {
#ifdef A2CLIENT
        // CRASH_fix_458CF9 (client 458CF9): validate the computed row pointers
        // before the copy; a bad clip result or freed surface aborts the blit
        if (dst == nullptr || src == nullptr) {
            return;
        }
#endif
        memcpy(dst, src, w * 2);
        dst += g_selDrawBitmap.lPitch;
        src -= src_width * 2;
    }
}

// 45525a (client: 458e9a)
void Blit16Masked(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t* src_data, int32_t src_width, int32_t src_height) {
    int32_t w = r - l;
    int32_t h = b - t;

#ifdef A2CLIENT
    if (src_data == nullptr || g_selDrawBitmap.lpSurface == nullptr || src_width <= 0 || src_height <= 0) {
        return;
    }
    if (l < 0) {
        x -= l;
        w += l;
        l = 0;
    }
    if (t < 0) {
        y -= t;
        h += t;
        t = 0;
    }
#endif

    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        l += g_clipRect.left - x;
        x = g_clipRect.left;
    }
    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        t += g_clipRect.top - y;
        y = g_clipRect.top;
    }
    if (x + w >= g_clipRect.right) {
        w = g_clipRect.right - x;
    }

    if (y + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - y;
    }

#ifdef A2CLIENT
    if (l >= src_width || t >= src_height) {
        return;
    }
    if (l + w > src_width) {
        w = src_width - l;
    }
    if (t + h > src_height) {
        h = src_height - t;
    }
#endif

    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2;
    uint16_t* src = (uint16_t*)(src_data + (((src_height - 1) - t) * src_width + l) * 2);
    for (; h; h--) {
        gfx_simd::Blit16MaskedSpan((uint16_t*)dst, src, w);
        dst += g_selDrawBitmap.lPitch;
        src -= src_width;
    }
}

// 4550e8 (client: 458d28)
void Blit16Add(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t* src_data, int32_t src_width, int32_t src_height) {
    int32_t w = r - l;
    int32_t h = b - t;

#ifdef A2CLIENT
    if (src_data == nullptr || g_selDrawBitmap.lpSurface == nullptr || src_width <= 0 || src_height <= 0) {
        return;
    }
    if (l < 0) {
        x -= l;
        w += l;
        l = 0;
    }
    if (t < 0) {
        y -= t;
        h += t;
        t = 0;
    }
#endif

    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        l += g_clipRect.left - x;
        x = g_clipRect.left;
    }
    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        t += g_clipRect.top - y;
        y = g_clipRect.top;
    }
    if (x + w >= g_clipRect.right) {
        w = g_clipRect.right - x;
    }

    if (y + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - y;
    }

#ifdef A2CLIENT
    if (l >= src_width || t >= src_height) {
        return;
    }
    if (l + w > src_width) {
        w = src_width - l;
    }
    if (t + h > src_height) {
        h = src_height - t;
    }
#endif

    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2;
    uint16_t* src = (uint16_t*)(src_data + (((src_height - 1) - t) * src_width + l) * 2);
    for (; h; h--) {
        gfx_simd::Add16Span((uint16_t*)dst, src, w);
        dst += g_selDrawBitmap.lPitch;
        src -= src_width;
    }
}



// 4559d4 (client: 459614)
void __cdecl BlitRle8(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, const uint16_t* clr) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t *)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle8Cmd cmd = *src;
                src++;
                uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst += count;
                        xx += count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = clr[*src];
                            }
                            src++;
                            dst++;
                            xx++;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count / 2; i > 0; i--) {
                        *(uint32_t*)dst = (clr[src[1]] << 16) | clr[src[0]];
                        src += 2;
                        dst += 2;
                    }
                    if (count & 1) {
                        *dst = clr[*src];
                        src++;
                        dst++;
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            h--;
        }
    }
}


// 456a0d (client: 45a64d)
void __cdecl BlitRle8FlipX(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, const uint16_t* clr) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x + w - 1;
        while (h != 0) {
            while (xx >= x) {
                const Rle8Cmd cmd = *src;
                src++;
                uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst -= count;
                        xx -= count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = clr[*src];
                            }
                            src++;
                            dst--;
                            xx--;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx -= count;
                }
            }
            xx = x + w - 1;
            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count; i > 0; i--) {
                        *dst = clr[ *src ];
                        src++;
                        dst--;
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            h--;
        }
    }
}


// 45614c (client: 459d8c)
void __cdecl BlitLightRle8(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, int32_t blvl) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }
    if (blvl <= 0) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    src += count;
                    if (yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                        const int32_t c0 = (std::max)(xx, static_cast<int32_t>(g_clipRect.left));
                        const int32_t c1 = (std::min)(xx + count, static_cast<int32_t>(g_clipRect.right));
                        if (c0 < c1) {
                            gfx_simd::DarkenRgb565Span(dst + (c0 - xx), c1 - c0, blvl);
                        }
                    }
                    dst += count;
                    xx += count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    src += count;
                    gfx_simd::DarkenRgb565Span(dst, count, blvl);
                    dst += count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            h--;
        }
    }
}

// 457141 (client: 45ad81)
void __cdecl BlitLightRle8FlipX(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, int32_t blvl) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }
    if (blvl <= 0) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x + w - 1;
        while (h != 0) {
            while (xx >= x) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    src += count;
                    if (yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                        const int32_t span_l = xx - count + 1;
                        const int32_t span_r = xx + 1;
                        const int32_t c0 = (std::max)(span_l, static_cast<int32_t>(g_clipRect.left));
                        const int32_t c1 = (std::min)(span_r, static_cast<int32_t>(g_clipRect.right));
                        if (c0 < c1) {
                            gfx_simd::DarkenRgb565Span(dst - count + 1 + (c0 - span_l), c1 - c0, blvl);
                        }
                    }
                    dst -= count;
                    xx -= count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx -= count;
                }
            }
            xx = x + w - 1;
            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    src += count;
                    gfx_simd::DarkenRgb565Span(dst - count + 1, count, blvl);
                    dst -= count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            h--;
        }
    }
}


// 455ce6 (client: 459926)
void __cdecl BlitRle8Blend(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, const uint16_t* clr) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle8Cmd cmd = *src;
                src++;
                uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst += count;
                        xx += count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = ((clr[*src] >> 1) & g_ColorAddMask) + ((*dst >> 1) & g_ColorAddMask);
                            }
                            src++;
                            dst++;
                            xx++;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count; i > 0; i--) {
                        *dst = ((clr[*src] >> 1) & g_ColorAddMask) + ((*dst >> 1) & g_ColorAddMask);
                        src++;
                        dst++;
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            h--;
        }
    }
}


// 456ca7 (client: 45a8e7)
void __cdecl BlitRle8BlendFlipX(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, const uint16_t* clr) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x + w - 1;
        while (h != 0) {
            while (xx >= x) {
                const Rle8Cmd cmd = *src;
                src++;
                uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst -= count;
                        xx -= count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = ((clr[*src] >> 1) & g_ColorAddMask) + ((*dst >> 1) & g_ColorAddMask);
                            }
                            src++;
                            dst--;
                            xx--;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx -= count;
                }
            }
            xx = x + w - 1;
            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count; i > 0; i--) {
                        *dst = ((clr[*src] >> 1) & g_ColorAddMask) + ((*dst >> 1) & g_ColorAddMask);
                        src++;
                        dst--;
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst -= count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            h--;
        }
    }
}



// 4566ff (client: 45a33f)
void __cdecl BlitLightRle8Tilt(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, int32_t blvl, int32_t tilt) {
    int32_t off = (tilt * h) / 65536;
    int32_t aoff = abs(off);

    if (x + w + aoff <= g_clipRect.left) {
        return;
    }
    if (x - aoff >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }
    if (blvl <= 0) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;
    int32_t tl = 0;

    if (x - aoff < g_clipRect.left || x + w + aoff > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (off + x) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    src += count;
                    if (yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                        const int32_t sx = xx + off;
                        const int32_t c0 = (std::max)(sx, static_cast<int32_t>(g_clipRect.left));
                        const int32_t c1 = (std::min)(sx + count, static_cast<int32_t>(g_clipRect.right));
                        if (c0 < c1) {
                            gfx_simd::DarkenRgb565Span(dst + (c0 - sx), c1 - c0, blvl);
                        }
                    }
                    dst += count;
                    xx += count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    int32_t tmp = tl + count * tilt;
                    tl = tmp & 0xffff;
                    tmp = (int16_t)(tmp >> 16);
                    off -= tmp;

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch - tmp * 2);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }

            int32_t tmp = tl + tilt;
            tl = tmp & 0xffff;
            tmp = (int16_t)(tmp >> 16);
            off -= tmp;

            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - (w + tmp) * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (off + x) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    src += count;
                    gfx_simd::DarkenRgb565Span(dst, count, blvl);
                    dst += count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    int32_t tmp = tl + count * tilt;
                    tl = tmp & 0xffff;
                    tmp = (int16_t)(tmp >> 16);

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch - tmp * 2);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            int32_t tmp = tl + tilt;
            tl = tmp & 0xffff;
            tmp = (int16_t)(tmp >> 16);

            dst = (uint16_t*)((uint8_t*)dst - (w + tmp) * 2 + dstpitch);
            h--;
        }
    }
}

// 4576b1 (client: 45b2f1)
void __cdecl BlitLightRle8TiltFlipX(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, int32_t blvl, int32_t tilt) {
    int32_t off = (tilt * h) / 65536;
    int32_t aoff = abs(off);

    if (x + w + aoff <= g_clipRect.left) {
        return;
    }
    if (x - aoff >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }
    if (blvl <= 0) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;
    int32_t tl = 0;

    if (x - aoff < g_clipRect.left || x + w + aoff > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (off + x + w - 1) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x + w - 1;
        while (h != 0) {
            while (xx >= x) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    src += count;
                    if (yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                        const int32_t span_l = xx + off - count + 1;
                        const int32_t span_r = xx + off + 1;
                        const int32_t c0 = (std::max)(span_l, static_cast<int32_t>(g_clipRect.left));
                        const int32_t c1 = (std::min)(span_r, static_cast<int32_t>(g_clipRect.right));
                        if (c0 < c1) {
                            gfx_simd::DarkenRgb565Span(dst - count + 1 + (c0 - span_l), c1 - c0, blvl);
                        }
                    }
                    dst -= count;
                    xx -= count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    int32_t tmp = tl + count * tilt;
                    tl = tmp & 0xffff;
                    tmp = (int16_t)(tmp >> 16);
                    off -= tmp;

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch - tmp * 2);
                    h -= count;
                } else {
                    dst -= count;
                    xx -= count;
                }
            }

            int32_t tmp = tl + tilt;
            tl = tmp & 0xffff;
            tmp = (int16_t)(tmp >> 16);
            off -= tmp;

            xx = x + w - 1;
            dst = (uint16_t*)((uint8_t*)dst + (w - tmp) * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (off + x + w - 1) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    xx += count;
                    src += count;
                    gfx_simd::DarkenRgb565Span(dst - count + 1, count, blvl);
                    dst -= count;
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    int32_t tmp = tl + count * tilt;
                    tl = tmp & 0xffff;
                    tmp = (int16_t)(tmp >> 16);

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch - tmp * 2);
                    h -= count;
                } else {
                    dst -= count;
                    xx += count;
                }
            }
            int32_t tmp = tl + tilt;
            tl = tmp & 0xffff;
            tmp = (int16_t)(tmp >> 16);

            dst = (uint16_t*)((uint8_t*)dst + (w - tmp) * 2 + dstpitch);
            h--;
        }
    }
}



// 455c55 (client: 459895)
void __cdecl BlitRle8IndexMask(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, uint8_t mv) {
    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + x + y * dstpitch;
    while (h > 0) {
        int32_t xx = 0;
        while (xx < w) {
            const Rle8Cmd cmd = *src;
            src++;
            const uint8_t count = cmd.count;
            if (cmd.op == Rle8Cmd::OP_PIXELS) {
                xx += count;
                src += count;

                for (int i = count; i > 0; i--) {
                    *dst = mv;
                    dst++;
                }
            } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                if (h <= count) {
                    return;
                }

                dst = (uint8_t*)dst + count * dstpitch;
                h -= count;
            } else {
                dst += count;
                xx += count;
            }
        }

        dst = (uint8_t*)dst - w + dstpitch;
        h--;
    }
}


// 459f3d (client: 45db6b)
void __cdecl BlitRle16(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t* src, const uint16_t* clr) { //
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle16Cmd cmd = *src;
                src++;
                uint16_t count = cmd.count;
                if (cmd.op == Rle16Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst += count;
                        xx += count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                const Rle16Pixel px = *src;
                                *dst = clr[px.clut_index] + gfx_simd::DarkenRgb565Scalar(*dst, 15u - px.alpha_level);
                            }
                            src++;
                            dst++;
                            xx++;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle16Cmd cmd = *src;
                src++;
                const uint16_t count = cmd.count;
                if (cmd.op == Rle16Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count; i > 0; i--) {
                        const Rle16Pixel px = *src;
                        *dst = clr[px.clut_index] + gfx_simd::DarkenRgb565Scalar(*dst, 15u - px.alpha_level);
                        src++;
                        dst++;
                    }
                } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                    dst += count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            h--;
        }
    }
}

// 45a2b2 (client: 45dee0)
void __cdecl BlitRle16FlipX(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t* src, const uint16_t* clr) { //
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x + w - 1;
        while (h != 0) {
            while (xx >= x) {
                const Rle16Cmd cmd = *src;
                src++;
                uint16_t count = cmd.count;
                if (cmd.op == Rle16Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst -= count;
                        xx -= count;
                    } else {
                        while (count) {
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                const Rle16Pixel px = *src;
                                *dst = clr[px.clut_index] + gfx_simd::DarkenRgb565Scalar(*dst, 15u - px.alpha_level);
                            }
                            src++;
                            dst--;
                            xx--;
                            count--;
                        }
                    }
                } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                    dst -= count;
                    xx -= count;
                }
            }
            xx = x + w - 1;
            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + w - 1) * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle16Cmd cmd = *src;
                src++;
                const uint16_t count = cmd.count;
                if (cmd.op == Rle16Cmd::OP_PIXELS) {
                    xx += count;
                    for (int i = count; i > 0; i--) {
                        const Rle16Pixel px = *src;
                        *dst = clr[px.clut_index] + gfx_simd::DarkenRgb565Scalar(*dst, 15u - px.alpha_level);
                        src++;
                        dst--;
                    }
                } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                    dst -= count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst + w * 2 + dstpitch);
            h--;
        }
    }
}

// 455761 (client: 4593a1)
void __cdecl BlitRle4(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t* src, const uint16_t* clr) {
    if (x + w <= g_clipRect.left) {
        return;
    }
    if (x >= g_clipRect.right) {
        return;
    }
    if (y + h <= g_clipRect.top) {
        return;
    }
    if (y >= g_clipRect.bottom) {
        return;
    }

    const uint32_t dstpitch = g_selDrawBitmap.lPitch;

    if (x < g_clipRect.left || x + w > g_clipRect.right || y < g_clipRect.top || y + h > g_clipRect.bottom) {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        int32_t yy = y;
        int32_t xx = x;
        while (h != 0) {
            while (xx - x < w) {
                const Rle8Cmd cmd = *src;
                src++;
                uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    if (yy < g_clipRect.top || yy >= g_clipRect.bottom) {
                        src += count;
                        dst += count * 2;
                        xx += count * 2;

                        if ((src[-1] & 0xf0) == 0) {
                            dst--;
                            xx--;
                        }
                    } else {
                        while (count) {
                            uint8_t bb = *src;
                            src++;

                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = clr[bb & 0xf];
                            }
                            dst++;
                            xx++;

                            bb >>= 4;
                            if (bb == 0) {
                                break;
                            }
                            if (xx >= g_clipRect.left && xx < g_clipRect.right) {
                                *dst = clr[bb];
                            }
                            dst++;
                            xx++;

                            count--;
                        }
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            yy++;
            h--;
        }
    } else {
        uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + x * 2 + y * dstpitch);
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const Rle8Cmd cmd = *src;
                src++;
                const uint8_t count = cmd.count;
                if (cmd.op == Rle8Cmd::OP_PIXELS) {
                    for (int i = count; i > 0; i--) {
                        uint8_t bb = *src;
                        src++;

                        *dst = clr[bb & 0xf];
                        dst++;
                        xx++;

                        bb >>= 4;
                        if (bb == 0) {
                            break;
                        }
                        *dst = clr[bb];
                        dst++;
                        xx++;
                    }
                } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                    if (h <= count) {
                        return;
                    }

                    dst = (uint16_t*)((uint8_t*)dst + count * dstpitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }

            dst = (uint16_t*)((uint8_t*)dst - w * 2 + dstpitch);
            h--;
        }
    }
}



// 4586a4 (client: 45c2d2)
void __cdecl SetPixelColor(int32_t x, int32_t y, uint32_t clr) {
    // Маршрутизация через активный пайплайн: в GPU-режиме (внутри
    // RenderScope) пиксель уходит в текущий sprite-кадр (GUI FBO),
    // а не только в CPU back surface.
    RenderPipeline* pipeline = GetRenderPipeline();
    if (pipeline != nullptr) {
        pipeline->SetPixelColor(x, y, clr);
        return;
    }
    if (x >= g_clipRect.left && x < g_clipRect.right &&
        y >= g_clipRect.top && y < g_clipRect.bottom) {
        ((uint16_t*)g_selDrawBitmap.lpSurface)[x + y * (g_selDrawBitmap.lPitch / 2)] = clr;
    }
}

// 457aa6 (client: 45b6e6)
void __cdecl FillRectClippedCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) {
    if (l < g_clipRect.left) {
        l = g_clipRect.left;
    }
    if (r > g_clipRect.right) {
        r = g_clipRect.right;
    }

    uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + l * 2 + t * g_selDrawBitmap.lPitch);
    int32_t width = r - l;

    if (width <= 0) {
        return;
    }

    for (int32_t y = t; y < b; y++) {
        if (y >= g_clipRect.top && y < g_clipRect.bottom) {
            gfx_simd::Add16ConstSpan(dst, width, clr);
        }
        dst = (uint16_t*)((uint8_t*)dst + g_selDrawBitmap.lPitch);
    }
}

// 457c5d (client: 45b89d)
void __cdecl FillRectBrightnessCpu(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) {
    uint16_t add = (uint16_t)(((((brightness << 4) - 1) >> (8 - g_RBits)) << g_RBitShift) |
                              ((((brightness << 4) - 1) >> (8 - g_GBits)) << g_GBitShift) |
                              ((((brightness << 4) - 1) >> (8 - g_BBits)) << g_BBitShift));

    if (l < g_clipRect.left) {
        l = g_clipRect.left;
    }
    if (r > g_clipRect.right) {
        r = g_clipRect.right;
    }

    uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + l * 2 + t * g_selDrawBitmap.lPitch);
    int32_t width = r - l;

    if (width <= 0) {
        return;
    }

    for (int32_t y = t; y < b; y++) {
        if (y >= g_clipRect.top && y < g_clipRect.bottom) {
            gfx_simd::DarkenAddRgb565Span(dst, width, brightness, add);
        }
        dst = (uint16_t*)((uint8_t*)dst + g_selDrawBitmap.lPitch);
    }
}

// 4586fe (client: 45c32c)
void __cdecl PlotPixelBlend(int32_t x, int32_t y, int32_t r, int32_t g, int32_t b, int32_t alpha) {
    if (x < g_clipRect.left || x >= g_clipRect.right || y < g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    if (alpha < 0) {
        alpha = 0;
    }

    uint16_t* dst = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + (x + y * (g_selDrawBitmap.lPitch >> 1)) * 2);
    uint16_t pixel = *dst;

    int32_t src_r = ((pixel & g_RBitMask) >> g_RBitShift) << (8 - g_RBits);
    int32_t src_g = ((pixel & g_GBitMask) >> g_GBitShift) << (8 - g_GBits);
    int32_t src_b = ((pixel & g_BBitMask) >> g_BBitShift) << (8 - g_BBits);

    int32_t new_r = (((255 - alpha) * src_r) / 255 + (r * alpha) / 255) >> (8 - g_RBits);
    int32_t new_g = (((255 - alpha) * src_g) / 255 + (g * alpha) / 255) >> (8 - g_GBits);
    int32_t new_b = (((255 - alpha) * src_b) / 255 + (b * alpha) / 255) >> (8 - g_BBits);

    *dst = (uint16_t)((new_r << g_RBitShift) | (new_g << g_GBitShift) | (new_b << g_BBitShift));
}

// 4588ec (client: 45c51a)
void __cdecl PlotGlowDot(int32_t x, int32_t y, int32_t r, int32_t g, int32_t b, int32_t alpha) {
    PlotPixelBlend(x, y, r, g, b, alpha);
    PlotPixelBlend(x + 1, y, r, g, b, alpha * 3 / 4);
    PlotPixelBlend(x, y + 1, r, g, b, alpha * 3 / 4);
    PlotPixelBlend(x - 1, y, r, g, b, alpha * 3 / 4);
    PlotPixelBlend(x, y - 1, r, g, b, alpha * 3 / 4);
    PlotPixelBlend(x + 2, y, r, g, b, alpha / 2);
    PlotPixelBlend(x, y + 2, r, g, b, alpha / 2);
    PlotPixelBlend(x - 2, y, r, g, b, alpha / 2);
    PlotPixelBlend(x, y - 2, r, g, b, alpha / 2);
    PlotPixelBlend(x + 1, y + 1, r, g, b, alpha / 4);
    PlotPixelBlend(x - 1, y + 1, r, g, b, alpha / 4);
    PlotPixelBlend(x + 1, y - 1, r, g, b, alpha / 4);
    PlotPixelBlend(x - 1, y - 1, r, g, b, alpha / 4);
}

// 457dcc (client: 45ba0c)
void __cdecl FillRectColorCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    uint16_t* sp = (uint16_t*)g_selDrawBitmap.lpSurface;

    int32_t w = abs(r - l);
    int32_t h = abs(b - t);

    int32_t bb;
    int32_t rr;
    int32_t dl;
    int32_t dd;
    int32_t dp;

    if (h < w) {
        dp = h * 2 - w;
        dl = h - w;
        rr = r;
        dd = h;
    } else {
        dp = w * 2 - h;
        dl = w - h;
        bb = b;
        dd = w;
    }

    dd *= 2;
    dl *= 2;

    int32_t dx = 1;
    if (r < l) {
        dx = -1;
    }

    int32_t dy = 1;
    if (b < t) {
        dy = -1;
    }

    int32_t xx = l;
    int32_t yy = t;

    if (l >= g_clipRect.left && l < g_clipRect.right &&
        t >= g_clipRect.top && t < g_clipRect.bottom) {
        sp[l + t * (g_selDrawBitmap.lPitch / 2)] = clr;
    }

    if (h < w) {
        while (xx != rr) {
            xx += dx;
            w = dd;
            if (dp > -1) {
                yy += dy;
                w = dl;
            }
            dp += w;

            if (xx >= g_clipRect.left && xx < g_clipRect.right &&
                yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                sp[xx + yy * (g_selDrawBitmap.lPitch / 2)] = clr;
            }
        }
    } else {
        while (yy != bb) {
            yy += dy;
            w = dd;
            if (dp > -1) {
                xx += dx;
                w = dl;
            }
            dp += w;

            if (xx >= g_clipRect.left && xx < g_clipRect.right &&
                yy >= g_clipRect.top && yy < g_clipRect.bottom) {
                sp[xx + yy * (g_selDrawBitmap.lPitch / 2)] = clr;
            }
        }
    }
}

// 4579d8 (client: 45b618)
void __cdecl FillRectColorSimpleCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    if (g_IsServer != 0) {
        return;
    }

    if (l < g_clipRect.left) {
        l = g_clipRect.left;
    }
    if (r > g_clipRect.right) {
        r = g_clipRect.right;
    }
    if (t < g_clipRect.top) {
        t = g_clipRect.top;
    }
    if (b > g_clipRect.bottom) {
        b = g_clipRect.bottom;
    }

    const int32_t num = r - l;
    if (num <= 0) {
        return;
    }

    const uint16_t clr16 = static_cast<uint16_t>(clr);
    for (int32_t y = t; y < b; y++) {
        uint16_t* dout = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + l * 2);
        gfx_simd::Fill16Span(dout, num, clr16);
    }
}

// 457b6f (client: 45b7af)
void __cdecl ShadowRectCpu(Rect rect, int shadow) {
    rect.IntersectRect(rect, g_clipRect);

    const int32_t w = rect.Width();
    if (w <= 0 || rect.Height() <= 0) {
        return;
    }

    uint16_t* px = (uint16_t*)g_selDrawBitmap.lpSurface + (g_selDrawBitmap.lPitch / 2) * rect.top + rect.left;
    for (int32_t y = rect.top; y < rect.bottom; y++) {
        gfx_simd::DarkenRgb565Span(px, w, shadow);
        px += g_selDrawBitmap.lPitch / 2;
    }
}


// 45424d (client: 457e8d)
void CopyIndexedSkip0(uint8_t* dst, uint8_t* src, int32_t size) {
    while (size > 0) {
        uint8_t px = *src;
        if (px != 0) {
            *dst = px;
        }
        dst++;
        src++;
        size--;
    }
}


struct DeformDivTables {
    int32_t pix_step[256];
    uint32_t recip[256];
};

static constexpr DeformDivTables MakeDeformDivTables() {
    DeformDivTables t{};
    t.pix_step[0] = 0;
    t.recip[0] = 0;
    t.pix_step[1] = 32 << 16;
    t.recip[1] = 0;
    for (uint32_t d = 2; d < 256; ++d) {
        t.pix_step[d] = (32 << 16) / static_cast<int32_t>(d);
        t.recip[d] = static_cast<uint32_t>(((1ULL << 32) + d - 1) / d);
    }
    return t;
}

static constexpr DeformDivTables kDeformDiv = MakeDeformDivTables();

static inline int32_t FastDivByRows(int32_t diff, int32_t rows) {
    if (diff == 0) {
        return 0;
    }
    if (rows == 1) {
        return diff;
    }
    const uint32_t mag = diff < 0 ? (0u - static_cast<uint32_t>(diff)) : static_cast<uint32_t>(diff);
    if (rows < 256 && mag < 0x1000000u) {
        const int32_t q = static_cast<int32_t>((static_cast<uint64_t>(mag) * kDeformDiv.recip[rows]) >> 32);
        return diff < 0 ? -q : q;
    }
    return diff / rows;
}

// 458b29 (client: 45c757)
void DrawFlatTile(int32_t x, int32_t y, int32_t l1, int32_t l2, int32_t l3, int32_t l4, uint8_t* src, uint16_t* pal) {
#ifdef A2CLIENT
    if (x + 32 <= g_clipRect.left || x >= g_clipRect.right || y >= g_clipRect.bottom || y + 32 <= g_clipRect.top) {
        return;
    }
    const int32_t i_start = (std::max)(0, static_cast<int32_t>(g_clipRect.left) - x);
    const int32_t i_end = (std::min)(32, static_cast<int32_t>(g_clipRect.right) - x);
    if (i_start >= i_end) {
        return;
    }
#else
    if (x < g_clipRect.left || x + 32 > g_clipRect.right || y >= g_clipRect.bottom || y + 32 <= g_clipRect.top) {
        return;
    }
    const int32_t i_start = 0;
    const int32_t i_end = 32;
#endif

    const int32_t y_start = (std::max)(y, static_cast<int32_t>(g_clipRect.top));
    const int32_t y_end = (std::min)(y + 32, static_cast<int32_t>(g_clipRect.bottom));
    if (y_start >= y_end) {
        return;
    }

    const int32_t y_skip = y_start - y;
    const int32_t pitch = g_selDrawBitmap.lPitch;
    uint8_t* dst_row = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y_start * pitch + x * 2;
    const uint8_t* src_row = src + y_skip * 32;

    if (l1 == l2 && l1 == l3 && l1 == l4) {
        const uint16_t* pal_row = pal + (l1 << 8);
        for (int32_t yy = y_start; yy < y_end; yy++) {
            uint16_t* dst16 = reinterpret_cast<uint16_t*>(dst_row);
            for (int32_t i = i_start; i < i_end; i++) {
                dst16[i] = pal_row[src_row[i]];
            }
            dst_row += pitch;
            src_row += 32;
        }
        return;
    }

    const int32_t tl = (l2 - l1) << 4; // top light diff
    const int32_t bl = (l4 - l3) << 4; // bottom light diff

    int32_t cur_l1 = (l1 << 9) + i_start * tl;
    int32_t cur_l3 = (l3 << 9) + i_start * bl;

    // Process 4 columns at a time so light accumulators stay in registers and writes are contiguous.
    int32_t i = i_start;
    for (; i + 4 <= i_end; i += 4) {
        const int32_t lstep0 = (cur_l3 - cur_l1) / 32;
        int32_t lght0 = cur_l1 + 0x100 + y_skip * lstep0;
        cur_l1 += tl;
        cur_l3 += bl;

        const int32_t lstep1 = (cur_l3 - cur_l1) / 32;
        int32_t lght1 = cur_l1 + 0x100 + y_skip * lstep1;
        cur_l1 += tl;
        cur_l3 += bl;

        const int32_t lstep2 = (cur_l3 - cur_l1) / 32;
        int32_t lght2 = cur_l1 + 0x100 + y_skip * lstep2;
        cur_l1 += tl;
        cur_l3 += bl;

        const int32_t lstep3 = (cur_l3 - cur_l1) / 32;
        int32_t lght3 = cur_l1 + 0x100 + y_skip * lstep3;
        cur_l1 += tl;
        cur_l3 += bl;

        uint8_t* row_dst = dst_row + i * 2;
        const uint8_t* row_src = src_row + i;
        for (int32_t yy = y_start; yy < y_end; yy++) {
            uint16_t* dst16 = reinterpret_cast<uint16_t*>(row_dst);
            dst16[0] = pal[((lght0 & ~0x1ff) >> 1) + row_src[0]];
            dst16[1] = pal[((lght1 & ~0x1ff) >> 1) + row_src[1]];
            dst16[2] = pal[((lght2 & ~0x1ff) >> 1) + row_src[2]];
            dst16[3] = pal[((lght3 & ~0x1ff) >> 1) + row_src[3]];
            lght0 += lstep0;
            lght1 += lstep1;
            lght2 += lstep2;
            lght3 += lstep3;
            row_dst += pitch;
            row_src += 32;
        }
    }
    for (; i < i_end; i++) {
        const int32_t lstep = (cur_l3 - cur_l1) / 32;
        int32_t lght = cur_l1 + 0x100 + y_skip * lstep;
        uint8_t* col_dst = dst_row + i * 2;
        const uint8_t* col_src = src_row + i;
        for (int32_t yy = y_start; yy < y_end; yy++) {
            *reinterpret_cast<uint16_t*>(col_dst) = pal[((lght & ~0x1ff) >> 1) + *col_src];
            lght += lstep;
            col_dst += pitch;
            col_src += 32;
        }
        cur_l1 += tl;
        cur_l3 += bl;
    }
}


// 458ca0 (client: 45c8ce)
void DrawDeformedTile(int32_t x0, int32_t x1, int32_t h0, int32_t h1, int32_t h2, int32_t h3, int32_t l1, int32_t l2, int32_t l3, int32_t l4, uint8_t* src, uint16_t* pal) {
    const int32_t clip_left = g_clipRect.left;
    const int32_t clip_right = g_clipRect.right;
    const int32_t clip_top = g_clipRect.top;
    const int32_t clip_bottom = g_clipRect.bottom;
#ifdef A2CLIENT
    if (x1 <= clip_left || x0 >= clip_right ||
#else
    if (x0 < clip_left || x1 > clip_right ||
#endif
        (h0 >= clip_bottom && h1 >= clip_bottom) ||
        (h2 < clip_top && h3 < clip_top)) {
        return;
    }

    int32_t dtop = abs(h1 - h0);
    int32_t dbtm = abs(h3 - h2);
    int32_t tl = (l2 - l1) << 4;
    int32_t bl = (l4 - l3) << 4;

    l1 <<= 9;
    l3 <<= 9;

    int32_t tidx = 0;
    int32_t bidx = 0;

    if (h1 < h0) {
        tidx = dtop - 1;
    }

    if (h2 < h3) {
        bidx = dbtm - 1;
    }

    bool bVar2 = false;
    bool bVar3 = false;

    const int32_t pitch = g_selDrawBitmap.lPitch;
    uint8_t* const surf_base = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface);

    for (int32_t i = 0; i < 32; i++) {
        if (!bVar2) {
            if (h0 < h1) {
                while (g_TerrainHelper[dtop][tidx] <= i && tidx < dtop) {
                    h0++;
                    tidx++;
                }
            } else {
                while (32 - g_TerrainHelper[dtop][tidx] <= i && tidx > -1) {
                    h0--;
                    tidx--;
                }
            }

            if (tidx < 0 || tidx == dtop) {
                bVar2 = true;
            }
        }

        if (!bVar3) {
            if (h2 < h3) {
                while (32 - g_TerrainHelper[dbtm][bidx] <= i && bidx > -1) {
                    h2++;
                    bidx--;
                }
            } else {
                while (g_TerrainHelper[dbtm][bidx] <= i && bidx < dbtm) {
                    h2--;
                    bidx++;
                }
            }

            if (bidx < 0 || bidx == dbtm) {
                bVar3 = true;
            }
        }

        const int32_t orig_rows = h2 - h0;
#ifdef A2CLIENT
        if (orig_rows > 0 && x0 + i >= clip_left && x0 + i < clip_right) {
#else
        if (orig_rows > 0) {
#endif
            const int32_t y_start = (std::max)(h0, clip_top);
            const int32_t y_end = (std::min)(h2, clip_bottom);
            if (y_start < y_end) {
                const int32_t pix_step = (orig_rows < 256) ? kDeformDiv.pix_step[orig_rows] : ((32 << 16) / orig_rows);
                const int32_t light_step = FastDivByRows(l3 - l1, orig_rows);
                const int32_t skip = y_start - h0;
                int32_t num_rows = y_end - y_start;
                int32_t pix_float = skip * pix_step;
                int32_t lght = l1 + 0x100 + skip * light_step;
                const uint8_t* srcpx = src + i;
                uint8_t* out_dst = surf_base + y_start * pitch + (x0 + i) * 2;

                if (light_step == 0) {
                    const uint16_t* pal_col = pal + ((lght & ~0x1ff) >> 1);
                    do {
                        *reinterpret_cast<uint16_t*>(out_dst) = pal_col[srcpx[(pix_float >> 16) << 5]];
                        out_dst += pitch;
                        pix_float += pix_step;
                    } while (--num_rows > 0);
                } else {
                    do {
                        const int32_t pal_idx = (lght & ~0x1ff) >> 1; // 256 entries per light level
                        *reinterpret_cast<uint16_t*>(out_dst) = pal[pal_idx + srcpx[(pix_float >> 16) << 5]];
                        out_dst += pitch;
                        lght += light_step;
                        pix_float += pix_step;
                    } while (--num_rows > 0);
                }
            }
        }

        l1 += tl;
        l3 += bl;
    }
}



#ifdef A2CLIENT
static inline void ZeroClippedSpan16(uint8_t* row_base, int32_t sx, int32_t ex) {
    int32_t cx0 = (std::max)(sx, (int32_t)g_clipRect.left);
    int32_t cx1 = (std::min)(ex, (int32_t)g_clipRect.right);
    if (cx0 < cx1) {
        memset(row_base + cx0 * 2, 0, (size_t)(cx1 - cx0) * 2);
    }
}

static inline void GreyClippedSpan16(uint8_t* row_base, int32_t sx, int32_t ex) {
    int32_t cx0 = (std::max)(sx, (int32_t)g_clipRect.left);
    int32_t cx1 = (std::min)(ex, (int32_t)g_clipRect.right);
    if (cx0 < cx1) {
        gfx_simd::HalveRgb565Span((uint16_t*)(row_base + cx0 * 2), cx1 - cx0, g_ColorAddMask);
    }
}
#endif

// 458fe6 (client: 45cc14)
void FillFlatTerrain(int32_t x, int32_t h0, int32_t h2) {
#ifdef A2CLIENT
    int32_t x_start = (std::max)(x, (int32_t)g_clipRect.left);
    int32_t x_end = (std::min)(x + 32, (int32_t)g_clipRect.right);
    if (x_start >= x_end || h0 >= g_clipRect.bottom || h2 < g_clipRect.top) {
        return;
    }
#else
    if (h0 >= g_clipRect.bottom || h2 < g_clipRect.top) {
        return;
    }
#endif

    if (h0 < g_clipRect.top) {
        h0 = g_clipRect.top;
    }

    int32_t num_rows = h2 - h0;
    if (g_clipRect.bottom < h2) {
        num_rows = g_clipRect.bottom - h0;
    }

#ifdef A2CLIENT
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x_start * 2;
    size_t span_bytes = (size_t)(x_end - x_start) * 2;
    while (num_rows > 0) {
        memset(dst, 0, span_bytes);

        dst += g_selDrawBitmap.lPitch;
        num_rows--;
    }
#else
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x * 2;
    while (num_rows > 0) {
        memset(dst, 0, 32 * 2);

        dst += g_selDrawBitmap.lPitch;
        num_rows--;
    }
#endif
}

// 4590ef (client: 45cd1d)
void FillDeformedTerrain(int32_t x0, int32_t x1, int32_t h0, int32_t h1, int32_t h2, int32_t h3) {
#ifdef A2CLIENT
    if (x1 <= g_clipRect.left || x0 >= g_clipRect.right ||
#else
    if (x0 < g_clipRect.left || x1 > g_clipRect.right ||
#endif
        (h0 >= g_clipRect.bottom && h1 >= g_clipRect.bottom) ||
        (h2 < g_clipRect.top && h3 < g_clipRect.top)) {
        return;
    }

    int32_t local_30 = h3;
    if (h2 < h3) {
        local_30 = h2;
    }

    int32_t local_34 = h1;
    if (h1 < h0) {
        local_34 = h0;
    }

    if (local_34 < local_30) {
        if (h0 < h1) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h1 - h0;
            int32_t idx = 0;
            while (h0 < h1) {
                if (h0 >= g_clipRect.top && h0 < g_clipRect.bottom) {
                    uint8_t num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    ZeroClippedSpan16(out_dst - x0 * 2, x0, x0 + num);
#else
                    memset(out_dst, 0, num * 2);
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h0++;
                idx++;
            }
        } else if (h1 < h0) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h1 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h0 - h1;
            int32_t idx = 0;
            while (h1 < h0) {
                if (h1 >= g_clipRect.top && h1 < g_clipRect.bottom) {
                    uint8_t num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    ZeroClippedSpan16(out_dst - x0 * 2, x0 + 32 - num, x0 + 32);
#else
                    memset(out_dst + 32 * 2 - num * 2, 0, num * 2);
#endif
                }
                h1++;
                idx++;
                out_dst += g_selDrawBitmap.lPitch;
            }
        }

        if (local_34 < local_30) {
            FillFlatTerrain(x0, local_34, local_30);
        }

        if (h3 < h2) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h3 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h2 - h3;
            int32_t idx = hid - 1;
            while (h3 < h2) {
                if (h3 >= g_clipRect.top && h3 < g_clipRect.bottom) {
                    uint8_t num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    ZeroClippedSpan16(out_dst - x0 * 2, x0, x0 + num);
#else
                    memset(out_dst, 0, num * 2);
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h3++;
                idx--;
            }
        } else if (h2 < h3) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h2 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h3 - h2;
            int32_t idx = hid - 1;
            while (h2 < h3) {
                if (h2 >= g_clipRect.top && h2 < g_clipRect.bottom) {
                    uint8_t num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    ZeroClippedSpan16(out_dst - x0 * 2, x0 + 32 - num, x0 + 32);
#else
                    memset(out_dst + 32 * 2 - num * 2, 0, num * 2);
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h2++;
                idx--;
            }
        }
    } else {
        FillDeformedLight(x0, x1, h0, h1, h2, h3, 16, 16, 16, 16);
    }
}


// 459449 (client: 45d077)
void FillFlatLight(int32_t x, int32_t y, int32_t t0, int32_t t1, int32_t t2, int32_t t3) {
#ifdef A2CLIENT
    if (x + 32 <= g_clipRect.left || x >= g_clipRect.right || y >= g_clipRect.bottom || y + 32 < g_clipRect.top) {
        return;
    }
#else
    if (x < g_clipRect.left || x + 32 > g_clipRect.right || y >= g_clipRect.bottom || y + 32 < g_clipRect.top) {
        return;
    }
#endif

    const int32_t y_start = (std::max)(y, static_cast<int32_t>(g_clipRect.top));
    const int32_t y_end = (std::min)(y + 32, static_cast<int32_t>(g_clipRect.bottom));
    if (y_start >= y_end) {
        return;
    }

    const int32_t y_skip = y_start - y;
    const int32_t pitch = g_selDrawBitmap.lPitch;
    const int32_t c = 0x10000;
    int32_t tl = ((t1 - t0) * c) >> 4; // top light diff
    int32_t bl = ((t3 - t2) * c) >> 4; // bottom light diff

    t0 *= c * 2;
    t2 *= c * 2;

    const __m128i v16 = _mm_set1_epi16(16);
    const __m128i zero = _mm_setzero_si128();
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + y_start * pitch + x * 2;

    for (int32_t col = 0; col < 32; col += 8) {
        int32_t lght_arr[8];
        int32_t step_arr[8];
        for (int32_t k = 0; k < 8; ++k) {
            const int32_t lstep = (t2 - t0) / 32;
            step_arr[k] = lstep;
            lght_arr[k] = t0 + c + y_skip * lstep;
            t0 += tl;
            t2 += bl;
        }

        const bool group_unclipped = (x + col >= g_clipRect.left && x + col + 8 <= g_clipRect.right);
        if (group_unclipped) {
            __m128i lght_lo = _mm_loadu_si128(reinterpret_cast<const __m128i*>(lght_arr));
            __m128i lght_hi = _mm_loadu_si128(reinterpret_cast<const __m128i*>(lght_arr + 4));
            const __m128i step_lo = _mm_loadu_si128(reinterpret_cast<const __m128i*>(step_arr));
            const __m128i step_hi = _mm_loadu_si128(reinterpret_cast<const __m128i*>(step_arr + 4));
            uint8_t* row = dst;
            for (int32_t yy = y_start; yy < y_end; ++yy) {
                const __m128i lvl = _mm_packs_epi32(_mm_srai_epi32(lght_lo, 17), _mm_srai_epi32(lght_hi, 17));
                __m128i vbr = _mm_sub_epi16(v16, lvl);
                vbr = _mm_min_epi16(_mm_max_epi16(vbr, zero), v16);
                const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(row), gfx_simd::DarkenRgb565Vec(p, vbr));
                lght_lo = _mm_add_epi32(lght_lo, step_lo);
                lght_hi = _mm_add_epi32(lght_hi, step_hi);
                row += pitch;
            }
        } else {
            for (int32_t k = 0; k < 8; ++k) {
                if (x + col + k < g_clipRect.left || x + col + k >= g_clipRect.right) {
                    continue;
                }
                int32_t lght = lght_arr[k];
                const int32_t lstep = step_arr[k];
                uint8_t* pix = dst + k * 2;
                for (int32_t yy = y_start; yy < y_end; ++yy) {
                    const int32_t level = lght >> 17;
                    const uint32_t br = level <= 0 ? 16u : (level >= 16 ? 0u : static_cast<uint32_t>(16 - level));
                    *(uint16_t*)pix = gfx_simd::DarkenRgb565Scalar(*(uint16_t*)pix, br);
                    lght += lstep;
                    pix += pitch;
                }
            }
        }

        dst += 16;
    }
}

// 4595fd (client: 45d22b)
void FillDeformedLight(int32_t x0, int32_t x1, int32_t h0, int32_t h1, int32_t h2, int32_t h3, int32_t t0, int32_t t1, int32_t t2, int32_t t3) {
    const int32_t clip_left = g_clipRect.left;
    const int32_t clip_right = g_clipRect.right;
    const int32_t clip_top = g_clipRect.top;
    const int32_t clip_bottom = g_clipRect.bottom;
#ifdef A2CLIENT
    if (x1 <= clip_left || x0 >= clip_right ||
#else
    if (x0 < clip_left || x1 > clip_right ||
#endif
        (h0 >= clip_bottom && h1 >= clip_bottom) ||
        (h2 < clip_top && h3 < clip_top)) {
        return;
    }

    int32_t dtop = abs(h1 - h0);
    int32_t dbtm = abs(h3 - h2);
    const int32_t c = 0x10000;
    int32_t tl = ((t1 - t0) * c * 2) >> 5;
    int32_t bl = ((t3 - t2) * c * 2) >> 5;

    t0 *= c * 2;
    t2 *= c * 2;

    int32_t tidx = 0;
    if (h0 >= h1 && dtop > 0) {
        tidx = dtop - 1;
    }

    int32_t bidx = 0;
    if (h2 < h3 && dbtm > 0) {
        bidx = dbtm - 1;
    }

    bool bVar2 = false;
    bool bVar3 = false;
    const int32_t pitch = g_selDrawBitmap.lPitch;
    uint8_t* const surf_base = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface);

    for (int32_t i = 0; i < 32; i++) {
        if (!bVar2) {
            if (h0 < h1) {
                while (i >= g_TerrainHelper[dtop][tidx] && tidx < dtop) {
                    h0++;
                    tidx++;
                }
            } else {
                while (i >= 32 - g_TerrainHelper[dtop][tidx] && tidx > -1) {
                    h0--;
                    tidx--;
                }
            }

            if (tidx < 0 || tidx == dtop) {
                bVar2 = true;
            }
        }
        if (!bVar3) {
            if (h2 < h3) {
                while (i >= 32 - g_TerrainHelper[dbtm][bidx] && bidx > -1) {
                    h2++;
                    bidx--;
                }
            } else {
                while (i >= g_TerrainHelper[dbtm][bidx] && bidx < dbtm) {
                    h2--;
                    bidx++;
                }
            }

            if (bidx < 0 || bidx == dbtm) {
                bVar3 = true;
            }
        }

        const int32_t orig_rows = h2 - h0;
#ifdef A2CLIENT
        if (orig_rows > 0 && x0 + i >= clip_left && x0 + i < clip_right) {
#else
        if (orig_rows > 0) {
#endif
            const int32_t y_start = (std::max)(h0, clip_top);
            const int32_t y_end = (std::min)(h2, clip_bottom);
            if (y_start < y_end) {
                const int32_t light_step = FastDivByRows(t2 - t0, orig_rows);
                const int32_t skip = y_start - h0;
                int32_t num_rows = y_end - y_start;
                int32_t uVar10 = t0 + c + skip * light_step;
                uint8_t* dst = surf_base + y_start * pitch + (x0 + i) * 2;

                if (light_step == 0) {
                    const int32_t level = uVar10 >> 17;
                    const uint32_t br = level <= 0 ? 16u : (level >= 16 ? 0u : static_cast<uint32_t>(16 - level));
                    if (br == 0u) {
                        do {
                            *reinterpret_cast<uint16_t*>(dst) = 0;
                            dst += pitch;
                        } while (--num_rows > 0);
                    } else if (br < 16u) {
                        do {
                            *reinterpret_cast<uint16_t*>(dst) = gfx_simd::DarkenRgb565Scalar(*reinterpret_cast<uint16_t*>(dst), br);
                            dst += pitch;
                        } while (--num_rows > 0);
                    }
                } else {
                    do {
                        const int32_t level = uVar10 >> 17;
                        const uint32_t br = level <= 0 ? 16u : (level >= 16 ? 0u : static_cast<uint32_t>(16 - level));
                        *reinterpret_cast<uint16_t*>(dst) = gfx_simd::DarkenRgb565Scalar(*reinterpret_cast<uint16_t*>(dst), br);
                        uVar10 += light_step;
                        dst += pitch;
                    } while (--num_rows > 0);
                }
            }
        }

        t0 += tl;
        t2 += bl;
    }
}


// 45995e (client: 45d58c)
void FillFlatGrey(int32_t x, int32_t h0, int32_t h2) {
#ifdef A2CLIENT
    int32_t x_start = (std::max)(x, (int32_t)g_clipRect.left);
    int32_t x_end = (std::min)(x + 32, (int32_t)g_clipRect.right);
    if (x_start >= x_end || h0 >= g_clipRect.bottom || h2 < g_clipRect.top) {
        return;
    }
#else
    if (h0 >= g_clipRect.bottom || h2 < g_clipRect.top) {
        return;
    }
#endif

    if (h0 < g_clipRect.top) {
        h0 = g_clipRect.top;
    }

    int32_t num_rows = h2 - h0;
    if (g_clipRect.bottom < h2) {
        num_rows = g_clipRect.bottom - h0;
    }

#ifdef A2CLIENT
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x_start * 2;
    int32_t span_cols = x_end - x_start;
    while (num_rows > 0) {
        gfx_simd::HalveRgb565Span((uint16_t*)dst, span_cols, g_ColorAddMask);

        dst += g_selDrawBitmap.lPitch;
        num_rows--;
    }
#else
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x * 2;
    while (num_rows > 0) {
        gfx_simd::HalveRgb565Span((uint16_t*)dst, 32, g_ColorAddMask);

        dst += g_selDrawBitmap.lPitch;
        num_rows--;
    }
#endif
}

// 459b72 (client: 45d7a0)
void FillDeformedGrey(int32_t x0, int32_t x1, int32_t h0, int32_t h1, int32_t h2, int32_t h3) {
#ifdef A2CLIENT
    if (x1 <= g_clipRect.left || x0 >= g_clipRect.right ||
#else
    if (x0 < g_clipRect.left || x1 > g_clipRect.right ||
#endif
        (h0 >= g_clipRect.bottom && h1 >= g_clipRect.bottom) ||
        (h2 < g_clipRect.top && h3 < g_clipRect.top)) {
        return;
    }

    int32_t h_bottom = h3;
    if (h2 < h3) {
        h_bottom = h2;
    }

    int32_t h_top = h1;
    if (h1 < h0) {
        h_top = h0;
    }

    if (h_top < h_bottom) {
        if (h0 < h1) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h0 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h1 - h0;
            int32_t idx = 0;
            while (h0 < h1) {
                if (h0 >= g_clipRect.top && h0 < g_clipRect.bottom) {
#ifdef A2CLIENT
                    GreyClippedSpan16(out_dst - x0 * 2, x0, x0 + g_TerrainHelper[hid][idx]);
#else
                    uint16_t* pix = (uint16_t*)out_dst;
                    for (int num = g_TerrainHelper[hid][idx]; num > 0; num--) {
                        *pix = (*pix >> 1) & g_ColorAddMask;
                        pix++;
                    }
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h0++;
                idx++;
            }
        } else if (h1 < h0) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h1 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h0 - h1;
            int32_t idx = 0;
            while (h1 < h0) {
                if (h1 >= g_clipRect.top && h1 < g_clipRect.bottom) {
                    int num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    GreyClippedSpan16(out_dst - x0 * 2, x0 + 32 - num, x0 + 32);
#else
                    uint16_t* pix = (uint16_t*)(out_dst + 32 * 2 - num * 2);
                    for (; num > 0; num--) {
                        *pix = (*pix >> 1) & g_ColorAddMask;
                        pix++;
                    }
#endif
                }
                h1++;
                idx++;
                out_dst += g_selDrawBitmap.lPitch;
            }
        }

        if (h_top < h_bottom) {
            FillFlatGrey(x0, h_top, h_bottom);
        }

        if (h3 < h2) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h3 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h2 - h3;
            int32_t idx = hid - 1;
            while (h3 < h2) {
                if (h3 >= g_clipRect.top && h3 < g_clipRect.bottom) {
#ifdef A2CLIENT
                    GreyClippedSpan16(out_dst - x0 * 2, x0, x0 + g_TerrainHelper[hid][idx]);
#else
                    uint16_t* pix = (uint16_t*)out_dst;
                    for (int num = g_TerrainHelper[hid][idx]; num > 0; num--) {
                        *pix = (*pix >> 1) & g_ColorAddMask;
                        pix++;
                    }
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h3++;
                idx--;
            }
        } else if (h2 < h3) {
            uint8_t* out_dst = (uint8_t*)g_selDrawBitmap.lpSurface + h2 * g_selDrawBitmap.lPitch + x0 * 2;
            const int32_t hid = h3 - h2;
            int32_t idx = hid - 1;
            while (h2 < h3) {
                if (h2 >= g_clipRect.top && h2 < g_clipRect.bottom) {
                    int num = g_TerrainHelper[hid][idx];
#ifdef A2CLIENT
                    GreyClippedSpan16(out_dst - x0 * 2, x0 + 32 - num, x0 + 32);
#else
                    uint16_t* pix = (uint16_t*)(out_dst + 32 * 2 - num * 2);
                    for (; num > 0; num--) {
                        *pix = (*pix >> 1) & g_ColorAddMask;
                        pix++;
                    }
#endif
                }
                out_dst += g_selDrawBitmap.lPitch;
                h2++;
                idx--;
            }
        }
    } else {
        FillDeformedLight(x0, x1, h0, h1, h2, h3, 8, 8, 8, 8);
    }
}


// 458035 (client: 45bc73)
void __cdecl DrawRectangleFrameCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    FillRectColorCpu(l, t, r, t, clr); //up
    FillRectColorCpu(l, b, r, b, clr); //down
    FillRectColorCpu(r, t, r, b, clr); //right
    FillRectColorCpu(l, t, l, b, clr); //left
}

// --- Диспетчерские обёртки (RenderPipeline) ---
void __cdecl FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    GetRenderPipeline()->FillRectColor(l, t, r, b, clr);
}
void __cdecl FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    GetRenderPipeline()->FillRectColorSimple(l, t, r, b, clr);
}
void __cdecl FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) {
    GetRenderPipeline()->FillRectClipped(l, t, r, b, clr);
}
void __cdecl FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) {
    GetRenderPipeline()->FillRectBrightness(l, t, r, b, brightness);
}
void __cdecl ShadowRect(Rect rect, int shadow) {
    GetRenderPipeline()->ShadowRect(rect, shadow);
}
void __cdecl DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    GetRenderPipeline()->DrawRectangleFrame(l, t, r, b, clr);
}

// 454a54 (client: 458694)
void __cdecl CopySurface16Rect(uint8_t* src, int32_t sx, int32_t sy, uint8_t* dst, int32_t dx, int32_t dy, int32_t w, int32_t h, int32_t sp, int32_t dp) {
    int32_t t = g_clipRect.left - dx;
    if (t > 0) {
        sx += t;
        dx += t;
        w -= t;
    }
    t = (dx + w) - g_clipRect.right;
    if (t > -1) {
        w -= t;
    }

    t = g_clipRect.top - dy;
    if (t > 0) {
        sy += t;
        dy += t;
        h -= t;
    }

    t = (dy + h) - g_clipRect.bottom;
    if (t > -1) {
        h -= t;
    }

    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* s = src + sy * sp + sx * 2;
    uint8_t* d = dst + dy * dp + dx * 2;

    for (; h; h--) {
        memcpy(d, s, w * 2);
        s += sp;
        d += dp;
    }
}

// 454e40 (client: 458a80)
void __cdecl CopyScreenBlock(int32_t sx, int32_t sy, int32_t w, int32_t h) {
    LockTerrainSurface();
    uint8_t* src = (uint8_t*)g_selDrawBitmap.lpSurface;
    int32_t spitch = g_selDrawBitmap.lPitch;
    LockBackSurface();
    uint8_t* dst = (uint8_t*)g_selDrawBitmap.lpSurface;

    int32_t sx32 = sx << 5;
    int32_t sy32 = sy << 5;

    CopySurface16Rect(src, sx32, sy32, dst, 0, 0, w - sx32, h - sy32, spitch, g_selDrawBitmap.lPitch);
    CopySurface16Rect(src, 0, 0, dst, w - sx32, h - sy32, sx32, sy32, spitch, g_selDrawBitmap.lPitch);
    CopySurface16Rect(src, sx32, 0, dst, 0, h - sy32, w - sx32, sy32, spitch, g_selDrawBitmap.lPitch);
    CopySurface16Rect(src, 0, sy32, dst, w - sx32, 0, sx32, h - sy32, spitch, g_selDrawBitmap.lPitch);

    UnlockBackSurface();
    g_selDrawBitmap.lpSurface = src;
    UnlockTerrainSurface();
}

static Rect GetEffectiveDisplaySize() {
    if (g_DisplaySize.right > 0 && g_DisplaySize.bottom > 0) {
        return g_DisplaySize;
    }
    return g_ScreenSize;
}

Point PhysicalToLogicalPoint(POINT pt) {
    Rect disp = GetEffectiveDisplaySize();
    int32_t disp_w = disp.right;
    int32_t disp_h = disp.bottom;
    int32_t scr_w = g_ScreenSize.right;
    int32_t scr_h = g_ScreenSize.bottom;
    if (disp_w <= 1 || disp_h <= 1 || scr_w <= 1 || scr_h <= 1 ||
        (disp_w == scr_w && disp_h == scr_h)) {
        return Point(pt.x, pt.y);
    }

    int32_t px = (std::max)(int32_t(0), (std::min)(static_cast<int32_t>(pt.x), disp_w - 1));
    int32_t py = (std::max)(int32_t(0), (std::min)(static_cast<int32_t>(pt.y), disp_h - 1));
    int32_t lx = static_cast<int32_t>((static_cast<int64_t>(px) * (scr_w - 1) + (disp_w - 1) / 2) / (disp_w - 1));
    int32_t ly = static_cast<int32_t>((static_cast<int64_t>(py) * (scr_h - 1) + (disp_h - 1) / 2) / (disp_h - 1));
    return Point(lx, ly);
}

Point LogicalToPhysicalPoint(int32_t x, int32_t y) {
    Rect disp = GetEffectiveDisplaySize();
    int32_t disp_w = disp.right;
    int32_t disp_h = disp.bottom;
    int32_t scr_w = g_ScreenSize.right;
    int32_t scr_h = g_ScreenSize.bottom;
    if (disp_w <= 1 || disp_h <= 1 || scr_w <= 1 || scr_h <= 1 ||
        (disp_w == scr_w && disp_h == scr_h)) {
        return Point(x, y);
    }

    int32_t lx = (std::max)(0, (std::min)(x, scr_w - 1));
    int32_t ly = (std::max)(0, (std::min)(y, scr_h - 1));
    int32_t px = static_cast<int32_t>((static_cast<int64_t>(lx) * (disp_w - 1) + (scr_w - 1) / 2) / (scr_w - 1));
    int32_t py = static_cast<int32_t>((static_cast<int64_t>(ly) * (disp_h - 1) + (scr_h - 1) / 2) / (scr_h - 1));
    return Point(px, py);
}

Rect LogicalToPhysicalRect(const Rect& rect) {
    Rect disp = GetEffectiveDisplaySize();
    int32_t disp_w = disp.right;
    int32_t disp_h = disp.bottom;
    int32_t scr_w = g_ScreenSize.right;
    int32_t scr_h = g_ScreenSize.bottom;
    if (disp_w <= 0 || disp_h <= 0 || scr_w <= 0 || scr_h <= 0 ||
        (disp_w == scr_w && disp_h == scr_h)) {
        return rect;
    }

    int32_t pl = static_cast<int32_t>((static_cast<int64_t>(rect.left) * disp_w) / scr_w);
    int32_t pt = static_cast<int32_t>((static_cast<int64_t>(rect.top) * disp_h) / scr_h);
    int32_t pr = static_cast<int32_t>((static_cast<int64_t>(rect.right) * disp_w + scr_w - 1) / scr_w);
    int32_t pb = static_cast<int32_t>((static_cast<int64_t>(rect.bottom) * disp_h + scr_h - 1) / scr_h);
    return Rect(pl, pt, pr, pb);
}

Rect PhysicalToLogicalRect(const Rect& rect) {
    Rect disp = GetEffectiveDisplaySize();
    int32_t disp_w = disp.right;
    int32_t disp_h = disp.bottom;
    int32_t scr_w = g_ScreenSize.right;
    int32_t scr_h = g_ScreenSize.bottom;
    if (disp_w <= 0 || disp_h <= 0 || scr_w <= 0 || scr_h <= 0 ||
        (disp_w == scr_w && disp_h == scr_h)) {
        return rect;
    }

    int32_t ll = static_cast<int32_t>((static_cast<int64_t>(rect.left) * scr_w) / disp_w) - 2;
    int32_t lt = static_cast<int32_t>((static_cast<int64_t>(rect.top) * scr_h) / disp_h) - 2;
    int32_t lr = static_cast<int32_t>((static_cast<int64_t>(rect.right) * scr_w + disp_w - 1) / disp_w) + 2;
    int32_t lb = static_cast<int32_t>((static_cast<int64_t>(rect.bottom) * scr_h + disp_h - 1) / disp_h) + 2;
    Rect out((std::max)(0, ll), (std::max)(0, lt), (std::min)(scr_w, lr), (std::min)(scr_h, lb));
    return out;
}

int32_t GetLogicalCursorPos(LPPOINT lpPoint) {
    if (lpPoint == nullptr || !SdlPlatformIsActive()) {
        return 0;
    }
    int32_t lx = 0;
    int32_t ly = 0;
    if (!SdlPlatformGetLogicalCursorPos(&lx, &ly)) {
        return 0;
    }
    lpPoint->x = lx;
    lpPoint->y = ly;
    return 1;
}

int32_t SetLogicalCursorPos(int32_t x, int32_t y) {
    if (!SdlPlatformIsActive()) {
        return 0;
    }
    return SdlPlatformSetLogicalCursorPos(x, y) ? 1 : 0;
}

void PresentPrimarySurfaceRect(const Rect& rect, bool upload_frame, const GpuCursorOverlay* cursor) {
    if (g_IsServer != 0 || g_active_presenter == nullptr) {
        return;
    }
    if (g_active_presenter->RequiresComposeBuffer() && g_compose_buf.IsNull()) {
        return;
    }

    MainWindow* mwnd = GetMainWindow();
    if (mwnd == nullptr) {
        return;
    }
    if (SdlPlatformIsActive()) {
        if (SdlPlatformIsMinimized()) {
            return;
        }
    } else if (mwnd->m_hWnd == nullptr || ::IsIconic(mwnd->m_hWnd)) {
        return;
    }

    g_active_presenter->Present(g_compose_buf, g_ScreenSize, GetEffectiveDisplaySize(), rect, upload_frame, cursor);
}

// 454c74 (client: 4588b4)
void __cdecl gfxFlushRect(const Rect& rect) {
    MainWindow* mwnd = GetMainWindow();

    if (mwnd != nullptr && g_IsServer == 0 && g_surf1_buf.IsNotNull() && g_surf2_buf.IsNotNull()) {
        Rect r;
        r.IntersectRect(&rect, &g_ScreenSize);

        int32_t w = r.Width();
        int32_t h = r.Height();
        if (w < 1 || h < 1) {
            return;
        }

        // rawgl3 presenters composite GPU layers directly: no CPU back→primary
        // surface copy is needed, only dirty tracking/frame wakeup.
        if (g_active_presenter != nullptr && !g_active_presenter->RequiresComposeBuffer()) {
            {
                std::lock_guard<std::mutex> dlock(g_dirty_mutex);
                UnionDirtyRect(g_dirty_rect, r);
            }
            MarkFrameDirty();
#ifdef A2CLIENT
            // CPU path triggers ProcLastScreenshot from UnlockPrimarySurface;
            // the rawgl3 flush skips primary-surface copies, so trigger it here.
            tangar_client::ProcLastScreenshot();
#endif
            return;
        }

        LockBackSurface();

        void* sv = g_selDrawBitmap.lpSurface;

        uint8_t* src = (uint8_t*)g_selDrawBitmap.lpSurface + r.top * g_selDrawBitmap.lPitch + r.left * 2;
        int32_t spitch = g_selDrawBitmap.lPitch;

        LockPrimarySurface();

        CopySurface16Rect(src, 0, 0,
                          (uint8_t*)g_selDrawBitmap.lpSurface + r.top * g_selDrawBitmap.lPitch + r.left * 2, 0, 0,
                          w, h,
                          spitch,
                          g_selDrawBitmap.lPitch);

        UnlockPrimarySurface();

        g_selDrawBitmap.lpSurface = sv;

        UnlockBackSurface();

        // Record the flushed region so the presenter can copy only the changed part
        // into the compose buffer (dirty rect).
        {
            std::lock_guard<std::mutex> dlock(g_dirty_mutex);
            UnionDirtyRect(g_dirty_rect, r);
        }

        MarkFrameDirty();
    }
}

// Accessors to the CPU compose buffer (RGB565).  Used by the shader-based
// terrain renderer (rawgl3) to read GPU-rendered terrain back into the buffer
// the presenter uploads.
uint16_t* GetComposeBuffer() {
    return g_compose_buf.data();
}
int32_t GetComposeWidth() {
    return g_compose_buf.Width();
}
int32_t GetComposeHeight() {
    return g_compose_buf.Height();
}

// 454e18 (client: 458a58)
void __cdecl FlushScreen() {
    gfxFlushRect(Rect(g_ScreenSize));
}



// 45431c (client: 457f5c)
uint32_t LockPrimarySurface() {
    if (g_IsServer || g_surf1_buf.IsNull()) {
        return 0;
    }

    if (g_ddsurf_lock == 0) {
        g_selDrawBitmap.lpSurface = g_surf1_buf.data();
        g_selDrawBitmap.dwWidth = g_ScreenSize.right;
        g_selDrawBitmap.dwHeight = g_ScreenSize.bottom + 1;
        g_selDrawBitmap.lPitch = g_ScreenSize.right * 2;
    }
    g_ddsurf_lock++;
    return 1;
}


// 454378 (client: 457fb8)
uint32_t UnlockPrimarySurface() {
    if (g_IsServer) {
        return 0;
    }

    uint32_t res = 0;
    if (g_ddsurf_lock != 0) {

#ifdef A2CLIENT
        // imp_MakeScreenshotNet (client: 457ff4): capture any armed HAT
        // screenshot request while the primary draw surface is still mapped.
        tangar_client::ProcLastScreenshot();
#endif
        g_ddsurf_lock--;
        res = 1;
    }
    return res;
}


// 45426e (client: 457eae)
uint32_t LockBackSurface() {
    if (g_IsServer || g_surf2_buf.IsNull()) {
        return 0;
    }

    if (g_ddsurf_lock2 == 0) {
        g_selDrawBitmap.lpSurface = g_surf2_buf.data();
        g_selDrawBitmap.dwWidth = g_ScreenSize.right;
        g_selDrawBitmap.dwHeight = g_ScreenSize.bottom + 1;
        g_selDrawBitmap.lPitch = g_ScreenSize.right * 2;
    }
    g_ddsurf_lock2++;
    return 1;
}

// 4542ca (client: 457f0a)
uint32_t UnlockBackSurface() {
    if (g_IsServer) {
        return 0;
    }

    uint32_t res = 0;
    if (g_ddsurf_lock2 != 0) {
        g_ddsurf_lock2--;
        res = 1;
    }
    return res;
}

// 4543ca (client: 45800a)
uint32_t LockTerrainSurface() {
    if (g_IsServer || g_surf3_buf.IsNull()) {
        return 0;
    }

    if (g_ddsurf_lock3 == 0) {
        g_selDrawBitmap.lpSurface = g_surf3_buf.data();
        g_selDrawBitmap.dwWidth = g_surf3_w;
        g_selDrawBitmap.dwHeight = g_surf3_h;
        g_selDrawBitmap.lPitch = g_surf3_w * 2;
    }
    g_ddsurf_lock3++;
    return 1;
}


// 45444f (client: 45808f)
uint32_t UnlockTerrainSurface() {
    if (g_IsServer) {
        return 0;
    }

    uint32_t res = 0;
    if (g_ddsurf_lock3 != 0) {
        g_ddsurf_lock3--;
        res = 1;
    }
    return res;
}

// 4538e1 (client: 457521)
uint32_t GetBackSurfaceLockCount() { return g_ddsurf_lock2; }

// 45455e (client: 45819e)
void __cdecl CopyScreenRectToBmp64(int32_t x, int32_t y, int32_t w, int32_t h, int32_t dw, int32_t dh, uint8_t* dst) {
    int32_t dy = 0;
    int32_t dx = 0;
    if (x < g_clipRect.left) {
        w -= g_clipRect.left - x;
        dx = g_clipRect.left - x;
        x = g_clipRect.left;
    }
    if (y < g_clipRect.top) {
        h -= g_clipRect.top - y;
        dy = g_clipRect.top - y;
        y = g_clipRect.top;
    }
    if (g_clipRect.right <= x + w) {
        w = g_clipRect.right - x;
    }
    if (g_clipRect.bottom <= y + h) {
        h = g_clipRect.bottom - y;
    }


    /* additional checks for destination */
    if (dst == nullptr || g_selDrawBitmap.lpSurface == nullptr || dw <= 0 || dh <= 0 || dx >= dw || dy >= dh) {
        return;
    }
    if (dx + w > dw) {
        w = dw - dx;
    }
    if (dy + h > dh) {
        h = dh - dy;
    }



    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* s = (uint8_t*)g_selDrawBitmap.lpSurface + y * g_selDrawBitmap.lPitch + x * 2;
    uint8_t* d = (uint8_t*)dst + dx * 2 + ((dh - dy) - 1) * dw * 2;
    for (int32_t yy = y; yy < y + h; yy++) {
        memcpy(d, s, w * 2);
        s += g_selDrawBitmap.lPitch;
        d -= dw * 2;
    }
}

// 453f5c (client: 457b9c)
int BitmaskLowBound(uint32_t bm) {
    for (int32_t i = 0; i < 32; i++) {
        if (bm & (1u << i)) {
            return i;
        }
    }
    return -1;
}

// 453f94 (client: 457bd4)
int BitmaskHighBound(uint32_t bm) {
    int32_t max = 31;

    for (int32_t i = max; i >= 0; i--) {
        if (bm & (1u << i)) {
            return i;
        }
    }
    return -1;
}

// 4538eb (client: 45752b)
void CalculateBrightness() {
    MEMORYSTATUS ms;
    GlobalMemoryStatus(&ms);

    g_isLowMemory = ms.dwTotalPhys < 24 * 1000 * 1000;

    for (int32_t i = 1; i < 128; i++) {
        int32_t val = 0;
        for (int32_t j = 0; j < i; j++) {
            val += 32 * 0x10000 / (i + 1);
            g_TerrainHelper[i][j] = (val + 0x8000) >> 16; //  (val + 0x8000) / 0x10000    --- 0.5 round to ceil
        }
    }

    g_ColorAddMask = GetColorRGB(0x7f, 0x7f, 0x7f);
}

// 46011e (client: 463d30)
void CalcColorsAndPalettes() {
    for (int32_t i = 0; i < 0x10; i++) {
        clrsh_Black[i] = GetColorRGB(8, 8, 8);
        clrsh_ShockingBlack[i] = GetColorRGB(i * 0x11, i * 0x11, i * 0x11);
        clrsh_TechBlack[i] = GetColorRGB(i * 0xe, i * 0xe, i * 0xe);
        clrsh_DullGold[i] = GetColorRGB((i * 0xb9) / 0xf, (i * 0x9f) / 0xf, (i * 0x49) / 0xf);
        clrsh_Oxley[i] = GetColorRGB((i * 0x6b) / 0xf, (i * 0x9a) / 0xf, (i * 0x78) / 0xf);
        clrsh_GoldenFizz[i] = GetColorRGB((i * 0xff) / 0xf, (i * 0xff) / 0xf, (i * 0x40) / 0xf);
        clrsh_CoralRed[i] = GetColorRGB((i * 0xff) / 0xf, (i * 0x40) / 0xf, (i * 0x40) / 0xf);
        clrsh_ScreaminGreen[i] = GetColorRGB((i * 0x40) / 0xf, (i * 0xff) / 0xf, (i * 0x40) / 0xf);
        clrsh_LuxorGold[i] = GetColorRGB((i * 0xa0) / 0xf, (i * 0x78) / 0xf, (i * 0x32) / 0xf);
        clrsh_Cumin[i] = GetColorRGB((i * 0x8b) / 0xf, (i * 0x41) / 0xf, (i * 0x20) / 0xf);
        clrsh_CharlieBrown[i] = GetColorRGB((i * 0x96) / 0xf, (i * 0x5a) / 0xf, 0);
        clrsh_CreteToRed[i] = GetColorRGB(0x8d - (i * 0x3d) / 0xf, (i * 0x7e) / 0xf, (i * 0x31) / 0xf);
        clrsh_ScreamGreenToRed[i] = GetColorRGB(0xff - (i * 0xaf) / 0xf, (i * 0xfc) / 0xf, (i * 0x62) / 0xf);
        clrsh_InvBarleyCorn[i] = GetColorRGB(((0xf - i) * 0xa0) / 0xf + 0x20, ((0xf - i) * 0x94) / 0xf + 0x20, ((0xf - i) * 0x58) / 0xf + 0x20);
    }

    // seems this colors was define static, but we do not want useless memory usage. dynamic
    std::vector<RGBQUAD>clrs_husk(256);
    std::vector<RGBQUAD>clrs_paris_daisy(256);
    std::vector<RGBQUAD>clrs_black(256);
    std::vector<RGBQUAD>clrs_brown_derby(256);
    std::vector<RGBQUAD>clrs_tawny_port(256);

    for (int32_t i = 0; i < 0x100; i++) {
        clrs_husk[i].rgbRed = (i * 0xb9) / 0xff;
        clrs_husk[i].rgbGreen = (i * 0x9f) / 0xff;
        clrs_husk[i].rgbBlue = (i * 0x49) / 0xff;
        clrs_paris_daisy[i].rgbRed = (i * 0xff) / 0xff;
        clrs_paris_daisy[i].rgbGreen = (i * 0xff) / 0xff;
        clrs_paris_daisy[i].rgbBlue = (i * 0x74) / 0xff;
        clrs_black[i].rgbRed = 0;
        clrs_black[i].rgbGreen = 0;
        clrs_black[i].rgbBlue = 0;
        clrs_brown_derby[i].rgbRed = (i * 0x41) / 0xff;
        clrs_brown_derby[i].rgbGreen = (i * 0x2f) / 0xff;
        clrs_brown_derby[i].rgbBlue = (i * 0x14) / 0xff;
        clrs_tawny_port[i].rgbRed = (i * 0x65) / 0xff;
        clrs_tawny_port[i].rgbGreen = (i * 0x27) / 0xff;
        clrs_tawny_port[i].rgbBlue = (i * 0x3d) / 0xff;
    }

    palette_husk = new CGamePalette();
    palette_husk->SetPalette(clrs_husk.data(), 0x10, 4, 0);

    palette_paris_daisy = new CGamePalette();
    palette_paris_daisy->SetPalette(clrs_paris_daisy.data(), 0x10, 4, 0);

    palette_black = new CGamePalette();
    palette_black->SetPalette(clrs_black.data(), 0x10, 4, 0);

    palette_brown_derby = new CGamePalette();
    palette_brown_derby->SetPalette(clrs_brown_derby.data(), 0x10, 4, 0);

    palette_tawny_port = new CGamePalette();
    palette_tawny_port->SetPalette(clrs_tawny_port.data(), 0x10, 4, 0);
}


// 45488c (client: 4584cc)
uint32_t InitPixelColors() {
    // Internal software rendering is pinned to 16-bit RGB565; each presenter
    // backend handles conversion to its own display surface format.
    g_RBits = 5;
    g_GBits = 6;
    g_BBits = 5;
    g_RBitShift = 11;
    g_GBitShift = 5;
    g_BBitShift = 0;
    g_RBitMask = 0xF800;
    g_GBitMask = 0x07E0;
    g_BBitMask = 0x001F;

    if (!g_pixel_tables_ready) {
        CalculateBrightness();
        CalcColorsAndPalettes();
        g_pixel_tables_ready = true;
    }

    GetMainWindow()->UpdateClipCursor();

    return g_RBitMask;
}

// 453fcc (client: 457c0c)
int32_t InitVideo() {
    if (g_IsServer) {
        CalcColorsAndPalettes();
        return 1;
    }

    StopGfxPresenter();

    if (g_active_presenter != nullptr) {
        g_active_presenter->Shutdown();
        delete g_active_presenter;
        g_active_presenter = nullptr;
    }

    g_ddsurf_lock = 0;
    g_ddsurf_lock2 = 0;
    g_ddsurf_lock3 = 0;

    g_ScreenSize.top = 0;
    g_ScreenSize.left = 0;
    g_clipRect = g_ScreenSize;

    gfx_bits = 32;

    g_compose_buf.Clear();
    g_surf1_buf.Clear();
    g_surf2_buf.Clear();
    g_surf3_buf.Clear();

    g_surf3_w = ((g_ScreenSize.right - 160) + 31) & ~31;
    g_surf3_h = ((g_ScreenSize.bottom + 31) & ~31) + 1;

    const uint32_t surf12_w = static_cast<uint32_t>(g_ScreenSize.Width());
    const uint32_t surf12_h = static_cast<uint32_t>(g_ScreenSize.Height()) + 1;
    g_compose_buf.Resize(surf12_w, surf12_h);
    g_surf1_buf.Resize(surf12_w, surf12_h);
    g_surf2_buf.Resize(surf12_w, surf12_h);
    g_surf3_buf.Resize(g_surf3_w, g_surf3_h);
    g_compose_buf.Fill(0);
    g_surf1_buf.Fill(0);
    g_surf2_buf.Fill(0);
    g_surf3_buf.Fill(0);

    // Compose buffer starts zeroed, so the presenter must upload a full frame first.
    g_first_present.store(true, std::memory_order_release);

    g_selDrawBitmap = DrawSurfaceDesc{};
    g_selDrawBitmap.lpSurface = g_surf2_buf.data();
    g_selDrawBitmap.dwWidth = g_ScreenSize.right;
    g_selDrawBitmap.dwHeight = g_ScreenSize.bottom + 1;
    g_selDrawBitmap.lPitch = g_ScreenSize.right * 2;

    GfxPresenterType requested = GfxPresenterType::Auto;
#ifdef A2CLIENT
    const char* cfg_name = tangar_cfg::GetPresenter();
    if (!ParseGfxPresenterType(cfg_name, &requested)) {
        log_format("Presenter: unknown presenter '%s', defaulting to 'auto'\n", cfg_name);
        requested = GfxPresenterType::Auto;
    }
#endif

    g_active_presenter = CreateAndInitGfxPresenter(requested);
    if (g_active_presenter == nullptr) {
        return 0;
    }

    if (InitPixelColors() == 0) {
        ShowMessageBox("Unable to set video mode", 0, 0);
        exit(-1);
    }

    g_frame_dirty.store(true, std::memory_order_release);
    g_presenter_active = true;
    g_presenter_was_focused = false;

    return 1;
}

// 4546c6 (client: 458306)
int32_t SetVideoMode() {
    if (g_IsServer) {
        return 1;
    }
    if (g_active_presenter == nullptr) {
        return 0;
    }

    GetMainWindow()->UpdateClipCursor();
    return 1;
}



// 45e0d0 (client: 461cf0)
CGameFont::CGameFont() {
    this->bitmap = nullptr;
    this->char_widths = nullptr;
}

// 45e0f9 (client: 461d19)
CGameFont::~CGameFont() {
    if (this->char_widths) {
        delete[] this->char_widths;
    }

    if (this->bitmap) {
        delete this->bitmap;
    }
}

// 460f60 (client: 464b40)
void CGameFont::DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colosh) {
}

void CGameFont::DrawTxtCpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colosh) {
}

void CGameFont::DrawTextGpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colosh) {
}

// 460f70 (client: 464b50)
uint16_t* CGameFont::GetShadowColors() {
    return nullptr;
}

// 45ebda (client: 4627f6)
void CGameFont::DrawTextWithShadow(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colorsh, int32_t shadow_dxy) {
    uint16_t* shdow = this->GetShadowColors();
    this->DrawTxt(x + shadow_dxy, y + shadow_dxy, txt, align, shdow);
    this->DrawTxt(x, y, txt, align, colorsh);
}


// 45e1f9 (client: 461e19)
int32_t CGameFont::GetStrWidth(const char* str) {
    int32_t wi = 0;
    int ln = strlen(str);

    for (int i = 0; i < ln; i++) {
        char c = str[i];
        if ((uint8_t)c >= ' ') { // 0x20
            if (c == '~') {
                if ((i != ln - 1) && str[i + 1] == '~') {
                    i++;

                    uint8_t n = DecodeChar('~') - 0x20;
                    wi += this->char_widths[n] + this->space;
                    if (n == 0) {
                        wi += this->bitmap->GetHeight(0) / 2;
                    }
                }
            } else {
                uint8_t n = DecodeChar(c) - 0x20;
                wi += this->char_widths[n] + this->space;
                if (n == 0) {
                    wi += this->bitmap->GetHeight(0) / 2;
                }
            }
        }
    }

    return wi;
}


// 402a90 (client: 402860)
int32_t CGameFont::GetHeight() {
    return this->bitmap->GetHeight(0);
}


// 45e959 (client: 462575) - internal
std::vector<std::string>& CGameFont::StrToArray(const char* str) {
    static std::vector<std::string> out;  //static for return

    std::string s = StrFromCStr(str);
    out.clear();

    std::string tmp;

    while (!s.empty()) {
        int pos = StrFind(s, '\r');
        if (pos == -1) {
            break;
        }

        if (s[pos + 1] == '\n') {
            tmp = StrLeft(s, pos + 1);
            StrTrimLeft(tmp);
            out.push_back( tmp );

            s = StrRight(s, IntSize(s) - (pos + 2));
            StrTrimLeft(s);
        }
    }

    if (!s.empty()) {
        out.push_back(s);
    }

    return out;
}

// 45e35f (client: 461f7b) - internal
std::vector<std::string>& CGameFont::StrSplitToFitWidth(const Rect& r, const char* str) {
    static std::vector<std::string> out;  //static for return

    std::string s = StrFromCStr(str);
    std::string tmp1;
    std::string tmp2;

    out.clear();

    StrTrimLeft(s);
    StrTrimRight(s);

    int32_t split_pos;

    const int32_t w = r.Width();
    do {
        int32_t x = 0;
        if (this->GetStrWidth(s.c_str()) >= w) {
            tmp2 = s;
            while (true) {
                split_pos = x;

                int32_t pos = StrFind(tmp2, ' ');
                if (pos == -1) {
                    x = IntSize(s);
                } else {
                    x += pos + 1;
                }

                tmp1 = StrLeft(s, x);

                tmp2 = StrRight(s, IntSize(s) - x);

                if (tmp2.empty()) {
                    if (this->GetStrWidth(tmp1.c_str()) < w) {
                        split_pos = x;
                        break;
                    }
                }

                if (this->GetStrWidth(tmp1.c_str()) >= w) {
                    break;
                }
            }
        } else {
            s += '\r';
            split_pos = IntSize(s);
        }

        if (w <= this->GetStrWidth(tmp1.c_str()) && split_pos == 0) {
            split_pos = x;
        }

        tmp1 = StrLeft(s, split_pos);
        StrTrimLeft(tmp1);

        out.push_back(tmp1);

        s = StrRight(s, IntSize(s) - split_pos);
        StrTrimLeft(s);
    } while (!s.empty());

    return out;
}

// 45eb1d (client: 462739)
std::vector<std::string>& CGameFont::StringArrayForRect(const Rect& r, const char* str) {

    static std::vector<std::string> out;

    out.clear();

    std::vector<std::string>& lines = this->StrToArray(str);

    for (int i = 0; i < IntSize(lines); i++) {
        std::vector<std::string>& spl = this->StrSplitToFitWidth(r, lines[i].c_str());
        VecAppend(out, spl);
    }
    return out;
}

// 45f6c2 (client: 4632dd)
void CGameFont::DrawTextLinesShadow(const Rect& r, int32_t first, int32_t last, const std::vector<std::string>& lines, uint16_t* clr, int32_t dy) {
    if (last > IntSize(lines)) {
        last = IntSize(lines);
    }
    if (dy == 0) {
        dy = this->GetHeight();
    }

    for (int32_t i = first; i < last; i++) {
        uint8_t flags = 0;
        std::string line = lines[i];
        if (i != IntSize(lines) - 1) {
            if (line.back() != '\r') {
                flags |= 2;
            }
        }

        if (i == 0) {
            flags |= 1;
            if (this->GetStrWidth((line + ' ').c_str()) > r.Width()) {
                flags |= 2;
            }
        } else {
            const std::string& s = lines[i - 1];

            if (s.back() == '\r') {
                flags |= 1;
                if (this->GetStrWidth((line + ' ').c_str()) > r.Width()) {
                    flags |= 2;
                }
            }
        }

        if (i == IntSize(lines) - 1) {
            flags |= 4;
        } else {
            if (line.back() != '\r') {
                flags |= 4;
            }
        }

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if ((flags & 2) == 0) {
            if ((flags & 1) == 0) {
                this->DrawTextWithShadow(r.left, r.top + (i - first) * dy, line.c_str(), ALIGN_LEFT_TOP, clr, 1);
            } else {
                this->DrawTextWithShadow(r.left + this->char_widths[' '], r.top + (i - first) * dy, line.c_str(), ALIGN_LEFT_TOP, clr, 1);
            }
        } else if ((flags & 1) == 0) {
            this->DrawTextJustifyShadow(r.left, r.top + (i - first) * dy, r.Width(), line, clr);
        } else {
            this->DrawTextJustifyShadow(r.left + this->char_widths[' '], r.top + (i - first) * dy, r.Width() - this->char_widths[' '], line, clr);
        }
    }
}

// 45f33e (client: 462f5a)
void CGameFont::DrawTextLines(const Rect& r, int32_t first, int32_t last, const std::vector<std::string>& lines, uint16_t* clr, int32_t dy) {
    if (last > IntSize(lines)) {
        last = IntSize(lines);
    }
    if (dy == 0) {
        dy = this->GetHeight();
    }

    for (int32_t i = first; i < last; i++) {
        uint8_t flags = 0;
        std::string line = lines[i];
        if (i != IntSize(lines) - 1) {
            if (line.back() != '\r') {
                flags |= 2;
            }
        }

        if (i == 0) {
            flags |= 1;
            if (this->GetStrWidth((line + ' ').c_str()) > r.Width()) {
                flags |= 2;
            }
        } else {
            const std::string& s = lines[i - 1];

            if (s.back() == '\r') {
                flags |= 1;
                if (this->GetStrWidth((line + ' ').c_str()) > r.Width()) {
                    flags |= 2;
                }
            }
        }

        if (i == IntSize(lines) - 1) {
            flags |= 4;
        } else {
            if (line.back() != '\r') {
                flags |= 4;
            }
        }

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if ((flags & 2) == 0) {
            if ((flags & 1) == 0) {
                this->DrawTxt(r.left, r.top + (i - first) * dy, line.c_str(), ALIGN_LEFT_TOP, clr);
            } else {
                this->DrawTxt(r.left + this->char_widths[' '], r.top + (i - first) * dy, line.c_str(), ALIGN_LEFT_TOP, clr);
            }
        } else if ((flags & 1) == 0) {
            this->DrawTextJustify(r.left, r.top + (i - first) * dy, r.Width(), line, clr);
        } else {
            this->DrawTextJustify(r.left + this->char_widths[' '], r.top + (i - first) * dy, r.Width() - this->char_widths[' '], line, clr);
        }
    }
}


// 45f10b (client: 462d27)
void CGameFont::DrawTextJustifyShadow(int32_t x, int32_t y, int32_t w, std::string txt, uint16_t* clr) {
    int32_t space_width = this->char_widths[' '];

    std::vector<std::string> words;

    StrTrimRight(txt);
    int32_t words_width = 0;
    while (!txt.empty()) {
        StrTrimLeft(txt);

        int32_t word_end = StrFind(txt, ' ');
        if (word_end == -1) {
            word_end = IntSize(txt);
        }

        std::string wrd = StrLeft(txt, word_end);
        StrTrimRight(wrd);

        words.push_back(wrd);

        words_width += this->GetStrWidth(wrd.c_str());

        txt = StrRight(txt, IntSize(txt) - word_end);
    }

    double word_space = (w - words_width);
    if (IntSize(words) > 1) {
        word_space /= (double)(IntSize(words) - 1);
    }

    double xx = (double)x;
    for (int i = 0; i < IntSize(words); i++) {
        this->DrawTextWithShadow((int32_t)xx, y, words[i].c_str(), ALIGN_LEFT_TOP, clr, 1);
        xx += word_space + this->GetStrWidth(words[i].c_str());
    }
}

// 45eed7 (client: 462af3)
void CGameFont::DrawTextJustify(int32_t x, int32_t y, int32_t w, std::string txt, uint16_t* clr) {
    int32_t space_width = this->char_widths[' '];

    std::vector<std::string> words;

    StrTrimRight(txt);
    int32_t words_width = 0;
    while (!txt.empty()) {
        StrTrimLeft(txt);

        int32_t word_end = StrFind(txt, ' ');
        if (word_end == -1) {
            word_end = IntSize(txt);
        }

        std::string wrd = StrLeft(txt, word_end);
        StrTrimRight(wrd);

        words.push_back(wrd);

        words_width += this->GetStrWidth(wrd.c_str());

        txt = StrRight(txt, IntSize(txt) - word_end);
    }

    double word_space = (w - words_width);
    if (IntSize(words) > 1) {
        word_space /= (double)(IntSize(words) - 1);
    }

    double xx = (double)x;
    for (int i = 0; i < IntSize(words); i++) {
        this->DrawTxt((int32_t)xx, y, words[i].c_str(), ALIGN_LEFT_TOP, clr);
        xx += word_space + this->GetStrWidth(words[i].c_str());
    }
}


// 45ed37 (client: 462953)
void CGameFont::DrawTextJustifyInRectShadow(const Rect& r, const char* str, uint16_t* clr, int32_t dy) {
    std::vector<std::string>& array = this->StringArrayForRect(r, str);

    if (dy == 0) {
        dy = this->GetHeight();
    }

    for (int32_t i = 0; i < IntSize(array); i++) {
        if (i * dy + this->GetHeight() > r.Height()) {
            break;
        }
        this->DrawTextJustifyShadow(r.left, r.top + i * dy, r.Width(), array[i], clr);
    }

    array.clear();
}




void CGamePalette::operator=(const CGamePalette& b) {
    this->Free();

    this->count = b.count;
    this->colors = new uint16_t[256 * this->count];
    memcpy(this->colors, b.colors, this->count * 256 * sizeof(uint16_t));
}

// 423c6d (client: 425b9d)
CGamePalette::~CGamePalette() {
    this->Free();
}

// 42457a (client: 4264aa)
void CGamePalette::Free() {
    if (this->colors) {
        delete[] this->colors;
    }

    this->colors = nullptr;

    this->count = 0;
}

// 423cbe (client: 425bee)
void CGamePalette::SetPalette(RGBQUAD* rgb, uint32_t _count, int mode, int useColor) {
    this->count = _count;
    this->colors = new uint16_t[256 * this->count];

    uint32_t dg = g_DeltaCLR.g;
    uint32_t db = g_DeltaCLR.b;
    uint32_t dr = g_DeltaCLR.r;

    if (useColor == 0) {
        db = 0;
        dg = 0;
        dr = 0;
    }

    uint16_t* clrs = this->colors;

    switch (mode) {
    case 0:
        this->colors[0] = 0;
        for (int i = 1; i < 256; i++) {
            this->colors[i] = 0xffff;
        }
        break;

    case 1:
        for (int i = 0; i < 256; i++) {
            uint32_t r = rgb[i].rgbRed + dr;

            if (r > 255) {
                r = 255;
            }

            uint32_t g = rgb[i].rgbGreen + dg;

            if (g > 255) {
                g = 255;
            }

            uint32_t b = rgb[i].rgbBlue + db;

            if (b > 255) {
                b = 255;
            }

            this->colors[i] = GetColorRGB(r, g, b);
        }
        break;

    case 2:
        for (int j = this->count; j > 0; j--) {
            for (int i = 0; i < 256; i++) {
                int r = (rgb[i].rgbRed + dr) * j * 2 / this->count;
                if (r < 0) {
                    r = 0;
                } else if (r > 255) {
                    r = 255;
                }

                int g = (rgb[i].rgbGreen + dg) * j * 2 / this->count;
                if (g < 0) {
                    g = 0;
                } else if (g > 255) {
                    g = 255;
                }

                int b = (rgb[i].rgbBlue + db) * j * 2 / this->count;
                if (b < 0) {
                    b = 0;
                } else if (b > 255) {
                    b = 255;
                }

                clrs[i] = GetColorRGB(r, g, b);
            }
            clrs += 256;
        }
        break;

    case 3:
        for (int j = this->count; j > 0; j--) {
            for (int i = 0; i < 256; i++) {
                int r = (rgb[i].rgbRed + dr) * j / 32;
                if (r < 0) {
                    r = 0;
                } else if (r > 255) {
                    r = 255;
                }

                int g = (rgb[i].rgbGreen + dg) * j / 32;
                if (g < 0) {
                    g = 0;
                } else if (g > 255) {
                    g = 255;
                }

                int b = (rgb[i].rgbBlue + db) * j / 32;
                if (b < 0) {
                    b = 0;
                } else if (b > 255) {
                    b = 255;
                }

                clrs[i] = GetColorRGB(r, g, b);
            }
            clrs += 256;
        }
        break;

    case 4:
        for (int j = 1; j < 17; j++) {
            for (int i = 0; i < 256; i++) {
                int r, g, b;
                if (g_isLowMemory == 0) {
                    r = rgb[i].rgbRed * j / 16;
                    g = rgb[i].rgbGreen * j / 16;
                    b = rgb[i].rgbBlue * j / 16;
                } else {
                    r = rgb[i].rgbRed * j / 18;
                    g = rgb[i].rgbGreen * j / 18;
                    b = rgb[i].rgbBlue * j / 18;
                }
                if (r < 0) {
                    r = 0;
                } else if (r > 255) {
                    r = 255;
                }

                if (g < 0) {
                    g = 0;
                } else if (g > 255) {
                    g = 255;
                }

                if (b < 0) {
                    b = 0;
                } else if (b > 255) {
                    b = 255;
                }

                clrs[i] = GetColorRGB(r, g, b);
            }
            clrs += 256;
        }
        break;

    case 5:
        for (int j = this->count; j> 0; j--) {
            for (int i = 0; i < 256; i++) {
                int v = ((rgb[i].rgbRed + rgb[i].rgbGreen + rgb[i].rgbBlue) * j * 2) / 3 / this->count;
                if (v > 255) {
                    v = 255;
                }

                clrs[i] = GetColorRGB(v, v, v);
            }
            clrs += 256;
        }
    }
}

// 41ec40 (client: 420440)
uint16_t* CGamePalette::GetPalette(int32_t idx) {
    // CRASH_fix_420450 (client 420450): invalid palette -> null
    if (this == nullptr || this->colors == nullptr) {
        return nullptr;
    }
    return this->colors + 256 * idx;
}





// 4247a6 (client: 4266d6)
CGameBitmap::CGameBitmap() {}

// 4245c1 (client: 4264f1)
CGameBitmap::CGameBitmap(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, BinaryFile::kRead)) {
        std::string s = "FATAL ERROR: can't load ";
        s += fname;
#ifdef A2CLIENT
        tangar_crash::WriteDiagnostic(s.c_str());
#endif
        ShowMessageBox(s.c_str());
        exit(-1);
    }

    f.Seek(-4, BinaryFile::kEnd);
    f.Read(&this->frames_count, 4);
    this->data_size = f.GetLength();

    f.Rewind();

    this->palette_data = nullptr;

    this->pdata = new uint8_t[this->data_size];
    f.Read(this->pdata, this->data_size);
    f.Close();

    this->frames = new void*[this->frames_count];

    uint8_t* dpos = this->pdata;
    for (int i = 0; i < this->frames_count; i++) {
        SpriteFrame* frm = (SpriteFrame*)dpos;
        this->frames[i] = frm;
        dpos = frm->data + frm->datasize;
    }
}

// 4247fd (client: 42672d)
CGameBitmap::CGameBitmap(const CGameBitmap& src) {
    this->frames_count = src.frames_count;
    this->data_size = src.data_size;

    this->frames = new void* [this->frames_count];

    this->pdata = new uint8_t[this->data_size];

    memcpy(this->pdata, src.pdata, this->data_size);

    uint8_t* dpos = this->pdata;
    for (int i = 0; i < this->frames_count; i++) {
        SpriteFrame* frm = (SpriteFrame*)dpos;
        this->frames[i] = frm;
        dpos = frm->data + frm->datasize;
    }

    this->palette = src.palette;

    this->palette_data = src.palette_data; //FIXME
}

// 42496a (client: 42689a)
CGameBitmap::~CGameBitmap() {
    if (this->frames) {
        delete[] this->frames;
    }
    if (this->pdata) {
        delete[] this->pdata;
    }

    this->palette.Free();
}

// 428d60 (client: 42a820)
void CGameBitmap::DrawWithPalette(int32_t x, int32_t y, int frame, int palid, CGamePalette* ppalette, int mode) {
    GetRenderPipeline()->DrawBitmapWithPalette(this, x, y, frame, palid, ppalette, mode);
}

// 428d50 (client: 42a810)
void CGameBitmap::Draw(int32_t x, int32_t y, int frame, int palid, int mode) {
    GetRenderPipeline()->DrawBitmap(this, x, y, frame, palid, mode);
}

// 428d70 (client: 42a830)
void CGameBitmap::DrawBrightened(int32_t x, int32_t y, int frame, int blevel, int mode) {
    GetRenderPipeline()->DrawBitmapBrightened(this, x, y, frame, blevel, mode);
}

void CGameBitmap::DrawWithPaletteCpu(int32_t x, int32_t y, int frame, int palid, CGamePalette* ppalette, int mode) {
}

void CGameBitmap::DrawCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
}

void CGameBitmap::DrawBrightenedCpu(int32_t x, int32_t y, int frame, int blevel, int mode) {
}

// 424ce6 (client: 426c16)
int32_t CGameBitmap::GetWidth(int frame) {
    return ((SpriteFrame**)this->frames)[frame]->width;
}

// 424d11 (client: 426c41)
int32_t CGameBitmap::GetHeight(int frame) {
    return ((SpriteFrame**)this->frames)[frame]->height;
}

// 424d57 (client: 426c87)
void CGameBitmap::SelectBitmapForDraw() {
    g_selDrawBitmap.lpSurface = CGameBitmap::GetData();
    g_selDrawBitmap.dwWidth = this->GetWidth(0);
    g_selDrawBitmap.dwHeight = this->GetHeight(0);
    g_selDrawBitmap.lPitch = this->GetWidth(0) * this->GetPixelSize();
}

// 428d80 (client: 42a840)
void CGameBitmap::FlipVertical() {
}

// 428d90 (client: 42a850)
int CGameBitmap::GetPixelSize() {
    return 2;
}

// 41ec60 (client: 420460)
void* CGameBitmap::GetData() {
    return this->pdata + sizeof(BmpFrame);
}

// 424cb0 (client: 426be0)
void CGameBitmap::ResetPalette(uint32_t count, int mode, int useColor) {
    this->palette.Free();
    this->palette.SetPalette((RGBQUAD*)this->palette_data, count, mode, useColor);
}

// 4387f0 (client: 43ae10)
int32_t CGameBitmap::GetFrameCount() {
    return this->frames_count;
}










// 425f8c (client: 427eba)
CBmp256::CBmp256(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, BinaryFile::kRead)) {
        std::string s = "FATAL ERROR: can't load ";
        s += fname;
#ifdef A2CLIENT
        tangar_crash::WriteDiagnostic(s.c_str());
#endif
        ShowMessageBox(s.c_str());
        exit(-1);
    }

    BITMAPFILEHEADER fhdr;
    f.Read(&fhdr, sizeof(fhdr)); //0xe

    BITMAPINFOHEADER binf;
    f.Read(&binf, sizeof(binf)); //0x28

    f.Seek(0x36, BinaryFile::kBegin);

    const uint32_t pixsz = binf.biWidth * binf.biHeight; //pixel data size

    this->data_size = pixsz + 256 * 4 + sizeof(BmpFrame);

    this->pdata = new uint8_t[this->data_size];

    this->palette_data = this->pdata + pixsz + sizeof(BmpFrame);
    memset(this->palette_data, 0, 256 * 4);

    if (binf.biClrUsed == 0) {
        f.Read(this->palette_data, 256 * 4);
    } else {
        f.Read(this->palette_data, binf.biClrUsed * 4);
    }

    BmpFrame* frm = (BmpFrame*)this->pdata;
    frm->width = binf.biWidth;
    frm->height = binf.biHeight;

    f.Read(this->pdata + sizeof(BmpFrame), pixsz);
    f.Close();

    CBmp256::FlipVertical();

    this->frames = new void*[1];
    this->frames[0] = this->pdata + sizeof(BmpFrame);
}

// 4262d1 (client: 4281ff)
CBmp256::CBmp256(uint32_t w, uint32_t h) {

    this->data_size = w * h + sizeof(BmpFrame);
    this->pdata = new uint8_t[this->data_size];

    memset(this->pdata, 0, this->data_size);

    this->palette_data = nullptr;

    BmpFrame* frm = (BmpFrame*)this->pdata;
    frm->width = w;
    frm->height = h;

    this->frames = new void* [1];
    this->frames[0] = this->pdata + sizeof(BmpFrame);
}

// 428a40 (client: 42aba0)
CBmp256::~CBmp256() {
    // rawgl3: убрать декодированный кадр из кэша (адрес может быть переиспользован).
    GetSpriteGL3().InvalidateSprite(this);
}

// 4263df (client: 42830d)
void CBmp256::DrawCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
    const uint16_t* pal = this->palette.GetPalette(palid);
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    BlitPaletted(x, y, 0, 0, frm->width, frm->height, this->pdata + sizeof(BmpFrame), frm->width, frm->height, pal);
}

// 4264c0 (client: 4283ee)
int32_t CBmp256::GetWidth(int frame) {
    return ((BmpFrame*)this->pdata)->width;
}

// 4264d5 (client: 428403)
int32_t CBmp256::GetHeight(int frame) {
    return ((BmpFrame*)this->pdata)->height;
}

// 4261a6 (client: 4280d4)
void CBmp256::FlipVertical() {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    uint8_t* a = this->pdata + sizeof(BmpFrame);
    uint8_t* b = this->pdata + sizeof(BmpFrame) + (frm->height - 1) * frm->width;
    for (int i = 0; i < frm->height / 2; i++) {
        memcpy(g_GfxTempBuffer, a, frm->width);
        memcpy(a, b, frm->width);
        memcpy(b, g_GfxTempBuffer, frm->width);

        a += frm->width;
        b -= frm->width;
    }
}

// 428da0 (client: 42ab60)
int CBmp256::GetPixelSize() {
    return 1;
}

// 426385 (client: 4282b3)
void CBmp256::DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int palid) {
    GetRenderPipeline()->DrawBmp256SubRect(this, x, y, l, t, r, b, palid);
}

// 426440 (client: 42836e)
void CBmp256::DrawSubRectAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int palid) {
    GetRenderPipeline()->DrawBmp256SubRectAdd(this, x, y, l, t, r, b, palid);
}

void CBmp256::DrawSubRectCpu(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int palid) {
    const uint16_t* pal = this->palette.GetPalette(palid);
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    BlitPaletted(x, y, l, t, r, b, this->pdata + sizeof(BmpFrame), frm->width, frm->height, pal);
}

void CBmp256::DrawSubRectAddCpu(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int palid) {
    const uint16_t* pal = this->palette.GetPalette(palid);
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    BlitFlipPalettedAdd(x, y, l, t, r, b, this->pdata + sizeof(BmpFrame), frm->width, frm->height, pal);
}






// 42576d (client: 42769b)
CBmp64::CBmp64(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, BinaryFile::kRead)) {
        std::string s = "FATAL ERROR: can't load ";
        s += fname;
#ifdef A2CLIENT
        tangar_crash::WriteDiagnostic(s.c_str());
#endif
        ShowMessageBox(s.c_str());
        exit(-1);
    }

    BITMAPFILEHEADER fhdr;
    f.Read(&fhdr, sizeof(fhdr)); //0xe

    BITMAPINFOHEADER binf;
    f.Read(&binf, sizeof(binf)); //0x28

    f.Seek(0x36, BinaryFile::kBegin);

    const uint32_t pixsz = binf.biWidth * binf.biHeight; //pixel data size

    this->data_size = pixsz * 2 + sizeof(BmpFrame);

    this->pdata = new uint8_t[this->data_size];

    this->palette_data = nullptr;

    BmpFrame* frm = (BmpFrame*)this->pdata;
    frm->width = binf.biWidth;
    frm->height = binf.biHeight;

    this->frames = new void*[1];
    this->frames[0] = this->pdata + sizeof(BmpFrame);

    uint16_t* dat = (uint16_t*)this->frames[0];
    for (int32_t rawdata = binf.biWidth * binf.biHeight * 3; rawdata; ) {
        int32_t rsz = sizeof(g_GfxTempBuffer);
        if (rawdata < rsz) {
            rsz = rawdata;
        }

        f.Read(g_GfxTempBuffer, rsz);
        Convert24To16(g_GfxTempBuffer, dat, rsz / 3);
        dat += rsz / 3;

        rawdata -= rsz;
    }
    f.Close();
}

// 42597e (client: 4278ac)
CBmp64::CBmp64(uint32_t w, uint32_t h) {
    this->data_size = w * h * 2 + sizeof(BmpFrame);
    this->pdata = new uint8_t[this->data_size];

    this->palette_data = nullptr;

    BmpFrame* frm = (BmpFrame*)this->pdata;
    frm->width = w;
    frm->height = h;

    this->frames = new void*[1];
    this->frames[0] = this->pdata + sizeof(BmpFrame);
}

// 4289f0 (client: 42ab40)
CBmp64::~CBmp64() {
    GetSpriteGL3().InvalidateBmp(this);
}

// 425e0c (client: 427d3a)
void CBmp64::DrawCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    Blit16(x, y, 0, 0, frm->width, frm->height, this->pdata + sizeof(BmpFrame), frm->width, frm->height);
}

// 425f61 (client: 427e8f)
int32_t CBmp64::GetWidth(int frame) {
    return ((BmpFrame*)this->pdata)->width;
}

// 425f76 (client: 427ea4)
int32_t CBmp64::GetHeight(int frame) {
    return ((BmpFrame*)this->pdata)->height;
}

// 425cdb (client: 427c09)
void CBmp64::FlipVertical() {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    uint16_t* a = (uint16_t*)((uint8_t*)this->pdata + sizeof(BmpFrame));
    uint16_t* b = (uint16_t*)((uint8_t*)this->pdata + sizeof(BmpFrame)) + (frm->height - 1) * frm->width;
    for (int i = 0; i < frm->height / 2; i++) {
        memcpy(g_GfxTempBuffer, a, frm->width * 2);
        memcpy(a, b, frm->width * 2);
        memcpy(b, g_GfxTempBuffer, frm->width * 2);

        a += frm->width;
        b -= frm->width;
    }
}

// 425e5d (client: 427d8b)
void CBmp64::DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    GetRenderPipeline()->DrawBmpSubRect(this, x, y, l, t, r, b);
}

// 425ea7 (client: 427dd5)
void CBmp64::DrawSubRectMasked(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    GetRenderPipeline()->DrawBmpSubRectMasked(this, x, y, l, t, r, b);
}

// 425ef1 (client: 427e1f)
void CBmp64::DrawSubRectAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    GetRenderPipeline()->DrawBmpSubRectAdd(this, x, y, l, t, r, b);
}

void CBmp64::DrawSubRectCpu(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    Blit16(x, y, l, t, r, b, this->pdata + sizeof(BmpFrame), frm->width, frm->height);
}

void CBmp64::DrawSubRectMaskedCpu(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    Blit16Masked(x, y, l, t, r, b, this->pdata + sizeof(BmpFrame), frm->width, frm->height);
}

void CBmp64::DrawSubRectAddCpu(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    const BmpFrame* frm = (BmpFrame*)this->pdata;
    Blit16Add(x, y, l, t, r, b, this->pdata + sizeof(BmpFrame), frm->width, frm->height);
}

// 425a17 (client: 427945)
void CBmp64::LoadFile(const char* fname, CGameBitmap* bmp2) {
    ResArchiveFile f;
    if (!f.Open(fname, BinaryFile::kRead)) {
        std::string s = "FATAL ERROR: can't load ";
        s += fname;
#ifdef A2CLIENT
        tangar_crash::WriteDiagnostic(s.c_str());
#endif
        ShowMessageBox(s.c_str());
        exit(-1);
    }

    BITMAPFILEHEADER fhdr;
    f.Read(&fhdr, sizeof(fhdr)); //0xe

    BITMAPINFOHEADER binf;
    f.Read(&binf, sizeof(binf)); //0x28

    uint16_t* dat = (uint16_t*)(this->pdata + sizeof(BmpFrame));
    for (int32_t rawdata = binf.biWidth * binf.biHeight * 3; rawdata; ) {
        int32_t rsz = sizeof(g_GfxTempBuffer);
        if (rawdata < rsz) {
            rsz = rawdata;
        }

        f.Read(g_GfxTempBuffer, rsz);
        Convert24To16(g_GfxTempBuffer, dat, rsz / 3);
        dat += rsz / 3;

        rawdata -= rsz;
    }

    if (bmp2) {
        f.Read(bmp2->GetData(), binf.biWidth * binf.biHeight);
    }

    f.Close();
}

// 425b95 (client: 427ac3)
void CBmp64::WriteFile(const char* fname, CGameBitmap* bmp2) {
    DiskFile f;
    f.Open(fname, BinaryFile::kCreate | BinaryFile::kWrite);

    BITMAPFILEHEADER fhdr;
    f.Write(&fhdr, sizeof(fhdr)); //0xe

    BITMAPINFOHEADER binf;
    binf.biWidth = this->GetWidth();
    binf.biHeight = this->GetHeight();
    f.Write(&binf, sizeof(binf)); //0x28

    uint16_t* dat = (uint16_t*)(this->pdata + sizeof(BmpFrame));
    for (int32_t rawdata = binf.biWidth * binf.biHeight * 3; rawdata; ) {
        int32_t rsz = sizeof(g_GfxTempBuffer);
        if (rawdata < rsz) {
            rsz = rawdata;
        }

        Convert16To24(dat, g_GfxTempBuffer, rsz / 3);
        f.Write(g_GfxTempBuffer, rsz);

        dat += rsz / 3;
        rawdata -= rsz;
    }

    if (bmp2) {
        f.Write(bmp2->GetData(), binf.biWidth * binf.biHeight);
    }

    f.Close();
}




// 424e79 (client: 426da9)
CSprite256::CSprite256(const char* fname) {

    ResArchiveFile f;
    if (!f.Open(fname, BinaryFile::kRead)) {
        std::string s = "FATAL ERROR: can't load ";
        s += fname;
#ifdef A2CLIENT
        tangar_crash::WriteDiagnostic(s.c_str());
#endif
        ShowMessageBox(s.c_str());
        exit(-1);
    }

    SpriteTrailer trailer;
    f.Seek(-4, BinaryFile::kEnd);
    f.Read(&trailer.raw, 4);
    this->data_size = f.GetLength();

    f.Rewind();

    bool has_pal = trailer.has_palette != 0;

    this->frames_count = trailer.frames_count;

    this->pdata = new uint8_t[this->data_size];

    this->palette_data = this->pdata + this->data_size - 4 * 256;

    if (has_pal) {
        f.Read(this->palette_data, 4 * 256);
        this->data_size -= 4 * 256;
    }

    f.Read(this->pdata, this->data_size);
    f.Close();

    this->frames = new void*[this->frames_count];

    uint8_t* dpos = this->pdata;
    for (int i = 0; i < this->frames_count; i++) {
        SpriteFrame* frm = (SpriteFrame*)dpos;
        this->frames[i] = frm;
        dpos = frm->data + frm->datasize;
    }
}


// 4250bf (client: 426fef)
CSprite256::CSprite256(const CSprite256& b)
: CGameBitmap(b) {
}

// 4289a0 (client: 42aaf0)
CSprite256::~CSprite256() {
    // rawgl3: убрать декодированные кадры из кэша (адрес может быть
    // переиспользован новым спрайтом с другим содержимым).
    GetSpriteGL3().InvalidateSprite(this);
}

// 425210 (client: 427140)
void CSprite256::DrawWithPaletteCpu(int32_t x, int32_t y, int frame, int palid, CGamePalette* ppalette, int mode) {
    const uint16_t* pal = ppalette->GetPalette(palid);
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitRle8(x, y, frm->width, frm->height, frm->data, pal);
    } else {
        BlitRle8FlipX(x, y, frm->width, frm->height, frm->data, pal);
    }
}

// 4250e4 (client: 427014)
void CSprite256::DrawCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
    const uint16_t* pal = this->palette.GetPalette(palid);
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitRle8(x, y, frm->width, frm->height, frm->data, pal);
    } else {
        BlitRle8FlipX(x, y, frm->width, frm->height, frm->data, pal);
    }
}

// 425330 (client: 427260)
void CSprite256::DrawBrightenedCpu(int32_t x, int32_t y, int frame, int blevel, int mode) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitLightRle8(x, y, frm->width, frm->height, frm->data, blevel);
    } else {
        BlitLightRle8FlipX(x, y, frm->width, frm->height, frm->data, blevel);
    }
}

// 4252a0 (client: 4271d0)
void CSprite256::DrawWithPaletteBlend(int32_t x, int32_t y, int frame, int palid, CGamePalette* ppalette, int mode) {
    GetRenderPipeline()->DrawSpriteWithPaletteBlend(this, x, y, frame, palid, ppalette, mode);
}

void CSprite256::DrawWithPaletteBlendCpu(int32_t x, int32_t y, int frame, int palid, CGamePalette* ppalette, int mode) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitRle8Blend(x, y, frm->width, frm->height, frm->data, ppalette->GetPalette(palid));
    } else {
        BlitRle8BlendFlipX(x, y, frm->width, frm->height, frm->data, ppalette->GetPalette(palid));
    }
}

// 42517a (client: 4270aa)
void CSprite256::DrawBlend(int32_t x, int32_t y, int frame, int palid, int mode) {
    GetRenderPipeline()->DrawSpriteBlend(this, x, y, frame, palid, mode);
}

void CSprite256::DrawBlendCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitRle8Blend(x, y, frm->width, frm->height, frm->data, this->palette.GetPalette(palid));
    } else {
        BlitRle8BlendFlipX(x, y, frm->width, frm->height, frm->data, this->palette.GetPalette(palid));
    }
}

// 425414 (client: 427344)
void CSprite256::DrawShadowed(int32_t x, int32_t y, int frame, int blevel, int32_t tilt, int mode) {
    GetRenderPipeline()->DrawSpriteShadowed(this, x, y, frame, blevel, tilt, mode);
}

void CSprite256::DrawShadowedCpu(int32_t x, int32_t y, int frame, int blevel, int32_t tilt, int mode) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    if (mode == 0) {
        BlitLightRle8Tilt(x, y, frm->width, frm->height, frm->data, blevel, tilt);
    } else {
        BlitLightRle8TiltFlipX(x, y, frm->width, frm->height, frm->data, blevel, tilt);
    }
}

// 425508 (client: 427438)
void CSprite256::DrawIndexMask(int32_t x, int32_t y, int frame, uint32_t mv) {
    GetRenderPipeline()->DrawSpriteIndexMask(this, x, y, frame, mv);
}

void CSprite256::DrawIndexMaskCpu(int32_t x, int32_t y, int frame, uint32_t mv) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    BlitRle8IndexMask(x, y, frm->width, frm->height, frm->data, mv);
}





// 4287ff (client: 42a71b)
CA16::CA16(const char* fname)
: CSprite256(fname)
{}


// 428824 (client: 42a740)
void CA16::DrawCpu(int32_t x, int32_t y, int frame, int palid, int mode) {
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];

    uint16_t* pal = (uint16_t*)palid;
    if (!pal) {
        pal = this->palette.GetPalette(0);
    }

    if (mode == 0) {
        BlitRle16(x, y, frm->width, frm->height, (uint16_t*)frm->data, pal);
    } else {
        BlitRle16FlipX(x, y, frm->width, frm->height, (uint16_t*)frm->data, pal);
    }
}





// 424db8 (client: 426ce8)
CSprite16::CSprite16(const char* fname)
: CGameBitmap(fname)
{}


// 424ddd (client: 426d0d)
void CSprite16::DrawRle4(int32_t x, int32_t y, int frame, uint16_t* pcolor, int mode) {
    (void)mode;
    SpriteFrame* frm = ((SpriteFrame**)this->frames)[frame];
    BlitRle4(x, y, frm->width, frm->height, frm->data, pcolor);
}





// 45fa44 (client: 46365e)
CSpriteFont16::CSpriteFont16(const char* fname, int32_t _space) {
    std::string buf = fname;
    buf += ".16";

    this->bitmap = new CSprite16(buf.c_str());

    buf = fname;
    buf += ".dat";

    ResArchiveFile f;
    f.Open(buf.c_str(), BinaryFile::kRead);

    this->char_widths = new int32_t[f.GetLength() / 4];
    f.Read(this->char_widths, f.GetLength());

    f.Close();

    this->space = _space;
}

// 45fbd7 (client: 4637f1)
void CSpriteFont16::DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    GetRenderPipeline()->DrawText(this, x, y, txt, align, clr);
}

void CSpriteFont16::DrawTextGpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    // rawgl3: GPU-путь (инстансы в terrain FBO). Точный паритет с CPU-циклом
    // ниже, включая квирки ALIGN_BOTTOM/VCENTER (GetWidth) и '~'-подчёркивание.
    if ((align & ALIGN_RIGHT) != 0)   x -= this->GetStrWidth(txt);
    if ((align & ALIGN_HCENTER) != 0) x -= this->GetStrWidth(txt) / 2;
    if ((align & ALIGN_BOTTOM) != 0)  y -= this->bitmap->GetWidth();
    if ((align & ALIGN_VCENTER) != 0) y -= this->bitmap->GetWidth() / 2;

    int32_t pal_row = GetSpriteGL3().RegisterTextPalette(clr);
    if (pal_row < 0) return;
    CSprite16* spr = (CSprite16*)this->bitmap;
    int32_t tlen = strlen(txt);
    for (int32_t i = 0; i < tlen; i++) {
        uint8_t chr1 = DecodeChar(txt[i]) - 0x20;
        uint8_t chr2 = DecodeChar(txt[i + 1]) - 0x20;

        if (chr1 == 0x5e && chr2 != 0x5e) {
            int32_t uw = this->char_widths[chr2];
            if (uw > 0) {
                GetSpriteGL3().DrawRect(x, y + this->bitmap->GetHeight(), uw, 1, clr[15], 1.0f);
            }
        } else {
            if (chr1 == 0) {
                x += this->bitmap->GetHeight() / 2;
            } else {
                GetSpriteGL3().DrawGlyph8(x, y, chr1, spr, pal_row);
            }
            x += this->char_widths[chr1] + this->space;
        }

        if (chr1 == 0x5e && chr2 == 0x5e) {
            i++;
        }
    }
}

void CSpriteFont16::DrawTxtCpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    if ((align & ALIGN_RIGHT) != 0) {
        x -= this->GetStrWidth(txt);
    }

    if ((align & ALIGN_HCENTER) != 0) {
        x -= this->GetStrWidth(txt) / 2;
    }

    if ((align & ALIGN_BOTTOM) != 0) {
        y -= this->bitmap->GetWidth();
    }

    if ((align & ALIGN_VCENTER) != 0) {
        y -= this->bitmap->GetWidth() / 2;
    }

    int32_t tlen = strlen(txt);
    for (int32_t i = 0; i < tlen; i++) {
        uint8_t chr1 = DecodeChar(txt[i]) - 0x20;
        uint8_t chr2 = DecodeChar(txt[i + 1]) - 0x20;

        if (chr1 == 0x5e && chr2 != 0x5e) {
            FillRectColorCpu(x, y + this->bitmap->GetHeight(), x + this->char_widths[chr2], y + this->bitmap->GetHeight(), clr[15]);
        } else {
            if (chr1 == 0) {
                x += this->bitmap->GetHeight() / 2;
            } else {
                ((CSprite16*)this->bitmap)->DrawRle4(x, y, chr1, clr);
            }

            x += this->char_widths[chr1] + this->space;
        }

        if (chr1 == 0x5e && chr2 == 0x5e) {
            i++;
        }
    }
}

// 45fdf2 (client: 463a06)
uint16_t* CSpriteFont16::GetShadowColors() {
    return clrsh_Black;
}



// 45fe02 (client: 463a16)
CSpriteFont16a::CSpriteFont16a(const char* fname, int32_t _space) {
    std::string buf = fname;
    buf += ".16a";

    this->bitmap = new CA16(buf.c_str());

    buf = fname;
    buf += ".dat";

    ResArchiveFile f;
    f.Open(buf.c_str(), BinaryFile::kRead);

    this->char_widths = new int32_t[f.GetLength() / 4];
    f.Read(this->char_widths, f.GetLength());

    f.Close();

    this->space = _space;

    this->bitmap->ResetPalette(16, 4, 0);
}

// 461000 (client: 464c10)
CSpriteFont16a::~CSpriteFont16a() {
}

// 45ffa9 (client: 463bbd)
void CSpriteFont16a::DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    GetRenderPipeline()->DrawText(this, x, y, txt, align, clr);
}

void CSpriteFont16a::DrawTextGpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    // rawgl3: GPU-путь (RLE16 глифы, premultiplied blit). Паритет с CPU-циклом
    // ниже (здесь нет '~'-подчёркивания, в отличие от CSpriteFont16).
    if ((align & ALIGN_RIGHT) != 0)   x -= this->GetStrWidth(txt);
    if ((align & ALIGN_HCENTER) != 0) x -= this->GetStrWidth(txt) / 2;
    if ((align & ALIGN_BOTTOM) != 0)  y -= this->bitmap->GetWidth();
    if ((align & ALIGN_VCENTER) != 0) y -= this->bitmap->GetWidth() / 2;

    CA16* spr = (CA16*)this->bitmap;
    int32_t tlen = strlen(txt);
    for (int32_t i = 0; i < tlen; i++) {
        uint8_t chr1 = DecodeChar(txt[i]) - 0x20;
        if (chr1 == 0) {
            x += this->bitmap->GetHeight() / 2;
        } else {
            GetSpriteGL3().DrawGlyph16(x, y, chr1, spr, clr);
        }
        x += this->char_widths[chr1] + this->space;
    }
}

void CSpriteFont16a::DrawTxtCpu(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* clr) {
    if ((align & ALIGN_RIGHT) != 0) {
        x -= this->GetStrWidth(txt);
    }

    if ((align & ALIGN_HCENTER) != 0) {
        x -= this->GetStrWidth(txt) / 2;
    }

    if ((align & ALIGN_BOTTOM) != 0) {
        y -= this->bitmap->GetWidth();
    }

    if ((align & ALIGN_VCENTER) != 0) {
        y -= this->bitmap->GetWidth() / 2;
    }

    int32_t tlen = strlen(txt);
    for (int32_t i = 0; i < tlen; i++) {
        uint8_t chr1 = DecodeChar(txt[i]) - 0x20;
        if (chr1 == 0) {
            x += this->bitmap->GetHeight() / 2;
        } else {
            ((CA16*)this->bitmap)->DrawCpu(x, y, chr1, (int)clr, 0); //FIXME
        }

        x += this->char_widths[chr1] + this->space;
    }
}

// 460106 (client: 463d18)
uint16_t* CSpriteFont16a::GetShadowColors() {
    return palette_black->GetPalette(0);
}












// 47819d (client: 47bedd)
void LoadGraphics() {
        g_bmp_crystalr = new CBmp64("graphics\\interface\\CrystalR.bmp");
        g_bmp_crystall = new CBmp64("graphics\\interface\\CrystalL.bmp");
        g_bmp_headsr = new CBmp64("graphics\\interface\\HeadsR.bmp");
        g_bmp_headsl = new CBmp64("graphics\\interface\\HeadsL.bmp");

        g_mousept.Update();

        g_bmp_cmdbarr = new CBmp64("graphics\\interface\\CommandBarR.bmp");
        g_bmp_cmdbarl = new CBmp64("graphics\\interface\\CommandBarL.bmp");
        g_bmp_cmddnr = new CBmp64("graphics\\interface\\CommandDnR.bmp");
        g_bmp_cmdempr = new CBmp64("graphics\\interface\\CommandEmpR.bmp");
        g_bmp_humanbackl = new CBmp64("graphics\\interface\\HumanBackL.bmp");

        g_mousept.Update();

        g_bmp_humanbackr = new CBmp64("graphics\\interface\\HumanBackR.bmp");
        g_bmp_textbackl = new CBmp64("graphics\\interface\\TextBackL.bmp");
        g_bmp_textbackr = new CBmp64("graphics\\interface\\TextBackR.bmp");
        g_bmp_bookopened = new CBmp64("graphics\\interface\\BookOpened.bmp");
        g_bmp_bookclosed = new CBmp64("graphics\\interface\\BookClosed.bmp");
        g_bmp_backpackop = new CBmp64("graphics\\interface\\BackPackOp.bmp");
        g_bmp_backpackcl = new CBmp64("graphics\\interface\\BackPackCl.bmp");

        g_mousept.Update();

        g_bmp_humanmode = new CBmp64("graphics\\interface\\HumanMode.bmp");
        g_bmp_textmode = new CBmp64("graphics\\interface\\TextMode.bmp");
        g_bmp_diskette = new CBmp64("graphics\\interface\\diskette.bmp");
        g_bmp_ar1 = new CBmp64("graphics\\interface\\ar1.bmp");
        g_bmp_ar2 = new CBmp64("graphics\\interface\\ar2.bmp");
        g_bmp_ar3 = new CBmp64("graphics\\interface\\ar3.bmp");
        g_bmp_ar4 = new CBmp64("graphics\\interface\\ar4.bmp");

        g_mousept.Update();

        g_bmp_spellbook = new CBmp64("graphics\\interface\\SpellBook.bmp");
        g_bmp_spellback = new CBmp64("graphics\\interface\\SpellBack.bmp");
        gfx_ball = new CBmp64("graphics\\interface\\Ball.bmp");

        g_spr_backpack = new CSprite256("graphics\\backpack\\sprites.256");
        g_spr_backpackb = new CSprite256("graphics\\backpack\\spritesb.256");
        g_spr_backpack->ResetPalette(0x10, 2, 1);

        g_bmp_invframe = new CBmp64("graphics\\interface\\InvFrame.bmp");
        g_bmp_invarrow1 = new CBmp64("graphics\\interface\\InvArrow1.bmp");
        g_bmp_invarrow2 = new CBmp64("graphics\\interface\\InvArrow2.bmp");
        g_bmp_invarrow3 = new CBmp64("graphics\\interface\\InvArrow3.bmp");
        g_bmp_invarrow4 = new CBmp64("graphics\\interface\\InvArrow4.bmp");
        g_bmp_backinv = new CBmp64("graphics\\interface\\backinv.bmp");

        g_mousept.Update();

#ifdef A2CLIENT
        if (g_ScreenSize.bottom > 480) {
            g_bmp_extra800l = new CBmp64("graphics\\interface\\extra800l.bmp");
            g_bmp_extra800r = new CBmp64("graphics\\interface\\extra800r.bmp");
            g_bmp_extra1024l = new CBmp64("graphics\\interface\\extra1024l.bmp");
            g_bmp_extra1024r = new CBmp64("graphics\\interface\\extra1024r.bmp");
        }
        if (g_ScreenSize.right > 800) {
            g_bmp_spb1024l = new CBmp64("graphics\\interface\\spb1024l.bmp");
            g_bmp_spb1024r = new CBmp64("graphics\\interface\\spb1024r.bmp");
            g_bmp_inv1024l = new CBmp64("graphics\\interface\\inv1024l.bmp");
            g_bmp_inv1024r = new CBmp64("graphics\\interface\\inv1024r.bmp");
        } else if (g_ScreenSize.right > 640) {
            g_bmp_spb800l = new CBmp64("graphics\\interface\\spb800l.bmp");
            g_bmp_spb800r = new CBmp64("graphics\\interface\\spb800r.bmp");
        }
#else
        if (g_ScreenSize.bottom < 601) {
            if (g_ScreenSize.bottom > 480) {
                g_bmp_spb800l = new CBmp64("graphics\\interface\\spb800l.bmp");
                g_bmp_spb800r = new CBmp64("graphics\\interface\\spb800r.bmp");
                g_bmp_extra800l = new CBmp64("graphics\\interface\\extra800l.bmp");
                g_bmp_extra800r = new CBmp64("graphics\\interface\\extra800r.bmp");
            }
        } else {
            g_bmp_spb1024l = new CBmp64("graphics\\interface\\spb1024l.bmp");
            g_bmp_spb1024r = new CBmp64("graphics\\interface\\spb1024r.bmp");
            g_bmp_extra1024l = new CBmp64("graphics\\interface\\extra1024l.bmp");
            g_bmp_extra1024r = new CBmp64("graphics\\interface\\extra1024r.bmp");
            g_bmp_inv1024l = new CBmp64("graphics\\interface\\inv1024l.bmp");
            g_bmp_inv1024r = new CBmp64("graphics\\interface\\inv1024r.bmp");
        }
#endif

        gfx_interface_lm = new CSprite256("graphics\\interface\\lm.256");
        gfx_interface_lm->ResetPalette(1, 1, 0);

        g_mousept.Update();

        gfx_scrollbars = new CSprite256("graphics\\interface\\scrlbars.256");
        gfx_scrollbars->ResetPalette(1, 1, 0);

        gfx_radiob = new CSprite256("graphics\\interface\\radiob.256");
        gfx_radiob->ResetPalette(1, 1, 0);

        g_ca16_money = new CA16("graphics\\interface\\money\\money.16a");
        g_ca16_money->ResetPalette(0x10, 4, 0);

        g_mousept.Update();

        g_spr_t_border = new CSprite256("graphics\\interface\\t_border.256");
        g_spr_t_border->ResetPalette(1, 1, 0);

        g_bmp_t_back = new CBmp64("graphics\\interface\\t_back.bmp");
        g_spr_backm = new CSprite256("graphics\\interface\\heroback\\backm.256");
        g_spr_backm->ResetPalette(1, 1, 0);

        g_spr_backf = new CSprite256("graphics\\interface\\heroback\\backf.256");
        g_spr_backf->ResetPalette(1, 1, 0);

        g_mousept.Update();

        g_bmp_server = new CBmp64("graphics\\interface\\server.bmp");
#ifdef A2CLIENT
        g_ca16_yourflag = new CA16("graphics\\global.map\\yourflag\\sprites.16a");
        g_ca16_missionflag = new CA16("graphics\\global.map\\missionflag\\sprites.16a");
        g_ca16_yourflag->ResetPalette(0x10, 4, 0);
        g_ca16_missionflag->ResetPalette(0x10, 4, 0);
#endif
        g_bmp_minimapdata = new CBmp64("graphics\\interface\\MiniMapData.bmp");

        g_bmp_testiva = new CBmp256("graphics\\interface\\testiva.bmp");
        g_bmp_testiva->ResetPalette(0x10, 2, 0);
}


// 47961c (client: 47d439)
void UnloadGraphics() {
    if (g_bmp_crystalr) {
        delete g_bmp_crystalr;
    }
    if (g_bmp_crystall) {
        delete g_bmp_crystall;
    }
    if (g_bmp_headsr) {
        delete g_bmp_headsr;
    }
    if (g_bmp_headsl) {
        delete g_bmp_headsl;
    }
    if (g_bmp_cmdbarr) {
        delete g_bmp_cmdbarr;
    }
    if (g_bmp_cmdbarl) {
        delete g_bmp_cmdbarl;
    }
    if (g_bmp_cmddnr) {
        delete g_bmp_cmddnr;
    }
    if (g_bmp_cmdempr) {
        delete g_bmp_cmdempr;
    }
    if (g_bmp_humanbackl) {
        delete g_bmp_humanbackl;
    }
    if (g_bmp_humanbackr) {
        delete g_bmp_humanbackr;
    }
    if (g_bmp_textbackl) {
        delete g_bmp_textbackl;
    }
    if (g_bmp_textbackr) {
        delete g_bmp_textbackr;
    }
    if (g_bmp_bookopened) {
        delete g_bmp_bookopened;
    }
    if (g_bmp_bookclosed) {
        delete g_bmp_bookclosed;
    }
    if (g_bmp_backpackop) {
        delete g_bmp_backpackop;
    }
    if (g_bmp_backpackcl) {
        delete g_bmp_backpackcl;
    }
    if (g_bmp_humanmode) {
        delete g_bmp_humanmode;
    }
    if (g_bmp_textmode) {
        delete g_bmp_textmode;
    }
    if (g_bmp_diskette) {
        delete g_bmp_diskette;
    }
    if (g_bmp_ar1) {
        delete g_bmp_ar1;
    }
    if (g_bmp_ar2) {
        delete g_bmp_ar2;
    }
    if (g_bmp_ar3) {
        delete g_bmp_ar3;
    }
    if (g_bmp_ar4) {
        delete g_bmp_ar4;
    }
    if (g_bmp_spellbook) {
        delete g_bmp_spellbook;
    }
    if (g_bmp_spellback) {
        delete g_bmp_spellback;
    }
    if (g_bmp_invframe) {
        delete g_bmp_invframe;
    }
    if (g_bmp_invarrow1) {
        delete g_bmp_invarrow1;
    }
    if (g_bmp_invarrow2) {
        delete g_bmp_invarrow2;
    }
    if (g_bmp_invarrow3) {
        delete g_bmp_invarrow3;
    }
    if (g_bmp_invarrow4) {
        delete g_bmp_invarrow4;
    }
    if (g_bmp_backinv) {
        delete g_bmp_backinv;
    }
    if (g_bmp_spb1024l) {
        delete g_bmp_spb1024l;
    }
    if (g_bmp_spb1024r) {
        delete g_bmp_spb1024r;
    }
    if (g_bmp_extra1024l) {
        delete g_bmp_extra1024l;
    }
    if (g_bmp_extra1024r) {
        delete g_bmp_extra1024r;
    }
    if (g_bmp_inv1024l) {
        delete g_bmp_inv1024l;
    }
    if (g_bmp_inv1024r) {
        delete g_bmp_inv1024r;
    }
    if (g_bmp_spb800l) {
        delete g_bmp_spb800l;
    }
    if (g_bmp_spb800r) {
        delete g_bmp_spb800r;
    }
    if (g_bmp_extra800l) {
        delete g_bmp_extra800l;
    }
    if (g_bmp_extra800r) {
        delete g_bmp_extra800r;
    }
    if (gfx_interface_lm) {
        delete gfx_interface_lm;
    }
    if (gfx_scrollbars) {
        delete gfx_scrollbars;
    }
    if (gfx_radiob) {
        delete gfx_radiob;
    }
    if (g_ca16_money) {
        delete g_ca16_money;
    }
    if (g_spr_t_border) {
        delete g_spr_t_border;
    }
    if (g_bmp_t_back) {
        delete g_bmp_t_back;
    }
    if (g_spr_backm) {
        delete g_spr_backm;
    }
    if (g_spr_backf) {
        delete g_spr_backf;
    }
    if (g_bmp_minimapdata) {
        delete g_bmp_minimapdata;
    }
    if (g_bmp_server) {
        delete g_bmp_server;
    }
#ifdef A2CLIENT
    if (g_ca16_yourflag) {
        delete g_ca16_yourflag;
    }
    if (g_ca16_missionflag) {
        delete g_ca16_missionflag;
    }
#endif
    if (gfx_ball) {
        delete gfx_ball;
    }
    if (g_spr_backpack) {
        delete g_spr_backpack;
    }
    if (g_spr_backpackb) {
        delete g_spr_backpackb;
    }
    if (g_bmp_testiva) {
        delete g_bmp_testiva;
    }

    g_bmp_crystalr = nullptr;
    g_bmp_crystall = nullptr;
    g_bmp_headsr = nullptr;
    g_bmp_headsl = nullptr;
    g_bmp_cmdbarr = nullptr;
    g_bmp_cmdbarl = nullptr;
    g_bmp_cmddnr = nullptr;
    g_bmp_cmdempr = nullptr;
    g_bmp_humanbackl = nullptr;
    g_bmp_humanbackr = nullptr;
    g_bmp_textbackl = nullptr;
    g_bmp_textbackr = nullptr;
    g_bmp_bookopened = nullptr;
    g_bmp_bookclosed = nullptr;
    g_bmp_backpackop = nullptr;
    g_bmp_backpackcl = nullptr;
    g_bmp_humanmode = nullptr;
    g_bmp_textmode = nullptr;
    g_bmp_diskette = nullptr;
    g_bmp_ar1 = nullptr;
    g_bmp_ar2 = nullptr;
    g_bmp_ar3 = nullptr;
    g_bmp_ar4 = nullptr;
    g_bmp_spellbook = nullptr;
    g_bmp_spellback = nullptr;
    g_bmp_invframe = nullptr;
    g_bmp_invarrow1 = nullptr;
    g_bmp_invarrow2 = nullptr;
    g_bmp_invarrow3 = nullptr;
    g_bmp_invarrow4 = nullptr;
    g_bmp_backinv = nullptr;
    g_bmp_spb1024l = nullptr;
    g_bmp_spb1024r = nullptr;
    g_bmp_extra1024l = nullptr;
    g_bmp_extra1024r = nullptr;
    g_bmp_inv1024l = nullptr;
    g_bmp_inv1024r = nullptr;
    g_bmp_spb800l = nullptr;
    g_bmp_spb800r = nullptr;
    g_bmp_extra800l = nullptr;
    g_bmp_extra800r = nullptr;
    gfx_interface_lm = nullptr;
    gfx_scrollbars = nullptr;
    gfx_radiob = nullptr;
    g_ca16_money = nullptr;
    g_spr_t_border = nullptr;
    g_bmp_t_back = nullptr;
    g_spr_backm = nullptr;
    g_spr_backf = nullptr;
    g_bmp_minimapdata = nullptr;
    g_bmp_server = nullptr;
#ifdef A2CLIENT
    g_ca16_yourflag = nullptr;
    g_ca16_missionflag = nullptr;
#endif
    gfx_ball = nullptr;
    g_spr_backpack = nullptr;
    g_spr_backpackb = nullptr;
    g_bmp_testiva = nullptr;
}

// 47c6cd (client: 480587)
void UnloadUnitGfxFiles() {
    for (UnitGfxFile* gfx : g_UnitGfxFiles) {
        if (gfx != nullptr) {
            delete gfx;
        }
    }
    for (UnitVFXInfo* vfx : g_VFX_info) {
        if (vfx != nullptr) {
            delete vfx;
        }
    }
    g_UnitGfxFiles.clear();
    g_VFX_info.clear();
    for (CGamePalette* pal : g_Human_palettes) {
        if (pal != nullptr) {
            delete pal;
        }
    }
    g_Human_palettes.clear();
}

// 460c37 (client: 464849)
void LoadFonts() {
    g_font1 = new CSpriteFont16("graphics\\font1\\font1", 2);
    g_font2 = new CSpriteFont16("graphics\\font2\\font2", 2);
    g_font3 = new CSpriteFont16("graphics\\font3\\font3", 2);
    g_font4 = new CSpriteFont16a("graphics\\font4\\font4", 2);
}

// 460d7f (client: 464991)
void FreeFontData() {
    if (g_font1) {
        delete g_font1;
    }
    if (g_font2) {
        delete g_font2;
    }
    if (g_font3) {
        delete g_font3;
    }
    if (g_font4) {
        delete g_font4;
    }
    if (palette_paris_daisy) {
        delete palette_paris_daisy;
    }
    if (palette_husk) {
        delete palette_husk;
    }
    if (palette_black) {
        delete palette_black;
    }
    if (palette_brown_derby) {
        delete palette_brown_derby;
    }
    if (palette_tawny_port) {
        delete palette_tawny_port;
    }

    g_font2 = nullptr;
    g_font3 = nullptr;
    g_font4 = nullptr;
    palette_paris_daisy = nullptr;
    palette_husk = nullptr;
    palette_black = nullptr;
    palette_brown_derby = nullptr;
    palette_tawny_port = nullptr;
}

// 454219 (client: 457e59)
void FreeDDraw() {
    if (g_IsServer == 0) {
        StopGfxPresenter();

        if (g_active_presenter != nullptr) {
            g_active_presenter->Shutdown();
            delete g_active_presenter;
            g_active_presenter = nullptr;
        }

        g_compose_buf.Clear();
        g_surf1_buf.Clear();
        g_surf2_buf.Clear();
        g_surf3_buf.Clear();
    }
}


bool GfxCaptureFrameRGBA(int32_t width, int32_t height, std::vector<uint8_t>& out_rgba) {
    if (g_IsServer != 0 || g_active_presenter == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    return g_active_presenter->CaptureFrame(width, height, out_rgba);
}

#ifdef A2CLIENT
// Tangar SCREENSHOT_take (entry takeover of client 457973): save the frame as a
// timestamped PNG (lodepng) instead of the retail numbered BMP. The surface is
// read directly, like the patch does (no lock/unlock).
// 453d33 (client: 457973)
void SaveScreenshot() {
    int32_t si_width = g_ScreenSize.right - g_ScreenSize.left;
    int32_t si_height = g_ScreenSize.bottom - g_ScreenSize.top;

    uint32_t* ndata = new uint32_t[si_width * si_height];
    uint32_t* ndatap = ndata;

    std::vector<uint8_t> gpu_rgba;
    if (si_width > 0 && si_height > 0 &&
        GfxCaptureFrameRGBA(si_width, si_height, gpu_rgba)) {
        const uint8_t* px = gpu_rgba.data();
        const size_t count = static_cast<size_t>(si_width) * static_cast<size_t>(si_height);
        for (size_t i = 0; i < count; i++, px += 4) {
            *ndatap++ = 0xFF000000 | (static_cast<uint32_t>(px[2]) << 16) |
                        (static_cast<uint32_t>(px[1]) << 8) | static_cast<uint32_t>(px[0]);
        }
    } else {
        uint8_t* sdata = (uint8_t*)g_selDrawBitmap.lpSurface;
        uint32_t spitch = g_selDrawBitmap.lPitch;
        if (g_surf1_buf.IsNotNull() && g_compose_buf.size() == g_surf1_buf.size()) {
            MouseRenderSnapshot mouse_snap;
            g_mousept.SnapshotRenderState(mouse_snap);
            ComposePresentBuffer(g_ScreenSize, mouse_snap, true);
            g_compose_buf_valid = false;
            sdata = (uint8_t*)g_compose_buf.data();
            spitch = g_compose_buf.Width() * 2;
        } else if (g_surf1_buf.IsNotNull()) {
            sdata = (uint8_t*)g_surf1_buf.data();
            spitch = g_surf1_buf.Width() * 2;
        }

        for (int32_t y = 0; y < si_height; y++) {
            uint16_t* row = (uint16_t*)(sdata + y * spitch);
            for (int32_t x = 0; x < si_width; x++) {
                uint16_t clr = *row++;
                uint32_t r = (clr & 0xF800) >> 11;
                uint32_t g = (clr & 0x07E0) >> 5;
                uint32_t b = clr & 0x001F;
                r = r * 255 / 31;
                g = g * 255 / 63;
                b = b * 255 / 31;
                *ndatap++ = 0xFF000000 | (b << 16) | (g << 8) | r;
            }
        }
    }

    unsigned char* buf = nullptr;
    size_t size = 0;
    lodepng_encode32(&buf, &size, (const unsigned char*)ndata, si_width, si_height);
    delete[] ndata;

    std::string fname;
    time_t t = time(NULL);
    struct tm tmv;
    if (localtime_s(&tmv, &t) == 0) {
        fname = StrFormat("screenshot_%02u-%02u-%04u_%02u-%02u-%02u", tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    } else {
        fname = "screenshot";
    }
    if (tangar_cfg::z_screendir) {
        if (!FsExists("screenshots")) {
            FsCreateDirectory("screenshots");
        }
        fname = std::string("screenshots") + std::string("\\") + fname;
    }
    fname += ".png";

    FILE* outf = nullptr;
    if (fopen_s(&outf, fname.c_str(), "wb") == 0) {
        fwrite(buf, 1, size, outf);
        fclose(outf);

        const char* fmt = (txt_patch.GetCount() > 226) ? txt_patch.GetLine(226) : "Screenshot saved: %s";
        std::string msg;
        msg = StrFormat(fmt, fname.c_str());
        tangar_cfg::WriteChat(msg.c_str());
    }
    free(buf);
}
#else
// 453d33 (client: 457973)
void SaveScreenshot() {
    static int32_t screenshot_num = 0; //65dd24
    std::string fname;
    fname = StrFormat("Allods%04d.bmp", screenshot_num);
    screenshot_num++;

    int32_t pixnum = g_ScreenSize.right * g_ScreenSize.bottom;
    uint8_t* data = new uint8_t[pixnum * 3];

    uint8_t* dst = data;
    std::vector<uint8_t> gpu_rgba;
    if (GfxCaptureFrameRGBA(g_ScreenSize.right, g_ScreenSize.bottom, gpu_rgba)) {
        const size_t row_bytes = static_cast<size_t>(g_ScreenSize.right) * 4u;
        for (int32_t y = g_ScreenSize.bottom - 1; y >= 0; y--) {
            const uint8_t* row = gpu_rgba.data() + static_cast<size_t>(y) * row_bytes;
            for (int32_t x = 0; x < g_ScreenSize.right; x++) {
                dst[0] = row[static_cast<size_t>(x) * 4u + 2u];
                dst[1] = row[static_cast<size_t>(x) * 4u + 1u];
                dst[2] = row[static_cast<size_t>(x) * 4u + 0u];
                dst += 3;
            }
        }
    } else if (g_surf1_buf.IsNotNull() && g_compose_buf.size() == g_surf1_buf.size()) {
        MouseRenderSnapshot mouse_snap;
        g_mousept.SnapshotRenderState(mouse_snap);
        ComposePresentBuffer(g_ScreenSize, mouse_snap, true);
        g_compose_buf_valid = false;
        for (int32_t y = g_ScreenSize.bottom - 1; y >= 0; y--) {
            uint16_t* src = (uint16_t*)((uint8_t*)g_compose_buf.data() + y * g_compose_buf.Width() * 2);
            for (int32_t x = 0; x < g_ScreenSize.right; x++) {
                uint16_t clr = *src;
                dst[0] = ((clr & g_BBitMask) >> g_BBitShift) << (8 - g_BBits);
                dst[1] = ((clr & g_GBitMask) >> g_GBitShift) << (8 - g_GBits);
                dst[2] = ((clr & g_RBitMask) >> g_RBitShift) << (8 - g_RBits);

                src++;
                dst += 3;
            }
        }
    } else {
        LockPrimarySurface();
        for (int32_t y = g_ScreenSize.bottom - 1; y >= 0; y--) {
            uint16_t* src = (uint16_t*)((uint8_t*)g_selDrawBitmap.lpSurface + y * g_ScreenSize.right * 2);
            for (int32_t x = 0; x < g_ScreenSize.right; x++) {
                uint16_t clr = *src;
                dst[0] = ((clr & g_BBitMask) >> g_BBitShift) << (8 - g_BBits);
                dst[1] = ((clr & g_GBitMask) >> g_GBitShift) << (8 - g_GBits);
                dst[2] = ((clr & g_RBitMask) >> g_RBitShift) << (8 - g_RBits);

                src++;
                dst += 3;
            }
        }
        UnlockPrimarySurface();
    }

    DiskFile f(fname.c_str(), BinaryFile::kWrite | BinaryFile::kCreate);

    BITMAPFILEHEADER bhdr;
    bhdr.bfType = 0x4d42; //BM
    bhdr.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + pixnum * 3;
    bhdr.bfReserved2 = 0;
    bhdr.bfReserved1 = 0;
    bhdr.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);

    f.Write(&bhdr, sizeof(BITMAPFILEHEADER));

    BITMAPINFOHEADER binf;
    binf.biSize = 0x28;
    binf.biWidth = g_ScreenSize.right;
    binf.biHeight = g_ScreenSize.bottom;
    binf.biPlanes = 1;
    binf.biBitCount = 24;
    binf.biCompression = 0;
    binf.biSizeImage = 0;
    binf.biXPelsPerMeter = 0;
    binf.biYPelsPerMeter = 0;
    binf.biClrUsed = 0;
    binf.biClrImportant = 0;

    f.Write(&binf, sizeof(BITMAPINFOHEADER));

    f.Write(data, pixnum * 3);

    f.Close();

    delete[] data;
}
#endif
