#include <algorithm>
#include <mutex>
#include <vector>
#include "mouse.h"
#include "gfx.h"
#include "gfx_sprite_gl3.h"
#include "gfx_render_pipeline.h"
#include "gfx_terrain_gl3.h"
#include "game_app.h"
#include "main_window.h"
#include "vis_inventory.h"
#include "core/time_util.h"
#include "core/fs_util.h"
#include "sdl_platform.h"
#include "server.h"
#include "patch/client_config.h"

static std::mutex g_mouse_render_mutex;
static uint64_t g_next_cursor_image_id = 1;

CMousePointer g_mousept; //642c68
CCursor* g_Cursors[28]; //665420


// 4264eb (client: 428419)
CMousePointer::CMousePointer() {
    this->cursor_sprite = nullptr;
    this->current_cursor = nullptr;

    this->cursor_visible = true;
    this->frame = 0;

    this->mouse_hint_time = 0;
    this->mouse_hint_ts = 0;
    this->hint_state = 0;
    this->select_frame_state = 0;
    this->hint_enable = 0;
}

// 42709f (client: 428fcd)
void CMousePointer::CheckHintValues() {
    std::string ht = this->hint_text;
    this->hint_lines = 1;
    this->hint_max_width = 0;

    while (true) {
        int fpos = StrFind(ht, '#');
        if (fpos < 0) {
            break;
        }

        int32_t sw = g_font2->GetStrWidth(StrLeft(ht, fpos).c_str());
        if (this->hint_max_width < sw) {
            this->hint_max_width = sw;
        }

        ht = StrMid(ht, fpos + 1);

        this->hint_lines++;
    }

    int32_t sw = g_font2->GetStrWidth(ht.c_str());
    if (this->hint_max_width < sw) {
        this->hint_max_width = sw;
    }
}

// 426ce2 (client: 428c10)
void CMousePointer::DrawToScreen() {
    uint32_t ts = GetTicksMs();
    if (this->frame_delay < ts - this->frame_ts) {
        this->frame_ts = ts;
        this->frame++;
        if (this->frame >= this->frame_count) {
            this->frame = 0;
        }
    }

    Point draw_pos = this->pos - this->offset;
    this->cursor_sprite->Draw(draw_pos.x, draw_pos.y, this->frame, 0, 0);
    if (this->current_cursor != nullptr &&
        (this->current_cursor->overlay_spell_id != 0 || this->current_cursor->overlay_sphere != 0)) {
        DrawItemIconOverlay(this->current_cursor->overlay_spell_id, this->current_cursor->overlay_sphere, draw_pos.x, draw_pos.y);
    }
}

// 4287d9 (client: 42a6f5)
void CMousePointer::ForceDisableHint() {
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        if (this->hint_state) {
            this->hint_state = 0;
            changed = true;
        }
    }
    if (changed) {
        MarkFrameDirty();
    }
}

// 42707e (client: 428fac)
void CMousePointer::ResetUserMsgTimer() {
    this->user_msg_ts = GetTicksMs();
    this->user_msg_delay = 150;
}

// 427e23 (client: 429d51)
void CMousePointer::ResetStates() {
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        this->select_frame_state = 0;
        this->mouse_hint_time = 0;
        this->mouse_hint_ts = GetTicksMs();
    }
    MarkFrameDirty();
}

// 426aa5 (client: 4289d3)
void CMousePointer::SetCursor(CSprite256* spr, int32_t off_x, int32_t off_y, int32_t count, int32_t delay) {
    if (g_IsServer) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        this->current_cursor = nullptr;
        this->cursor_sprite = spr;
        this->offset.x = off_x;
        this->offset.y = off_y;
        this->frame = 0;
        this->frame_ts = 0;
        this->user_msg_ts = 0;
        this->frame_delay = delay;
        this->frame_count = count;
    }
    MarkFrameDirty();
}

void CMousePointer::SetCursor(CCursor* cur) {
    if (g_IsServer || cur == nullptr) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        this->current_cursor = cur;
        this->cursor_sprite = cur->GetSprite();
        this->offset.x = cur->x_off;
        this->offset.y = cur->y_off;
        this->frame = 0;
        this->frame_ts = 0;
        this->user_msg_ts = 0;
        this->frame_delay = cur->delay;
        this->frame_count = cur->frames_count;
    }
    MarkCursorDirty();
}

void CMousePointer::OnCursorDestroyed(CCursor* cur) {
    if (cur == nullptr) {
        return;
    }

    bool was_active = false;
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        if (this->current_cursor == cur) {
            this->current_cursor = nullptr;
            this->cursor_sprite = nullptr;
            was_active = true;
        }
    }

    if (was_active && !g_IsServer) {
        MarkCursorDirty();
    }
}

// 427db1 (client: 429cdf)
void CMousePointer::StartSelect(const Point& point) {
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        this->select_frame_state = 1;
        this->select_frame_rect.SetRect(point, point);
        this->hint_state = 0;
    }
    MarkFrameDirty();
}

