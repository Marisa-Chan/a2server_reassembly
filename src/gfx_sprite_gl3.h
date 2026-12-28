#pragma once

// ============================================================================
// gfx_sprite_gl3.h
//
// GPU-отрисовка спрайтов (юниты, объекты, тени) для presenter rawgl3
// (OpenGL 3.3). Портирует CPU-блитование RLE8/RLE16-спрайтов (BlitRle8 /
// BlitLightRle8Tilt / BlitRle16) на инстанседные квэды.
//
// Атласы:
//   * atlas16_tex (RGBA8) — 16-битные спрайты (CSprite16 / CA16).
//     Упаковано: R,G = RGB565 (lo,hi), B = (alpha_level<<1)|opaque, A = 255.
//     Как в CPU BlitRle16: палитра mode4 содержит 16 блоков по 256 цветов,
//     блок alpha_level = base*(alpha_level+1)/16 (premultiplied src), а
//     dst затемняется на (15-alpha_level)/16.  Пиксель OP_PIXELS:
//     dst' = clr[clut_index] + dst*(15-alpha_level)/16, OP_SKIP_PIXELS не
//     меняет dst.  В шейдере RGB восстанавливается из 565, alpha = (alpha_level+1)/16,
//     blend = GL_ONE, GL_ONE_MINUS_SRC_ALPHA (premultiplied alpha).
//   * atlas8_tex  (RG8)   — 8-битные спрайты с палитрой (CSprite256).
//     R = индекс палитры (0..255), G = маска непрозрачности (255 = OP_PIXELS,
//     0 = OP_SKIP_PIXELS).  В CPU прозрачность задаётся командой пропуска, а
//     не индексом 0 (индекс 0 — обычный цвет палитры).
//   * palette_tex (RGBA8, 256xSPRITE_PALETTE_ROWS) — палитры: строка p = 256
//     цветов RGB565 -> RGBA8.  Alpha у всех цветов 255 (прозрачность из маски).
//
// Конвейер:
//   * 8-битный кадр декодируется один раз на (sprite, frame) и кэшируется;
//     палитра/свет применяются в шейдере через palette_tex.
//   * Каждый DrawSprite/DrawShadow добавляет инстанс квэда: позиция, размер,
//     UV во атласе, тип спрайта, строку палитры, цвет/тень/наклон.
//   * EndFrame() рисует инстансы партиями по blend-режиму во внутренний FBO
//     (тот же, что у TerrainGL3).
//
// Режимы шейдера (v_mode):
//   0 = нормальный спрайт (8-бит: цвет из палитры; 16-бит: аддитивный blit)
//   1 = затемнение спрайта (rgb *= shadow_level, blevel: (16-blevel)/16)
//   2 = осветление спрайта (rgb *= bright_level)
//   3 = тень на ландшафте (силуэт = (shadow_level,)*3, blend DST_COLOR*ZERO)
//   4 = свет/масштаб на ландшафте (силуэт = (bright_level,)*3, blend DST_COLOR*ZERO)
//   5 = чёрный силуэт (0,0,0)
//   6 = белый силуэт (1,1,1)
//
// Blend-режимы:
//   * ALPHA  (8-бит normal, alpha=0.5 для smooth/ghost): SRC_ALPHA, ONE_MINUS_SRC_ALPHA
//     (эквивалент CPU BlitRle8Blend: 0.5*src + 0.5*dst).
//   * DST_MUL (тень/осветление на ландшафте, CPU BlitLightRle8*): DST_COLOR, ZERO.
//   * PREMULT (16-бит normal, CPU BlitRle16): ONE, ONE_MINUS_SRC_ALPHA,
//     RGB уже premultiplied палитрой, A = (alpha_level+1)/16.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <string>

#include <SDL3/SDL_opengl.h>

#include "core/geom.h"

class CGameBitmap;
class CGamePalette;
class CBmp64;
class CBmp256;
class CA16;
class CSprite16;
class CSprite256;
class TerrainGL3;

enum SpriteAtlasType : uint8_t {
    SPRITE_8BIT_INDEXED = 0,  // R8 атлас + поиск в текстуре палитр
    SPRITE_16BIT_RGBA   = 1,  // RGBA8 атлас, полный цвет
    SPRITE_SOLID_COLOR  = 2,  // сплошной цвет из v_color (прямоугольники баров и т.п.)
};

