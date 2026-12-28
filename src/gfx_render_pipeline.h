#pragma once

// ============================================================================
// gfx_render_pipeline.h
//
// Единый виртуальный слой рисования: CPU-пайплайн (старые близкие к оригиналу
// примитивы, пишущие в back surface) и GPU-пайплайн (SpriteGL3 / terrain FBO /
// GUI FBO).  Места отрисовки вызывают обычные методы (CGameBitmap::Draw*,
// CSprite256::*, CGameFont::DrawTxt, FillRectColor* и т.п.) — невидимые
// диспетчерские обёртки пересылают вызов в активный пайплайн.
//
// Явный CPU-вызов: RenderCpuScope (переключает активный пайплайн на CPU на
// время жизни объекта, не трогая слои/локи).
// ============================================================================

#include <cstdint>

#include "gfx.h"

enum class RenderLayer : uint8_t {
    Terrain = 0,
    Gui     = 1,
};

class RenderPipeline {
public:
    virtual ~RenderPipeline() = default;

    virtual bool IsGpu() const { return false; }

    // Слой/сессия отрисовки: CPU — LockBackSurface/UnlockBackSurface;
    // GPU — SetRenderTarget+BEGIN/END кадр SpriteGL3 (с depth-счётчиком).
    virtual void BeginLayer(RenderLayer layer) = 0;
    virtual void EndLayer(RenderLayer layer) = 0;

    // --- Битмапы / спрайты (по фактическим типам CGameBitmap) ---
    virtual void DrawBitmap(CGameBitmap* bmp, int32_t x, int32_t y, int32_t frame,
                            int32_t palid, int32_t mode) = 0;
    virtual void DrawBitmapWithPalette(CGameBitmap* bmp, int32_t x, int32_t y,
                                       int32_t frame, int32_t palid,
                                       CGamePalette* ppalette, int32_t mode) = 0;
    virtual void DrawBitmapBrightened(CGameBitmap* bmp, int32_t x, int32_t y,
                                      int32_t frame, int32_t blevel, int32_t mode) = 0;

    virtual void DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                                int32_t l, int32_t t, int32_t r, int32_t b) = 0;
    virtual void DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                                      int32_t l, int32_t t, int32_t r, int32_t b) = 0;
    virtual void DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                                   int32_t l, int32_t t, int32_t r, int32_t b) = 0;
    virtual void DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                         int32_t l, int32_t t, int32_t r, int32_t b) = 0;

    virtual void DrawBmp256SubRect(CBmp256* bmp, int32_t x, int32_t y,
                                   int32_t l, int32_t t, int32_t r, int32_t b,
                                   int32_t palid) = 0;
    virtual void DrawBmp256SubRectAdd(CBmp256* bmp, int32_t x, int32_t y,
                                      int32_t l, int32_t t, int32_t r, int32_t b,
                                      int32_t palid) = 0;

    virtual void DrawSpriteBlend(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                 int32_t palid, int32_t mode) = 0;
    virtual void DrawSpriteWithPaletteBlend(CSprite256* spr, int32_t x, int32_t y,
                                            int32_t frame, int32_t palid,
                                            CGamePalette* ppalette, int32_t mode) = 0;
    virtual void DrawSpriteShadowed(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                    int32_t blevel, int32_t tilt, int32_t mode) = 0;
    virtual void DrawSpriteIndexMask(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                                     uint32_t mv) = 0;

    // --- Текст ---
    virtual void DrawText(CGameFont* font, int32_t x, int32_t y, const char* txt,
                          uint32_t align, uint16_t* clr) = 0;

    // --- Прямоугольники/заливки ---
    virtual void FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) = 0;
    virtual void FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) = 0;
    virtual void FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) = 0;
    virtual void FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) = 0;
    virtual void ShadowRect(Rect rect, int32_t shadow) = 0;
    virtual void DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) = 0;
    virtual void PlotGlowDot(int32_t x, int32_t y, int32_t alpha) = 0;

    // Пиксель в текущем target (CPU: back surface; GPU: текущий sprite-кадр).
    // Аналог глобального SetPixelColor, маршрутизируется через активный пайплайн.
    virtual void SetPixelColor(int32_t x, int32_t y, uint32_t clr) = 0;
};

