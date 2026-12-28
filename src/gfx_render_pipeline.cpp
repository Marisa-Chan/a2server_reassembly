#include "gfx_render_pipeline.h"

#include "gfx_sprite_gl3.h"
#include "gfx_terrain_gl3.h"
#include "server.h"

#include <algorithm>

// ============================================================================
// Активный пайплайн
// ============================================================================
static CpuRenderPipeline g_cpu_render_pipeline;
static GpuRenderPipeline g_gpu_render_pipeline;

RenderPipeline* g_RenderPipeline = &g_cpu_render_pipeline;

RenderPipeline* GetRenderPipeline() {
    return g_RenderPipeline;
}

CpuRenderPipeline& GetCpuRenderPipeline() {
    return g_cpu_render_pipeline;
}

GpuRenderPipeline& GetGpuRenderPipeline() {
    return g_gpu_render_pipeline;
}

RenderScope::RenderScope(RenderLayer layer, bool force_cpu)
    : layer_(layer) {
    const bool gpu = !force_cpu && GetTerrainGL3().initialized();
    active_ = gpu ? static_cast<RenderPipeline*>(&g_gpu_render_pipeline)
                  : static_cast<RenderPipeline*>(&g_cpu_render_pipeline);
    prev_ = g_RenderPipeline;
    g_RenderPipeline = active_;
    active_->BeginLayer(layer_);
}

RenderScope::~RenderScope() {
    if (active_ != nullptr) {
        active_->EndLayer(layer_);
    }
    g_RenderPipeline = prev_;
}

RenderCpuScope::RenderCpuScope()
    : prev_(g_RenderPipeline) {
    g_RenderPipeline = &g_cpu_render_pipeline;
}

RenderCpuScope::~RenderCpuScope() {
    g_RenderPipeline = prev_;
}

RenderCpuOffscreenScope::RenderCpuOffscreenScope()
    : cpu_()
    , prev_target_(g_selDrawBitmap) {
}

RenderCpuOffscreenScope::~RenderCpuOffscreenScope() {
    g_selDrawBitmap = prev_target_;
}

RenderGpuScope::RenderGpuScope(bool enabled)
    : prev_(g_RenderPipeline)
    , active_(enabled) {
    if (active_) {
        g_RenderPipeline = &g_gpu_render_pipeline;
    }
}

RenderGpuScope::~RenderGpuScope() {
    if (active_) {
        g_RenderPipeline = prev_;
    }
}

// ============================================================================
// CpuRenderPipeline — делегирует старым CPU-телам
// ============================================================================
void CpuRenderPipeline::BeginLayer(RenderLayer /*layer*/) {
    LockBackSurface();
}

void CpuRenderPipeline::EndLayer(RenderLayer /*layer*/) {
    UnlockBackSurface();
}

void CpuRenderPipeline::DrawBitmap(CGameBitmap* bmp, int32_t x, int32_t y, int32_t frame,
                                   int32_t palid, int32_t mode) {
    if (bmp == nullptr) return;
    bmp->DrawCpu(x, y, frame, palid, mode);
}

void CpuRenderPipeline::DrawBitmapWithPalette(CGameBitmap* bmp, int32_t x, int32_t y,
                                              int32_t frame, int32_t palid,
                                              CGamePalette* ppalette, int32_t mode) {
    if (bmp == nullptr) return;
    bmp->DrawWithPaletteCpu(x, y, frame, palid, ppalette, mode);
}

void CpuRenderPipeline::DrawBitmapBrightened(CGameBitmap* bmp, int32_t x, int32_t y,
                                             int32_t frame, int32_t blevel, int32_t mode) {
    if (bmp == nullptr) return;
    bmp->DrawBrightenedCpu(x, y, frame, blevel, mode);
}

void CpuRenderPipeline::DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                                       int32_t l, int32_t t, int32_t r, int32_t b) {
    if (bmp == nullptr) return;
    bmp->DrawSubRectCpu(x, y, l, t, r, b);
}

