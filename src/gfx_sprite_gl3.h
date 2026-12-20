#pragma once

// ============================================================================
// gfx_sprite_gl3.h
//
// GPU-отрисовка спрайтов (юниты, объекты, тени) для presenter rawgl3
// (OpenGL 3.3). Портирует CPU-блитование RLE8/RLE16-спрайтов (BlitRle8 /
// BlitLightRle8Tilt / BlitRle16) на инстанседные квэды.
//
// Атласы:
//   * atlas16_tex (RGBA8) — 16-битные спрайты (CSprite16 / полный цвет),
//     декодируются RLE16 -> RGBA8888 (цвет из 16-цветного клатупа + alpha).
//   * atlas8_tex  (R8)    — 8-битные спрайт с палитрой (CSprite256),
//     декодируются RLE8 -> индекс палитры (0..255).
//   * palette_tex (RGBA8, 256x256) — палитры: строка p = 256 цветов палитры p
//     в формате RGBA8888. Индекс 0 -> A=0 (прозрачно).
//
// Конвейер:
//   * Кадр декодируется на CPU один за (sprite, frame, палитра/свет) и
//     кэшируется.  Индекс 0 / alpha 0 = прозрачно.
//   * 8-битные кадры пакуются в R8-атлас, 16-битные — в RGBA8-атлас.
//   * Каждый DrawSprite/DrawShadow добавляет инстанс квэда: позиция, размер,
//     UV во атласе, тип спрайта, id палитры, цвет/тень-параметр.
//   * Flush() рисует все накопленные инстансы одним проходом во внутренний
//     FBO (тот же, что у TerrainGL3 — спрайты и тени под compose_buf, поверх
//     террейна).
//
// Режимы шейдера (u_mode):
//   0 = нормальный спрайт (цвет из атласа/палитры, умножение на u_color)
//   1 = затемнение спрайта (rgb *= shadow_level, где shadow_level=(16-blevel)/16)
//   2 = осветление спрайта  (rgb *= (16+bright_level)/16)
//   3 = теневой силуэт      (непрозрачные пиксели -> 0,0,0,1)
//   4 = световой силуэт     (непрозрачные пиксели -> 1,1,1,1)
//
// Для эффектов "тень/свет на уже нарисованных пикселях" (ландшафт под спрайтом)
// используются функции смешивания (blend), а не чтение из фреймбуфера в шейдере
// (избегаем обратной связи текстуры):
//   * тень на ландшафте:   glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA),
//                          цвет спрайта = (br,br,br,1), br=(16-blevel)/16
//   * свет на ландшафте:   glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA),
//                          цвет спрайта = (1,1,1,1)*brightness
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
class CSprite16;
class CSprite256;
class TerrainGL3;

enum SpriteAtlasType : uint8_t {
    SPRITE_8BIT_INDEXED = 0,  // R8 атлас + поиск в текстуре палитр
    SPRITE_16BIT_RGBA   = 1,  // RGBA8 атлас, полный цвет
};

enum SpriteDrawMode : uint8_t {
    SPRITE_MODE_NORMAL      = 0,  // обычный спрайт (цвет из атласа/палитры * u_color)
    SPRITE_MODE_DARKEN      = 1,  // затемнение самого спрайта: rgb *= shadow_level
    SPRITE_MODE_BRIGHTEN    = 2,  // осветление самого спрайта: rgb *= bright_level
    SPRITE_MODE_SHADOW_MUL  = 3,  // тень на ландшафте: исходник=(shadow_level,*,*,1), blend DST_COLOR*ZERO
    SPRITE_MODE_LIGHT_MUL   = 4,  // свет на ландшафте: исходник=(bright_level,*,*,1), blend ONE*ONE_MINUS_SRC_COLOR
    SPRITE_MODE_SILHOUETTE_B= 5,  // чёрный силуэт: исходник=(0,0,0,1)
    SPRITE_MODE_SILHOUETTE_W= 6,  // белый силуэт: исходник=(1,1,1,1)
};

enum SpriteBlendMode : uint8_t {
    SPRITE_BLEND_ALPHA      = 0,  // GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA (обычный спрайт)
    SPRITE_BLEND_DST_MUL    = 1,  // GL_DST_COLOR, GL_ZERO               (тень на ландшафте)
    SPRITE_BLEND_SCREEN     = 2,  // GL_ONE, GL_ONE_MINUS_SRC_COLOR      (свет на ландшафте)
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
    void UploadPalette(int32_t palette_id, CGamePalette* palette, int32_t light_idx);