class CpuRenderPipeline : public RenderPipeline {
public:
    bool IsGpu() const override { return false; }
    void BeginLayer(RenderLayer layer) override;
    void EndLayer(RenderLayer layer) override;

    void DrawBitmap(CGameBitmap* bmp, int32_t x, int32_t y, int32_t frame,
                    int32_t palid, int32_t mode) override;
    void DrawBitmapWithPalette(CGameBitmap* bmp, int32_t x, int32_t y,
                               int32_t frame, int32_t palid,
                               CGamePalette* ppalette, int32_t mode) override;
    void DrawBitmapBrightened(CGameBitmap* bmp, int32_t x, int32_t y,
                              int32_t frame, int32_t blevel, int32_t mode) override;

    void DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                        int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                              int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                 int32_t l, int32_t t, int32_t r, int32_t b) override;

    void DrawBmp256SubRect(CBmp256* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b,
                           int32_t palid) override;
    void DrawBmp256SubRectAdd(CBmp256* bmp, int32_t x, int32_t y,
                              int32_t l, int32_t t, int32_t r, int32_t b,
                              int32_t palid) override;

    void DrawSpriteBlend(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                         int32_t palid, int32_t mode) override;
    void DrawSpriteWithPaletteBlend(CSprite256* spr, int32_t x, int32_t y,
                                    int32_t frame, int32_t palid,
                                    CGamePalette* ppalette, int32_t mode) override;
    void DrawSpriteShadowed(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                            int32_t blevel, int32_t tilt, int32_t mode) override;
    void DrawSpriteIndexMask(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                             uint32_t mv) override;

    void DrawText(CGameFont* font, int32_t x, int32_t y, const char* txt,
                  uint32_t align, uint16_t* clr) override;

    void FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) override;
    void FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) override;
    void ShadowRect(Rect rect, int32_t shadow) override;
    void DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void PlotGlowDot(int32_t x, int32_t y, int32_t alpha) override;
    void SetPixelColor(int32_t x, int32_t y, uint32_t clr) override;
};

class GpuRenderPipeline : public RenderPipeline {
public:
    bool IsGpu() const override { return true; }
    void BeginLayer(RenderLayer layer) override;
    void EndLayer(RenderLayer layer) override;

    void DrawBitmap(CGameBitmap* bmp, int32_t x, int32_t y, int32_t frame,
                    int32_t palid, int32_t mode) override;
    void DrawBitmapWithPalette(CGameBitmap* bmp, int32_t x, int32_t y,
                               int32_t frame, int32_t palid,
                               CGamePalette* ppalette, int32_t mode) override;
    void DrawBitmapBrightened(CGameBitmap* bmp, int32_t x, int32_t y,
                              int32_t frame, int32_t blevel, int32_t mode) override;