void CpuRenderPipeline::DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                                             int32_t l, int32_t t, int32_t r, int32_t b) {
    if (bmp == nullptr) return;
    bmp->DrawSubRectMaskedCpu(x, y, l, t, r, b);
}

void CpuRenderPipeline::DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                                          int32_t l, int32_t t, int32_t r, int32_t b) {
    if (bmp == nullptr) return;
    bmp->DrawSubRectAddCpu(x, y, l, t, r, b);
}

void CpuRenderPipeline::DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                                int32_t l, int32_t t, int32_t r, int32_t b) {
    // CPU-аналог = обычная отрисовка (обновление относится только к атласу GPU).
    DrawBmpSubRect(bmp, x, y, l, t, r, b);
}

void CpuRenderPipeline::DrawBmp256SubRect(CBmp256* bmp, int32_t x, int32_t y,
                                          int32_t l, int32_t t, int32_t r, int32_t b,
                                          int32_t palid) {
    if (bmp == nullptr) return;
    bmp->DrawSubRectCpu(x, y, l, t, r, b, palid);
}

void CpuRenderPipeline::DrawBmp256SubRectAdd(CBmp256* bmp, int32_t x, int32_t y,
                                             int32_t l, int32_t t, int32_t r, int32_t b,
                                             int32_t palid) {
    if (bmp == nullptr) return;
    bmp->DrawSubRectAddCpu(x, y, l, t, r, b, palid);
}

void CpuRenderPipeline::DrawSpriteBlend(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                        int32_t palid, int32_t mode) {
    if (spr == nullptr) return;
    spr->DrawBlendCpu(x, y, frame, palid, mode);
}

void CpuRenderPipeline::DrawSpriteWithPaletteBlend(CSprite256* spr, int32_t x, int32_t y,
                                                   int32_t frame, int32_t palid,
                                                   CGamePalette* ppalette, int32_t mode) {
    if (spr == nullptr) return;
    spr->DrawWithPaletteBlendCpu(x, y, frame, palid, ppalette, mode);
}

void CpuRenderPipeline::DrawSpriteShadowed(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                           int32_t blevel, int32_t tilt, int32_t mode) {
    if (spr == nullptr) return;
    spr->DrawShadowedCpu(x, y, frame, blevel, tilt, mode);
}

void CpuRenderPipeline::DrawSpriteIndexMask(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                            uint32_t mv) {
    if (spr == nullptr) return;
    spr->DrawIndexMaskCpu(x, y, frame, mv);
}

void CpuRenderPipeline::DrawText(CGameFont* font, int32_t x, int32_t y, const char* txt,
                                 uint32_t align, uint16_t* clr) {
    if (font == nullptr) return;
    font->DrawTxtCpu(x, y, txt, align, clr);
}

void CpuRenderPipeline::FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    FillRectColorCpu(l, t, r, b, clr);
}

void CpuRenderPipeline::FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    FillRectColorSimpleCpu(l, t, r, b, clr);
}

void CpuRenderPipeline::FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) {
    FillRectClippedCpu(l, t, r, b, clr);
}

void CpuRenderPipeline::FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) {
    FillRectBrightnessCpu(l, t, r, b, brightness);
}

void CpuRenderPipeline::ShadowRect(Rect rect, int32_t shadow) {
    ShadowRectCpu(rect, shadow);
}

void CpuRenderPipeline::DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    DrawRectangleFrameCpu(l, t, r, b, clr);
}

void CpuRenderPipeline::PlotGlowDot(int32_t x, int32_t y, int32_t alpha) {
    ::PlotGlowDot(x, y, 0xFF, 0, 0xFF, alpha);
}

void CpuRenderPipeline::SetPixelColor(int32_t x, int32_t y, uint32_t clr) {
    Rect clip;
    GetClipRect(&clip);
    if (x >= clip.left && x < clip.right && y >= clip.top && y < clip.bottom) {
        ((uint16_t*)g_selDrawBitmap.lpSurface)[x + y * (g_selDrawBitmap.lPitch / 2)] = clr;
    }
}