void CMousePointer::HideMouse() {
    if (g_IsServer) {
        return;
    }
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        if (this->cursor_visible) {
            this->cursor_visible = false;
            changed = true;
        }
    }
    if (changed) {
        MarkCursorDirty();
    }
}

void CMousePointer::ShowMouse() {
    if (g_IsServer) {
        return;
    }
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
        if (!this->cursor_visible) {
            this->cursor_visible = true;
            changed = true;
        }
    }
    if (changed) {
        MarkCursorDirty();
    }
}

// 4271e6 (client: 429114)
void CMousePointer::Update() {
    if (g_IsServer) {
        return;
    }

    uint32_t ts = GetTicksMs();

    MainWindow* wnd = GetMainWindow();

    const bool rbutton_down = SdlPlatformIsKeyDown(VK_RBUTTON);
    if (!rbutton_down && wnd->has_focus != 0) {
        Point pt;
        GetLogicalCursorPos(&pt);

        if (this->pos != pt && this->cursor_sprite) {
            bool need_frame_redraw = false;
            {
                std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
                need_frame_redraw = (this->hint_state != 0) || (this->select_frame_state != 0) || (this->current_cursor == nullptr);
                this->mouse_hint_time = 0;
                this->mouse_hint_ts = GetTicksMs();
                this->hint_state = 0;
                this->pos = pt;
                this->select_frame_rect.SetRect(this->select_frame_rect.left, this->select_frame_rect.top, this->pos.x, this->pos.y);
            }
            if (need_frame_redraw) {
                MarkFrameDirty();
            } else {
                MarkCursorDirty();
            }
        }
    }

    if (this->user_msg_delay < ts - this->user_msg_ts && g_LButtonDown != 0) {
        wnd->PostMessage(MAIN_MSG_MOUSE, 1, (this->pos.x & 0xFFFF) | (this->pos.y << 16));

        this->user_msg_ts = ts;
        this->user_msg_delay = 66;
    }

    int32_t prev_time = this->mouse_hint_time;

    this->mouse_hint_time += ts - this->mouse_hint_ts;
    this->mouse_hint_ts = ts;

    if (this->mouse_hint_time >= 500 && this->mouse_hint_time < 25500 &&
        prev_time < 500 &&
        this->select_frame_state == 0 &&
        this->hint_enable != 0 &&
        wnd && wnd->vis_root && wnd->has_focus != 0) {
        CVisualObject* vobj = wnd->vis_root->GetChildAt(ToWinPoint(this->pos));
        if (vobj) {
            std::string new_hint = StrFromCStr(vobj->GetHint());
            if (!new_hint.empty()) {
                {
                    std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
                    this->hint_text = new_hint;
                    this->CheckHintValues();
                    this->UpdateHint();
                    this->hint_state = 1;
                }
                MarkFrameDirty();
            }
        }
    }

    if (this->mouse_hint_time > 25499 && this->hint_state != 0 &&
        wnd && wnd->has_focus != 0) {
        {
            std::lock_guard<std::mutex> lock(g_mouse_render_mutex);
            this->hint_state = 0;
        }
        MarkFrameDirty();
    }

    if (wnd->music_update_proc) {
        wnd->music_update_proc();
    }
}

bool CMousePointer::SnapshotRenderState(MouseRenderSnapshot& out) {
    std::lock_guard<std::mutex> lock(g_mouse_render_mutex);

    bool anim_changed = false;
    if (this->cursor_visible && this->cursor_sprite != nullptr && this->frame_count > 1) {
        uint32_t ts = GetTicksMs();
        if (this->frame_delay < ts - this->frame_ts) {
            this->frame_ts = ts;
            this->frame++;
            if (this->frame >= this->frame_count) {
                this->frame = 0;
            }
            anim_changed = true;
        }
    }

    out.cursor_sprite = this->cursor_sprite;
    out.pos = this->pos;
    out.offset = this->offset;
    out.frame = this->frame;
    out.overlay_spell_id = (this->current_cursor != nullptr) ? this->current_cursor->overlay_spell_id : 0;
    out.overlay_sphere = (this->current_cursor != nullptr) ? this->current_cursor->overlay_sphere : 0;
    out.cursor_visible = (this->cursor_visible && this->cursor_sprite != nullptr);
    out.gpu_cursor = GpuCursorOverlay{};
    if (this->cursor_visible && this->current_cursor != nullptr) {
        const CursorRgbaFrame* rgba = this->current_cursor->GetRgbaFrame(this->frame);
        if (rgba != nullptr && !rgba->pixels.empty()) {
            out.gpu_cursor.pixels = rgba->pixels.data();
            out.gpu_cursor.width = rgba->width;
            out.gpu_cursor.height = rgba->height;
            out.gpu_cursor.draw_x = this->pos.x - this->offset.x;
            out.gpu_cursor.draw_y = this->pos.y - this->offset.y;
            out.gpu_cursor.image_id = rgba->image_id;
            out.gpu_cursor.visible = true;
        }
    }
    out.hint_state = (this->hint_state != 0);
    out.hint_rect = this->hint_rect;
    if (out.hint_state) {
        out.hint_text.assign(this->hint_text.c_str(), IntSize(this->hint_text));
    } else {
        out.hint_text.clear();
    }
    out.select_frame_state = (this->select_frame_state != 0);
    out.select_frame_rect = this->select_frame_rect;
    return anim_changed;
}

