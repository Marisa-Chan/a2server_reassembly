#pragma once

// ============================================================================
// gfx_terrain_gl3.h
//
// Shader-based terrain / tile renderer for the "rawgl3" (OpenGL 3.3) presenter.
//
// Портирует CPU-отрисовку terreno (DrawFlatTile / DrawDeformedTile +
// FillFlatTerrain / FillDeformedTerrain) из gfx.cpp на OpenGL фрагментный
// шейдер.
//
// Ключевой момент: таблица g_TerrainHelper (предвычисленный CPU-DDA для
// наклонных краёв тайла) НЕ нужна на GPU — край тайла считается аналитически
// на каждом фрагменте по формуле, выведенной из расчёта таблицы:
//
//   g_TerrainHelper[i][j] = round((j + 1) * 32 / (i + 1))
//
// где i = разница высот углов, j = индекс шага. Для колонки `col` (0..31):
//
//   steps = clamp(ceil((col + 0.5) * (dtop + 1) / 32.0) - 1, 0, dtop)
//   h_cur = h0 + (h0 <= h1 ? steps : -steps)
//
// Нет g_TerrainHelper и никаких других сторонних таблиц.
//
// Архитектура со статическим буфером:
//   * BuildStaticBuffer(tw, th) заранее заполняет статический буфер вершин
//     размером tw*th тайлов.  В него записываются ПОСТОЯННЫЕ данные:
//     экранная позиция x0, высоты углов h0-h3, UV в атласе, mode, dirt.
//     Вызывать при загрузке/смене карты или изменении размера поля.
//   * Каждый кадр передаются только ДИНАМИЧЕСКИЕ данные — освещение по углам
//     l0-l3 (f18-карта) — через отдельный инстанс-буфер с divisor=1.
//   * DrawTileIndexed(tile_index, l0..l3) отрисовывает тайл по индексу в
//     статическом буфере, не пересчитывая x,y Positionen.
//   * BuildAtlas() загружает все субтайлы tierra и оверлеи скорченной грязи
//     (scorched dirt) в одну RGBA8-атласовую текстуру.  Атлас хранит ИСХОДНЫЕ
//     RGB пикселей (0..255 на канал).  A = valid-флаг.
//   * Затемнение считается ПРЯМО В ШЕЙДЕРЕ формулой — без таблиц цветов,
//     точно как CGamePalette::SetPalette mode 3 + GetColorRGB.
//   * Фрагментный шейдер отбрасывает фрагменты вне deformed-события тайла,
//     затем сэмплирует исходный цвет из атласа и применяет формулу затемнения.
//   * Рендеринг идёт во внутренний FBO; презентер забирает terrain_texture()
//     и показывает её как фон под юнитами/UI.
//
// Интеграция (RenderGameAreaGPU):
//
//       g_terrainGL3.BeginFrame(screen_w, screen_h, clip);
//       g_terrainGL3.BuildStaticBuffer(view_tiles_x, view_tiles_y);  // при смене поля
//       for (каждый видимый тайл) {
//           int32_t idx = ty * view_tiles_x + tx;
//           g_terrainGL3.DrawTileIndexed(idx, l1, l2, l3, l4);
//       }
//       ...
//       g_terrainGL3.EndFrame(nullptr, screen_w, screen_h);
//
//   CPU-пути (DrawTerrainFull/Animated/Scrolled) чистые, без GPU-веток.
//   Остальной конвейер (юниты, Fill*-пересветки) работает поверх tierra
//   без изменений.
// ============================================================================

#include <cstdint>
#include <vector>

#include <SDL3/SDL_opengl.h>

#include "2darray.h"
#include "core/geom.h"

class CGameBitmap;
class CGamePalette;

struct GfxTerrainTile {
    int32_t x0;          // screen X left  (ширина тайла 32: x1 = x0 + 32)
    int32_t x1;          // screen X right
    int32_t h0, h1;      // верхний край Y слева / справа (screen Y, сверху вниз)
    int32_t h2, h3;      // нижний край Y слева / справа
    int32_t l0, l1, l2, l3;   // уровень затемнения по углам 0..94 (ф18-карта; больше = темнее)
    int32_t tileset;     // terrain palette/tile group 0..31 (land_val >> 6)
    int32_t variant;     // 0..3
    int32_t subtile;     // 0..15  (land_val & 0xF)
    uint8_t mode;        // 0 = текстура+свет, 1 = очистка чёрным, 2 = scorched
    int32_t dirt_variant;// 0..3 индекс грязи для scorched, -1 если нет
};

