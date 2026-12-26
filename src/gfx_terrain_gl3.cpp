// ============================================================================
// gfx_terrain_gl3.cpp
//
// Shader-based terrain / tile renderer for "rawgl3" (OpenGL 3.3).
//
// См. gfx_terrain_gl3.h — там дизайн и формула замены g_TerrainHelper.
//
// Статический буфер:
//   * Статические данные (x0, h0-h3, uv, mode, dirt) лежат в vbo_static_
//     без divisor — одна строка на тайл, дублируется на 4 угла инстанса.
//   * Динамические данные (l0-l3, освещение) лежат в vbo_dyn_ с divisor=1.
//   * glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count) — 4 угла на тайл.
// ============================================================================

#include "gfx_terrain_gl3.h"

#include <cstddef>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include "gfx.h"  // g_ter_tiles, g_TerDirtBmp, g_DeltaCLR, CGameBitmap, RGBQUAD
#include "game_app.h"  // g_DistortMap (offsets/radius)
#include "patch/tangar_log.h"

// ---------------------------------------------------------------------------
// Формула замены g_TerrainHelper
//
// CPU (gfx.cpp, CalculateBrightness):
//   for i in 1..127:
//     val = 0
//     for j in 0..i-1:
//       val += 32 * 0x10000 / (i + 1)
//       g_TerrainHelper[i][j] = (val + 0x8000) >> 16   // = round((j+1)*32/(i+1))
//
// На GPU, для колонки `col` (0..31) внутри тайла и разницы высот dtop:
//
//   steps = clamp( ceil((col + 0.5) * (dtop + 1) / 32.0) - 1, 0, dtop )
//   h_cur = h0 + (h0 <= h1 ? steps : -steps)
//
// Это даёт те же пошаговые края, что и таблица, но без самой таблицы.
// ---------------------------------------------------------------------------

static const char* kTerrainVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in float a_cid;            // corner id 0..3\n"
    "// Статические данные таила (без divisor, одно значение на инстанс)\n"
    "layout(location = 1) in vec4 i_static_x_h01;    // (x0, h0, h1, pad)\n"
    "layout(location = 2) in vec4 i_static_h23_uv0;  // (h2, h3, u0, v0)\n"
    "layout(location = 3) in vec4 i_static_uv1_md;   // (u1, v1, mode, dirt)\n"
    "// Динамические данные (divisor=1, одно значение на инстанс)\n"
    "layout(location = 4) in vec4 i_dyn_light;       // (l0, l1, l2, l3)\n"
    "layout(location = 5) in vec4 i_static_duv;      // UV грязи (scorched) в dirt-атласе\n"
    "uniform vec2 u_screen;                          // (w, h)\n"
    "uniform vec2 u_sun_dir;                         // направление солнца в экранном пространстве (нормализовано)\n"
    "uniform float u_sun_elev;                       // возвышение солнца 0..1 (0 = горизонт, 1 = зенит)\n"
    "flat out vec4  f_h;\n"
    "flat out vec4  f_l;\n"
    "flat out vec4  f_uv;\n"
    "flat out vec4  f_duv;\n"
    "flat out float f_mode;\n"
    "flat out float f_dirt;\n"
    "flat out float f_x0, f_x1;\n"
    "flat out float f_shadow;                        // коэфф. самозатенения ландшафта 0..1\n"
    "void main()\n"
    "{\n"
    "    float x0 = i_static_x_h01.x;\n"
    "    float x1 = x0 + 32.0;                        // ширина тайла всегда 32\n"
    "    float h0 = i_static_x_h01.y;\n"
    "    float h1 = i_static_x_h01.z;\n"
    "    float h2 = i_static_h23_uv0.x;\n"
    "    float h3 = i_static_h23_uv0.y;\n"
    "    float u0 = i_static_h23_uv0.z;\n"
    "    float v0 = i_static_h23_uv0.w;\n"
    "    float u1 = i_static_uv1_md.x;\n"
    "    float v1 = i_static_uv1_md.y;\n"
    "    float cx = (a_cid == 1.0 || a_cid == 3.0) ? x1 : x0;\n"
    "    // Растеризуем консервативный прямоугольник: реальная граница деформированного\n"
    "    // тайла — ступенчатая (как в CPU DrawDeformedTile), она может выходить за\n"
    "    // прямую линию между углами h0..h1 / h2..h3. Точную форму тайла задаёт\n"
    "    // discard в фрагментном шейдере, поэтому геометрия должна накрывать весь\n"
    "    // диапазон высот, иначе между тайлами остаются дырки.\n"
    "    float cy_top = min(min(h0, h1), min(h2, h3));\n"
    "    float cy_bot = max(max(h0, h1), max(h2, h3));\n"
    "    float cy = (a_cid == 0.0 || a_cid == 1.0) ? cy_top : cy_bot;\n"
    "    vec2 ndc;\n"
    "    ndc.x = (cx / u_screen.x) * 2.0 - 1.0;\n"
    "    ndc.y = 1.0 - (cy / u_screen.y) * 2.0;      // top-down screen Y -> NDC\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "    f_h = vec4(h0, h1, h2, h3);\n"
    "    f_l = i_dyn_light;\n"
    "    f_uv = vec4(u0, v0, u1, v1);\n"
    "    f_duv = i_static_duv;\n"
    "    f_mode = i_static_uv1_md.z;\n"
    "    f_dirt = i_static_uv1_md.w;\n"
    "    f_x0 = x0; f_x1 = x1;\n"
    "\n"
    "    // --- самозатенение ландшафта (gradient-based) ---\n"
    "    // Градиент высоты по тайлу (константный на всем тале, так как h — flat)\n"
    "    float dh_dx = ((h1 - h0) + (h3 - h2)) / 64.0;   // средний уклон по X (на 32 пикселя тайла)\n"
    "    float dh_dy = ((h2 - h0) + (h3 - h1)) / 64.0;   // средний уклон по Y\n"
    "    vec3 normal = normalize(vec3(-dh_dx, -dh_dy, 1.0));\n"
    "    vec3 sun  = normalize(vec3(u_sun_dir, u_sun_elev));\n"
    "    f_shadow = clamp(dot(normal, sun), 0.15, 1.0);  // минимум 0.15 чтобы не было абсолютно чёрным\n"
    "}\n";