enum SpriteDrawMode : uint8_t {
    SPRITE_MODE_NORMAL      = 0,  // обычный спрайт (цвет из атласа/палитры * u_color)
    SPRITE_MODE_DARKEN      = 1,  // затемнение самого спрайта: rgb *= shadow_level
    SPRITE_MODE_BRIGHTEN    = 2,  // осветление самого спрайта: rgb *= bright_level
    SPRITE_MODE_SHADOW_MUL  = 3,  // тень на ландшафте: исходник=(shadow_level,*,*,1), blend DST_COLOR*ZERO
    SPRITE_MODE_LIGHT_MUL   = 4,  // свет на ландшафте: исходник=(bright_level,*,*,1), blend ONE*ONE_MINUS_SRC_COLOR
    SPRITE_MODE_SILHOUETTE_B= 5,  // чёрный силуэт: исходник=(0,0,0,1)
    SPRITE_MODE_SILHOUETTE_W= 6,  // белый силуэт: исходник=(1,1,1,1)
    SPRITE_MODE_RECT_SHADOW = 7,  // заливка-затемнение (ShadowRect): rgb=(shadow_level), blend DST_COLOR*ZERO
};

enum SpriteBlendMode : uint8_t {
    SPRITE_BLEND_ALPHA      = 0,  // GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA (обычный 8-бит спрайт / blend 0.5)
    SPRITE_BLEND_DST_MUL    = 1,  // GL_DST_COLOR, GL_ZERO               (тень/затемнение на ландшафте)
    SPRITE_BLEND_SCREEN     = 2,  // GL_ONE, GL_ONE_MINUS_SRC_COLOR      (не используется)
    SPRITE_BLEND_PREMULT    = 3,  // GL_ONE, GL_ONE_MINUS_SRC_ALPHA      (16-бит BlitRle16, premultiplied alpha)
    SPRITE_BLEND_ADD        = 4,  // GL_ONE, GL_ONE                      (аддитивная заливка, FillRectClipped)
};

struct SpriteInstance {
    float x, y;           // позиция экрана (left, top)
    float w, h;           // размер
    float u0, v0, u1, v1; // UV во атласе
    float r, g, b, a;     // цвет мультипликанта
    float shadow_level;   // (16-blevel)/16, используется режимом 3
    float bright_level;   // (16+bright)/16, используется режимом 4
    float mode;           // SpriteDrawMode
    float blend_mode;     // SpriteBlendMode: 0=alpha,1=dst_mul,2=screen
    float sprite_type;    // SpriteAtlasType: 0 = 8-бит индекс, 1 = 16-бит RGBA
    float palette_id;     // номер строки в palette_tex (для 8-бит)
    float tilt;           // наклон тени (fixed 16.16 -> экранное смещение)
};

class SpriteGL3 {
public:
    SpriteGL3();
    ~SpriteGL3();

    SpriteGL3(const SpriteGL3&) = delete;
    SpriteGL3& operator=(const SpriteGL3&) = delete;

    bool Init();                 // один раз с текущим OpenGL 3.3 контекстом
    void Shutdown();

    bool initialized() const { return initialized_; }

    // Загрузить/обновить палитру в текстуру палитр.
    // palette_id — строка (0..255).  colors — 256 RGB565 (uint16_t) или
    // nullptr если палитру нужно взять из CGamePalette.
    void UploadPalette(int32_t palette_id, const uint16_t* rgb565, int32_t count);

    // Назначить палитру текстуре по паре (CGamePalette*, light). Возвращает
    // строку palette_tex, которую нужно передать в Draw* как palette_id.
    int32_t RegisterPalette(CGamePalette* palette, int32_t light_idx);

    // Зарегистрировать 16-цветную текстовую палитру (сырой массив RGB565, как
    // clr в CGameFont::DrawTxt) в строку palette_tex. Ключ — (ptr, hash 16
    // цветов): одинаковый массив => та же строка, разные цвета => разные
    // строки в рамках кадра. Возвращает строку для DrawGlyph8 или -1.
    int32_t RegisterTextPalette(const uint16_t* clr16);