// Tip/hint-окошко рисуется в GUI-слой (gui_fbo) через SpriteGL3: фон, рамка,
// угловые шарики (gfx_ball) и текст. Вызывается из RenderGameAreaGPU после
// BeginGuiFrame. Паритет с CPU-версией (FillRectColorSimple/FillRectColor/
// DrawSubRectMasked/DrawTextWithShadow), которая удалена из DrawOverlays.
void CMousePointer::DrawHintGPU(const MouseRenderSnapshot& snap) {
    if (!snap.hint_state) return;
    Rect r = snap.hint_rect;
    r.DeflateRect(1, 1, 1, 2);

    SpriteGL3& spr = GetSpriteGL3();
    // Фон (FillRectColorSimple: opaque заливка).
    spr.DrawRect(r.left, r.top, r.Width(), r.Height(),
                 (uint16_t)GetColorRGB(0x24, 0x2c, 0x27), 1.0f);

    const uint16_t c1 = (uint16_t)GetColorRGB(0xa0, 0x78, 0x32);
    const uint16_t c2 = (uint16_t)GetColorRGB(0x50, 0x3c, 0x18);

    // Угловые шарики (CBmp64::DrawSubRectMasked => DrawBmpSubRectMasked).
    if (gfx_ball != nullptr) {
        spr.DrawBmpSubRectMasked(gfx_ball, r.left - 1, r.top - 1, 0, 0, 4, 4);
        spr.DrawBmpSubRectMasked(gfx_ball, r.right - 2, r.top - 1, 0, 0, 4, 4);
        spr.DrawBmpSubRectMasked(gfx_ball, r.left - 1, r.bottom - 2, 0, 0, 4, 4);
        spr.DrawBmpSubRectMasked(gfx_ball, r.right - 2, r.bottom - 2, 0, 0, 4, 4);
    }

    // Рамка 1px (FillRectColor: c1 внешняя, c2 внутренняя кромка).
    spr.DrawRect(r.left + 2, r.top, r.Width() - 4, 1, c1, 1.0f);
    spr.DrawRect(r.left + 2, r.top + 1, r.Width() - 4, 1, c2, 1.0f);
    spr.DrawRect(r.left + 2, r.bottom - 1, r.Width() - 4, 1, c1, 1.0f);
    spr.DrawRect(r.left + 2, r.bottom, r.Width() - 4, 1, c2, 1.0f);
    spr.DrawRect(r.left, r.top + 2, 1, r.Height() - 4, c1, 1.0f);
    spr.DrawRect(r.left + 1, r.top + 2, 1, r.Height() - 4, c2, 1.0f);
    spr.DrawRect(r.right - 1, r.top + 2, 1, r.Height() - 4, c1, 1.0f);
    spr.DrawRect(r.right, r.top + 2, 1, r.Height() - 4, c2, 1.0f);

    // Текст (разбиение по '#' как в CPU-версии).
    if (g_font2 != nullptr) {
        size_t start = 0;
        int line = 0;
        while (true) {
            size_t fpos = snap.hint_text.find('#', start);
            if (fpos == std::string::npos) {
                break;
            }
            std::string part = snap.hint_text.substr(start, fpos - start);
            g_font2->DrawTextWithShadow(snap.hint_rect.left + 5, snap.hint_rect.top + 4 + line * 14, part.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_LuxorGold, 1);
            start = fpos + 1;
            line++;
        }
        g_font2->DrawTextWithShadow(snap.hint_rect.left + 5, snap.hint_rect.top + 4 + line * 14, snap.hint_text.c_str() + start, CGameFont::ALIGN_LEFT_TOP, clrsh_LuxorGold, 1);
    }
}