// Параметрическое затемнение: точный перенос CPU-математики по каналам.
//
// CPU (gfx.cpp, CGamePalette::SetPalette mode 3 + GetColorRGB):
//   для блока b (0..95):  j = 96 - b
//     r = clamp((rgb[i].rgbRed   + dr) * j / 32, 0, 255)   // целочисленное,
//     g = clamp((rgb[i].rgbGreen + dg) * j / 32, 0, 255)   // усечение к нулю
//     b = clamp((rgb[i].rgbBlue  + db) * j / 32, 0, 255)
//     colors[b*256+i] = ((r>>3)<<11) | ((g>>2)<<5) | (b>>3)   // RGB565
//   dr/dg/db = g_DeltaCLR.r/g/b (useColor=1).  Блок 0 = j=96 = яркий,
//   блок 95 = j=1 = тёмный, блок 64 = j=32 = исходный цвет.  Большое l = темнее.
//
// GPU: атлас хранит ИСХОДНЫЕ rgb пикселя (palette_data, 0..255).  Шейдер сам
// считает формулу — никаких таблиц цветов.  Итог квантуется в 565 и раскрывается
// обратно в 8 бит так же, как презентер (r/31, g/63, b/31), — посимвольно совпадает
// с тем, что рисует CPU.
static const char* kTerrainFragmentShader =
    "#version 330 core\n"
    "flat in vec4  f_h;\n"
    "flat in vec4  f_l;\n"
    "flat in vec4  f_uv;\n"
    "flat in vec4  f_duv;\n"
    "flat in float f_mode;\n"
    "flat in float f_dirt;\n"
    "flat in float f_x0, f_x1;\n"
    "flat in float f_shadow;\n"
    "out vec4 fragColor;\n"
    "uniform sampler2D u_atlas;      // RGB = исходный цвет пикселя, A = valid-флаг\n"
    "uniform sampler2D u_dirt_atlas; // RGB = грязь, A = idx != 0\n"
    "uniform vec2  u_screen;\n"
    "uniform vec4  u_clip;\n"
    "uniform vec3  u_delta;          // g_DeltaCLR r/g/b (0..255) — тонировка\n"
    "uniform float u_shadow_strength; // сила самозатенения 0..1\n"
    "uniform float u_fow_pass;        // 1 = проход затемнения FOW поверх мира\n"
    "void main()\n"
    "{\n"
    "    float fx = gl_FragCoord.x;\n"
    "    float sy = u_screen.y - gl_FragCoord.y;     // window Y -> top-down screen Y\n"
    "    if (fx < u_clip.x || fx >= u_clip.z ||\n"
    "        sy < u_clip.y || sy >= u_clip.w)        discard;\n"
    "    if (fx < f_x0 || fx >= f_x1)                discard;\n"
    "\n"
    "    // mode 1 = очистка чёрным\n"
    "    if (f_mode > 0.5 && f_mode < 1.5) {\n"
    "        fragColor = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "\n"
    "    float h0 = f_h.x, h1 = f_h.y, h2 = f_h.z, h3 = f_h.w;\n"
    "    float col = fx - f_x0;                      // 0..31 внутри тайла\n"
    "    float t  = col / (f_x1 - f_x0);             // 0..1 по ширине\n"
    "\n"
    "    // --- замена g_TerrainHelper: аналитические пошаговые края ---\n"
    "    float dtop = abs(h1 - h0);\n"
    "    int top_steps = 0;\n"
    "    if (dtop > 0.0) {\n"
    "        top_steps = clamp(int(ceil((col + 0.5) * (dtop + 1.0) / 32.0)) - 1, 0, int(dtop));\n"
    "    }\n"
    "    float te = (h0 <= h1) ? (h0 + float(top_steps)) : (h0 - float(top_steps));\n"
    "\n"
    "    float dbtm = abs(h3 - h2);\n"
    "    int bot_steps = 0;\n"
    "    if (dbtm > 0.0) {\n"
    "        bot_steps = clamp(int(ceil((col + 0.5) * (dbtm + 1.0) / 32.0)) - 1, 0, int(dbtm));\n"
    "    }\n"
    "    float be = (h2 <= h3) ? (h2 + float(bot_steps)) : (h2 - float(bot_steps));\n"
    "\n"
    "    if (sy < te || sy > be)                     discard;   // вне deformed-события\n"
    "\n"
    "    float vt = clamp((sy - te) / max(be - te, 0.0001), 0.0, 1.0);\n"
    "\n"
    "    // --- FOW overlay pass (рисуется поверх мира, blend DST_COLOR) ---\n"
    "    if (u_fow_pass > 0.5) {\n"
    "        float fL = mix(mix(f_l.x, f_l.y, t), mix(f_l.z, f_l.w, t), vt);\n"
    "        float level = clamp(floor(fL + 0.5), 0.0, 16.0);\n"
    "        float br = (16.0 - level) / 16.0;\n"
    "        fragColor = vec4(br, br, br, 1.0);\n"
    "        return;\n"
    "    }\n"
    "\n"
    "    // --- исходный цвет пикселя из атласа ---\n"
    "    vec2 uv = vec2(mix(f_uv.x, f_uv.z, t),\n"
    "                   mix(f_uv.y, f_uv.w, vt));\n"
    "    vec4 tex = texture(u_atlas, uv);\n"
    "    if (tex.a < 0.5) {                          // тайл отсутствует -> magenta\n"
    "        fragColor = vec4(1.0, 0.0, 1.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec3 base = tex.rgb;\n"
    "\n"
    "    // --- scorched: оверлей грязи, CopyIndexedSkip0 (A=255 -> idx != 0) ---\n"
    "    if (f_mode > 1.0 && f_dirt >= 0.0 && f_duv.z > f_duv.x) {\n"
    "        vec2 duv = vec2(mix(f_duv.x, f_duv.z, t),\n"
    "                        mix(f_duv.y, f_duv.w, vt));\n"
    "        vec4 dirt = texture(u_dirt_atlas, duv);\n"
    "        if (dirt.a > 0.5) {                     // dirt idx != 0 -> перекрывает tierra\n"
    "            base = dirt.rgb;\n"
    "        }\n"
    "    }\n"
    "\n"
    "    // --- свет по углам, билинейно (как CPU: tl/bl по колонкам, шаг по строкам) ---\n"
    "    float l0 = f_l.x, l1 = f_l.y, l2 = f_l.z, l3 = f_l.w;\n"
    "    float lt = mix(l0, l1, t);\n"
    "    float lb = mix(l2, l3, t);\n"
    "    float L  = mix(lt, lb, vt);\n"
    "\n"
    "    // --- самозатенение ландшафта: тень от самого рельефа ---\n"
    "    L += (1.0 - f_shadow) * u_shadow_strength * 32.0;\n"
    "    L = clamp(L, 0.0, 95.0);\n"
    "\n"
    "    // --- формула затемнения CPU (SetPalette mode 3), по каналам ---\n"
    "    float block = clamp(floor(L + 0.5), 0.0, 95.0);   // block = round(L)\n"
    "    float j     = 96.0 - block;                        // 96..1\n"
    "    float r = (base.r * 255.0 + u_delta.x) * j / 32.0;\n"
    "    float g = (base.g * 255.0 + u_delta.y) * j / 32.0;\n"
    "    float b = (base.b * 255.0 + u_delta.z) * j / 32.0;\n"
    "    // Целочисленное деление с усечением + кламп 0..255.  EPS компенсирует\n"
    "    // погрешность float32 (byte/255*255 даёт < 1e-3), при этом дробная часть\n"
    "    // точного значения кратна 1/32 = 0.03125, так что floor совпадает с CPU.\n"
    "    r = clamp(floor(r + 0.001), 0.0, 255.0);\n"
    "    g = clamp(floor(g + 0.001), 0.0, 255.0);\n"
    "    b = clamp(floor(b + 0.001), 0.0, 255.0);\n"
    "\n"
    "    // --- GetColorRGB: квантование 888 -> RGB565 (r>>3, g>>2, b>>3) ---\n"
    "    float r5 = floor(r / 8.0);\n"
    "    float g6 = floor(g / 4.0);\n"
    "    float b5 = floor(b / 8.0);\n"
    "\n"
    "    // --- раскрытие 565 -> 888 (ровно как презентер: r/31, g/63, b/31) ---\n"
    "    fragColor = vec4(r5 / 31.0, g6 / 63.0, b5 / 31.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
TerrainGL3::TerrainGL3() = default;

TerrainGL3::~TerrainGL3() {
    Shutdown();
}