    // Глиф шрифта CSpriteFont16 (RLE4, CSprite16): декодировать кадр в atlas8
    // (индекс 0..15 + маска) и добавить инстанс. pal_row — из
    // RegisterTextPalette. Непрозрачный блит (CPU BlitRle4): alpha=1,
    // пропущенные пиксели (mask=0) отбрасываются, индекс 0 — обычный цвет.
    void DrawGlyph8(int32_t x, int32_t y, int32_t frame, CSprite16* spr, int32_t pal_row);

    // Глиф шрифта CSpriteFont16a (RLE16, CA16): декодировать кадр в atlas16 с
    // clut=clr16 (16 цветов текстовой палитры) и добавить premultiplied
    // инстанс (CPU BlitRle16; у глифов alpha_level=0 => src.a=1/16).
    void DrawGlyph16(int32_t x, int32_t y, int32_t frame, CA16* spr, const uint16_t* clr16);

    // Начать кадр: инстансы рисуются во внутренний FBO (размер screen).
    // Вызывать после TerrainGL3::BeginFrame (тот же FBO привязан).
    void BeginFrame(int32_t screen_w, int32_t screen_h);

    // Рендер-таргет для EndFrame. fbo=0 (по умолчанию) — terrain FBO
    // (GetTerrainGL3().BindFramebuffer()). Ненулевой fbo — отдельный FBO
    // (например GUI-слой): вызывающий сам биндит его и задаёт вьюпорт.
    void SetRenderTarget(GLuint fbo) { render_fbo_ = fbo; }

    // GUI-clip: включает/выключает клип инстансов по g_clipRect. Используется
    // только GUI-слоем (RenderScope(Gui) -> GpuRenderPipeline::BeginLayer):
    // каждый дочерний элемент окна вызывает DrawBackground(&child_rect), и на
    // CPU он клипается к g_clipRect, поэтому на GPU тоже нужно клипаться —
    // иначе фон окна перерисовывается целиком и стирает ранее нарисованные
    // элементы (остаются только рамка + последний элемент). Сам rect читается
    // в PushInstance СВЕЖЕ с g_clipRect (он меняется в течение кадра).
    void EnableClip()  { clip_active_ = true; }
    void DisableClip() { clip_active_ = false; }

    // Добавить цветной спрайт (юнит / объект / деталь).
    //   sprite   — CGameBitmap* (CSprite256 или CSprite16, тип определяется
    //              автоматически через GetPixelSize/dynamic_cast).
    //   palette  — CGamePalette* (для 8-бит).  light — индекс блока цветов.
    //   alpha    — прозрачность (1.0 обычный, 0.5 для Blend-вариантов).
    void DrawSprite(int32_t x, int32_t y, int32_t frame,
                    CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                    bool flipX = false, float alpha = 1.0f);

    // Сплошной прямоугольник (GPU-аналог FillRectColorSimple/FillRectClipped).
    // Цвет задаётся в RGB565 как в CPU; alpha — для полупрозрачной заливки.
    void DrawRect(int32_t x, int32_t y, int32_t w, int32_t h,
                  uint16_t rgb565, float alpha = 1.0f);

    // Аддитивная заливка (GPU-аналог FillRectClipped/Add16ConstSpan).
    void DrawRectAdd(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t rgb565);