void CMousePointer::DrawOverlays(const MouseRenderSnapshot& snap, bool draw_cursor) {
    // Рамка выделения и tip/hint в GPU-режиме рисуются в RenderGameAreaGPU
    // (рамка — в terrain FBO поверх мира, hint — в gui_fbo через DrawHintGPU).
    // В CPU-режиме они рисуются здесь (паритет с прежним CPU-путём), иначе при
    // переключении на CPU пропадают рамка выделения и подсказка.
    if (!GfxGpuRenderingEnabled()) {
        if (snap.select_frame_state && snap.select_frame_rect.Width() && snap.select_frame_rect.Height()) {
            Rect r = snap.select_frame_rect;
            r.NormalizeRect();
            DrawRectangleFrame(r.left, r.top, r.right - 1, r.bottom - 1, GetColorRGB(0xff, 0xff, 0xff));
        }

        if (snap.hint_state) {
            Rect r = snap.hint_rect;
            r.DeflateRect(1, 1, 1, 2);

            FillRectColorSimple(r.left, r.top, r.right, r.bottom, GetColorRGB(0x24, 0x2c, 0x27));

            uint32_t c1 = GetColorRGB(0xa0, 0x78, 0x32);
            uint32_t c2 = GetColorRGB(0x50, 0x3c, 0x18);

            if (gfx_ball != nullptr) {
                gfx_ball->DrawSubRectMasked(r.left - 1, r.top - 1, 0, 0, 4, 4);
                gfx_ball->DrawSubRectMasked(r.right - 2, r.top - 1, 0, 0, 4, 4);
                gfx_ball->DrawSubRectMasked(r.left - 1, r.bottom - 2, 0, 0, 4, 4);
                gfx_ball->DrawSubRectMasked(r.right - 2, r.bottom - 2, 0, 0, 4, 4);
            }

            FillRectColor(r.left + 2, r.top, r.right - 2, r.top, c1);
            FillRectColor(r.left + 2, r.top + 1, r.right - 2, r.top + 1, c2);
            FillRectColor(r.left + 2, r.bottom - 1, r.right - 2, r.bottom - 1, c1);
            FillRectColor(r.left + 2, r.bottom, r.right - 2, r.bottom, c2);
            FillRectColor(r.left, r.top + 2, r.left, r.bottom - 2, c1);
            FillRectColor(r.left + 1, r.top + 2, r.left + 1, r.bottom - 2, c2);
            FillRectColor(r.right - 1, r.top + 2, r.right - 1, r.bottom - 2, c1);
            FillRectColor(r.right, r.top + 2, r.right, r.bottom - 2, c2);

            if (g_font2 != nullptr) {
                size_t start = 0;
                int line = 0;
                while (true) {
                    size_t fpos = snap.hint_text.find('#', start);
                    if (fpos == std::string::npos) {
                        break;
                    }
                    std::string part = snap.hint_text.substr(start, fpos - start);
                    g_font2->DrawTextWithShadow(snap.hint_rect.left + 5, snap.hint_rect.top + 4 + line * 14, part.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_LuxorGold, 1);
                    start = fpos + 1;
                    line++;
                }
                g_font2->DrawTextWithShadow(snap.hint_rect.left + 5, snap.hint_rect.top + 4 + line * 14, snap.hint_text.c_str() + start, CGameFont::ALIGN_LEFT_TOP, clrsh_LuxorGold, 1);
            }
        }
    }

    if (snap.cursor_visible && snap.cursor_sprite != nullptr && (draw_cursor || !snap.gpu_cursor.visible)) {
        Point draw_pos = snap.pos - snap.offset;
        snap.cursor_sprite->Draw(draw_pos.x, draw_pos.y, snap.frame, 0, 0);
        if (snap.overlay_spell_id != 0 || snap.overlay_sphere != 0) {
            DrawItemIconOverlay(snap.overlay_spell_id, snap.overlay_sphere, draw_pos.x, draw_pos.y);
        }
    }
}

// 42819d (client: 42a0cb)
void CMousePointer::UpdateHint() {
    this->hint_rect.SetRect(this->pos.x, this->pos.y - 5 - this->hint_lines * 14, this->pos.x + 11 + this->hint_max_width, this->pos.y);

    if (this->hint_rect.right > g_ScreenSize.right) {
        this->hint_rect.OffsetRect(g_ScreenSize.right - this->hint_rect.right, 0);
    }

    if (this->hint_rect.top < g_ScreenSize.top) {
        this->hint_rect.OffsetRect(0, g_ScreenSize.top - this->hint_rect.top);
    }

}


// 438830 (client: 43aa60)
void CMousePointer::DisableHint() {
    this->hint_enable = 0;
    this->ForceDisableHint();
}
// 438810 (client: 43aa40)
void CMousePointer::EnableHint() { this->hint_enable = 1; }
// 41eca0 (client: 420820)
CSprite256* CMousePointer::GetCursorSprite() { return this->cursor_sprite; }
// 41ed20 (client: 4208a0)
Rect& CMousePointer::GetSelectFrame() { return this->select_frame_rect; }
// 41ed00 (client: 420880)
int32_t CMousePointer::GetSelectState() { return this->select_frame_state; }
// 41ecc0 (client: 420840)
int32_t CMousePointer::GetX() { return this->pos.x; }
// 41ece0 (client: 420860)
int32_t CMousePointer::GetY() { return this->pos.y; }