    // Назначить палитру текстуре по паре (CGamePalette*, light). Возвращает
    // строку palette_tex, которую нужно передать в Draw* как palette_id.
    int32_t RegisterPalette(CGamePalette* palette, int32_t light_idx);

    // Начать кадр: инстансы рисуются во внутренний FBO (размер screen).
    // Вызывать после TerrainGL3::BeginFrame (тот же FBO привязан).
    void BeginFrame(int32_t screen_w, int32_t screen_h);

    // Добавить цветной спрайт (юнит / объект / деталь).
    //   sprite   — CGameBitmap* (CSprite256 или CSprite16, тип определяется
    //              автоматически через GetPixelSize/dynamic_cast).
    //   palette  — CGamePalette* (для 8-бит).  light — индекс блока цветов.
    //   alpha    — прозрачность (1.0 обычный, 0.5 для Blend-вариантов).
    void DrawSprite(int32_t x, int32_t y, int32_t frame,
                    CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                    bool flipX = false, float alpha = 1.0f);

    // Добавить тень (DrawShadowed семантика).
    //   blevel   — уровень затемнения (0..16), tilt — наклон (sun_tanval).
    void DrawShadow(int32_t x, int32_t y, int32_t frame,
                    CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                    int32_t blevel, int32_t tilt, bool flipX = false);

    // Добавить осветление (DrawBrightened семантика).
    //   bright_level — уровень осветления (0..16).
    void DrawBrightened(int32_t x, int32_t y, int32_t frame,
                        CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                        int32_t bright_level, bool flipX = false);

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
    void MarkCacheDirty() { cache_dirty_ = true; ClearDecodedCache(); }

private:
    void LoadGLFunctions();
    GLuint CompileShaders();
    void EnsureAtlas16();
    void EnsureAtlas8();
    void EnsurePaletteTex();
    void ClearDecodedCache();

    // Декодирование RLE8 -> индексы палитры (R8) для 8-бит спрайтов.
    struct DecodedFrame8 {
        int32_t width = 0, height = 0;
        std::vector<uint8_t> idx;  // step = width, значения 0..255
    };
    // Декодирование RLE16 -> RGBA8 для 16-бит спрайтов.
    struct DecodedFrame16 {
        int32_t width = 0, height = 0;
        std::vector<uint8_t> rgba; // step = width*4
    };

    DecodedFrame8  DecodeRle8ToIndex(CSprite256* spr, int32_t frame);
    DecodedFrame16 DecodeRle16ToRgba(CSprite16* spr, int32_t frame,
                                     const uint16_t* clut16);

    void UploadFrame8ToAtlas(const DecodedFrame8& fr, int32_t* out_x,
                             int32_t* out_y, int32_t* out_w, int32_t* out_h);
    void UploadFrame16ToAtlas(const DecodedFrame16& fr, int32_t* out_x,
                              int32_t* out_y, int32_t* out_w, int32_t* out_h);

    bool initialized_ = false;
    bool cache_dirty_ = false;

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

    PFNGLGENTEXTURESPROC_T                    glGenTextures_             = nullptr;
    PFNGLDELETETEXTURESPROC_T                 glDeleteTextures_          = nullptr;
    PFNGLBINDTEXTUREPROC_T                    glBindTexture_             = nullptr;
    PFNGLTEXPARAMETERIPROC_T                  glTexParameteri_           = nullptr;
    PFNGLTEXIMAGE2DPROC_T                     glTexImage2D_              = nullptr;
    PFNGLTEXSUBIMAGE2DPROC_T                  glTexSubImage2D_           = nullptr;
    PFNGLACTIVETEXTUREPROC                    glActiveTexture_           = nullptr;
    PFNGLDRAWARRAYSINSTANCEDPROC_T            glDrawArraysInstanced_     = nullptr;
    PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T glDrawArraysInstancedBaseInstance_ = nullptr;
    PFNGLENABLEPROC_T                glEnable_                  = nullptr;
    PFNGLDISABLEPROC_T               glDisable_                 = nullptr;
    PFNGLBLENDFUNCPROC_T             glBlendFunc_               = nullptr;