bool TerrainGL3::Init() {
    if (initialized_) {
        return true;
    }
    LoadGLFunctions();
    if (!glCreateShader_ || !glCreateProgram_ || !glGenFramebuffers_ ||
        !glGenVertexArrays_ || !glGenBuffers_ || !glBufferSubData_) {
        return false;
    }

    CompileShaders();

    // ---- corner quad (4 вершины, corner id 0..3) ----
    float quad_cid[] = { 0.0f, 1.0f, 2.0f, 3.0f };
    glGenVertexArrays_(1, &vao_);
    glBindVertexArray_(vao_);

    glGenBuffers_(1, &vbo_quad_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_quad_);
    glBufferData_(GL_ARRAY_BUFFER, sizeof(quad_cid), quad_cid, GL_STATIC_DRAW);
    glEnableVertexAttribArray_(0);
    glVertexAttribPointer_(0, 1, GL_FLOAT, GL_FALSE, sizeof(float), reinterpret_cast<void*>(0));
    glVertexAttribDivisor_(0, 0);

    // ---- Статический буфер тайлов (без divisor) ----
    glGenBuffers_(1, &vbo_static_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_static_);
    // Резервируем место под максимальное поле; реальный размер задаётся в BuildStaticBuffer.
    glBufferData_(GL_ARRAY_BUFFER, 4096 * sizeof(StaticTile), nullptr, GL_STREAM_DRAW);

    const size_t static_stride = sizeof(StaticTile);
    // loc 1: i_static_x_h01 = (x0, h0, h1, pad)
    glEnableVertexAttribArray_(1);
    glVertexAttribPointer_(1, 4, GL_FLOAT, GL_FALSE, static_stride, reinterpret_cast<void*>(offsetof(StaticTile, x0)));
    glVertexAttribDivisor_(1, 1);
    // loc 2: i_static_h23_uv0 = (h2, h3, u0, v0)
    glEnableVertexAttribArray_(2);
    glVertexAttribPointer_(2, 4, GL_FLOAT, GL_FALSE, static_stride, reinterpret_cast<void*>(offsetof(StaticTile, h2)));
    glVertexAttribDivisor_(2, 1);
    // loc 3: i_static_uv1_md = (u1, v1, mode, dirt)
    glEnableVertexAttribArray_(3);
    glVertexAttribPointer_(3, 4, GL_FLOAT, GL_FALSE, static_stride, reinterpret_cast<void*>(offsetof(StaticTile, u1)));
    glVertexAttribDivisor_(3, 1);
    // loc 5: i_static_duv = (du0, dv0, du1, dv1)
    glEnableVertexAttribArray_(5);
    glVertexAttribPointer_(5, 4, GL_FLOAT, GL_FALSE, static_stride, reinterpret_cast<void*>(offsetof(StaticTile, du0)));
    glVertexAttribDivisor_(5, 1);

    // ---- Динамический буфер (divisor=1, только освещение) ----
    glGenBuffers_(1, &vbo_dyn_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_dyn_);
    glBufferData_(GL_ARRAY_BUFFER, 4096 * sizeof(DynTile), nullptr, GL_STREAM_DRAW);
    const size_t dyn_stride = sizeof(DynTile);
    glEnableVertexAttribArray_(4);
    glVertexAttribPointer_(4, 4, GL_FLOAT, GL_FALSE, dyn_stride, reinterpret_cast<void*>(offsetof(DynTile, l0)));
    glVertexAttribDivisor_(4, 1);

    // ---- VAO/VBO для линий сетки/отладки ----
    glGenVertexArrays_(1, &grid_vao_);
    glBindVertexArray_(grid_vao_);
    glGenBuffers_(1, &grid_vbo_);
    glBindBuffer_(GL_ARRAY_BUFFER, grid_vbo_);
    glBufferData_(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray_(0);
    glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
    glVertexAttribDivisor_(0, 0);

    // ---- Пустой VAO для distort-прохода (рисует по gl_VertexID) ----
    glGenVertexArrays_(1, &distort_vao_);

    glBindVertexArray_(0);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);

    initialized_ = true;
    return true;
}

void TerrainGL3::Shutdown() {
    if (!initialized_) {
        return;
    }
    if (vao_)             { glDeleteVertexArrays_(1, &vao_);             vao_ = 0; }
    if (grid_vao_)        { glDeleteVertexArrays_(1, &grid_vao_);        grid_vao_ = 0; }
    if (distort_vao_)     { glDeleteVertexArrays_(1, &distort_vao_);     distort_vao_ = 0; }
    if (vbo_quad_)        { glDeleteBuffers_(1, &vbo_quad_);             vbo_quad_ = 0; }
    if (vbo_static_)      { glDeleteBuffers_(1, &vbo_static_);           vbo_static_ = 0; }
    if (vbo_dyn_)         { glDeleteBuffers_(1, &vbo_dyn_);              vbo_dyn_ = 0; }
    if (grid_vbo_)        { glDeleteBuffers_(1, &grid_vbo_);             grid_vbo_ = 0; }
    if (program_)         { glDeleteProgram_(program_);                  program_ = 0; }
    if (grid_program_)    { glDeleteProgram_(grid_program_);             grid_program_ = 0; }
    if (distort_program_) { glDeleteProgram_(distort_program_);          distort_program_ = 0; }
    if (fbo_)             { glDeleteFramebuffers_(1, &fbo_);             fbo_ = 0; }
    if (distort_fbo_)     { glDeleteFramebuffers_(1, &distort_fbo_);     distort_fbo_ = 0; }
    if (gui_fbo_)         { glDeleteFramebuffers_(1, &gui_fbo_);         gui_fbo_ = 0; }
    if (gui_fbo_tex_)     { glDeleteTextures_(1, &gui_fbo_tex_);         gui_fbo_tex_ = 0; }
    if (fbo_tex_)         { glDeleteTextures_(1, &fbo_tex_);             fbo_tex_ = 0; }
    if (distort_tex_)     { glDeleteTextures_(1, &distort_tex_);         distort_tex_ = 0; }
    if (offsets_tex_)     { glDeleteTextures_(1, &offsets_tex_);         offsets_tex_ = 0; }
    if (atlas_tex_)       { glDeleteTextures_(1, &atlas_tex_);           atlas_tex_ = 0; }
    if (dirt_atlas_tex_)  { glDeleteTextures_(1, &dirt_atlas_tex_);      dirt_atlas_tex_ = 0; }
    delete[] atlas_pixels_; atlas_pixels_ = nullptr;
    atlas_built_ = false;
    initialized_ = false;
}

void TerrainGL3::LoadGLFunctions() {
    auto load = [](const char* name) {
        return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
    };

    glGenFramebuffers_         = (PFNGLGENFRAMEBUFFERSPROC)         load("glGenFramebuffers");
    glBindFramebuffer_         = (PFNGLBINDFRAMEBUFFERPROC)         load("glBindFramebuffer");
    glFramebufferTexture2D_    = (PFNGLFRAMEBUFFERTEXTURE2DPROC)    load("glFramebufferTexture2D");
    glDeleteFramebuffers_      = (PFNGLDELETEFRAMEBUFFERSPROC)      load("glDeleteFramebuffers");
    glGenTextures_             = (PFNGLGENTEXTURESPROC_T)           load("glGenTextures");
    glDeleteTextures_          = (PFNGLDELETETEXTURESPROC_T)        load("glDeleteTextures");
    glBindTexture_             = (PFNGLBINDTEXTUREPROC_T)           load("glBindTexture");
    glTexParameteri_           = (PFNGLTEXPARAMETERIPROC_T)         load("glTexParameteri");
    glTexImage2D_              = (PFNGLTEXIMAGE2DPROC_T)            load("glTexImage2D");
    glTexSubImage2D_           = (PFNGLTEXSUBIMAGE2DPROC_T)         load("glTexSubImage2D");
    glPixelStorei_             = (PFNGLPIXELSTOREIPROC_T)           load("glPixelStorei");

    glGenVertexArrays_         = (PFNGLGENVERTEXARRAYSPROC)         load("glGenVertexArrays");
    glBindVertexArray_         = (PFNGLBINDVERTEXARRAYPROC)         load("glBindVertexArray");
    glDeleteVertexArrays_      = (PFNGLDELETEVERTEXARRAYSPROC)      load("glDeleteVertexArrays");
    glGenBuffers_              = (PFNGLGENBUFFERSPROC)              load("glGenBuffers");
    glDeleteBuffers_           = (PFNGLDELETEBUFFERSPROC)           load("glDeleteBuffers");
    glBindBuffer_              = (PFNGLBINDBUFFERPROC)              load("glBindBuffer");
    glBufferData_              = (PFNGLBUFFERDATAPROC)              load("glBufferData");
    glBufferSubData_           = (PFNGLBUFFERSUBDATAPROC)           load("glBufferSubData");
    glEnableVertexAttribArray_ = (PFNGLENABLEVERTEXATTRIBARRAYPROC) load("glEnableVertexAttribArray");
    glVertexAttribPointer_     = (PFNGLVERTEXATTRIBPOINTERPROC)     load("glVertexAttribPointer");
    glVertexAttribDivisor_     = (PFNGLVERTEXATTRIBDIVISORPROC)     load("glVertexAttribDivisor");

    glCreateShader_            = (PFNGLCREATESHADERPROC)            load("glCreateShader");
    glShaderSource_            = (PFNGLSHADERSOURCEPROC)            load("glShaderSource");
    glCompileShader_           = (PFNGLCOMPILESHADERPROC)           load("glCompileShader");
    glGetShaderiv_             = (PFNGLGETSHADERIVPROC)             load("glGetShaderiv");
    glGetShaderInfoLog_        = (PFNGLGETSHADERINFOLOGPROC)        load("glGetShaderInfoLog");
    glCreateProgram_           = (PFNGLCREATEPROGRAMPROC)           load("glCreateProgram");
    glAttachShader_            = (PFNGLATTACHSHADERPROC)            load("glAttachShader");
    glLinkProgram_             = (PFNGLLINKPROGRAMPROC)             load("glLinkProgram");
    glGetProgramiv_            = (PFNGLGETPROGRAMIVPROC)            load("glGetProgramiv");
    glGetProgramInfoLog_       = (PFNGLGETPROGRAMINFOLOGPROC)       load("glGetProgramInfoLog");
    glUseProgram_              = (PFNGLUSEPROGRAMPROC)              load("glUseProgram");
    glGetUniformLocation_      = (PFNGLGETUNIFORMLOCATIONPROC)      load("glGetUniformLocation");
    glUniform1i_               = (PFNGLUNIFORM1IPROC)               load("glUniform1i");
    glUniform1f_               = (PFNGLUNIFORM1FPROC)               load("glUniform1f");
    glUniform4f_               = (PFNGLUNIFORM4FPROC)               load("glUniform4f");
    glUniform3f_               = (PFNGLUNIFORM3FPROC)               load("glUniform3f");
    glUniform2f_               = (PFNGLUNIFORM2FPROC)               load("glUniform2f");
    glDeleteShader_            = (PFNGLDELETESHADERPROC)            load("glDeleteShader");
    glDeleteProgram_           = (PFNGLDELETEPROGRAMPROC)           load("glDeleteProgram");
    glActiveTexture_           = (PFNGLACTIVETEXTUREPROC)           load("glActiveTexture");
    glDrawArraysInstanced_     = (PFNGLDRAWARRAYSINSTANCEDPROC)     load("glDrawArraysInstanced");
    glCheckFramebufferStatus_  = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)  load("glCheckFramebufferStatus");
    glReadPixels_              = (PFNGLREADPIXELSPROC_T)            load("glReadPixels");
}