    // Затемнение области (GPU-аналог ShadowRect/DarkenRgb565Span):
    // level 0..16, множитель (16-level)/16 к уже нарисованному.
    void DrawDarkenRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t level);

    // 16-битный CBmp64 (сырой BITMAP без RLE), подпрямоугольник с ключом
    // прозрачности 0 — GPU-аналог CBmp64::DrawSubRectMasked (Blit16Masked).
    void DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                              int32_t l, int32_t t, int32_t r, int32_t b);

    // 16-битный CBmp64 без ключа прозрачности — GPU-аналог CBmp64::DrawSubRect
    // / CBmp64::Draw (Blit16): пиксель 0 — обычный чёрный цвет.
    void DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                        int32_t l, int32_t t, int32_t r, int32_t b);

    // Как DrawBmpSubRect, но содержимое CBmp64 изменилось: если запись уже
    // есть в атласе — перезалить её на месте (без роста атласа).
    void DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                 int32_t l, int32_t t, int32_t r, int32_t b);

    // 16-битный CBmp64 аддитивно (CPU Blit16Add).
    void DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b);

    // 8-битный CBmp256 (BMP с палитрой), подпрямоугольник с palid (блок
    // палитры). additive=true повторяет CPU BlitFlipPalettedAdd (вертикально
    // перевёрнутый аддитивный блит).
    void DrawBmp256(CBmp256* bmp, int32_t x, int32_t y,
                    int32_t l, int32_t t, int32_t r, int32_t b,
                    int32_t light, bool additive = false);

    // Удалить из кэша записи для данного CBmp64 (после delete/пересоздания).
    void InvalidateBmp(CBmp64* bmp);

    // Удалить из кэшей декодированных кадров (8/16-бит) записи для данного
    // спрайта — после delete/пересоздания CSprite256/CA16 (например, иконки
    // инвентаря).
    void InvalidateSprite(CGameBitmap* spr);

    // Raw-RGBA8 буфер (0xAABBGGRR: R в младшем байте, A в старшем — как в
    // PatchImage / menu_avatars) -> квад во ВНЕШНИЙ render-таргет (GUI-FBO,
    // биндится здесь же) с попиксельным alpha-блендингом (SRC_ALPHA,
    // ONE_MINUS_SRC_ALPHA). Нужно Tangar-меню, которое блинтит сырые пиксели в
    // back surface мимо render-пайплайна. (src_x, src_y, src_w, src_h) —
    // подпрямоугольник-источник в текстуре; (x, y) — цель на экране; no_alpha
    // — бинаризация alpha (>127 => непрозрачный), как PatchImage::DisplayEx.
    // Текстура кэшируется по указателю `pixels` (см. InvalidateRgbaTexture).
    void DrawRgbaBuffer(const uint32_t* pixels, int32_t tex_w, int32_t tex_h,
                        int32_t x, int32_t y,
                        int32_t src_x, int32_t src_y, int32_t src_w, int32_t src_h,
                        bool no_alpha);

    // Удалить кэшированную текстуру для данного буфера — вызывать перед
    // delete[]/пересозданием буфера (иначе ключ-указатель станет висячим).
    void InvalidateRgbaTexture(const uint32_t* pixels);

    // Стриминговая RGBA8-текстура (0xAABBGGRR, top-down) с ключом `key`:
    // создаётся при первом вызове/смене размера, при update=true
    // перезаливается целиком через glTexSubImage2D, затем рисуется одним
    // непрозрачным квадом в GUI-FBO в (dst_x, dst_y). Не использует атлас.
    void DrawStreamRgbaTexture(const void* key, const uint32_t* pixels,
                               int32_t w, int32_t h,
                               int32_t dst_x, int32_t dst_y, bool update);
    void ReleaseStreamRgbaTexture(const void* key);

    // Аналог FillRectBrightness (CPU): затемнение на (16-level)/16 и аддитивная
    // добавка (level*16-1), — две последовательные заливки в 8-битном канале.
    void DrawBrightnessRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t level);

    // Добавить тень (DrawShadowed семантика CPU).
    //   blevel — уровень затемнения (0..16); <=0 — ранний выход как в BlitLightRle8*.
    //   tilt   — наклон (fixed 16.16, сдвиг верхней кромки на tilt*height).
    //   mode   — флаг FlipX как в CSprite256::DrawShadowed (mode != 0 = зеркало).
    void DrawShadow(int32_t x, int32_t y, int32_t frame,
                    CGameBitmap* sprite, CGamePalette* palette,
                    int32_t blevel, int32_t tilt, int32_t mode = 0,
                    bool flipX = false);

    // Закончить кадр: отрисовать все накопленные инстансы во внутренний FBO.
    void EndFrame();

    // Текстуры (для диагностики / отладки).
    GLuint atlas16_texture() const { return atlas16_tex_; }
    GLuint atlas8_texture()  const { return atlas8_tex_; }
    GLuint palette_texture() const { return palette_tex_; }

    // Очистить накопленные инстансы (вызывается автоматически в EndFrame).
    void Clear() { instances_.clear(); }

    // Сбросить кэш декодированных кадров (после загрузки спрайтов / смены
    // палитров / смены сценария).
    void MarkCacheDirty() { ClearDecodedCache(); }