class TerrainGL3 {
public:
    TerrainGL3();
    ~TerrainGL3();

    TerrainGL3(const TerrainGL3&) = delete;
    TerrainGL3& operator=(const TerrainGL3&) = delete;

    bool Init();           // вызвать один раз с текущим OpenGL 3.3 контекстом
    void Shutdown();

    // Перестроить атлас (вызывать после загрузки тайлов / смены палитр).
    void RebuildAtlas();

    // Отметить атлас устаревшей (перезагрузка тайлов: LoadTerrainTiles при
    // смене сценария меняет индексы пикселей и palette_data).  В BeginFrame
    // перестроится атлас с исходными RGB.  Безопасно вызывать и до Init/
    // первого кадра.  Смена освещения (g_DeltaCLR) атласа НЕ требует —
    // delta приходит юниформом каждый кадр.
    void MarkAtlasDirty() { atlas_dirty_ = true; }

    bool initialized() const { return initialized_; }

    void BeginFrame(int32_t screen_w, int32_t screen_h, const Rect& clip);

    // --- Статический буфер ландшафта ---

    // Построить статический буфер для поля размера tw x th тайлов.
    // Записываются только ПОСТОЯННЫЕ данные (x, высоты, UV, mode, dirt).
    // Вызывать при загрузке карты / изменении размера поля.
    void BuildStaticBuffer(int32_t tw, int32_t th);

    // Обновить один тайл в статическом буфере (например, при смене типа
    // террейна или выравнивании ландшафта).  tx, ty — индексы тайла в поле.
    void UpdateStaticTile(int32_t tx, int32_t ty, const GfxTerrainTile& tt);

    // Отрисовать тайл по индексу в статическом буфере.
    // l0..l3 — динамические уровни освещения по углам (передаются каждый кадр).
    void DrawTileIndexed(int32_t tile_index, int32_t l0, int32_t l1, int32_t l2, int32_t l3);
    // FOW overlay: тайл с corner_tile_kind (0/8/16) в углах; рисуется поверх мира.
    void DrawFowTileIndexed(int32_t tile_index, int32_t t0, int32_t t1, int32_t t2, int32_t t3);
    void FlushFowOverlay();

    // Сетка/отладка ландшафта (аналог CPU FillRectColor-линий): 1px линии
    // в screen-координатах (top-down), рисуются в terrain FBO перед спрайтами.
    void SetGridColor(uint16_t rgb565);
    void AddGridLine(float x0, float y0, float x1, float y1);

    // Эффект искажения DistortMap (case 7): очередь запросов, применяется
    // пост-проходом по terrain FBO после всех спрайтов/FOW.
    void QueueDistort(int32_t x, int32_t y, const Rect& clip);
    void ApplyDistortRequests();

    // Обратная совместимость: отрисовать тайл по полной структуре.
    // Внутренне ищет или добавляет тайл в статический буфер.
    void DrawTile(const GfxTerrainTile& t);

    // Загрузить/обновить текстуру tile_light (FOW/видимость) для шейдера.
    // data — массив uint8_t размером w*h, где 0 = светло, выше = темнее.
    // Вызывать каждый кадр перед BeginFrame, если данные tile_light изменились.
    void UpdateTileLight(const uint8_t* data, int32_t w, int32_t h);

    // Параметры солнца для самозатенения ландшафта.
    // sun_dir — направление солнца в экранном пространстве (нормализованный 2D-вектор).
    // sun_elev — возвышение солнца 0..1 (0 = горизонт, 1 = зенит).
    // shadow_strength — сила эффекта самозатенения 0..1.
    void SetSunParams(float sun_dir_x, float sun_dir_y, float sun_elev, float shadow_strength);