    void DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                        int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                              int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b) override;
    void DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                 int32_t l, int32_t t, int32_t r, int32_t b) override;

    void DrawBmp256SubRect(CBmp256* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b,
                           int32_t palid) override;
    void DrawBmp256SubRectAdd(CBmp256* bmp, int32_t x, int32_t y,
                              int32_t l, int32_t t, int32_t r, int32_t b,
                              int32_t palid) override;

    void DrawSpriteBlend(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                         int32_t palid, int32_t mode) override;
    void DrawSpriteWithPaletteBlend(CSprite256* spr, int32_t x, int32_t y,
                                    int32_t frame, int32_t palid,
                                    CGamePalette* ppalette, int32_t mode) override;
    void DrawSpriteShadowed(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                            int32_t blevel, int32_t tilt, int32_t mode) override;
    void DrawSpriteIndexMask(CSprite256* spr, int32_t x, int32_t y, int32_t frame,
                             uint32_t mv) override;

    void DrawText(CGameFont* font, int32_t x, int32_t y, const char* txt,
                  uint32_t align, uint16_t* clr) override;

    void FillRectColor(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void FillRectColorSimple(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void FillRectClipped(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr) override;
    void FillRectBrightness(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness) override;
    void ShadowRect(Rect rect, int32_t shadow) override;
    void DrawRectangleFrame(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) override;
    void PlotGlowDot(int32_t x, int32_t y, int32_t alpha) override;
    void SetPixelColor(int32_t x, int32_t y, uint32_t clr) override;

private:
    int32_t depth_ = 0;
    RenderLayer layer_ = RenderLayer::Terrain;
};

// Активный пайплайн (по умолчанию CPU).
extern RenderPipeline* g_RenderPipeline;
RenderPipeline* GetRenderPipeline();
CpuRenderPipeline& GetCpuRenderPipeline();
GpuRenderPipeline& GetGpuRenderPipeline();

// RAII: выбрать GPU (если rawgl3 инициализирован) или CPU, открыть слой.
// Вложенность безопасна: каждый объект восстанавливает предыдущий активный
// пайплайн и вызывает BeginLayer/EndLayer своего слоя (depth-счётчик у GPU).
class RenderScope {
public:
    explicit RenderScope(RenderLayer layer, bool force_cpu = false);
    ~RenderScope();

    RenderScope(const RenderScope&) = delete;
    RenderScope& operator=(const RenderScope&) = delete;

private:
    RenderPipeline* prev_ = nullptr;
    RenderPipeline* active_ = nullptr;
    RenderLayer layer_ = RenderLayer::Terrain;
};

// RAII: явный CPU-рисунок (переключает только активный пайплайн, без слоёв).
class RenderCpuScope {
public:
    RenderCpuScope();
    ~RenderCpuScope();

    RenderCpuScope(const RenderCpuScope&) = delete;
    RenderCpuScope& operator=(const RenderCpuScope&) = delete;

private:
    RenderPipeline* prev_ = nullptr;
};

// RAII: явный CPU-рисунок в offscreen-битмап (SelectBitmapForDraw).
// Сохраняет/восстанавливает активный пайплайн и g_selDrawBitmap, чтобы
// GPU-пайплайн и последующие CPU-примитивы возвращались к прежней цели.
class RenderCpuOffscreenScope {
public:
    RenderCpuOffscreenScope();
    ~RenderCpuOffscreenScope();

    RenderCpuOffscreenScope(const RenderCpuOffscreenScope&) = delete;
    RenderCpuOffscreenScope& operator=(const RenderCpuOffscreenScope&) = delete;

private:
    RenderCpuScope cpu_;
    DrawSurfaceDesc prev_target_{};
};

// RAII: явный GPU-рисунок (переключает только активный пайплайн, без слоёв).
// Нужен там, где кадр SpriteGL3 открыт вручную (BeginFrame/EndFrame), но
// текст/примитивы обязаны идти через GPU-пайплайн, а не в CPU back surface.
class RenderGpuScope {
public:
    explicit RenderGpuScope(bool enabled = true);
    ~RenderGpuScope();

    RenderGpuScope(const RenderGpuScope&) = delete;
    RenderGpuScope& operator=(const RenderGpuScope&) = delete;

private:
    RenderPipeline* prev_ = nullptr;
    bool active_ = false;
};

// --- CPU-реализации старых примитивов (для CpuRenderPipeline и *Cpu-методов) ---
void __cdecl FillRectColorCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr);
void __cdecl FillRectColorSimpleCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr);
void __cdecl FillRectClippedCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint16_t clr);
void __cdecl FillRectBrightnessCpu(int32_t l, int32_t t, int32_t r, int32_t b, int32_t brightness);
void __cdecl ShadowRectCpu(Rect rect, int32_t shadow);
void __cdecl DrawRectangleFrameCpu(int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr);