static GLuint CompileShader(GLenum type, const char* src,
                            PFNGLCREATESHADERPROC   createShader,
                            PFNGLSHADERSOURCEPROC   shaderSource,
                            PFNGLCOMPILESHADERPROC  compileShader,
                            PFNGLGETSHADERIVPROC    getShaderiv,
                            PFNGLGETSHADERINFOLOGPROC getShaderInfoLog,
                            PFNGLDELETESHADERPROC   deleteShader) {
    GLuint sh = createShader(type);
    if (sh == 0) return 0;
    shaderSource(sh, 1, &src, nullptr);
    compileShader(sh);
    GLint ok = 0;
    getShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        getShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        getShaderInfoLog(sh, len, nullptr, log.data());
        log_format("[TerrainGL3] Shader compile failed (type=%u):\n%s\n", type, log.data());
        deleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint LinkProgram(GLuint vs, GLuint fs,
                          PFNGLCREATEPROGRAMPROC     createProgram,
                          PFNGLATTACHSHADERPROC      attachShader,
                          PFNGLLINKPROGRAMPROC       linkProgram,
                          PFNGLGETPROGRAMIVPROC      getProgramiv,
                          PFNGLGETPROGRAMINFOLOGPROC getProgramInfoLog,
                          PFNGLDELETESHADERPROC      deleteShader,
                          PFNGLDELETEPROGRAMPROC     deleteProgram) {
    GLuint prog = createProgram();
    if (prog == 0) return 0;
    attachShader(prog, vs);
    attachShader(prog, fs);
    linkProgram(prog);
    GLint ok = 0;
    getProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        getProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        getProgramInfoLog(prog, len, nullptr, log.data());
        log_format("[TerrainGL3] Program link failed:\n%s\n", log.data());
        deleteProgram(prog);
        return 0;
    }
    deleteShader(vs);
    deleteShader(fs);
    return prog;
}