    // Закончить кадр: инстансед прорисовка во внутренний FBO (compose_buf
    // больше не читается — презентер показывает terrain_texture() как фон).
    Rect EndFrame(uint16_t* compose_buf, int32_t screen_w, int32_t screen_h);

    // Привязать внутренний FBO террейна, чтобы другие рендереры (SpriteGL3)
    // могли рисовать в ту же текстуру, что и террейн.
    void BindFramebuffer();

    GLuint terrain_texture() const { return fbo_tex_; }
    int32_t terrain_width() const { return screen_w_; }
    int32_t terrain_height() const { return screen_h_; }

private:
    void LoadGLFunctions();
    void CompileShaders();
    void BuildAtlas();
    void Flush();
    void DrawGrid();
    void ReadBackDirty(uint16_t* compose_buf, int32_t screen_w, int32_t screen_h);

    bool initialized_ = false;
    bool atlas_built_ = false;
    bool atlas_dirty_ = false;     // атлас устарел (перезагрузка тайлов)

    // ---- OpenGL function pointers (загружаются через SDL_GL_GetProcAddress,
    // как в gfx_presenter_gl3.cpp, т.к. Windows-заголовки OpenGL ограничены
    // версией 1.1) ----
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

    PFNGLGENFRAMEBUFFERSPROC         glGenFramebuffers_         = nullptr;
    PFNGLBINDFRAMEBUFFERPROC         glBindFramebuffer_         = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC    glFramebufferTexture2D_    = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC      glDeleteFramebuffers_      = nullptr;
    PFNGLGENTEXTURESPROC_T           glGenTextures_             = nullptr;
    PFNGLDELETETEXTURESPROC_T        glDeleteTextures_          = nullptr;
    PFNGLBINDTEXTUREPROC_T           glBindTexture_             = nullptr;
    PFNGLTEXPARAMETERIPROC_T         glTexParameteri_           = nullptr;
    PFNGLTEXIMAGE2DPROC_T            glTexImage2D_              = nullptr;
    PFNGLTEXSUBIMAGE2DPROC_T         glTexSubImage2D_           = nullptr;
    typedef void (APIENTRY *PFNGLPIXELSTOREIPROC_T)(GLenum, GLint);
    PFNGLPIXELSTOREIPROC_T           glPixelStorei_             = nullptr;

    PFNGLGENVERTEXARRAYSPROC         glGenVertexArrays_         = nullptr;
    PFNGLBINDVERTEXARRAYPROC         glBindVertexArray_         = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC      glDeleteVertexArrays_      = nullptr;
    PFNGLGENBUFFERSPROC              glGenBuffers_              = nullptr;
    PFNGLDELETEBUFFERSPROC           glDeleteBuffers_           = nullptr;
    PFNGLBINDBUFFERPROC              glBindBuffer_              = nullptr;
    PFNGLBUFFERDATAPROC              glBufferData_              = nullptr;
    PFNGLBUFFERSUBDATAPROC           glBufferSubData_           = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray_ = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC     glVertexAttribPointer_     = nullptr;
    PFNGLVERTEXATTRIBDIVISORPROC     glVertexAttribDivisor_     = nullptr;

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
    PFNGLUNIFORM3FPROC               glUniform3f_               = nullptr;
    PFNGLUNIFORM2FPROC               glUniform2f_               = nullptr;
    PFNGLACTIVETEXTUREPROC           glActiveTexture_           = nullptr;
    PFNGLDRAWARRAYSINSTANCEDPROC     glDrawArraysInstanced_     = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC  glCheckFramebufferStatus_  = nullptr;
    // glReadPixels может не иметь стандартного typedef в Windows-заголовках;
    // объявляем свой, если нужно.
    typedef void (APIENTRY *PFNGLREADPIXELSPROC_T)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
    PFNGLREADPIXELSPROC_T            glReadPixels_              = nullptr;