// ============================================================================
// GpuRenderPipeline — вызовы SpriteGL3 1:1 с существующими GPU-ветками
// ============================================================================
void GpuRenderPipeline::BeginLayer(RenderLayer layer) {
    layer_ = layer;
    if (depth_++ != 0) return;
    SpriteGL3& spr = GetSpriteGL3();
    if (layer == RenderLayer::Gui) {
        GetTerrainGL3().EnsureGuiFramebuffer(g_ScreenSize.right, g_ScreenSize.bottom);
        spr.SetRenderTarget(GetTerrainGL3().gui_fbo_id());
        // GUI-слой клипается к g_clipRect, как и CPU-пути (Blit*/Fill*). Это
        // нужно, потому что каждый дочерний элемент окна вызывает
        // DrawBackground(&child_rect): без клипа он перерисовывал бы весь фон
        // окна и стирал ранее нарисованные элементы (остались бы рамка +
        // последний элемент). Сам rect читается в SpriteGL3::PushInstance с
        // g_clipRect (он меняется в течение кадра).
        spr.EnableClip();
    } else {
        spr.SetRenderTarget(0);
    }
    spr.BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
}

void GpuRenderPipeline::EndLayer(RenderLayer /*layer*/) {
    if (depth_ <= 0) return;
    if (--depth_ != 0) return;
    SpriteGL3& spr = GetSpriteGL3();
    spr.EndFrame();
    spr.SetRenderTarget(0);
    if (layer_ == RenderLayer::Gui) {
        spr.DisableClip();
        GetTerrainGL3().EndGuiFrame();
    }
}

void GpuRenderPipeline::DrawBitmap(CGameBitmap* bmp, int32_t x, int32_t y, int32_t frame,
                                   int32_t palid, int32_t mode) {
    if (bmp == nullptr) return;
    if (CBmp64* b = dynamic_cast<CBmp64*>(bmp)) {
        GetSpriteGL3().DrawBmpSubRect(b, x, y, 0, 0, b->GetWidth(0), b->GetHeight(0));
        return;
    }
    if (CA16* ca = dynamic_cast<CA16*>(bmp)) {
        if (palid == 0) {
            GetSpriteGL3().DrawSprite(x, y, frame, ca, nullptr, 0, mode != 0);
        } else {
            ca->DrawCpu(x, y, frame, palid, mode);
        }
        return;
    }
    if (CSprite256* spr = dynamic_cast<CSprite256*>(bmp)) {
        GetSpriteGL3().DrawSprite(x, y, frame, spr, &spr->palette, palid, mode != 0);
        return;
    }
    if (CBmp256* bm = dynamic_cast<CBmp256*>(bmp)) {
        bm->DrawCpu(x, y, frame, palid, mode);
        return;
    }
}

void GpuRenderPipeline::DrawBitmapWithPalette(CGameBitmap* bmp, int32_t x, int32_t y,
                                              int32_t frame, int32_t palid,
                                              CGamePalette* ppalette, int32_t mode) {
    if (bmp == nullptr) return;
    if (CSprite256* spr = dynamic_cast<CSprite256*>(bmp)) {
        GetSpriteGL3().DrawSprite(x, y, frame, spr, ppalette, palid, mode != 0);
    }
}

void GpuRenderPipeline::DrawBitmapBrightened(CGameBitmap* bmp, int32_t x, int32_t y,
                                             int32_t frame, int32_t blevel, int32_t mode) {
    if (bmp == nullptr) return;
    // CBmp64::DrawBrightened / CBmp256::DrawBrightened в CPU — пустые (не override).
    if (dynamic_cast<CBmp64*>(bmp) != nullptr || dynamic_cast<CBmp256*>(bmp) != nullptr) {
        return;
    }
    if (CSprite256* spr = dynamic_cast<CSprite256*>(bmp)) {
        GetSpriteGL3().DrawShadow(x, y, frame, spr, &spr->palette, blevel, 0, mode, false);
    }
}

void GpuRenderPipeline::DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                                       int32_t l, int32_t t, int32_t r, int32_t b) {
    GetSpriteGL3().DrawBmpSubRect(bmp, x, y, l, t, r, b);
}