static void DecodeRle16FrameToPremultArgb(const SpriteFrame* frm, const RGBQUAD* pal, uint32_t* dst) {
    if (frm == nullptr || pal == nullptr || dst == nullptr) {
        return;
    }

    const int32_t fw = static_cast<int32_t>(frm->width);
    const int32_t fh = static_cast<int32_t>(frm->height);
    const uint16_t* src = reinterpret_cast<const uint16_t*>(frm->data);
    const uint16_t* src_end = src + (frm->datasize / sizeof(uint16_t));

    int32_t y = 0;
    while (y < fh && src < src_end) {
        int32_t x = 0;
        while (x < fw && src < src_end) {
            const Rle16Cmd cmd = *src++;
            const uint16_t count = cmd.count;
            if (cmd.op == Rle16Cmd::OP_PIXELS) {
                for (uint16_t i = 0; i < count && src < src_end; ++i) {
                    const Rle16Pixel px = *src++;
                    if (x >= 0 && x < fw && y >= 0 && y < fh) {
                        const RGBQUAD& c = pal[px.color_index];
                        const uint32_t j = static_cast<uint32_t>(px.alpha_level) + 1u;
                        const uint32_t a = (j * 255u + 8u) / 16u;
                        const uint32_t r = (static_cast<uint32_t>(c.rgbRed) * j + 8u) / 16u;
                        const uint32_t g = (static_cast<uint32_t>(c.rgbGreen) * j + 8u) / 16u;
                        const uint32_t b = (static_cast<uint32_t>(c.rgbBlue) * j + 8u) / 16u;
                        dst[static_cast<size_t>(y) * static_cast<size_t>(fw) + static_cast<size_t>(x)] =
                            (a << 24) | (r << 16) | (g << 8) | b;
                    }
                    x++;
                }
            } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                y += count;
                if (y >= fh) {
                    return;
                }
            } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                x += count;
            }
        }
        y++;
    }
}

static void CompositeRle16SubRectOverPremultArgb(
    const SpriteFrame* frm,
    const RGBQUAD* pal,
    uint32_t* dst,
    int32_t dst_w,
    int32_t dst_h,
    int32_t clip_l,
    int32_t clip_t,
    int32_t clip_r,
    int32_t clip_b) {
    if (frm == nullptr || pal == nullptr || dst == nullptr) {
        return;
    }

    const int32_t fw = static_cast<int32_t>(frm->width);
    const int32_t fh = static_cast<int32_t>(frm->height);
    const uint16_t* src = reinterpret_cast<const uint16_t*>(frm->data);
    const uint16_t* src_end = src + (frm->datasize / sizeof(uint16_t));

    int32_t y = 0;
    while (y < fh && src < src_end) {
        int32_t x = 0;
        while (x < fw && src < src_end) {
            const Rle16Cmd cmd = *src++;
            const uint16_t count = cmd.count;
            if (cmd.op == Rle16Cmd::OP_PIXELS) {
                for (uint16_t i = 0; i < count && src < src_end; ++i) {
                    const Rle16Pixel px = *src++;
                    if (x >= clip_l && x < clip_r && y >= clip_t && y < clip_b &&
                        x >= 0 && x < dst_w && y >= 0 && y < dst_h) {
                        const RGBQUAD& c = pal[px.color_index];
                        const uint32_t j = static_cast<uint32_t>(px.alpha_level) + 1u;
                        const uint32_t sa = (j * 255u + 8u) / 16u;
                        const uint32_t sr = (static_cast<uint32_t>(c.rgbRed) * j + 8u) / 16u;
                        const uint32_t sg = (static_cast<uint32_t>(c.rgbGreen) * j + 8u) / 16u;
                        const uint32_t sb = (static_cast<uint32_t>(c.rgbBlue) * j + 8u) / 16u;

                        uint32_t& dst_px = dst[static_cast<size_t>(y) * static_cast<size_t>(dst_w) + static_cast<size_t>(x)];
                        const uint32_t inv_sa = 255u - sa;
                        const uint32_t da = (dst_px >> 24) & 0xFFu;
                        const uint32_t dr = (dst_px >> 16) & 0xFFu;
                        const uint32_t dg = (dst_px >> 8) & 0xFFu;
                        const uint32_t db = dst_px & 0xFFu;

                        const uint32_t oa = (std::min)(255u, sa + (da * inv_sa + 127u) / 255u);
                        const uint32_t or_ = (std::min)(255u, sr + (dr * inv_sa + 127u) / 255u);
                        const uint32_t og = (std::min)(255u, sg + (dg * inv_sa + 127u) / 255u);
                        const uint32_t ob = (std::min)(255u, sb + (db * inv_sa + 127u) / 255u);
                        dst_px = (oa << 24) | (or_ << 16) | (og << 8) | ob;
                    }
                    x++;
                }
            } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
                y += count;
                if (y >= fh) {
                    return;
                }
            } else if (cmd.op == Rle16Cmd::OP_SKIP_PIXELS) {
                x += count;
            }
        }
        y++;
    }
}