void TerrainGL3::CompileShaders() {
    GLuint vs = CompileShader(GL_VERTEX_SHADER, kTerrainVertexShader,
                              glCreateShader_, glShaderSource_, glCompileShader_,
                              glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kTerrainFragmentShader,
                              glCreateShader_, glShaderSource_, glCompileShader_,
                              glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    program_ = LinkProgram(vs, fs,
                           glCreateProgram_, glAttachShader_, glLinkProgram_,
                           glGetProgramiv_, glGetProgramInfoLog_,
                           glDeleteShader_, glDeleteProgram_);

    static const char* kGridVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 a_pos;\n"
        "uniform vec2 u_screen;\n"
        "void main() {\n"
        "    vec2 ndc;\n"
        "    ndc.x = (a_pos.x / u_screen.x) * 2.0 - 1.0;\n"
        "    ndc.y = 1.0 - (a_pos.y / u_screen.y) * 2.0;\n"
        "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
        "}\n";
    static const char* kGridFragmentShader =
        "#version 330 core\n"
        "uniform vec3 u_color;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    fragColor = vec4(u_color, 1.0);\n"
        "}\n";
    GLuint gvs = CompileShader(GL_VERTEX_SHADER, kGridVertexShader,
                               glCreateShader_, glShaderSource_, glCompileShader_,
                               glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    GLuint gfs = CompileShader(GL_FRAGMENT_SHADER, kGridFragmentShader,
                               glCreateShader_, glShaderSource_, glCompileShader_,
                               glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    grid_program_ = LinkProgram(gvs, gfs,
                                glCreateProgram_, glAttachShader_, glLinkProgram_,
                                glGetProgramiv_, glGetProgramInfoLog_,
                                glDeleteShader_, glDeleteProgram_);

    // DistortMap-постэффект: копирует пиксели из scratch-текстуры со смещением
    // по таблице DistortMap (точная замена CPU RenderDistort).
    static const char* kDistortVertexShader =
        "#version 330 core\n"
        "uniform vec4 u_rect;   // x0,y0,x1,y1 в top-down пикселях\n"
        "uniform vec2 u_screen;\n"
        "void main() {\n"
        "    float px = (gl_VertexID == 0 || gl_VertexID == 2) ? u_rect.x : u_rect.z;\n"
        "    float py = (gl_VertexID < 2) ? u_rect.y : u_rect.w;\n"
        "    vec2 ndc;\n"
        "    ndc.x = (px / u_screen.x) * 2.0 - 1.0;\n"
        "    ndc.y = 1.0 - (py / u_screen.y) * 2.0;\n"
        "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
        "}\n";
    static const char* kDistortFragmentShader =
        "#version 330 core\n"
        "uniform sampler2D u_src;\n"
        "uniform isampler2D u_offsets;\n"
        "uniform vec2 u_screen;\n"
        "uniform vec2 u_center;\n"
        "uniform int u_radius;\n"
        "uniform vec4 u_clip;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    int px = int(floor(gl_FragCoord.x));\n"
        "    int py = int(floor(u_screen.y - gl_FragCoord.y));\n"
        "    int dx = px - int(u_center.x);\n"
        "    int dy = py - int(u_center.y);\n"
        "    int i = abs(dx);\n"
        "    int j = abs(dy);\n"
        "    if (i >= u_radius || j >= u_radius) discard;\n"
        "    if (px < int(u_clip.x) || px >= int(u_clip.z) ||\n"
        "        py < int(u_clip.y) || py >= int(u_clip.w)) discard;\n"
        "    ivec2 off = texelFetch(u_offsets, ivec2(i, j), 0).xy;\n"
        "    int sx = int(u_center.x) + (dx >= 0 ? off.x : -off.x);\n"
        "    int sy = int(u_center.y) + (dy >= 0 ? off.y : -off.y);\n"
        "    if (sx < int(u_clip.x) || sx >= int(u_clip.z) ||\n"
        "        sy < int(u_clip.y) || sy >= int(u_clip.w)) discard;\n"
        "    fragColor = texelFetch(u_src, ivec2(sx, int(u_screen.y) - 1 - sy), 0);\n"
        "}\n";
    GLuint dvs = CompileShader(GL_VERTEX_SHADER, kDistortVertexShader,
                               glCreateShader_, glShaderSource_, glCompileShader_,
                               glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    GLuint dfs = CompileShader(GL_FRAGMENT_SHADER, kDistortFragmentShader,
                               glCreateShader_, glShaderSource_, glCompileShader_,
                               glGetShaderiv_, glGetShaderInfoLog_, glDeleteShader_);
    distort_program_ = LinkProgram(dvs, dfs,
                                   glCreateProgram_, glAttachShader_, glLinkProgram_,
                                   glGetProgramiv_, glGetProgramInfoLog_,
                                   glDeleteShader_, glDeleteProgram_);
}

// ---------------------------------------------------------------------------
// Статический буфер ландшафта
// ---------------------------------------------------------------------------

void TerrainGL3::BuildStaticBuffer(int32_t tw, int32_t th) {
    if (tw <= 0 || th <= 0) return;

    int32_t count = tw * th;
    if (count != static_count_ || static_tw_ != tw || static_th_ != th) {
        static_tw_ = tw;
        static_th_ = th;
        static_count_ = count;
        static_tiles_.assign(static_cast<size_t>(count), StaticTile{});
    }

    // Заполняем статические данные.  Вначале всё нулевое (пустые тайлы).
    // Конкретные тайлы заполняются через UpdateStaticTile при отрисовке.
    // Здесь мы просто гарантируем размер буфера.
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_static_);
    size_t buf_bytes = static_cast<size_t>(count) * sizeof(StaticTile);
    glBufferData_(GL_ARRAY_BUFFER, buf_bytes, static_tiles_.data(), GL_STREAM_DRAW);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);
}

void TerrainGL3::UpdateStaticTile(int32_t tx, int32_t ty, const GfxTerrainTile& tt) {
    if (tx < 0 || ty < 0 || tx >= static_tw_ || ty >= static_th_) return;
    size_t idx = static_cast<size_t>(ty) * static_cast<size_t>(static_tw_) + static_cast<size_t>(tx);

    StaticTile st{};
    st.x0 = static_cast<float>(tt.x0);
    st.h0 = static_cast<float>(tt.h0);
    st.h1 = static_cast<float>(tt.h1);
    st.h2 = static_cast<float>(tt.h2);
    st.h3 = static_cast<float>(tt.h3);

    // UV в атласе: слот = (tileset*4 + variant)*16 + subtile, раскладка 64×32
    // (см. BuildAtlas).  top-down: v0 = верх субтайла (CPU row 0).
    {
        int32_t ts = tt.tileset;
        int32_t va = tt.variant;
        int32_t sub = tt.subtile;
        if (ts < 0 || ts > 31) ts = 0;
        if (va < 0 || va > 3) va = 0;
        if (sub < 0 || sub > 15) sub = 0;
        int32_t order = (ts * 4 + va) * 16 + sub;
        int32_t ax = (order % 64) * 32;
        int32_t ay = (order / 64) * 32;
        float aw = atlas_w_ > 0 ? (float)atlas_w_ : 2048.0f;
        float ah = atlas_h_ > 0 ? (float)atlas_h_ : 2048.0f;
        st.u0 = (float)ax / aw;
        st.v0 = (float)ay / ah;
        st.u1 = (float)(ax + 32) / aw;
        st.v1 = (float)(ay + 32) / ah;
    }

    st.mode = static_cast<float>(tt.mode);
    st.dirt = static_cast<float>(tt.dirt_variant >= 0 ? tt.dirt_variant : -1);
    if (tt.dirt_variant >= 0) {
        int32_t dv = tt.dirt_variant & 3;
        int32_t ts2 = tt.tileset;
        if (ts2 < 0 || ts2 > 31) ts2 = 0;
        int32_t slot = (ts2 * 4 + dv) & 127;   // 32 tileset × 4 варианта
        int32_t dx = (slot % 32) * 32;
        int32_t dy = (slot / 32) * 32;
        float dw = dirt_atlas_w_ > 0 ? (float)dirt_atlas_w_ : 1024.0f;
        float dh = dirt_atlas_h_ > 0 ? (float)dirt_atlas_h_ : 128.0f;
        st.du0 = (float)dx / dw;
        st.dv0 = (float)dy / dh;
        st.du1 = (float)(dx + 32) / dw;
        st.dv1 = (float)(dy + 32) / dh;
    }

    static_tiles_[idx] = st;

    // Загружаем изменённую строку в GPU.
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_static_);
    glBufferSubData_(GL_ARRAY_BUFFER, idx * sizeof(StaticTile), sizeof(StaticTile), &st);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);
}

// ---------------------------------------------------------------------------
// Отрисовка тайлов
// ---------------------------------------------------------------------------

void TerrainGL3::DrawTileIndexed(int32_t tile_index, int32_t l0, int32_t l1, int32_t l2, int32_t l3) {
    if (!initialized_) return;
    if (tile_index < 0 || tile_index >= static_count_) return;

    // Статические данные в порядке отрисовки должны совпадать с dyn_tiles_:
    // glDrawArraysInstanced индексирует оба divisor=1 буфера по номеру инстанса.
    frame_static_.push_back(static_tiles_[static_cast<size_t>(tile_index)]);

    // Добавляем динамические данные (освещение) для этого тайла.
    DynTile dt{};
    dt.l0 = static_cast<float>(l0);
    dt.l1 = static_cast<float>(l1);
    dt.l2 = static_cast<float>(l2);
    dt.l3 = static_cast<float>(l3);
    dyn_tiles_.push_back(dt);
}

void TerrainGL3::DrawFowTileIndexed(int32_t tile_index, int32_t t0, int32_t t1, int32_t t2, int32_t t3) {
    if (!initialized_) return;
    if (tile_index < 0 || tile_index >= static_count_) return;
    fow_static_.push_back(static_tiles_[static_cast<size_t>(tile_index)]);
    DynTile dt{};
    dt.l0 = static_cast<float>(t0);
    dt.l1 = static_cast<float>(t1);
    dt.l2 = static_cast<float>(t2);
    dt.l3 = static_cast<float>(t3);
    fow_dyn_.push_back(dt);
}