    // ---- GL objects ----
    GLuint program_ = 0;
    GLuint grid_program_ = 0;      // простой шейдер для линий сетки/отладки
    GLuint grid_vao_ = 0;
    GLuint grid_vbo_ = 0;
    GLuint distort_program_ = 0;   // шейдер DistortMap-постэффекта
    GLuint distort_vao_ = 0;
    GLuint distort_fbo_ = 0;
    GLuint distort_tex_ = 0;       // копия текущего FBO для сэмплинга
    GLuint offsets_tex_ = 0;       // RG16I таблица смещений DistortMap
    GLuint vao_ = 0;
    GLuint vbo_quad_ = 0;          // 4 угла квэда (положение corner id)
    GLuint vbo_static_ = 0;        // статический буфер: по одной строке на тайл
    GLuint vbo_dyn_ = 0;           // динамический буфер: только освещение l0-l3
    GLuint fbo_ = 0;
    GLuint fbo_tex_ = 0;
    GLuint atlas_tex_ = 0;
    GLuint dirt_atlas_tex_ = 0;    // отдельная текстура для оверлея скорченной грязи
    GLuint tile_light_tex_ = 0;    // текстура tile_light (FOW/видимость), R8
    GLint  atlas_w_ = 0, atlas_h_ = 0;
    GLint  dirt_atlas_w_ = 0, dirt_atlas_h_ = 0;
    GLint  tile_light_w_ = 0, tile_light_h_ = 0;

    int32_t screen_w_ = 0;
    int32_t screen_h_ = 0;
    int32_t fbo_w_ = 0, fbo_h_ = 0;
    Rect clip_;
    int32_t atlas_filled_count_ = 0;   // кол-во заполненных слотов атласа (диагностика)
    int32_t frame_instance_count_ = 0; // кол-во инстансов в текущем кадре (диагностика)

    // Host-side pixel buffer for building the terrain atlas.
    // Заполняется BuildAtlas(), затем загружается в atlas_tex_ via glTexSubImage2D.
    uint8_t* atlas_pixels_ = nullptr;

    // Размер статического буфера (в тайлах).
    int32_t static_tw_ = 0;
    int32_t static_th_ = 0;
    int32_t static_count_ = 0;

    // Параметры солнца (устанавливаются каждый кадр перед Flush).
    float sun_dir_x_ = 1.0f, sun_dir_y_ = 0.0f; // направление солнца (экранное пространство)
    float sun_elev_ = 0.5f;                     // возвышение 0..1
    float shadow_strength_ = 0.5f;              // сила самозатенения 0..1

    // Статические данные тайла (копируются в per-frame инстанс-буфер в порядке отрисовки).
    // Раскладка важна: loc3 читает (u1,v1,mode,dirt) начиная с offsetof(u1),
    // поэтому mode и dirt обязаны идти сразу за v1.
    struct StaticTile {
        float x0;           // экранная позиция left тайла
        float h0, h1, h2, h3; // высоты углов
        float u0, v0, u1, v1; // UV tierra в атласе
        float mode;         // 0 = текстура, 1 = очистка, 2 = scorched
        float dirt;         // dirt variant, -1 = нет
        float du0, dv0, du1, dv1; // UV грязи (scorched)
    };
    static_assert(sizeof(StaticTile) == 15 * sizeof(float), "static tile layout");

    // Динамические данные тайла (передаются каждый кадр через vbo_dyn_).
    struct DynTile {
        float l0, l1, l2, l3; // уровни освещения по углам
    };
    static_assert(sizeof(DynTile) == 4 * sizeof(float), "dyn tile layout");

    std::vector<StaticTile> static_tiles_;   // копия в CPU для UpdateStaticTile
    std::vector<StaticTile> frame_static_;   // статические тайлы в порядке отрисовки кадра
    std::vector<DynTile>     dyn_tiles_;     // инстанс-данные текущего кадра
    std::vector<StaticTile> fow_static_;     // статические тайлы FOW-прохода
    std::vector<DynTile>     fow_dyn_;       // уровни FOW по углам
    std::vector<float>       grid_verts_;    // x0,y0,x1,y1 на линию (экранные пиксели)
    float grid_r_ = 0.0f, grid_g_ = 0.0f, grid_b_ = 0.0f;

    struct DistortRequest {
        int32_t x;
        int32_t y;
        Rect clip;
    };
    std::vector<DistortRequest> distort_requests_;
    Rect dirty_;        // union of drawn tile rects (clipped to screen), для readback
};

TerrainGL3& GetTerrainGL3();