static void DecodeRle8FrameToPremultArgb(const SpriteFrame* frm, const RGBQUAD* pal, uint32_t* dst) {
    if (frm == nullptr || pal == nullptr || dst == nullptr) {
        return;
    }

    const int32_t fw = static_cast<int32_t>(frm->width);
    const int32_t fh = static_cast<int32_t>(frm->height);
    const uint8_t* src = frm->data;
    const uint8_t* src_end = src + frm->datasize;

    int32_t y = 0;
    while (y < fh && src < src_end) {
        int32_t x = 0;
        while (x < fw && src < src_end) {
            const Rle8Cmd cmd = *src++;
            const uint8_t count = cmd.count;
            if (cmd.op == Rle8Cmd::OP_PIXELS) {
                for (uint8_t i = 0; i < count && src < src_end; ++i) {
                    const uint8_t idx = *src++;
                    if (x >= 0 && x < fw && y >= 0 && y < fh) {
                        const RGBQUAD& c = pal[idx];
                        dst[static_cast<size_t>(y) * static_cast<size_t>(fw) + static_cast<size_t>(x)] =
                            0xFF000000u |
                            (static_cast<uint32_t>(c.rgbRed) << 16) |
                            (static_cast<uint32_t>(c.rgbGreen) << 8) |
                            static_cast<uint32_t>(c.rgbBlue);
                    }
                    x++;
                }
            } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
                y += count;
                if (y >= fh) {
                    return;
                }
            } else {
                x += count;
            }
        }
        y++;
    }
}

// 47cf99 (client: 480e53)
CCursor::~CCursor() {
    g_mousept.OnCursorDestroyed(this);
    if (this->sprite) {
        delete this->sprite;
    }
    this->sprite = nullptr;
}

// 47ce66 (client: 480d20)
CCursor::CCursor(const char* fname, int32_t xof, int32_t yof, int32_t _delay) {
    this->is_16a = (strstr(fname, "16a") != nullptr);
    if (!this->is_16a) {
        this->sprite = new CSprite256(fname);
        this->sprite->ResetPalette(1, 1, 0);
    } else {
        this->sprite = new CA16(fname);
        this->sprite->ResetPalette(16, 4, 0);
    }

    this->x_off = xof;
    this->y_off = yof;
    this->delay = _delay;
    this->frames_count = this->sprite->GetFrameCount();
}

static void CompositeStraightRgbaOverPremultArgb(
    const SphereIconImage* icon,
    uint32_t* dst,
    int32_t dst_w,
    int32_t dst_h,
    int32_t draw_x,
    int32_t draw_y
) {
    if (icon == nullptr || icon->pixels.empty() || dst == nullptr) {
        return;
    }
    for (int32_t sy = 0; sy < icon->height; sy++) {
        int32_t ty = draw_y + sy;
        if (ty < 0 || ty >= dst_h) {
            continue;
        }
        const uint32_t* src_row = icon->pixels.data() + static_cast<size_t>(sy) * static_cast<size_t>(icon->width);
        uint32_t* dst_row = dst + static_cast<size_t>(ty) * static_cast<size_t>(dst_w);
        for (int32_t sx = 0; sx < icon->width; sx++) {
            int32_t tx = draw_x + sx;
            if (tx < 0 || tx >= dst_w) {
                continue;
            }
            uint32_t px = src_row[sx];
            uint32_t sa = (px >> 24) & 0xFFu;
            if (sa == 0) {
                continue;
            }
            uint32_t sr = ((px & 0xFFu) * sa + 127u) / 255u;
            uint32_t sg = (((px >> 8) & 0xFFu) * sa + 127u) / 255u;
            uint32_t sb = (((px >> 16) & 0xFFu) * sa + 127u) / 255u;

            uint32_t dst_px = dst_row[tx];
            uint32_t inv_sa = 255u - sa;
            uint32_t da = (dst_px >> 24) & 0xFFu;
            uint32_t dr = (dst_px >> 16) & 0xFFu;
            uint32_t dg = (dst_px >> 8) & 0xFFu;
            uint32_t db = dst_px & 0xFFu;

            uint32_t oa = (std::min)(255u, sa + (da * inv_sa + 127u) / 255u);
            uint32_t or_ = (std::min)(255u, sr + (dr * inv_sa + 127u) / 255u);
            uint32_t og = (std::min)(255u, sg + (dg * inv_sa + 127u) / 255u);
            uint32_t ob = (std::min)(255u, sb + (db * inv_sa + 127u) / 255u);
            dst_row[tx] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
        }
    }
}