void TerrainGL3::FlushFowOverlay() {
    if (!initialized_ || fow_dyn_.empty()) {
        return;
    }
    glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
    glUseProgram_(program_);
    glBindVertexArray_(vao_);
    glActiveTexture_(GL_TEXTURE0);
    glBindTexture_(GL_TEXTURE_2D, atlas_tex_);
    GLint atlas_loc = glGetUniformLocation_(program_, "u_atlas");
    if (atlas_loc >= 0) glUniform1i_(atlas_loc, 0);

    glBindBuffer_(GL_ARRAY_BUFFER, vbo_static_);
    glBufferData_(GL_ARRAY_BUFFER, fow_static_.size() * sizeof(StaticTile),
                  fow_static_.data(), GL_STREAM_DRAW);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_dyn_);
    glBufferData_(GL_ARRAY_BUFFER, fow_dyn_.size() * sizeof(DynTile),
                  fow_dyn_.data(), GL_STREAM_DRAW);

    GLint screen_loc = glGetUniformLocation_(program_, "u_screen");
    GLint clip_loc   = glGetUniformLocation_(program_, "u_clip");
    GLint fow_loc    = glGetUniformLocation_(program_, "u_fow_pass");
    if (screen_loc >= 0) glUniform2f_(screen_loc, (float)screen_w_, (float)screen_h_);
    if (clip_loc >= 0) {
        glUniform4f_(clip_loc, (float)clip_.left, (float)clip_.top,
                     (float)clip_.right, (float)clip_.bottom);
    }
    if (fow_loc >= 0) glUniform1f_(fow_loc, 1.0f);

    glViewport(0, 0, screen_w_, screen_h_);
    glScissor(clip_.left, screen_h_ - clip_.bottom, clip_.Width(), clip_.Height());
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glDrawArraysInstanced_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)fow_dyn_.size());
    glDisable(GL_BLEND);

    glActiveTexture_(GL_TEXTURE0);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glBindVertexArray_(0);
    glUseProgram_(0);
    glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glFlush();
    fow_static_.clear();
    fow_dyn_.clear();
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void TerrainGL3::BeginFrame(int32_t screen_w, int32_t screen_h, const Rect& clip) {
    if (!atlas_built_) {
        BuildAtlas();
        atlas_dirty_ = false;
    } else if (atlas_dirty_) {
        // Перезагрузка тайлов (LoadTerrainTiles): перестроить атлас с исходными RGB.
        atlas_dirty_ = false;
        BuildAtlas();
    }
    // Смена освещения (ReloadPalettes / g_DeltaCLR) атласа НЕ требует:
    // delta передаётся юниформом u_delta каждый кадр в Flush.

    screen_w_ = screen_w;
    screen_h_ = screen_h;
    clip_ = clip;
    dyn_tiles_.clear();
    frame_static_.clear();
    fow_static_.clear();
    fow_dyn_.clear();
    grid_verts_.clear();
    distort_requests_.clear();

    EnsureGuiFramebuffer(screen_w, screen_h);

    if (fbo_tex_ == 0 || fbo_w_ != screen_w_ || fbo_h_ != screen_h_) {
        if (fbo_tex_ != 0) {
            glDeleteTextures_(1, &fbo_tex_);
            glDeleteFramebuffers_(1, &fbo_);
            fbo_tex_ = 0; fbo_ = 0;
        }
        glGenFramebuffers_(1, &fbo_);
        glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
        glGenTextures_(1, &fbo_tex_);
        glBindTexture_(GL_TEXTURE_2D, fbo_tex_);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, screen_w_, screen_h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbo_tex_, 0);
        glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        glBindTexture_(GL_TEXTURE_2D, 0);
        fbo_w_ = screen_w_;
        fbo_h_ = screen_h_;

        // Scratch FBO/текстура для DistortMap-постэффекта (копия кадра).
        if (distort_fbo_) { glDeleteFramebuffers_(1, &distort_fbo_); distort_fbo_ = 0; }
        if (distort_tex_) { glDeleteTextures_(1, &distort_tex_); distort_tex_ = 0; }
        glGenFramebuffers_(1, &distort_fbo_);
        glBindFramebuffer_(GL_FRAMEBUFFER, distort_fbo_);
        glGenTextures_(1, &distort_tex_);
        glBindTexture_(GL_TEXTURE_2D, distort_tex_);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, screen_w_, screen_h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, distort_tex_, 0);
        glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        glBindTexture_(GL_TEXTURE_2D, 0);
    }
}

void TerrainGL3::Flush() {
    if (dyn_tiles_.empty()) {
        // Даже без инстансов восстановить GL-состояние, иначе presenter
        // не сможет нарисовать compose_buf на весь экран (scissor/FBO
        // остались от предыдущего кадра).
        if (!grid_verts_.empty()) {
            glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
            DrawGrid();
            glBindFramebuffer_(GL_FRAMEBUFFER, 0);
            glDisable(GL_SCISSOR_TEST);
            glBindVertexArray_(0);
            glUseProgram_(0);
        }
        grid_verts_.clear();
        return;
    }
    // Гарантированно рисуем в terrain FBO (между BeginFrame и Flush могут
    // быть вызовы, которые отвязали его).
    glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
    glUseProgram_(program_);
    glBindVertexArray_(vao_);
    glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    GLint atlas_loc = glGetUniformLocation_(program_, "u_atlas");
    if (atlas_loc >= 0) glUniform1i_(atlas_loc, 0);

    glActiveTexture_(GL_TEXTURE2);
    if (dirt_atlas_tex_ != 0) {
        glBindTexture_(GL_TEXTURE_2D, dirt_atlas_tex_);
    }
    GLint dirt_loc = glGetUniformLocation_(program_, "u_dirt_atlas");
    if (dirt_loc >= 0) glUniform1i_(dirt_loc, 2);
    // Привязываем статический буфер тайлов (divisor=1, в порядке отрисовки).
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_static_);
    size_t static_bytes = frame_static_.size() * sizeof(StaticTile);
    glBufferData_(GL_ARRAY_BUFFER, static_bytes, frame_static_.data(), GL_STREAM_DRAW);

    // Привязываем динамический буфер освещения (divisor=1).
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_dyn_);
    size_t dyn_bytes = dyn_tiles_.size() * sizeof(DynTile);
    glBufferData_(GL_ARRAY_BUFFER, dyn_bytes, dyn_tiles_.data(), GL_STREAM_DRAW);

    GLint screen_loc = glGetUniformLocation_(program_, "u_screen");
    GLint clip_loc   = glGetUniformLocation_(program_, "u_clip");
    GLint delta_loc  = glGetUniformLocation_(program_, "u_delta");
    if (screen_loc >= 0) glUniform2f_(screen_loc, (float)screen_w_, (float)screen_h_);
    if (clip_loc >= 0) {
        // sy в шейдере уже top-down (u_screen.y - gl_FragCoord.y),
        // поэтому clip передаётся в тех же top-down координатах.
        glUniform4f_(clip_loc,
                     (float)clip_.left,
                     (float)clip_.top,
                     (float)clip_.right,
                     (float)clip_.bottom);
    }
    // Тонировка CPU (g_DeltaCLR) — каждый кадр, перестроение не нужно.
    if (delta_loc >= 0) {
        glUniform3f_(delta_loc,
                     (float)g_DeltaCLR.r,
                     (float)g_DeltaCLR.g,
                     (float)g_DeltaCLR.b);
    }
    // Параметры солнца и самозатенение ландшафта.
    GLint sun_dir_loc = glGetUniformLocation_(program_, "u_sun_dir");
    GLint sun_elev_loc = glGetUniformLocation_(program_, "u_sun_elev");
    GLint shadow_strength_loc = glGetUniformLocation_(program_, "u_shadow_strength");
    GLint fow_loc = glGetUniformLocation_(program_, "u_fow_pass");
    if (sun_dir_loc >= 0) glUniform2f_(sun_dir_loc, sun_dir_x_, sun_dir_y_);
    if (sun_elev_loc >= 0) glUniform1f_(sun_elev_loc, sun_elev_);
    if (shadow_strength_loc >= 0) glUniform1f_(shadow_strength_loc, shadow_strength_);
    if (fow_loc >= 0) glUniform1f_(fow_loc, 0.0f);

    glViewport(0, 0, screen_w_, screen_h_);
    glScissor(clip_.left, screen_h_ - clip_.bottom, clip_.Width(), clip_.Height());
    glEnable(GL_SCISSOR_TEST);

    // Рисуем: 4 угла на инстанс, количество инстансов = dyn_tiles_.size().
    // Статические атрибуты без divisor — одно значение на инстанс.
    // Динамический атрибут i_dyn_light с divisor=1 — одно значение на инстанс.
    glDrawArraysInstanced_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)dyn_tiles_.size());

    // Линии сетки/отладки — поверх террейна, но под спрайтами (в тот же FBO).
    if (!grid_verts_.empty()) {
        DrawGrid();
    }

    glBindTexture(GL_TEXTURE_2D, 0);           // unit 2 (dirt)
    glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);           // unit 1
    glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);           // unit 0 (атлас тайлов)
    glBindVertexArray_(0);
    glUseProgram_(0);
    glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);   // ВАЖНО: иначе presenter не сможет нарисовать compose_buf на весь экран
    glFlush();                    // Синхронизировать CPU и GPU перед возвратом в presenter
    dyn_tiles_.clear();
    grid_verts_.clear();
}