void GpuRenderPipeline::DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                                             int32_t l, int32_t t, int32_t r, int32_t b) {
    GetSpriteGL3().DrawBmpSubRectMasked(bmp, x, y, l, t, r, b);
}

void GpuRenderPipeline::DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                                          int32_t l, int32_t t, int32_t r, int32_t b) {
    // Аналога в SpriteGL3 нет — явный CPU-fallback (как в прежнем GPU-пути).
    if (bmp != nullptr) bmp->DrawSubRectAddCpu(x, y, l, t, r, b);
}

void GpuRenderPipeline::DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                                int32_t l, int32_t t, int32_t r, int32_t b) {
    GetSpriteGL3().DrawBmpSubRectRefreshed(bmp, x, y, l, t, r, b);
}

void GpuRenderPipeline::DrawBmp256SubRect(CBmp256* bmp, int32_t x, int32_t y,
                                          int32_t l, int32_t t, int32_t r, int32_t b,
                                          int32_t palid) {
    if (bmp != nullptr) bmp->DrawSubRectCpu(x, y, l, t, r, b, palid);
}

void GpuRenderPipeline::DrawBmp256SubRectAdd(CBmp256* bmp, int32_t x, int32_t y,
                                             int32_t l, int32_t t, int32_t r, int32_t b,
                                             int32_t palid) {
    if (bmp != nullptr) bmp->DrawSubRectAddCpu(x, y, l, t, r, b, palid);
}

void GpuRenderPipeline::DrawSpriteBlend(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                        int32_t palid, int32_t mode) {
    if (spr == nullptr) return;
    GetSpriteGL3().DrawSprite(x, y, frame, spr, &spr->palette, palid, mode != 0, 0.5f);
}

void GpuRenderPipeline::DrawSpriteWithPaletteBlend(CSprite256* spr, int32_t x, int32_t y,
                                                   int32_t frame, int32_t palid,
                                                   CGamePalette* ppalette, int32_t mode) {
    if (spr == nullptr) return;
    GetSpriteGL3().DrawSprite(x, y, frame, spr, ppalette, palid, mode != 0, 0.5f);
}

void GpuRenderPipeline::DrawSpriteShadowed(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                           int32_t blevel, int32_t tilt, int32_t mode) {
    if (spr == nullptr) return;
    GetSpriteGL3().DrawShadow(x, y, frame, spr, &spr->palette, blevel, tilt, mode, false);
}

void GpuRenderPipeline::DrawSpriteIndexMask(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                            uint32_t mv) {
    // Пока нет GPU-аналога — сохраняем прежнее поведение (CPU-блит).
    if (spr != nullptr) spr->DrawIndexMaskCpu(x, y, frame, mv);
}

void GpuRenderPipeline::DrawText(CGameFont* font, int32_t x, int32_t y, const char* txt,
                                 uint32_t align, uint16_t* clr) {
    if (font == nullptr) return;
    font->DrawTextGpu(x, y, txt, align, clr);
}

void GpuRenderPipeline::FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    Rect clip;
    GetClipRect(&clip);
    if (l > r) std::swap(l, r);
    if (t > b) std::swap(t, b);
    if (l < clip.left) l = clip.left;
    if (t < clip.top) t = clip.top;
    if (r >= clip.right) r = clip.right - 1;
    if (b >= clip.bottom) b = clip.bottom - 1;
    if (r < l || b < t) return;
    GetSpriteGL3().DrawRect(l, t, r - l + 1, b - t + 1, static_cast<uint16_t>(clr), 1.0f);
}

void GpuRenderPipeline::FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    if (g_IsServer != 0) return;
    Rect clip;
    GetClipRect(&clip);
    if (l < clip.left) l = clip.left;
    if (r > clip.right) r = clip.right;
    if (t < clip.top) t = clip.top;
    if (b > clip.bottom) b = clip.bottom;
    const int32_t w = r - l;
    const int32_t h = b - t;
    if (w <= 0 || h <= 0) return;
    // Паритет с CPU (FillRectColorSimpleCpu): заливка выполняется всегда,
    // включая clr == 0 (key-color/очистка в CPU-пути).
    GetSpriteGL3().DrawRect(l, t, w, h, static_cast<uint16_t>(clr), 1.0f);
}