    // ---- GL objects ----
    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_quad_ = 0;   // 4 вершины квэда (положение + UV)
    GLuint vbo_inst_ = 0;   // буфер инстансов (динамический)
    GLuint atlas16_tex_ = 0;// RGBA8 атлас 16-бит кадров
    GLuint atlas8_tex_  = 0;// R8   атлас 8-бит индексов
    GLuint palette_tex_ = 0;// RGBA8 256x256 текстура палитр (строка = палитра)
    GLint  atlas16_w_ = 0, atlas16_h_ = 0;
    GLint  atlas8_w_  = 0, atlas8_h_  = 0;

    int32_t screen_w_ = 0;
    int32_t screen_h_ = 0;

    // uniform locations
    GLint u_atlas16_ = -1;
    GLint u_atlas8_  = -1;
    GLint u_palette_ = -1;
    GLint u_screen_  = -1;
    GLint u_params_  = -1;   // (palette_id, sprite_type, mode, ...)

    // Кэш декодированных кадров.
    // Ключ 8-бит: (spr, frame, palette_ptr, light).
    // Ключ 16-бит: (spr, frame, clut_ptr).
    struct DecodedKey8 {
        const CSprite256* spr;
        const CGamePalette* palette;
        int32_t frame;
        int32_t light;
        bool operator==(const DecodedKey8& o) const noexcept {
            return spr == o.spr && palette == o.palette &&
                   frame == o.frame && light == o.light;
        }
    };
    struct DecodedKey8Hash {
        size_t operator()(const DecodedKey8& k) const noexcept {
            size_t h = (size_t)k.spr * 0x9e3779b9u;
            h ^= (size_t)k.palette * 0x85ebca6bu + (h << 6) + (h >> 2);
            h ^= (size_t)k.frame * 0xc2b2ae35u + (h << 6) + (h >> 2);
            h ^= (size_t)k.light + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct DecodedEntry8 {
        int32_t atlas_x, atlas_y, atlas_w, atlas_h;
        int32_t palette_row;
    };

    struct DecodedKey16 {
        const CSprite16* spr;
        const uint16_t* clut;
        int32_t frame;
        bool operator==(const DecodedKey16& o) const noexcept {
            return spr == o.spr && clut == o.clut && frame == o.frame;
        }
    };
    struct DecodedKey16Hash {
        size_t operator()(const DecodedKey16& k) const noexcept {
            size_t h = (size_t)k.spr * 0x9e3779b9u;
            h ^= (size_t)k.clut * 0x85ebca6bu + (h << 6) + (h >> 2);
            h ^= (size_t)k.frame * 0xc2b2ae35u + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct DecodedEntry16 {
        int32_t atlas_x, atlas_y, atlas_w, atlas_h;
    };

    std::unordered_map<DecodedKey8, DecodedEntry8, DecodedKey8Hash> decoded_cache_8_;
    std::unordered_map<DecodedKey16, DecodedEntry16, DecodedKey16Hash> decoded_cache_16_;
    size_t cache_bytes_ = 0;

    static constexpr size_t MAX_CACHE_ENTRIES = 2048;
    static constexpr size_t MAX_CACHE_BYTES = 128u * 1024u * 1024u;

    // Карта (palette_ptr, light_idx) -> строка palette_tex.
    struct PaletteKey {
        const CGamePalette* palette;
        int32_t light;
        bool operator==(const PaletteKey& o) const noexcept {
            return palette == o.palette && light == o.light;
        }
    };
    struct PaletteKeyHash {
        size_t operator()(const PaletteKey& k) const noexcept {
            return (size_t)k.palette * 0x9e3779b9u ^ (size_t)k.light;
        }
    };
    std::unordered_map<PaletteKey, int32_t, PaletteKeyHash> palette_rows_;
    int32_t next_palette_row_ = 0;

    // Линейная упаковка в атласы.
    int32_t atlas16_cursor_x_ = 0, atlas16_cursor_y_ = 0, atlas16_row_h_ = 0;
    int32_t atlas8_cursor_x_  = 0, atlas8_cursor_y_  = 0, atlas8_row_h_  = 0;

    static constexpr int32_t MAX_ATLAS_DIM = 2048;

    std::vector<SpriteInstance> instances_;
};

SpriteGL3& GetSpriteGL3();