void TerrainGL3::DrawGrid() {
    if (grid_verts_.empty() || grid_program_ == 0 || grid_vao_ == 0 || grid_vbo_ == 0) {
        return;
    }
    glUseProgram_(grid_program_);
    glBindVertexArray_(grid_vao_);
    glBindBuffer_(GL_ARRAY_BUFFER, grid_vbo_);
    glBufferData_(GL_ARRAY_BUFFER, (GLsizeiptr)(grid_verts_.size() * sizeof(float)),
                  grid_verts_.data(), GL_STREAM_DRAW);
    GLint screen_loc = glGetUniformLocation_(grid_program_, "u_screen");
    if (screen_loc >= 0) glUniform2f_(screen_loc, (float)screen_w_, (float)screen_h_);
    GLint color_loc = glGetUniformLocation_(grid_program_, "u_color");
    if (color_loc >= 0) glUniform3f_(color_loc, grid_r_, grid_g_, grid_b_);
    glViewport(0, 0, screen_w_, screen_h_);
    glScissor(clip_.left, screen_h_ - clip_.bottom, clip_.Width(), clip_.Height());
    glEnable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDrawArrays(GL_LINES, 0, (GLsizei)(grid_verts_.size() / 2));
}

void TerrainGL3::SetGridColor(uint16_t rgb565) {
    unsigned r5 = (rgb565 >> 11) & 31u;
    unsigned g6 = (rgb565 >> 5) & 63u;
    unsigned b5 = rgb565 & 31u;
    grid_r_ = (float)r5 / 31.0f;
    grid_g_ = (float)g6 / 63.0f;
    grid_b_ = (float)b5 / 31.0f;
}

void TerrainGL3::AddGridLine(float x0, float y0, float x1, float y1) {
    grid_verts_.push_back(x0);
    grid_verts_.push_back(y0);
    grid_verts_.push_back(x1);
    grid_verts_.push_back(y1);
}

void TerrainGL3::QueueDistort(int32_t x, int32_t y, const Rect& clip) {
    if (!initialized_) return;
    DistortRequest req;
    req.x = x;
    req.y = y;
    req.clip = clip;
    distort_requests_.push_back(req);
}

void TerrainGL3::ApplyDistortRequests() {
    if (!initialized_ || distort_requests_.empty()) {
        distort_requests_.clear();
        return;
    }
    if (g_DistortMap == nullptr || g_DistortMap->offsets == nullptr ||
        g_DistortMap->radius <= 0 || distort_program_ == 0 ||
        distort_fbo_ == 0 || distort_tex_ == 0) {
        distort_requests_.clear();
        return;
    }
    const int32_t radius = g_DistortMap->radius;
    std::vector<GLshort> offs(static_cast<size_t>(radius) * static_cast<size_t>(radius) * 2u);
    for (int32_t i = 0; i < radius; i++) {
        for (int32_t j = 0; j < radius; j++) {
            size_t k = (static_cast<size_t>(i) * static_cast<size_t>(radius) + static_cast<size_t>(j)) * 2u;
            offs[k + 0] = static_cast<GLshort>(g_DistortMap->offsets[i][j * 2]);
            offs[k + 1] = static_cast<GLshort>(g_DistortMap->offsets[i][j * 2 + 1]);
        }
    }

    glActiveTexture_(GL_TEXTURE0);
    if (offsets_tex_ == 0) {
        glGenTextures_(1, &offsets_tex_);
    }
    glBindTexture_(GL_TEXTURE_2D, offsets_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei_(GL_UNPACK_ALIGNMENT, 2);
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_RG16I, radius, radius, 0,
                  GL_RG_INTEGER, GL_SHORT, offs.data());
    glPixelStorei_(GL_UNPACK_ALIGNMENT, 4);

    // Копия текущего кадра для сэмплинга. Вызывается СРАЗУ после отрисовки
    // сущностей и ДО health bar / FOW (паритет с CPU: RenderDistort идёт
    // инлайн при отрисовке снарядов), поэтому в копии только terrain +
    // sprites — health bar и FOW не искажаются.
    glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
    glBindTexture_(GL_TEXTURE_2D, distort_tex_);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, screen_w_, screen_h_);

    glUseProgram_(distort_program_);
    glBindVertexArray_(distort_vao_);
    glDisable(GL_BLEND);
    glViewport(0, 0, screen_w_, screen_h_);

    glActiveTexture_(GL_TEXTURE0);
    glBindTexture_(GL_TEXTURE_2D, distort_tex_);
    GLint src_loc = glGetUniformLocation_(distort_program_, "u_src");
    if (src_loc >= 0) glUniform1i_(src_loc, 0);
    glActiveTexture_(GL_TEXTURE1);
    glBindTexture_(GL_TEXTURE_2D, offsets_tex_);
    GLint off_loc = glGetUniformLocation_(distort_program_, "u_offsets");
    if (off_loc >= 0) glUniform1i_(off_loc, 1);
    GLint scr_loc = glGetUniformLocation_(distort_program_, "u_screen");
    if (scr_loc >= 0) glUniform2f_(scr_loc, (float)screen_w_, (float)screen_h_);
    GLint rad_loc = glGetUniformLocation_(distort_program_, "u_radius");
    if (rad_loc >= 0) glUniform1i_(rad_loc, radius);
    GLint cen_loc = glGetUniformLocation_(distort_program_, "u_center");
    GLint clip_loc = glGetUniformLocation_(distort_program_, "u_clip");
    GLint rect_loc = glGetUniformLocation_(distort_program_, "u_rect");

    const float inset = static_cast<float>(radius - 1);
    for (size_t k = 0; k < distort_requests_.size(); k++) {
        const DistortRequest& req = distort_requests_[k];
        if (req.clip.IsRectEmpty()) continue;
        if (cen_loc >= 0) glUniform2f_(cen_loc, (float)req.x, (float)req.y);
        if (clip_loc >= 0) {
            glUniform4f_(clip_loc, (float)req.clip.left, (float)req.clip.top,
                         (float)req.clip.right, (float)req.clip.bottom);
        }
        if (rect_loc >= 0) {
            glUniform4f_(rect_loc, (float)req.x - inset, (float)req.y - inset,
                         (float)req.x + (float)radius, (float)req.y + (float)radius);
        }
        glScissor(req.clip.left, screen_h_ - req.clip.bottom,
                  req.clip.Width(), req.clip.Height());
        glEnable(GL_SCISSOR_TEST);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray_(0);
    glUseProgram_(0);
    glActiveTexture_(GL_TEXTURE1);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glActiveTexture_(GL_TEXTURE0);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glFlush();
    distort_requests_.clear();
}

Rect TerrainGL3::EndFrame(uint16_t* compose_buf, int32_t screen_w, int32_t screen_h) {
    // Больше не читаем FBO обратно в compose_buf — terrain уже отрисован
    // шейдерами во внутренний FBO.  Presenter сам заберет terrain_texture()
    // и покажет его на весь экран.
    Flush();
    return Rect();
}

void TerrainGL3::BindFramebuffer() {
    if (fbo_ != 0) {
        glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
        glViewport(0, 0, screen_w_, screen_h_);
    }
}

// --- GUI-слой (отдельный FBO) ---

void TerrainGL3::EnsureGuiFramebuffer(int32_t w, int32_t h) {
    if (!initialized_ || w <= 0 || h <= 0) return;
    if (gui_fbo_ != 0 && gui_fbo_tex_ != 0 && gui_fbo_w_ == w && gui_fbo_h_ == h) {
        return;
    }
    if (gui_fbo_tex_ != 0) {
        glDeleteTextures_(1, &gui_fbo_tex_);
        gui_fbo_tex_ = 0;
    }
    if (gui_fbo_ != 0) {
        glDeleteFramebuffers_(1, &gui_fbo_);
        gui_fbo_ = 0;
    }
    glGenFramebuffers_(1, &gui_fbo_);
    glBindFramebuffer_(GL_FRAMEBUFFER, gui_fbo_);
    glGenTextures_(1, &gui_fbo_tex_);
    glBindTexture_(GL_TEXTURE_2D, gui_fbo_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gui_fbo_tex_, 0);
    // Прозрачный старт (альфа=0), чтобы презентер композитил GUI поверх мира.
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glBindTexture_(GL_TEXTURE_2D, 0);
    gui_fbo_w_ = w;
    gui_fbo_h_ = h;
}