void GpuRenderPipeline::FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) {
    Rect clip;
    GetClipRect(&clip);
    if (l < clip.left) l = clip.left;
    if (r > clip.right) r = clip.right;
    if (t < clip.top) t = clip.top;
    if (b > clip.bottom) b = clip.bottom;
    const int32_t w = r - l;
    const int32_t h = b - t;
    if (w <= 0 || h <= 0) return;
    GetSpriteGL3().DrawRectAdd(l, t, w, h, clr);
}

void GpuRenderPipeline::FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) {
    Rect clip;
    GetClipRect(&clip);
    if (l < clip.left) l = clip.left;
    if (r > clip.right) r = clip.right;
    if (t < clip.top) t = clip.top;
    if (b > clip.bottom) b = clip.bottom;
    const int32_t w = r - l;
    const int32_t h = b - t;
    if (w <= 0 || h <= 0) return;
    GetSpriteGL3().DrawBrightnessRect(l, t, w, h, brightness);
}

void GpuRenderPipeline::ShadowRect(Rect rect, int32_t shadow) {
    Rect clip;
    GetClipRect(&clip);
    rect.IntersectRect(rect, clip);
    if (rect.Width() <= 0 || rect.Height() <= 0) return;
    GetSpriteGL3().DrawDarkenRect(rect.left, rect.top, rect.Width(), rect.Height(), shadow);
}

void GpuRenderPipeline::DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
    FillRectColor(l, t, r, t, clr);
    FillRectColor(l, b, r, b, clr);
    FillRectColor(r, t, r, b, clr);
    FillRectColor(l, t, l, b, clr);
}

void GpuRenderPipeline::PlotGlowDot(int32_t x, int32_t y, int32_t alpha) {
    // rawgl3: те же 13 пикселей/7 точек, что VisInvBase::DrawGlowTrail раньше
    // рисовал через SpriteGL3::DrawRect (alpha-блендинг, цвет 0xF81F).
    SpriteGL3& spr = GetSpriteGL3();
    const uint16_t clr = 0xF81F;
    const float a = (float)alpha;
    spr.DrawRect(x, y, 1, 1, clr, a / 255.0f);
    spr.DrawRect(x + 1, y, 1, 1, clr, (a * 3 / 4) / 255.0f);
    spr.DrawRect(x, y + 1, 1, 1, clr, (a * 3 / 4) / 255.0f);
    spr.DrawRect(x - 1, y, 1, 1, clr, (a * 3 / 4) / 255.0f);
    spr.DrawRect(x, y - 1, 1, 1, clr, (a * 3 / 4) / 255.0f);
    spr.DrawRect(x + 2, y, 1, 1, clr, (a / 2) / 255.0f);
    spr.DrawRect(x, y + 2, 1, 1, clr, (a / 2) / 255.0f);
    spr.DrawRect(x - 2, y, 1, 1, clr, (a / 2) / 255.0f);
    spr.DrawRect(x, y - 2, 1, 1, clr, (a / 2) / 255.0f);
    spr.DrawRect(x + 1, y + 1, 1, 1, clr, (a / 4) / 255.0f);
    spr.DrawRect(x - 1, y + 1, 1, 1, clr, (a / 4) / 255.0f);
    spr.DrawRect(x + 1, y - 1, 1, 1, clr, (a / 4) / 255.0f);
    spr.DrawRect(x - 1, y - 1, 1, 1, clr, (a / 4) / 255.0f);
}

void GpuRenderPipeline::SetPixelColor(int32_t x, int32_t y, uint32_t clr) {
    Rect clip;
    GetClipRect(&clip);
    if (x < clip.left || x >= clip.right || y < clip.top || y >= clip.bottom) return;
    // Один пиксель в текущем sprite-кадре (target: GUI FBO в Gui-слое).
    GetSpriteGL3().DrawRect(x, y, 1, 1, static_cast<uint16_t>(clr), 1.0f);
}