void CCursor::SetOverlayIcon(int32_t spell_id, int32_t sphere) {
    if (this->overlay_spell_id == spell_id && this->overlay_sphere == sphere) {
        return;
    }
    this->overlay_spell_id = spell_id;
    this->overlay_sphere = sphere;
    this->rgba_decoded = false;
    if (spell_id != 0) {
        GetScrollSpellSprite(spell_id);
    } else if (sphere != 0) {
        GetSphereOverlayIcon(sphere);
    }
}

const CursorRgbaFrame* CCursor::GetRgbaFrame(int32_t frame) {
    if (this->sprite == nullptr || this->sprite->frames == nullptr ||
        this->sprite->frames_count == 0 || this->sprite->palette_data == nullptr) {
        return nullptr;
    }

    if (!this->rgba_decoded) {
        this->rgba_decoded = true;
        const int32_t count = static_cast<int32_t>(this->sprite->frames_count);
        const RGBQUAD* pal = reinterpret_cast<const RGBQUAD*>(this->sprite->palette_data);
        this->rgba_frames.resize(static_cast<size_t>(count));

        for (int32_t f = 0; f < count; ++f) {
            const SpriteFrame* frm = static_cast<const SpriteFrame*>(this->sprite->frames[f]);
            CursorRgbaFrame& out = this->rgba_frames[static_cast<size_t>(f)];
            if (frm == nullptr || frm->width == 0 || frm->height == 0) {
                continue;
            }
            out.width = static_cast<int32_t>(frm->width);
            out.height = static_cast<int32_t>(frm->height);
            out.image_id = g_next_cursor_image_id++;
            out.pixels.assign(static_cast<size_t>(out.width) * static_cast<size_t>(out.height), 0u);
            if (this->is_16a) {
                DecodeRle16FrameToPremultArgb(frm, pal, out.pixels.data());
                if (this->overlay_spell_id != 0) {
                    CA16* scroll_sprite = GetScrollSpellSprite(this->overlay_spell_id);
                    if (scroll_sprite != nullptr && scroll_sprite->frames != nullptr &&
                        scroll_sprite->frames_count > 0 && scroll_sprite->palette_data != nullptr) {
                        const SpriteFrame* icon_frm = static_cast<const SpriteFrame*>(scroll_sprite->frames[0]);
                        const RGBQUAD* icon_pal = reinterpret_cast<const RGBQUAD*>(scroll_sprite->palette_data);
                        CompositeRle16SubRectOverPremultArgb(
                            icon_frm, icon_pal, out.pixels.data(), out.width, out.height,
                            kItemSpellIconLeft, kItemSpellIconTop, kItemSpellIconRight, kItemSpellIconBottom);
                    }
                } else if (this->overlay_sphere != 0) {
                    const SphereIconImage* icon = GetSphereOverlayIcon(this->overlay_sphere);
                    if (icon != nullptr) {
                        CompositeStraightRgbaOverPremultArgb(
                            icon, out.pixels.data(), out.width, out.height,
                            kItemSphereIconRightAnchor - icon->width, kItemSphereIconTop);
                    }
                }
            } else {
                DecodeRle8FrameToPremultArgb(frm, pal, out.pixels.data());
            }
        }
    }

    if (this->rgba_frames.empty()) {
        return nullptr;
    }
    if (frame < 0 || frame >= static_cast<int32_t>(this->rgba_frames.size())) {
        frame = 0;
    }
    return &this->rgba_frames[static_cast<size_t>(frame)];
}

// 47d025 (client: 480edf)
void CCursor::Use() {
    g_mousept.SetCursor(this);
}