void TerrainGL3::BeginGuiFrame() {
    if (gui_fbo_ == 0) return;
    glBindFramebuffer_(GL_FRAMEBUFFER, gui_fbo_);
    glViewport(0, 0, screen_w_, screen_h_);
    glDisable(GL_SCISSOR_TEST);
    // Прозрачный старт: альфа=0, чтобы презентер композитил GUI поверх мира
    // с настоящим alpha (пустые области GUI = прозрачные, не key-color).
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void TerrainGL3::EndGuiFrame() {
    if (gui_fbo_ == 0) return;
    glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
}

void TerrainGL3::BindGuiFramebuffer() {
    if (gui_fbo_ != 0) {
        glBindFramebuffer_(GL_FRAMEBUFFER, gui_fbo_);
        glViewport(0, 0, screen_w_, screen_h_);
    }
}

void TerrainGL3::SetSunParams(float sun_dir_x, float sun_dir_y, float sun_elev, float shadow_strength) {
    sun_dir_x_ = sun_dir_x;
    sun_dir_y_ = sun_dir_y;
    sun_elev_ = sun_elev;
    shadow_strength_ = shadow_strength;
}

TerrainGL3& GetTerrainGL3() {
    static TerrainGL3 inst;
    return inst;
}

void TerrainGL3::BuildAtlas() {
    if (!glGenTextures_ || !glBindTexture_ || !glTexImage2D_ || !glTexParameteri_ ||
        !glDeleteTextures_) {
        return;
    }

    // Удаляем старый атлас, если есть.
    if (atlas_tex_ != 0) {
        glDeleteTextures_(1, &atlas_tex_);
        atlas_tex_ = 0;
    }

    // Атлас 2048×2048 RGBA8: 64 колонки × 32 строки = 2048 субтайл-салотов.
    // Покрывает: 32 tileset × 4 variant × 16 subtile = 2048 всего.
    atlas_w_ = 2048;
    atlas_h_ = 2048;

    // Выделяем хост-буфер для сборки атласа (еще не выделен).
    if (!atlas_pixels_) {
        atlas_pixels_ = new uint8_t[atlas_w_ * atlas_h_ * 4];
    }
    memset(atlas_pixels_, 0, atlas_w_ * atlas_h_ * 4);

    glGenTextures_(1, &atlas_tex_);
    glBindTexture_(GL_TEXTURE_2D, atlas_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Формируем пиксели атласа из субтайлов g_ter_tiles.
    // Планерная раскладка: order = (tileset*4 + variant) * 16 + subtile
    // -> atlas_x = (order % 64) * 32, atlas_y = (order / 64) * 32
    for (int tileset = 0; tileset < 32; tileset++) {
        for (int variant = 0; variant < 4; variant++) {
            CBmp256* bmp = g_ter_tiles(variant, tileset);
            if (!bmp || !bmp->pdata) continue;

            for (int subtile = 0; subtile < 16; subtile++) {
                // Оффсет субтайл-данных внутри bitmap: GetData() == pdata + sizeof(BmpFrame).
                uint8_t* src = static_cast<uint8_t*>(bmp->GetData()) + subtile * 0x400;

                // Позиция в атласе: порядковый индекс order = (tileset*4+variant)*16+subtile
                int order = (tileset * 4 + variant) * 16 + subtile;
                int atlas_x = (order % 64) * 32;
                int atlas_y = (order / 64) * 32;

                // Расширяем 32×32 индексов палитры в RGBA8 с учётом pitch атласа.
                for (int y = 0; y < 32; y++) {
                    for (int x = 0; x < 32; x++) {
                        int src_idx = y * 32 + x;
                        uint8_t palette_idx = src[src_idx];
                        size_t dst_idx = (static_cast<size_t>(atlas_y + y) * atlas_w_ +
                                          static_cast<size_t>(atlas_x + x)) * 4;

                        // palette_data = BMP RGBQUAD: [B, G, R, reserved].
                        // Атлас хранит RGB + A=255 (тайл непрозрачный, индекс 0 — валидный цвет).
                        uint8_t* pal = bmp->palette_data;
                        if (pal) {
                            atlas_pixels_[dst_idx + 0] = pal[palette_idx * 4 + 2];
                            atlas_pixels_[dst_idx + 1] = pal[palette_idx * 4 + 1];
                            atlas_pixels_[dst_idx + 2] = pal[palette_idx * 4 + 0];
                            atlas_pixels_[dst_idx + 3] = 255;
                        } else {
                            // Прозрачный fallback (A=0) -> шейдер покажет magenta
                            atlas_pixels_[dst_idx + 0] = 0;
                            atlas_pixels_[dst_idx + 1] = 0;
                            atlas_pixels_[dst_idx + 2] = 0;
                            atlas_pixels_[dst_idx + 3] = 0;
                        }
                    }
                }
            }
        }
    }

    // Загружаем собранные пиксели в GPU текстуру.
    // glTexImage2D обязателен: до этого хранилище текстуры не выделено,
    // и glTexSubImage2D не создаёт его (текстура остаётся неполной).
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, atlas_w_, atlas_h_, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, atlas_pixels_);

    glBindTexture_(GL_TEXTURE_2D, 0);

    // --- Отдельный атлас грязи (scorched overlay): 32 tileset × 4 варианта,
    //     каждый 32×32, индексы прогнаны через палитру соответствующего tileset
    //     (CPU CopyIndexedSkip0 затем рисует их палитрой g_TerPalettes[ter_type]).
    {
        const int32_t dw = 32 * 32, dh = 4 * 32;   // 1024 × 128
        std::vector<uint8_t> dirt_px((size_t)dw * dh * 4u, 0);
        if (g_TerDirtBmp && g_TerDirtBmp->pdata) {
            const uint8_t* dirt_data = static_cast<const uint8_t*>(g_TerDirtBmp->GetData());
            for (int32_t ts = 0; ts < 32; ts++) {
                CBmp256* tile_bmp = g_ter_tiles(0, ts);
                if (!tile_bmp || !tile_bmp->palette_data) continue;
                uint8_t* pal = tile_bmp->palette_data;
                for (int32_t v = 0; v < 4; v++) {
                    const uint8_t* src = dirt_data + v * 0x400;
                    int32_t slot = ts * 4 + v;
                    int32_t ax = (slot % 32) * 32;
                    int32_t ay = (slot / 32) * 32;
                    for (int32_t y = 0; y < 32; y++) {
                        for (int32_t x = 0; x < 32; x++) {
                            uint8_t pi = src[y * 32 + x];
                            if (pi == 0) continue;
                            size_t di = ((size_t)(ay + y) * dw + (ax + x)) * 4u;
                            dirt_px[di + 0] = pal[pi * 4 + 2];
                            dirt_px[di + 1] = pal[pi * 4 + 1];
                            dirt_px[di + 2] = pal[pi * 4 + 0];
                            dirt_px[di + 3] = 255;
                        }
                    }
                }
            }
        }
        if (dirt_atlas_tex_ != 0) {
            glDeleteTextures_(1, &dirt_atlas_tex_);
            dirt_atlas_tex_ = 0;
        }
        glGenTextures_(1, &dirt_atlas_tex_);
        glBindTexture_(GL_TEXTURE_2D, dirt_atlas_tex_);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei_(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, dw, dh, 0,
                      GL_RGBA, GL_UNSIGNED_BYTE, dirt_px.data());
        glBindTexture_(GL_TEXTURE_2D, 0);
        dirt_atlas_w_ = dw;
        dirt_atlas_h_ = dh;
    }

    atlas_built_ = true;
}