private:
    void LoadGLFunctions();
    GLuint CompileShaders();
    void EnsureAtlas16();
    void EnsureAtlas8();
    void EnsurePaletteTex();
    void ClearDecodedCache();

    // Декодирование RLE8 -> RG8 (индекс палитры + маска непрозрачности).
    struct DecodedFrame8 {
        int32_t width = 0, height = 0;
        std::vector<uint8_t> idx;  // RG interleaved, step = width*2: [idx, opaque]
    };
    // Декодирование RLE16 -> упакованный RGBA8 (см. шапку файла).
    struct DecodedFrame16 {
        int32_t width = 0, height = 0;
        std::vector<uint8_t> rgba; // step = width*4: [lo565, hi565, (alpha<<1)|opaque, 255]
    };

    DecodedFrame8  DecodeRle8ToIndex(CSprite256* spr, int32_t frame);
    // RLE4 (CSprite16 / глифы шрифтов): 1-2 пикселя на байт (младший/старший
    // ниббл), старший ниббл 0 — терминатор (конец пиксель-рана). Как в CPU BlitRle4.
    DecodedFrame8  DecodeRle4ToIndex(CSprite16* spr, int32_t frame);
    DecodedFrame16 DecodeRle16ToRgba(CGameBitmap* spr, int32_t frame,
                                     const uint16_t* clut16, uint32_t clut_entries);

    // Выделить строку palette_tex (общий пул на 4096 строк для спрайтов и
    // текстовых палитр); переиспользует строки прошлого кадра при переполнении.
    int32_t AllocPaletteRow();

    void UploadFrame8ToAtlas(const DecodedFrame8& fr, int32_t* out_x,
                             int32_t* out_y, int32_t* out_w, int32_t* out_h);
    void UploadFrame16ToAtlas(const DecodedFrame16& fr, int32_t* out_x,
                              int32_t* out_y, int32_t* out_w, int32_t* out_h);

    void DrawBmpSubRectInternal(CBmp64* bmp, int32_t x, int32_t y,
                                int32_t l, int32_t t, int32_t r, int32_t b,
                                bool masked, bool refresh = false,
                                bool additive = false);
    DecodedFrame16 DecodeBmp64ToRgba(CBmp64* bmp, bool masked);
    DecodedFrame8 DecodeBmp256ToIndex(CBmp256* bmp);

    bool initialized_ = false;

    // ---- OpenGL function pointers ----
    PFNGLBINDFRAMEBUFFERPROC         glBindFramebuffer_         = nullptr;

    PFNGLGENVERTEXARRAYSPROC         glGenVertexArrays_         = nullptr;
    PFNGLBINDVERTEXARRAYPROC         glBindVertexArray_         = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC      glDeleteVertexArrays_      = nullptr;
    PFNGLGENBUFFERSPROC              glGenBuffers_              = nullptr;
    PFNGLDELETEBUFFERSPROC           glDeleteBuffers_           = nullptr;
    PFNGLBINDBUFFERPROC              glBindBuffer_              = nullptr;
    PFNGLBUFFERDATAPROC              glBufferData_              = nullptr;
    PFNGLBUFFERSUBDATAPROC           glBufferSubData_           = nullptr;
    typedef void (APIENTRY *PFNGLVERTEXATTRIBDIVISORPROC_T)(GLuint index, GLuint divisor);
    PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray_ = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC     glVertexAttribPointer_     = nullptr;
    PFNGLVERTEXATTRIBDIVISORPROC_T   glVertexAttribDivisor_     = nullptr;

    PFNGLCREATESHADERPROC            glCreateShader_            = nullptr;
    PFNGLSHADERSOURCEPROC            glShaderSource_            = nullptr;
    PFNGLCOMPILESHADERPROC           glCompileShader_           = nullptr;
    PFNGLGETSHADERIVPROC             glGetShaderiv_             = nullptr;
    PFNGLGETSHADERINFOLOGPROC        glGetShaderInfoLog_        = nullptr;
    PFNGLDELETESHADERPROC            glDeleteShader_            = nullptr;
    PFNGLCREATEPROGRAMPROC           glCreateProgram_           = nullptr;
    PFNGLATTACHSHADERPROC            glAttachShader_            = nullptr;
    PFNGLLINKPROGRAMPROC             glLinkProgram_             = nullptr;
    PFNGLGETPROGRAMIVPROC            glGetProgramiv_            = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC       glGetProgramInfoLog_       = nullptr;
    PFNGLDELETEPROGRAMPROC           glDeleteProgram_           = nullptr;
    PFNGLUSEPROGRAMPROC              glUseProgram_              = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC      glGetUniformLocation_      = nullptr;
    PFNGLUNIFORM1IPROC               glUniform1i_               = nullptr;
    PFNGLUNIFORM1FPROC               glUniform1f_               = nullptr;
    PFNGLUNIFORM4FPROC               glUniform4f_               = nullptr;
    PFNGLUNIFORM2FPROC               glUniform2f_               = nullptr;
    typedef void (APIENTRY *PFNGLGENTEXTURESPROC_T)(GLsizei n, GLuint* textures);
    typedef void (APIENTRY *PFNGLDELETETEXTURESPROC_T)(GLsizei n, const GLuint* textures);
    typedef void (APIENTRY *PFNGLBINDTEXTUREPROC_T)(GLenum target, GLuint texture);
    typedef void (APIENTRY *PFNGLTEXPARAMETERIPROC_T)(GLenum target, GLenum pname, GLint param);
    typedef void (APIENTRY *PFNGLTEXIMAGE2DPROC_T)(GLenum target, GLint level, GLint internalformat,
                                                    GLsizei width, GLsizei height, GLint border,
                                                    GLenum format, GLenum type, const void* pixels);
    typedef void (APIENTRY *PFNGLTEXSUBIMAGE2DPROC_T)(GLenum target, GLint level, GLint xoffset,
                                                      GLint yoffset, GLsizei width, GLsizei height,
                                                      GLenum format, GLenum type, const void* pixels);
    typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);
    typedef void (APIENTRY *PFNGLENABLEPROC_T)(GLenum cap);
    typedef void (APIENTRY *PFNGLDISABLEPROC_T)(GLenum cap);
    typedef void (APIENTRY *PFNGLBLENDFUNCPROC_T)(GLenum sfactor, GLenum dfactor);
    typedef void (APIENTRY *PFNGLDRAWARRAYSINSTANCEDPROC_T)(GLenum mode, GLint first, GLsizei count, GLsizei primcount);
    typedef void (APIENTRY *PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T)(GLenum mode, GLint first, GLsizei count, GLsizei primcount, GLuint baseinstance);
    typedef void (APIENTRY *PFNGLDRAWARRAYSPROC_T)(GLenum mode, GLint first, GLsizei count);

    PFNGLGENTEXTURESPROC_T                    glGenTextures_             = nullptr;
    PFNGLDELETETEXTURESPROC_T                 glDeleteTextures_          = nullptr;
    PFNGLBINDTEXTUREPROC_T                    glBindTexture_             = nullptr;
    PFNGLTEXPARAMETERIPROC_T                  glTexParameteri_           = nullptr;
    PFNGLTEXIMAGE2DPROC_T                     glTexImage2D_              = nullptr;
    PFNGLTEXSUBIMAGE2DPROC_T                  glTexSubImage2D_           = nullptr;
    PFNGLACTIVETEXTUREPROC                    glActiveTexture_           = nullptr;
    PFNGLDRAWARRAYSINSTANCEDPROC_T            glDrawArraysInstanced_     = nullptr;
    PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T glDrawArraysInstancedBaseInstance_ = nullptr;
    PFNGLDRAWARRAYSPROC_T                     glDrawArrays_              = nullptr;
    PFNGLENABLEPROC_T                glEnable_                  = nullptr;
    PFNGLDISABLEPROC_T               glDisable_                 = nullptr;
    PFNGLBLENDFUNCPROC_T             glBlendFunc_               = nullptr;

    // ---- GL objects ----
    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_quad_ = 0;   // 4 вершины квэда (положение + UV)
    GLuint vbo_inst_ = 0;   // буфер инстансов (динамический)
    GLuint atlas16_tex_ = 0;// RGBA8 атлас 16-бит кадров (упакованный)
    GLuint atlas8_tex_  = 0;// RG8   атлас 8-бит индексов + маски
    GLuint palette_tex_ = 0;// RGBA8 256xSPRITE_PALETTE_ROWS текстура палитр
    GLint  atlas16_w_ = 0, atlas16_h_ = 0;
    GLint  atlas8_w_  = 0, atlas8_h_  = 0;

    int32_t screen_w_ = 0;
    int32_t screen_h_ = 0;

    // Рендер-таргет EndFrame: 0 = terrain FBO (по умолчанию), иначе внешний FBO.
    GLuint render_fbo_ = 0;

    // uniform locations
    GLint u_atlas16_ = -1;
    GLint u_atlas8_  = -1;
    GLint u_palette_ = -1;
    GLint u_screen_  = -1;

    // ---- Raw-RGBA8 путь (Tangar-меню: PatchImage / menu_avatars) ----
    // Отдельная простая шейдерная программа (текстура + alpha-тест) и VAO с
    // юнит-квадом (углы 0..1); позиция/размер — униформы. Текстуры кэшируются
    // по указателю на пиксельный буфер.
    GLuint raw_program_ = 0;
    GLuint raw_vao_     = 0;
    GLuint raw_vbo_     = 0;
    GLint  u_raw_screen_   = -1;
    GLint  u_raw_pos_      = -1;
    GLint  u_raw_size_     = -1;
    GLint  u_raw_tex_      = -1;
    GLint  u_raw_alpha_test_ = -1;

    struct RgbaTexEntry {
        const uint32_t* pixels;
        int32_t w;
        int32_t h;
        GLuint  tex;
    };
    std::vector<RgbaTexEntry> rgba_tex_cache_;

    struct StreamTexEntry {
        const void* key;
        int32_t w;
        int32_t h;
        GLuint  tex;
    };
    std::vector<StreamTexEntry> stream_tex_cache_;

    GLuint FindRgbaTexture(const uint32_t* pixels, int32_t w, int32_t h);
    GLuint CompileRawShaders();

    // Кэш декодированных кадров.
    // Ключ 8-бит: (spr, frame) — индексы палитры не зависят от палитры/света;
    // палитра применяется в шейдере через palette_tex.
    // Ключ 16-бит: (spr, frame, clut_ptr).
    struct DecodedKey8 {
        const CSprite256* spr;
        int32_t frame;
        bool operator==(const DecodedKey8& o) const noexcept {
            return spr == o.spr && frame == o.frame;
        }
    };
    struct DecodedKey8Hash {
        size_t operator()(const DecodedKey8& k) const noexcept {
            size_t h = (size_t)k.spr * 0x9e3779b9u;
            h ^= (size_t)k.frame * 0xc2b2ae35u + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct DecodedEntry8 {
        int32_t atlas_x, atlas_y, atlas_w, atlas_h;
    };

    struct DecodedKey16 {
        const CGameBitmap* spr;
        const uint16_t* clut;
        int32_t frame;
        bool opaque = false; // CBmp64: true = Blit16 без ключа 0, false = Blit16Masked
        bool operator==(const DecodedKey16& o) const noexcept {
            return spr == o.spr && clut == o.clut && frame == o.frame && opaque == o.opaque;
        }
    };
    struct DecodedKey16Hash {
        size_t operator()(const DecodedKey16& k) const noexcept {
            size_t h = (size_t)k.spr * 0x9e3779b9u;
            h ^= (size_t)k.clut * 0x85ebca6bu + (h << 6) + (h >> 2);
            h ^= (size_t)k.frame * 0xc2b2ae35u + (h << 6) + (h >> 2);
            h ^= (size_t)k.opaque * 0x27d4eb2fu + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct DecodedEntry16 {
        int32_t atlas_x, atlas_y, atlas_w, atlas_h;
    };

    std::unordered_map<DecodedKey8, DecodedEntry8, DecodedKey8Hash> decoded_cache_8_;
    std::unordered_map<DecodedKey16, DecodedEntry16, DecodedKey16Hash> decoded_cache_16_;

    // Кэш глифов CSpriteFont16 (RLE4). Отдельный от decoded_cache_8_, т.к.
    // ключ — CSprite16* (не CSprite256*); данные те же (индекс + маска в atlas8).
    struct DecodedKeyFont8 {
        const CSprite16* spr;
        int32_t frame;
        bool operator==(const DecodedKeyFont8& o) const noexcept {
            return spr == o.spr && frame == o.frame;
        }
    };
    struct DecodedKeyFont8Hash {
        size_t operator()(const DecodedKeyFont8& k) const noexcept {
            size_t h = (size_t)k.spr * 0x9e3779b9u;
            h ^= (size_t)k.frame * 0xc2b2ae35u + (h << 6) + (h >> 2);
            return h;
        }
    };
    std::unordered_map<DecodedKeyFont8, DecodedEntry8, DecodedKeyFont8Hash> decoded_cache_font8_;
    // Кэш 8-битных BMP (CBmp256): один кадр на битмап.
    std::unordered_map<const CBmp256*, DecodedEntry8> decoded_cache_bmp256_;

    // Карта (palette_ptr, light_idx, hash цвета строки) -> строка palette_tex.
    // Хеш цвета ловит in-place изменения палитры (ReloadPalettes, временные
    // CGamePalette на стеке с тем же адресом).
    struct PaletteKey {
        const CGamePalette* palette;
        int32_t light;
        uint64_t hash;
        bool operator==(const PaletteKey& o) const noexcept {
            return palette == o.palette && light == o.light && hash == o.hash;
        }
    };
    struct PaletteKeyHash {
        size_t operator()(const PaletteKey& k) const noexcept {
            size_t h = (size_t)k.palette * 0x9e3779b9u;
            h ^= (size_t)k.light * 0x85ebca6bu + (h << 6) + (h >> 2);
            h ^= (size_t)k.hash + 0xc2b2ae35u + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct PaletteEntry {
        int32_t row = 0;
        uint64_t last_frame = 0;
    };
    std::unordered_map<PaletteKey, PaletteEntry, PaletteKeyHash> palette_rows_;
    int32_t next_palette_row_ = 0;
    uint64_t frame_id_ = 0;
    static constexpr int32_t SPRITE_PALETTE_ROWS = 4096;

    // Линейная упаковка в атласы.
    int32_t atlas16_cursor_x_ = 0, atlas16_cursor_y_ = 0, atlas16_row_h_ = 0;
    int32_t atlas8_cursor_x_  = 0, atlas8_cursor_y_  = 0, atlas8_row_h_  = 0;

    // Свободные слоты атласов (перераспределение): при инвалидации кэша
    // кадра его rect помечается свободным и может быть переиспользован
    // новой рамкой (TakeFreeSlot*), пока не будет сброшен весь атлас.
    struct AtlasFreeRect { int32_t x = 0, y = 0, w = 0, h = 0; };
    std::vector<AtlasFreeRect> free_slots_8_;
    std::vector<AtlasFreeRect> free_slots_16_;

    void AddFreeSlot8(const AtlasFreeRect& r);
    void AddFreeSlot16(const AtlasFreeRect& r);
    bool TakeFreeSlot8(int32_t w, int32_t h, int32_t& x, int32_t& y);
    bool TakeFreeSlot16(int32_t w, int32_t h, int32_t& x, int32_t& y);

    static constexpr int32_t MAX_ATLAS_DIM = 2048;

    // Clip для инстансов текущего кадра (только GUI-слой). clip_active_ = false
    // в terrain-слое (инстансы рисуются без клипа, как раньше). Сам rect
    // читается в PushInstance с g_clipRect (меняется в течение кадра).
    bool clip_active_ = false;

    // Добавить инстанс с учётом clip_: при clip_active_ инстанс отбрасывается,
    // если целиком вне clip_, иначе его UV/позиция пересчитываются так, чтобы
    // видимая часть fell-в-атлас совпала с видимой частью экрана (точное
    // совпадение с CPU-клипом Blit*). В terrain-слое (clip_active_ = false)
    // — просто push_back (историческое поведение).
    void PushInstance(const SpriteInstance& inst);

    std::vector<SpriteInstance> instances_;
};

SpriteGL3& GetSpriteGL3();