// 47d05d (client: 480f17)
void LoadCursors() {
    g_mousept.Update();

    bool use_a1 = false;
    if (tangar_cfg::IsA1Cursors() && FsIsRegularFile("data\\a1\\graphics\\cursors\\default\\sprites.16a")) {
        use_a1 = true;
    }

    // Hotspots (x_off, y_off) for RoM 1 (ROM.EXE 0x46d434) vs RoM 2 (allods2.exe 0x480f17).
    static const int32_t kHotspotsA2[28][2] = {
        {4, 4},   {2, 3},   {2, 3},   {3, 3},   {16, 16}, {3, 3},   {8, 25},  {16, 16},
        {16, 12}, {16, 6},  {16, 28}, {5, 16},  {26, 16}, {8, 9},   {8, 24},  {23, 9},
        {23, 24}, {1, 1},   {0, 0},   {0, 0},   {0, 0},   {0, 0},   {0, 0},   {38, 36},
        {16, 16}, {16, 16}, {16, 16}, {16, 16},
    };
    static const int32_t kHotspotsA1[28][2] = {
        {5, 5},   {15, 15}, {21, 21}, {3, 3},   {15, 13}, {3, 4},   {8, 25},  {15, 15},
        {12, 13}, {15, 5},  {16, 25}, {6, 16},  {25, 15}, {8, 9},   {8, 23},  {22, 8},
        {23, 22}, {2, 2},   {0, 0},   {0, 0},   {0, 0},   {0, 0},   {0, 0},   {38, 36},
        {16, 16}, {16, 16}, {16, 16}, {16, 16},
    };
    const int32_t (*hs)[2] = use_a1 ? kHotspotsA1 : kHotspotsA2;

    g_Cursors[0] = new CCursor("graphics\\cursors\\default\\sprites.16a", hs[0][0], hs[0][1], 2000000000);
    g_Cursors[1] = new CCursor("graphics\\cursors\\move\\sprites.16a", hs[1][0], hs[1][1], 100);
    g_Cursors[2] = new CCursor("graphics\\cursors\\swarm\\sprites.16a", hs[2][0], hs[2][1], 100);
    g_Cursors[3] = new CCursor("graphics\\cursors\\attack\\sprites.16a", hs[3][0], hs[3][1], 100);
    g_Cursors[4] = new CCursor("graphics\\cursors\\defend\\sprites.16a", hs[4][0], hs[4][1], 100);
    g_Cursors[5] = new CCursor("graphics\\cursors\\select\\sprites.16a", hs[5][0], hs[5][1], 100);
    g_Cursors[6] = new CCursor("graphics\\cursors\\patrol\\sprites.16a", hs[6][0], hs[6][1], 100);
    g_Cursors[7] = new CCursor("graphics\\cursors\\cast\\sprites.16a", hs[7][0], hs[7][1], 100);
    g_mousept.Update();
    g_Cursors[8] = new CCursor("graphics\\cursors\\pickup\\sprites.16a", hs[8][0], hs[8][1], 66);
    g_Cursors[9] = new CCursor("graphics\\cursors\\arrow0\\sprites.16a", hs[9][0], hs[9][1], 2000000000);
    g_Cursors[10] = new CCursor("graphics\\cursors\\arrow4\\sprites.16a", hs[10][0], hs[10][1], 2000000000);
    g_Cursors[11] = new CCursor("graphics\\cursors\\arrow6\\sprites.16a", hs[11][0], hs[11][1], 2000000000);
    g_Cursors[12] = new CCursor("graphics\\cursors\\arrow2\\sprites.16a", hs[12][0], hs[12][1], 2000000000);
    g_Cursors[13] = new CCursor("graphics\\cursors\\arrow7\\sprites.16a", hs[13][0], hs[13][1], 2000000000);
    g_Cursors[14] = new CCursor("graphics\\cursors\\arrow5\\sprites.16a", hs[14][0], hs[14][1], 2000000000);
    g_Cursors[15] = new CCursor("graphics\\cursors\\arrow1\\sprites.16a", hs[15][0], hs[15][1], 2000000000);
    g_Cursors[16] = new CCursor("graphics\\cursors\\arrow3\\sprites.16a", hs[16][0], hs[16][1], 2000000000);
    g_mousept.Update();
    g_Cursors[17] = new CCursor("graphics\\cursors\\sdefault\\sprites.16a", hs[17][0], hs[17][1], 2000000000);
    g_Cursors[18] = new CCursor("graphics\\cursors\\smove.256", hs[18][0], hs[18][1], 2000000000);
    g_Cursors[19] = new CCursor("graphics\\cursors\\sattack.256", hs[19][0], hs[19][1], 2000000000);
    g_Cursors[20] = new CCursor("graphics\\cursors\\sdefend.256", hs[20][0], hs[20][1], 2000000000);
    g_Cursors[21] = new CCursor("graphics\\cursors\\spatrol.256", hs[21][0], hs[21][1], 2000000000);
    g_Cursors[22] = new CCursor("graphics\\cursors\\scast.256", hs[22][0], hs[22][1], 2000000000);
    g_Cursors[23] = new CCursor("graphics\\cursors\\cantput\\sprites.16a", hs[23][0], hs[23][1], 2000000000);
    g_Cursors[24] = new CCursor("graphics\\cursors\\town\\sprites.16a", hs[24][0], hs[24][1], 2000000000);
    g_Cursors[25] = new CCursor("graphics\\cursors\\dice\\sprites.16a", hs[25][0], hs[25][1], 100);
    g_Cursors[26] = new CCursor("graphics\\cursors\\wait\\sprites.16a", hs[26][0], hs[26][1], 100);
    g_Cursors[27] = new CCursor("graphics\\cursors\\backpack\\sprites.16a", hs[27][0], hs[27][1], 100);

    g_mousept.Update();
}

// 47daf0 (client: 4819aa)
void DeleteCursors() {
    for (int i = 0; i < 28; i++) {
        delete g_Cursors[i];
    }
}

// 4750d0 (client: 477ed0)
int __cdecl ApplyCursor(CCursor* cur) {
    if (!cur) {
        return 0;
    }

    if (g_mousept.GetCursorSprite() == cur->GetSprite()) {
        return 0;
    }

    cur->Use();
    return 1;
}
