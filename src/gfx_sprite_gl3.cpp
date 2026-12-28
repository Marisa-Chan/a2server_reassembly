#include "gfx_sprite_gl3.h"
#include "gfx.h"
#include "gfx_terrain_gl3.h"
#include <algorithm>
#include <cstring>
#include <cmath>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include "patch/tangar_log.h"

SpriteGL3& GetSpriteGL3() {
    static SpriteGL3 instance;
    return instance;
}

SpriteGL3::SpriteGL3() {
    // Members are initialized via default member initializers in the header.
}

SpriteGL3::~SpriteGL3() {
    Shutdown();
}

GLuint SpriteGL3::CompileShaders() {
    if (!OpenGL3::glCreateShader_ || !OpenGL3::glCreateProgram_) return 0;

    // ---------- Vertex shader ----------
    static const char* kVert =
        "#version 330 core\n"
        "layout(location = 0) in vec2 a_pos;\n"   // quad corner NDC (-1..1)
        "layout(location = 1) in vec2 a_uv;\n"    // quad corner UV
        "layout(location = 2) in vec2 i_pos;\n"   // instance screen x,y
        "layout(location = 3) in vec2 i_size;\n"  // instance screen w,h
        "layout(location = 4) in vec4 i_uv;\n"    // instance atlas UV (u0,v0,u1,v1)
        "layout(location = 5) in vec4 i_color;\n" // instance color (r,g,b,a)
        "layout(location = 6) in float i_shadow;\n"
        "layout(location = 7) in float i_bright;\n"
        "layout(location = 8) in float i_mode;\n"
        "layout(location = 9) in float i_blend;\n"
        "layout(location = 10) in float i_spr_type;\n"
        "layout(location = 11) in float i_pal_id;\n"
        "layout(location = 12) in float i_tilt;\n"
        "uniform vec2 u_screen;\n"
        "out vec2 v_uv;\n"
        "out float v_spr_type;\n"
        "out float v_pal_id;\n"
        "out float v_mode;\n"
        "out float v_blend;\n"
        "out float v_shadow;\n"
        "out float v_bright;\n"
        "out vec4  v_color;\n"
        "void main() {\n"
        "    vec2 wh = (a_pos + 1.0) * 0.5;            // (0,0)..(1,1) across quad\n"
        "    float sx = mix(i_pos.x, i_pos.x + i_size.x, wh.x);\n"
        // Наклон тени: верхняя кромка сдвинута на tilt*height, нижняя — на 0
        // (линейный сдвиг по строкам, как в BlitLightRle8Tilt).
        "    sx += i_tilt * i_size.y * (1.0 - wh.y);\n"
        "    float sy = mix(i_pos.y, i_pos.y + i_size.y, wh.y);\n"
        "    float nx = (sx / u_screen.x) * 2.0 - 1.0;\n"
        "    float ny = 1.0 - (sy / u_screen.y) * 2.0; // top-down screen Y -> NDC\n"
        "    gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
        "    // UV: u по wh.x, v по wh.y; row 0 decoded data = top => v0 (i_uv.y) сверху\n"
        "    v_uv = vec2(mix(i_uv.x, i_uv.z, wh.x),\n"
        "                mix(i_uv.y, i_uv.w, wh.y));\n"
        "    v_spr_type = i_spr_type;\n"
        "    v_pal_id   = i_pal_id;\n"
        "    v_mode     = i_mode;\n"
        "    v_blend    = i_blend;\n"
        "    v_shadow   = i_shadow;\n"
        "    v_bright   = i_bright;\n"
        "    v_color    = i_color;\n"
        "}\n";

    // ---------- Fragment shader ----------
    static const char* kFrag =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "in float v_spr_type;\n"
        "in float v_pal_id;\n"
        "in float v_mode;\n"
        "in float v_blend;\n"
        "in float v_shadow;\n"
        "in float v_bright;\n"
        "in vec4  v_color;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D u_atlas16;\n"   // RGBA8 packed (16-bit sprites)
        "uniform sampler2D u_atlas8;\n"    // RG8   (8-bit: palette index + opaque mask)
        "uniform sampler2D u_palette;\n"   // RGBA8 256 x 4096 (one row per palette)
        "void main() {\n"
        "    float spr_opaque;\n"
        "    vec3  spr_rgb = vec3(0.0);\n"
        "    float spr_a   = 1.0;\n"
        "    if (v_spr_type > 1.5) {\n"
        "        spr_opaque = 1.0;\n"
        "        spr_rgb = vec3(1.0);\n"
        "        spr_a = 1.0;\n"
        "    } else if (v_spr_type > 0.5) {\n"
        "        vec4 px = floor(texture(u_atlas16, v_uv) * 255.0 + 0.5);\n"
        "        float c565 = px.g * 256.0 + px.r;\n"
        "        float r5 = floor(c565 / 2048.0);\n"
        "        float rem = c565 - r5 * 2048.0;\n"
        "        float g6 = floor(rem / 32.0);\n"
        "        float b5 = rem - g6 * 32.0;\n"
        "        spr_rgb = vec3(\n"
        "            (r5 * 8.0 + floor(r5 / 4.0)) / 255.0,\n"
        "            (g6 * 4.0 + floor(g6 / 16.0)) / 255.0,\n"
        "            (b5 * 8.0 + floor(b5 / 4.0)) / 255.0);\n"
        "        spr_opaque = mod(px.b, 2.0);\n"
        "        float alpha_level = floor(px.b / 2.0);\n"
        "        spr_a = (alpha_level + 1.0) / 16.0;\n"
        "    } else {\n"
        "        vec2 tex = texture(u_atlas8, v_uv).rg;\n"
        "        float idx = floor(tex.r * 255.0 + 0.5);\n"
        "        spr_opaque = tex.g;\n"
        "        if (spr_opaque > 0.5 && v_mode < 3.0) {\n"
        "            float tr = (floor(v_pal_id + 0.5) + 0.5) / 4096.0;\n"
        "            float ti = (idx + 0.5) / 256.0;\n"
        "            spr_rgb = texture(u_palette, vec2(ti, tr)).rgb;\n"
        "        }\n"
        "        spr_a = 1.0;\n"
        "    }\n"
        "\n"
        "    vec4 color;\n"
        "    if (v_spr_type > 1.5) {\n"
        "        if (v_mode == 7.0) color = vec4(vec3(v_shadow), 1.0);\n"
        "        else color = vec4(1.0, 1.0, 1.0, 1.0);\n"
        "    } else if (v_mode == 3.0) {\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        color = vec4(vec3(v_shadow), 1.0);\n"
        "    } else if (v_mode == 4.0) {\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        color = vec4(vec3(v_bright), 1.0);\n"
        "    } else if (v_mode == 5.0) {\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        color = vec4(0.0, 0.0, 0.0, 1.0);\n"
        "    } else if (v_mode == 6.0) {\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        color = vec4(1.0, 1.0, 1.0, 1.0);\n"
        "    } else if (v_spr_type > 0.5) {\n"
        "        // 16-bit normal: premultiplied alpha blit (CPU BlitRle16).\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        color = vec4(spr_rgb, spr_a);\n"
        "    } else {\n"
        "        // 8-bit normal: transparent only on OP_SKIP_PIXELS mask.\n"
        "        if (spr_opaque < 0.5) discard;\n"
        "        vec3 rgb = spr_rgb;\n"
        "        if (v_mode == 1.0)      rgb *= v_shadow;\n"
        "        else if (v_mode == 2.0) rgb *= v_bright;\n"
        "        color = vec4(rgb, 1.0);\n"
        "    }\n"
        "    color.rgb *= v_color.rgb;\n"
        "    if (v_spr_type > 1.5 || !(v_spr_type > 0.5 && v_mode < 3.0)) {\n"
        "        color.a *= v_color.a;\n"
        "    }\n"
        "    fragColor = color;\n"
        "}\n";

    GLuint vs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
    OpenGL3::glShaderSource_(vs, 1, &kVert, nullptr);
    OpenGL3::glCompileShader_(vs);
    GLint ok = 0;
    OpenGL3::glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(vs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetShaderInfoLog_(vs, len, nullptr, log.data());
        log_format("[SpriteGL3] VS compile:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(vs);
        return 0;
    }

    GLuint fs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
    OpenGL3::glShaderSource_(fs, 1, &kFrag, nullptr);
    OpenGL3::glCompileShader_(fs);
    ok = 0;
    OpenGL3::glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(fs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetShaderInfoLog_(fs, len, nullptr, log.data());
        log_format("[SpriteGL3] FS compile:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(vs);
        OpenGL3::glDeleteShader_(fs);
        return 0;
    }

    GLuint prog = OpenGL3::glCreateProgram_();
    OpenGL3::glAttachShader_(prog, vs);
    OpenGL3::glAttachShader_(prog, fs);
    OpenGL3::glLinkProgram_(prog);
    ok = 0;
    OpenGL3::glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
    OpenGL3::glDeleteShader_(vs);
    OpenGL3::glDeleteShader_(fs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetProgramiv_(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetProgramInfoLog_(prog, len, nullptr, log.data());
        log_format("[SpriteGL3] Link:\n%s\n", log.data());
        OpenGL3::glDeleteProgram_(prog);
        return 0;
    }
    return prog;
}

// Raw-RGBA8 путь (Tangar-меню): простая программа "текстура -> экран" с
// опциональным alpha-тестом (ноль-альфа => discard, иначе непрозрачный).
// Юнит-квад задаётся углами 0..1 (a_corner), позиция/размер — униформы в
// экранных координатах (top-down), как в основном шейдере.
GLuint SpriteGL3::CompileRawShaders() {
    if (!OpenGL3::glCreateShader_ || !OpenGL3::glCreateProgram_) return 0;

    static const char* kRawVert =
        "#version 330 core\n"
        "layout(location = 0) in vec2 a_corner;\n" // 0..1 across quad
        "uniform vec2 u_screen;\n"
        "uniform vec2 u_pos;\n"
        "uniform vec2 u_size;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    vec2 sp = u_pos + a_corner * u_size;\n"
        "    float nx = (sp.x / u_screen.x) * 2.0 - 1.0;\n"
        "    float ny = 1.0 - (sp.y / u_screen.y) * 2.0; // top-down screen Y -> NDC\n"
        "    gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
        "    v_uv = a_corner;\n"
        "}\n";

    static const char* kRawFrag =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "uniform sampler2D u_tex;\n"
        "uniform float u_alpha_test;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    vec4 tex = texture(u_tex, v_uv);\n"
        "    if (u_alpha_test > 0.5) {\n"
        "        // PatchImage no_alpha: src_a > 127 => opaque, else transparent.\n"
        "        if (tex.a < 0.5) discard;\n"
        "        fragColor = vec4(tex.rgb, 1.0);\n"
        "    } else {\n"
        "        fragColor = tex;\n"
        "    }\n"
        "}\n";

    GLuint vs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
    OpenGL3::glShaderSource_(vs, 1, &kRawVert, nullptr);
    OpenGL3::glCompileShader_(vs);
    GLint ok = 0;
    OpenGL3::glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(vs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetShaderInfoLog_(vs, len, nullptr, log.data());
        log_format("[SpriteGL3] RawVS compile:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(vs);
        return 0;
    }

    GLuint fs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
    OpenGL3::glShaderSource_(fs, 1, &kRawFrag, nullptr);
    OpenGL3::glCompileShader_(fs);
    ok = 0;
    OpenGL3::glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(fs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetShaderInfoLog_(fs, len, nullptr, log.data());
        log_format("[SpriteGL3] RawFS compile:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(vs);
        OpenGL3::glDeleteShader_(fs);
        return 0;
    }

    GLuint prog = OpenGL3::glCreateProgram_();
    OpenGL3::glAttachShader_(prog, vs);
    OpenGL3::glAttachShader_(prog, fs);
    OpenGL3::glLinkProgram_(prog);
    ok = 0;
    OpenGL3::glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
    OpenGL3::glDeleteShader_(vs);
    OpenGL3::glDeleteShader_(fs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetProgramiv_(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetProgramInfoLog_(prog, len, nullptr, log.data());
        log_format("[SpriteGL3] RawLink:\n%s\n", log.data());
        OpenGL3::glDeleteProgram_(prog);
        return 0;
    }
    return prog;
}

void SpriteGL3::EnsureAtlas16() {
    if (!OpenGL3::glGenTextures_ || !OpenGL3::glBindTexture_ || !OpenGL3::glTexImage2D_ || !OpenGL3::glTexParameteri_) return;
    if (atlas16_tex_ != 0) return;
    OpenGL3::glGenTextures_(1, &atlas16_tex_);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlas16_w_ = MAX_ATLAS_DIM;
    atlas16_h_ = MAX_ATLAS_DIM;
    OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, atlas16_w_, atlas16_h_, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::EnsureAtlas8() {
    if (!OpenGL3::glGenTextures_ || !OpenGL3::glBindTexture_ || !OpenGL3::glTexImage2D_ || !OpenGL3::glTexParameteri_) return;
    if (atlas8_tex_ != 0) return;
    OpenGL3::glGenTextures_(1, &atlas8_tex_);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlas8_w_ = MAX_ATLAS_DIM;
    atlas8_h_ = MAX_ATLAS_DIM;
    OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RG8, atlas8_w_, atlas8_h_, 0,
                  GL_RG, GL_UNSIGNED_BYTE, nullptr);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::EnsurePaletteTex() {
    if (!OpenGL3::glGenTextures_ || !OpenGL3::glBindTexture_ || !OpenGL3::glTexImage2D_ || !OpenGL3::glTexParameteri_) return;
    if (palette_tex_ != 0) return;
    OpenGL3::glGenTextures_(1, &palette_tex_);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // 256 columns x SPRITE_PALETTE_ROWS rows, RGBA8
    OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, 256, SPRITE_PALETTE_ROWS, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::UploadPalette(int32_t palette_id, const uint16_t* rgb565, int32_t count) {
    if (!OpenGL3::glBindTexture_ || !OpenGL3::glTexSubImage2D_ || !OpenGL3::glActiveTexture_) return;
    EnsurePaletteTex();
    if (palette_id < 0 || palette_id >= SPRITE_PALETTE_ROWS) return;
    if (!rgb565 || count <= 0) return;

    // Convert 256 RGB565 -> 256 RGBA8 for this palette row.
    static uint8_t row_data[256 * 4];
    int n = std::min(count, 256);
    for (int i = 0; i < n; i++) {
        uint16_t px = rgb565[i];
        uint32_t r5 = (px >> 11) & 31u;
        uint32_t g6 = (px >> 5)  & 63u;
        uint32_t b5 =  px        & 31u;
        // Expand 5/6/5 -> 8/8/8 (replicate top bits)
        uint32_t r8 = (r5 << 3) | (r5 >> 2);
        uint32_t g8 = (g6 << 2) | (g6 >> 4);
        uint32_t b8 = (b5 << 3) | (b5 >> 2);
        uint32_t a8 = 255u;  // прозрачность задаётся маской атласа, не палитрой
        row_data[i * 4 + 0] = (uint8_t)r8;
        row_data[i * 4 + 1] = (uint8_t)g8;
        row_data[i * 4 + 2] = (uint8_t)b8;
        row_data[i * 4 + 3] = (uint8_t)a8;
    }
    // Fill remaining indices with transparent black.
    for (int i = n; i < 256; i++) {
        row_data[i * 4 + 0] = 0;
        row_data[i * 4 + 1] = 0;
        row_data[i * 4 + 2] = 0;
        row_data[i * 4 + 3] = 0;
    }

    OpenGL3::glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    // Row = palette_id, each texel = one palette index.  y = row.
    OpenGL3::glTexSubImage2D_(GL_TEXTURE_2D, 0, 0, palette_id, 256, 1,
                     GL_RGBA, GL_UNSIGNED_BYTE, row_data);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
}

static uint64_t HashPaletteRow(const uint16_t* rgb565) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 256; i++) {
        h ^= (uint64_t)rgb565[i];
        h *= 1099511628211ull;
    }
    return h;
}

// Выделить строку palette_tex из общего пула (спрайты + текстовые палитры).
// При переполнении переиспользуется строка, не использованная в текущем кадре
// (инстансы прошлых кадров уже отрисованы и на неё не ссылаются).
int32_t SpriteGL3::AllocPaletteRow() {
    if (next_palette_row_ < SPRITE_PALETTE_ROWS) {
        return next_palette_row_++;
    }
    for (auto it2 = palette_rows_.begin(); it2 != palette_rows_.end(); ++it2) {
        if (it2->second.last_frame != frame_id_) {
            int32_t row = it2->second.row;
            palette_rows_.erase(it2);
            return row;
        }
    }
    // Патологический случай (>SPRITE_PALETTE_ROWS палитр за кадр):
    // перезаписываем последнюю строку.
    int32_t row = SPRITE_PALETTE_ROWS - 1;
    for (auto it2 = palette_rows_.begin(); it2 != palette_rows_.end(); ++it2) {
        if (it2->second.row == row) {
            palette_rows_.erase(it2);
            break;
        }
    }
    return row;
}

int32_t SpriteGL3::RegisterPalette(CGamePalette* palette, int32_t light_idx) {
    if (!palette || !palette->colors || palette->count == 0) return -1;
    // light_idx приходит из tile_light/параметров отрисовки; у палитр с
    // маленьким count (например item-палитры, count=1) он может выйти за
    // пределы blocks => GetPalette() прочитал бы память за массивом.
    if (light_idx < 0) light_idx = 0;
    if (light_idx >= (int32_t)palette->count) light_idx = (int32_t)palette->count - 1;
    const uint16_t* rgb565 = palette->GetPalette(light_idx);
    if (!rgb565) return -1;

    PaletteKey key{palette, light_idx, HashPaletteRow(rgb565)};
    auto it = palette_rows_.find(key);
    if (it != palette_rows_.end()) {
        it->second.last_frame = frame_id_;
        return it->second.row;
    }

    int32_t row = AllocPaletteRow();
    palette_rows_.emplace(key, PaletteEntry{row, frame_id_});
    UploadPalette(row, rgb565, 256);
    return row;
}

// Текстовая палитра: сырой массив 16 RGB565 (clr в CGameFont::DrawTxt).
// Ключ — (указатель на массив, hash 16 цветов); light = -1 отличает текстовые
// ключи от спрайтовых (у RegisterPalette light всегда >= 0).
static uint64_t HashTextPalette(const uint16_t* clr16) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 16; i++) {
        h ^= (uint64_t)clr16[i];
        h *= 1099511628211ull;
    }
    return h;
}

int32_t SpriteGL3::RegisterTextPalette(const uint16_t* clr16) {
    if (!clr16) return -1;
    PaletteKey key{(const CGamePalette*)clr16, -1, HashTextPalette(clr16)};
    auto it = palette_rows_.find(key);
    if (it != palette_rows_.end()) {
        it->second.last_frame = frame_id_;
        return it->second.row;
    }
    int32_t row = AllocPaletteRow();
    palette_rows_.emplace(key, PaletteEntry{row, frame_id_});
    UploadPalette(row, clr16, 16);
    return row;
}

bool SpriteGL3::Init() {
    if (initialized_) return true;

    if (!OpenGL3::glBindFramebuffer_ || !OpenGL3::glCreateProgram_ || !OpenGL3::glGenTextures_ ||
        !OpenGL3::glGenVertexArrays_ || !OpenGL3::glGenBuffers_ || !OpenGL3::glDrawArraysInstanced_) {
        return false;
    }

    program_ = CompileShaders();
    if (program_ == 0) return false;

    // Get uniform locations.
    u_atlas16_ = OpenGL3::glGetUniformLocation_(program_, "u_atlas16");
    u_atlas8_  = OpenGL3::glGetUniformLocation_(program_, "u_atlas8");
    u_palette_ = OpenGL3::glGetUniformLocation_(program_, "u_palette");
    u_screen_  = OpenGL3::glGetUniformLocation_(program_, "u_screen");

    // ---------- Quad VAO ----------
    float quad[] = {
        // pos        uv
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };
    OpenGL3::glGenVertexArrays_(1, &vao_);
    OpenGL3::glBindVertexArray_(vao_);

    OpenGL3::glGenBuffers_(1, &vbo_quad_);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, vbo_quad_);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    OpenGL3::glEnableVertexAttribArray_(0);
    OpenGL3::glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    OpenGL3::glEnableVertexAttribArray_(1);
    OpenGL3::glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    OpenGL3::glVertexAttribDivisor_(0, 0);
    OpenGL3::glVertexAttribDivisor_(1, 0);

    OpenGL3::glGenBuffers_(1, &vbo_inst_);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, vbo_inst_);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, 4096 * sizeof(SpriteInstance), nullptr, GL_STREAM_DRAW);
    const size_t stride = sizeof(SpriteInstance);
    // location 2: i_pos (vec2)
    OpenGL3::glEnableVertexAttribArray_(2);
    OpenGL3::glVertexAttribPointer_(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, x)));
    OpenGL3::glVertexAttribDivisor_(2, 1);
    // location 3: i_size (vec2)
    OpenGL3::glEnableVertexAttribArray_(3);
    OpenGL3::glVertexAttribPointer_(3, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, w)));
    OpenGL3::glVertexAttribDivisor_(3, 1);
    // location 4: i_uv (vec4)
    OpenGL3::glEnableVertexAttribArray_(4);
    OpenGL3::glVertexAttribPointer_(4, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, u0)));
    OpenGL3::glVertexAttribDivisor_(4, 1);
    // location 5: i_color (vec4)
    OpenGL3::glEnableVertexAttribArray_(5);
    OpenGL3::glVertexAttribPointer_(5, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, r)));
    OpenGL3::glVertexAttribDivisor_(5, 1);
    // location 6: i_shadow
    OpenGL3::glEnableVertexAttribArray_(6);
    OpenGL3::glVertexAttribPointer_(6, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, shadow_level)));
    OpenGL3::glVertexAttribDivisor_(6, 1);
    // location 7: i_bright
    OpenGL3::glEnableVertexAttribArray_(7);
    OpenGL3::glVertexAttribPointer_(7, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, bright_level)));
    OpenGL3::glVertexAttribDivisor_(7, 1);
    // location 8: i_mode
    OpenGL3::glEnableVertexAttribArray_(8);
    OpenGL3::glVertexAttribPointer_(8, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, mode)));
    OpenGL3::glVertexAttribDivisor_(8, 1);
    // location 9: i_blend
    OpenGL3::glEnableVertexAttribArray_(9);
    OpenGL3::glVertexAttribPointer_(9, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, blend_mode)));
    OpenGL3::glVertexAttribDivisor_(9, 1);
    // location 10: i_spr_type
    OpenGL3::glEnableVertexAttribArray_(10);
    OpenGL3::glVertexAttribPointer_(10, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, sprite_type)));
    OpenGL3::glVertexAttribDivisor_(10, 1);
    // location 11: i_pal_id
    OpenGL3::glEnableVertexAttribArray_(11);
    OpenGL3::glVertexAttribPointer_(11, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, palette_id)));
    OpenGL3::glVertexAttribDivisor_(11, 1);
    // location 12: i_tilt
    OpenGL3::glEnableVertexAttribArray_(12);
    OpenGL3::glVertexAttribPointer_(12, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, tilt)));
    OpenGL3::glVertexAttribDivisor_(12, 1);

    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, 0);

    // Create empty atlases + palette texture (lazily, but ensure objects exist).
    EnsureAtlas16();
    EnsureAtlas8();
    EnsurePaletteTex();

    // ---------- Raw-RGBA8 путь (Tangar-меню) ----------
    raw_program_ = CompileRawShaders();
    if (raw_program_ != 0) {
        u_raw_screen_   = OpenGL3::glGetUniformLocation_(raw_program_, "u_screen");
        u_raw_pos_      = OpenGL3::glGetUniformLocation_(raw_program_, "u_pos");
        u_raw_size_     = OpenGL3::glGetUniformLocation_(raw_program_, "u_size");
        u_raw_tex_      = OpenGL3::glGetUniformLocation_(raw_program_, "u_tex");
        u_raw_alpha_test_ = OpenGL3::glGetUniformLocation_(raw_program_, "u_alpha_test");

        // Юнит-квад: углы 0..1 (TRIANGLE_STRIP: TL, TR, BL, BR).
        static const float raw_quad[] = {
            0.0f, 0.0f,
            1.0f, 0.0f,
            0.0f, 1.0f,
            1.0f, 1.0f,
        };
        OpenGL3::glGenVertexArrays_(1, &raw_vao_);
        OpenGL3::glBindVertexArray_(raw_vao_);
        OpenGL3::glGenBuffers_(1, &raw_vbo_);
        OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, raw_vbo_);
        OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(raw_quad), raw_quad, GL_STATIC_DRAW);
        OpenGL3::glEnableVertexAttribArray_(0);
        OpenGL3::glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
        OpenGL3::glBindVertexArray_(0);
        OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, 0);
    }

    initialized_ = true;
    return true;
}

void SpriteGL3::Shutdown() {
    instances_.clear();
    ClearDecodedCache();
    palette_rows_.clear();
    next_palette_row_ = 0;

    if (initialized_) {
        if (vao_) { OpenGL3::glDeleteVertexArrays_(1, &vao_); vao_ = 0; }
        if (vbo_quad_) { OpenGL3::glDeleteBuffers_(1, &vbo_quad_); vbo_quad_ = 0; }
        if (vbo_inst_) { OpenGL3::glDeleteBuffers_(1, &vbo_inst_); vbo_inst_ = 0; }
        if (program_) { OpenGL3::glDeleteProgram_(program_); program_ = 0; }
        if (atlas16_tex_) { OpenGL3::glDeleteTextures_(1, &atlas16_tex_); atlas16_tex_ = 0; }
        if (atlas8_tex_)  { OpenGL3::glDeleteTextures_(1, &atlas8_tex_);  atlas8_tex_  = 0; }
        if (palette_tex_) { OpenGL3::glDeleteTextures_(1, &palette_tex_); palette_tex_ = 0; }
        if (raw_vao_) { OpenGL3::glDeleteVertexArrays_(1, &raw_vao_); raw_vao_ = 0; }
        if (raw_vbo_) { OpenGL3::glDeleteBuffers_(1, &raw_vbo_); raw_vbo_ = 0; }
        if (raw_program_) { OpenGL3::glDeleteProgram_(raw_program_); raw_program_ = 0; }
        for (size_t i = 0; i < rgba_tex_cache_.size(); i++) {
            if (rgba_tex_cache_[i].tex != 0) {
                OpenGL3::glDeleteTextures_(1, &rgba_tex_cache_[i].tex);
            }
        }
        rgba_tex_cache_.clear();
        for (size_t i = 0; i < stream_tex_cache_.size(); i++) {
            if (stream_tex_cache_[i].tex != 0) {
                OpenGL3::glDeleteTextures_(1, &stream_tex_cache_[i].tex);
            }
        }
        stream_tex_cache_.clear();
        initialized_ = false;
    }
    atlas16_w_ = atlas16_h_ = 0;
    atlas8_w_ = atlas8_h_ = 0;
    atlas16_cursor_x_ = atlas16_cursor_y_ = atlas16_row_h_ = 0;
    atlas8_cursor_x_ = atlas8_cursor_y_ = atlas8_row_h_ = 0;
    free_slots_8_.clear();
    free_slots_16_.clear();
}

void SpriteGL3::ClearDecodedCache() {
    decoded_cache_8_.clear();
    decoded_cache_16_.clear();
    decoded_cache_font8_.clear();
    decoded_cache_bmp256_.clear();
}

// ---------------------------------------------------------------------------
// RLE8 decode -> palette indices (R8)
// ---------------------------------------------------------------------------
SpriteGL3::DecodedFrame8 SpriteGL3::DecodeRle8ToIndex(CSprite256* spr, int32_t frame) {
    DecodedFrame8 out;
    if (!spr || !spr->frames) return out;
    if (frame < 0 || (uint32_t)frame >= spr->frames_count) {
        static int32_t warn8 = 0;
        if (warn8 < 16) {
            warn8++;
            log_format("[SpriteGL3] RLE8 bad frame %d (frames_count=%u) spr=%p\n",
                    frame, (unsigned)spr->frames_count, (void*)spr);
        }
        return out;
    }

    SpriteFrame* frm = ((SpriteFrame**)spr->frames)[frame];
    if (!frm || frm->width == 0 || frm->height == 0 || frm->datasize == 0) return out;

    out.width = (int32_t)frm->width;
    out.height = (int32_t)frm->height;
    // RG interleaved: R = palette index, G = 255 for OP_PIXELS (0 = skipped).
    out.idx.assign((size_t)out.width * (size_t)out.height * 2u, 0);

    const uint8_t* src = frm->data;
    const uint8_t* src_end = frm->data + frm->datasize;
    int32_t xx = 0;
    int32_t yy = 0;
    const int32_t line_end = out.width;
    const int32_t width = out.width;

    while (yy < out.height && src < src_end) {
        const Rle8Cmd cmd = *src++;
        const uint8_t count = cmd.count;

        if (cmd.op == Rle8Cmd::OP_PIXELS) {
            for (int i = 0; i < count && src < src_end; i++) {
                if (xx < line_end && yy < out.height) {
                    size_t off = ((size_t)yy * (size_t)width + (size_t)xx) * 2u;
                    out.idx[off + 0] = *src;
                    out.idx[off + 1] = 255;
                }
                src++;
                xx++;
            }
        } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
            yy += count;
            if (yy >= out.height) break;
        } else { // OP_SKIP_PIXELS
            xx += count;
        }

        if (xx >= line_end) {
            yy++;
            xx = 0;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// RLE4 decode (CSpriteFont16 glyphs) -> atlas8 index+mask.
//   OP_PIXELS: каждый байт = 1..2 пикселя (младший ниббл, затем старший).
//   Старший ниббл 0 — терминатор рана (как в CPU BlitRle4). Индекс 0 — обычный
//   цвет (прозрачность только через OP_SKIP_PIXELS => маска 0).
// ---------------------------------------------------------------------------
SpriteGL3::DecodedFrame8 SpriteGL3::DecodeRle4ToIndex(CSprite16* spr, int32_t frame) {
    DecodedFrame8 out;
    if (!spr || !spr->frames) return out;
    if (frame < 0 || (uint32_t)frame >= spr->frames_count) {
        static int32_t warnf = 0;
        if (warnf < 16) {
            warnf++;
            log_format("[SpriteGL3] RLE4 bad frame %d (frames_count=%u) spr=%p\n",
                    frame, (unsigned)spr->frames_count, (void*)spr);
        }
        return out;
    }

    SpriteFrame* frm = ((SpriteFrame**)spr->frames)[frame];
    if (!frm || frm->width == 0 || frm->height == 0 || frm->datasize == 0) return out;

    out.width = (int32_t)frm->width;
    out.height = (int32_t)frm->height;
    out.idx.assign((size_t)out.width * (size_t)out.height * 2u, 0);

    const uint8_t* src = frm->data;
    const uint8_t* src_end = frm->data + frm->datasize;
    int32_t xx = 0;
    int32_t yy = 0;
    const int32_t line_end = out.width;
    const int32_t width = out.width;

    while (yy < out.height && src < src_end) {
        const Rle8Cmd cmd = *src++;
        const uint8_t count = cmd.count;

        if (cmd.op == Rle8Cmd::OP_PIXELS) {
            for (int i = count; i > 0 && src < src_end; i--) {
                const uint8_t bb = *src++;
                if (xx < line_end && yy < out.height) {
                    size_t off = ((size_t)yy * (size_t)width + (size_t)xx) * 2u;
                    out.idx[off + 0] = (uint8_t)(bb & 0xFu);
                    out.idx[off + 1] = 255;
                }
                xx++;
                const uint8_t hi = (uint8_t)(bb >> 4);
                if (hi == 0) break;
                if (xx < line_end && yy < out.height) {
                    size_t off = ((size_t)yy * (size_t)width + (size_t)xx) * 2u;
                    out.idx[off + 0] = hi;
                    out.idx[off + 1] = 255;
                }
                xx++;
            }
        } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
            yy += count;
            if (yy >= out.height) break;
        } else { // OP_SKIP_PIXELS
            xx += count;
        }

        if (xx >= line_end) {
            yy++;
            xx = 0;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// RLE16 decode -> packed RGB565 + alpha_level/opaque
//   clut16: base pointer CGamePalette::GetPalette(0).  Как в CPU BlitRle16
//   цвет берётся по clut_index = (alpha_level<<8)|color_index: для mode4
//   палитры это premultiplied base*(alpha_level+1)/16.
//   В шейдере a = (alpha_level+1)/16, blend ONE/ONE_MINUS_SRC_ALPHA.
// ---------------------------------------------------------------------------
SpriteGL3::DecodedFrame16 SpriteGL3::DecodeRle16ToRgba(CGameBitmap* spr, int32_t frame,
                                                       const uint16_t* clut16,
                                                       uint32_t clut_entries) {
    DecodedFrame16 out;
    if (!spr || !spr->frames) return out;
    if (frame < 0 || (uint32_t)frame >= spr->frames_count) {
        static int32_t warn16 = 0;
        if (warn16 < 16) {
            warn16++;
            log_format("[SpriteGL3] RLE16 bad frame %d (frames_count=%u) spr=%p\n",
                    frame, (unsigned)spr->frames_count, (void*)spr);
        }
        return out;
    }

    SpriteFrame* frm = ((SpriteFrame**)spr->frames)[frame];
    if (!frm || frm->width == 0 || frm->height == 0) return out;

    out.width = (int32_t)frm->width;
    out.height = (int32_t)frm->height;
    // Packed RGBA8: [RGB565 lo, RGB565 hi, (alpha_level<<1)|opaque, 255].
    out.rgba.assign((size_t)out.width * (size_t)out.height * 4u, 0);

    const uint16_t* src = reinterpret_cast<const uint16_t*>(frm->data);
    const uint16_t* src_end = src + (frm->datasize / sizeof(uint16_t));

    int32_t xx = 0;
    int32_t yy = 0;
    const int32_t line_end = out.width;

    while (yy < out.height && src < src_end) {
        const Rle16Cmd cmd = *src++;
        const uint16_t count = cmd.count;

        if (cmd.op == Rle16Cmd::OP_PIXELS) {
            for (uint16_t i = 0; i < count && src < src_end; i++) {
                const Rle16Pixel px = *src++;
                if (xx < line_end && yy < out.height) {
                    const uint16_t clr565 = (clut16 && px.clut_index < clut_entries)
                        ? clut16[px.clut_index] : 0u;
                    // Смещение считается от начала буфера: yy*width + xx.
                    size_t off = ((size_t)yy * (size_t)out.width + (size_t)xx) * 4u;
                    out.rgba[off + 0] = (uint8_t)(clr565 & 0xFFu);
                    out.rgba[off + 1] = (uint8_t)(clr565 >> 8);
                    out.rgba[off + 2] = (uint8_t)(((px.alpha_level & 0xFu) << 1) | 1u);
                    out.rgba[off + 3] = 255;
                }
                xx++;
            }
        } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
            yy += count;
            if (yy >= out.height) break;
        } else { // OP_SKIP_PIXELS
            xx += count;
        }

        if (xx >= line_end) {
            yy++;
            xx = 0;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Free-slot helpers (перераспределение атласов)
// ---------------------------------------------------------------------------
void SpriteGL3::AddFreeSlot8(const AtlasFreeRect& r) {
    if (r.w <= 0 || r.h <= 0) return;
    // Склеиваем со смежными свободными прямоугольниками (та же полоса),
    // чтобы уменьшить фрагментацию атласа.
    AtlasFreeRect cur = r;
    bool merged = true;
    while (merged) {
        merged = false;
        for (size_t i = 0; i < free_slots_8_.size(); ++i) {
            const AtlasFreeRect& o = free_slots_8_[i];
            if (o.y == cur.y && o.h == cur.h &&
                (o.x + o.w == cur.x || cur.x + cur.w == o.x)) {
                cur = AtlasFreeRect{std::min(o.x, cur.x), cur.y, o.w + cur.w, cur.h};
                free_slots_8_[i] = free_slots_8_.back();
                free_slots_8_.pop_back();
                merged = true;
                break;
            }
            if (o.x == cur.x && o.w == cur.w &&
                (o.y + o.h == cur.y || cur.y + cur.h == o.y)) {
                cur = AtlasFreeRect{cur.x, std::min(o.y, cur.y), cur.w, o.h + cur.h};
                free_slots_8_[i] = free_slots_8_.back();
                free_slots_8_.pop_back();
                merged = true;
                break;
            }
        }
    }
    free_slots_8_.push_back(cur);
}

void SpriteGL3::AddFreeSlot16(const AtlasFreeRect& r) {
    if (r.w <= 0 || r.h <= 0) return;
    AtlasFreeRect cur = r;
    bool merged = true;
    while (merged) {
        merged = false;
        for (size_t i = 0; i < free_slots_16_.size(); ++i) {
            const AtlasFreeRect& o = free_slots_16_[i];
            if (o.y == cur.y && o.h == cur.h &&
                (o.x + o.w == cur.x || cur.x + cur.w == o.x)) {
                cur = AtlasFreeRect{std::min(o.x, cur.x), cur.y, o.w + cur.w, cur.h};
                free_slots_16_[i] = free_slots_16_.back();
                free_slots_16_.pop_back();
                merged = true;
                break;
            }
            if (o.x == cur.x && o.w == cur.w &&
                (o.y + o.h == cur.y || cur.y + cur.h == o.y)) {
                cur = AtlasFreeRect{cur.x, std::min(o.y, cur.y), cur.w, o.h + cur.h};
                free_slots_16_[i] = free_slots_16_.back();
                free_slots_16_.pop_back();
                merged = true;
                break;
            }
        }
    }
    free_slots_16_.push_back(cur);
}

bool SpriteGL3::TakeFreeSlot8(int32_t w, int32_t h, int32_t& x, int32_t& y) {
    // Best-fit: выбираем минимальный по площади подходящий слот.
    int best = -1;
    int64_t best_area = 0;
    for (int i = 0; i < (int)free_slots_8_.size(); ++i) {
        const AtlasFreeRect& r = free_slots_8_[i];
        if (r.w >= w && r.h >= h) {
            int64_t area = (int64_t)r.w * (int64_t)r.h;
            if (best < 0 || area < best_area) {
                best = i;
                best_area = area;
            }
        }
    }
    if (best < 0) return false;
    AtlasFreeRect r = free_slots_8_[best];
    free_slots_8_[best] = free_slots_8_.back();
    free_slots_8_.pop_back();
    x = r.x;
    y = r.y;
    // Guillotine-разбиение остатка: не теряем свободное место.
    if (r.w > w) AddFreeSlot8(AtlasFreeRect{r.x + w, r.y, r.w - w, r.h});
    if (r.h > h) AddFreeSlot8(AtlasFreeRect{r.x, r.y + h, w, r.h - h});
    return true;
}

bool SpriteGL3::TakeFreeSlot16(int32_t w, int32_t h, int32_t& x, int32_t& y) {
    int best = -1;
    int64_t best_area = 0;
    for (int i = 0; i < (int)free_slots_16_.size(); ++i) {
        const AtlasFreeRect& r = free_slots_16_[i];
        if (r.w >= w && r.h >= h) {
            int64_t area = (int64_t)r.w * (int64_t)r.h;
            if (best < 0 || area < best_area) {
                best = i;
                best_area = area;
            }
        }
    }
    if (best < 0) return false;
    AtlasFreeRect r = free_slots_16_[best];
    free_slots_16_[best] = free_slots_16_.back();
    free_slots_16_.pop_back();
    x = r.x;
    y = r.y;
    if (r.w > w) AddFreeSlot16(AtlasFreeRect{r.x + w, r.y, r.w - w, r.h});
    if (r.h > h) AddFreeSlot16(AtlasFreeRect{r.x, r.y + h, w, r.h - h});
    return true;
}

// ---------------------------------------------------------------------------
// Atlas upload helpers
// ---------------------------------------------------------------------------
void SpriteGL3::UploadFrame8ToAtlas(const DecodedFrame8& fr, int32_t* out_x,
                                    int32_t* out_y, int32_t* out_w,
                                    int32_t* out_h) {
    EnsureAtlas8();
    if (fr.width <= 0 || fr.height <= 0 || fr.idx.empty()) {
        *out_x = *out_y = *out_w = *out_h = 0;
        return;
    }

    // Перераспределение: сначала попробовать свободный слот (перенесённый
    // из уже инвалидированного кэша кадра).
    int32_t px = 0, py = 0;
    bool by_free = TakeFreeSlot8(fr.width, fr.height, px, py);
    if (!by_free) {
        // Linear packing: New row if doesn't fit.
        if (atlas8_cursor_x_ + fr.width > MAX_ATLAS_DIM) {
            atlas8_cursor_x_ = 0;
            atlas8_cursor_y_ += atlas8_row_h_;
            atlas8_row_h_ = 0;
        }
        if (atlas8_cursor_y_ + fr.height > MAX_ATLAS_DIM) {
            // Атлас переполнен: сначала дорисовать уже поставленные в очередь
            // инстансы (они ссылаются на текущее содержимое атласа), затем
            // сбросить кэш и начать упаковку заново.
            EndFrame();
            ClearDecodedCache();
            // Полный сброс атласа: линейный курсор начинается с (0,0), поэтому
            // старые free-slot'ы больше не валидны и обязаны быть забыты
            // (иначе они перекроют свежие линейные аллокации).
            free_slots_8_.clear();
            atlas8_cursor_x_ = 0;
            atlas8_cursor_y_ = 0;
            atlas8_row_h_ = 0;
        }
        px = atlas8_cursor_x_;
        py = atlas8_cursor_y_;
    }

    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    OpenGL3::glTexSubImage2D_(GL_TEXTURE_2D, 0, px, py,
                     fr.width, fr.height, GL_RG, GL_UNSIGNED_BYTE, fr.idx.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);

    *out_x = px;
    *out_y = py;
    *out_w = fr.width;
    *out_h = fr.height;

    // Линейный курсор двигается ТОЛЬКО при линейной аллокации. При
    // использовании free-slot'а (это дыра внутри уже выделенной курсором
    // области) курсор трогать нельзя: иначе он сдвинется назад/в сторону
    // и последующие аллокации перезапишут живые кэшированные кадры.
    if (!by_free) {
        atlas8_cursor_x_ = px + fr.width;
        atlas8_row_h_ = std::max(atlas8_row_h_, fr.height);
    }
}

void SpriteGL3::UploadFrame16ToAtlas(const DecodedFrame16& fr, int32_t* out_x,
                                     int32_t* out_y, int32_t* out_w,
                                     int32_t* out_h) {
    EnsureAtlas16();
    if (fr.width <= 0 || fr.height <= 0 || fr.rgba.empty()) {
        *out_x = *out_y = *out_w = *out_h = 0;
        return;
    }

    // Перераспределение: сначала попробовать свободный слот.
    int32_t px = 0, py = 0;
    bool by_free = TakeFreeSlot16(fr.width, fr.height, px, py);
    if (!by_free) {
        if (atlas16_cursor_x_ + fr.width > MAX_ATLAS_DIM) {
            atlas16_cursor_x_ = 0;
            atlas16_cursor_y_ += atlas16_row_h_;
            atlas16_row_h_ = 0;
        }
        if (atlas16_cursor_y_ + fr.height > MAX_ATLAS_DIM) {
            // См. комментарий в UploadFrame8ToAtlas: не перезаписывать слоты,
            // на которые ещё ссылаются инстансы текущего кадра.
            EndFrame();
            ClearDecodedCache();
            // См. комментарий в UploadFrame8ToAtlas: полный сброс — забываем
            // старые free-slot'ы, чтобы они не перекрыли новые аллокации.
            free_slots_16_.clear();
            atlas16_cursor_x_ = 0;
            atlas16_cursor_y_ = 0;
            atlas16_row_h_ = 0;
        }
        px = atlas16_cursor_x_;
        py = atlas16_cursor_y_;
    }

    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    OpenGL3::glTexSubImage2D_(GL_TEXTURE_2D, 0, px, py,
                     fr.width, fr.height, GL_RGBA, GL_UNSIGNED_BYTE, fr.rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);

    *out_x = px;
    *out_y = py;
    *out_w = fr.width;
    *out_h = fr.height;

    // Линейный курсор не двигаем при использовании free-slot'а.
    if (!by_free) {
        atlas16_cursor_x_ = px + fr.width;
        atlas16_row_h_ = std::max(atlas16_row_h_, fr.height);
    }
}

// ---------------------------------------------------------------------------
// Clip-aware instance push
// ---------------------------------------------------------------------------
// В terrain-слое clip_active_ = false: инстанс добавляется как раньше (без
// клипа). В GUI-слое (RenderScope(Gui)) clip_ = g_clipRect, и каждый инстанс
// клипается точно так же, как на CPU (Blit*): отбрасывается целиком вне clip_,
// иначе сдвигается + пересчитываются UV, чтобы видимая часть fell-в-атлас
// совпала с видимой частью экрана. Это критично для паритета: фон окна
// (DrawBackground) рисуется с clip = rect-ребёнка, иначе он перекрывал бы
// ранее нарисованные элементы.
void SpriteGL3::PushInstance(const SpriteInstance& inst) {
    if (!clip_active_) {
        instances_.push_back(inst);
        return;
    }

    // Clip читается СВЕЖЕ на каждый инстанс: g_clipRect меняется в течение
    // кадра (DrawBackground ставит/восстанавливает его вокруг каждого ребёнка),
    // поэтому кэш из BeginLayer не подходит. Это даёт точный паритет с CPU,
    // где каждый Blit* читает g_clipRect заново.
    Rect clip;
    GetClipRect(&clip);

    // Инстанс в экранных координатах: [x, x+w) x [y, y+h).
    const float x0 = inst.x;
    const float y0 = inst.y;
    const float x1 = inst.x + inst.w;
    const float y1 = inst.y + inst.h;

    // Пересечение с clip_.
    const float cx0 = (float)clip.left;
    const float cy0 = (float)clip.top;
    const float cx1 = (float)clip.right;
    const float cy1 = (float)clip.bottom;

    const float ix0 = (x0 > cx0) ? x0 : cx0;
    const float iy0 = (y0 > cy0) ? y0 : cy0;
    const float ix1 = (x1 < cx1) ? x1 : cx1;
    const float iy1 = (y1 < cy1) ? y1 : cy1;

    if (ix1 <= ix0 || iy1 <= iy0) {
        return; // целиком вне clip_
    }

    SpriteInstance out = inst;

    // Смещение позиции: левый-верхний угол видимой части.
    out.x = ix0;
    out.y = iy0;
    out.w = ix1 - ix0;
    out.h = iy1 - iy0;

    // UV: линейно по (wh.x, wh.y) в вершинном шейдере. Доля видимой части в
    // исходном инстансе:
    const float fx0 = (x1 > x0) ? (ix0 - x0) / (x1 - x0) : 0.0f;
    const float fx1 = (x1 > x0) ? (ix1 - x0) / (x1 - x0) : 1.0f;
    const float fy0 = (y1 > y0) ? (iy0 - y0) / (y1 - y0) : 0.0f;
    const float fy1 = (y1 > y0) ? (iy1 - y0) / (y1 - y0) : 1.0f;

    out.u0 = inst.u0 + (inst.u1 - inst.u0) * fx0;
    out.u1 = inst.u0 + (inst.u1 - inst.u0) * fx1;
    out.v0 = inst.v0 + (inst.v1 - inst.v0) * fy0;
    out.v1 = inst.v0 + (inst.v1 - inst.v0) * fy1;

    instances_.push_back(out);
}

// ---------------------------------------------------------------------------
// Draw entry points
// ---------------------------------------------------------------------------
void SpriteGL3::DrawSprite(int32_t x, int32_t y, int32_t frame,
                           CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                           bool flipX, float alpha) {
    if (!sprite) return;

    // Determine sprite type via RTTI.  CA16 derives from CSprite256 but its
    // frame data is RLE16, so check it before the 8-bit path.
    CSprite16* spr16 = dynamic_cast<CSprite16*>(sprite);
    CA16* ca16 = dynamic_cast<CA16*>(sprite);
    CSprite256* spr8 = dynamic_cast<CSprite256*>(sprite);
    const bool is16 = (spr16 != nullptr || ca16 != nullptr);
    if (!is16 && !spr8) return;  // unsupported bitmap type

    if (is16) {
        // CPU CA16::Draw uses the bitmap's own palette.GetPalette(0) (unless
        // an explicit pointer is passed); palette blocks select brightness by
        // alpha_level, so world 'light' is not used.
        CGamePalette* pal = palette ? palette : &sprite->palette;
        const uint16_t* clut = pal ? pal->GetPalette(0) : nullptr;
        if (!clut) {
            pal = &sprite->palette;
            clut = pal->GetPalette(0);
        }
        if (!clut) return;
        uint32_t clut_entries = (pal && pal->count > 0) ? pal->count * 256u : 0u;

        DecodedKey16 key{sprite, clut, frame};
        auto it = decoded_cache_16_.find(key);
        DecodedEntry16* entry = nullptr;
        if (it == decoded_cache_16_.end()) {
            DecodedFrame16 fr = DecodeRle16ToRgba(sprite, frame, clut, clut_entries);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame16ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_16_.emplace(key, DecodedEntry16{ax, ay, aw, ah});
            entry = &it2->second;
        } else {
            entry = &it->second;
        }

        float u0 = (float)entry->atlas_x / (float)atlas16_w_;
        float v0 = (float)entry->atlas_y / (float)atlas16_h_;
        float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas16_w_;
        float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas16_h_;
        if (flipX) { std::swap(u0, u1); }

        SpriteInstance inst;
        inst.x = (float)x; inst.y = (float)y;
        inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
        inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
        inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_NORMAL;
        inst.blend_mode = (float)SPRITE_BLEND_PREMULT;
        inst.sprite_type = (float)SPRITE_16BIT_RGBA;
        inst.palette_id = 0.0f;
        inst.tilt = 0.0f;
        PushInstance(inst);
    } else {
        // spr8 is guaranteed non-null here
        int32_t pal_row = palette ? RegisterPalette(palette, light) : -1;
        if (pal_row < 0) {
            pal_row = RegisterPalette(&spr8->palette, light);
        }
        // Нет палитры (colors==null/count==0) — рисовать нечем: иначе
        // шейдер сэмплирует случайную строку palette_tex (мусор/полосы).
        if (pal_row < 0) return;

        DecodedKey8 key{spr8, frame};
        auto it = decoded_cache_8_.find(key);
        DecodedEntry8* entry = nullptr;
        if (it == decoded_cache_8_.end()) {
            DecodedFrame8 fr = DecodeRle8ToIndex(spr8, frame);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_8_.emplace(key, DecodedEntry8{ax, ay, aw, ah});
            entry = &it2->second;
        } else {
            entry = &it->second;
        }

        float u0 = (float)entry->atlas_x / (float)atlas8_w_;
        float v0 = (float)entry->atlas_y / (float)atlas8_h_;
        float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas8_w_;
        float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas8_h_;
        if (flipX) { std::swap(u0, u1); }

        SpriteInstance inst;
        inst.x = (float)x; inst.y = (float)y;
        inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
        inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = alpha;
        inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_NORMAL;
        inst.blend_mode = (float)SPRITE_BLEND_ALPHA;
        inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
        inst.palette_id = (pal_row >= 0) ? (float)pal_row : 0.0f;
        inst.tilt = 0.0f;
        PushInstance(inst);
    }
}

// ---------------------------------------------------------------------------
// Глифы шрифтов (world-space текст: имена, номера групп, урон).
// ---------------------------------------------------------------------------

// CSpriteFont16 (RLE4, CSprite16): декод кадра в atlas8 (индекс 0..15 + маска)
// и инстанс с текстовой палитрой. Непрозрачный блит (CPU BlitRle4): каждый
// OP_PIXELS-пиксель рисуется clr[idx] (индекс 0 — обычный цвет), прозрачны
// только OP_SKIP_PIXELS (маска 0 => discard в шейдере).
void SpriteGL3::DrawGlyph8(int32_t x, int32_t y, int32_t frame, CSprite16* spr,
                           int32_t pal_row) {
    if (!spr || pal_row < 0) return;

    DecodedKeyFont8 key{spr, frame};
    auto it = decoded_cache_font8_.find(key);
    DecodedEntry8* entry = nullptr;
    if (it == decoded_cache_font8_.end()) {
        DecodedFrame8 fr = DecodeRle4ToIndex(spr, frame);
        if (fr.width <= 0 || fr.height <= 0) return;
        int32_t ax, ay, aw, ah;
        UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
        if (aw <= 0) return;
        auto [it2, inserted] = decoded_cache_font8_.emplace(key, DecodedEntry8{ax, ay, aw, ah});
        entry = &it2->second;
    } else {
        entry = &it->second;
    }

    float u0 = (float)entry->atlas_x / (float)atlas8_w_;
    float v0 = (float)entry->atlas_y / (float)atlas8_h_;
    float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas8_w_;
    float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas8_h_;

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
    inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
    inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
    inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)SPRITE_BLEND_ALPHA;
    inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
    inst.palette_id = (float)pal_row;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

// CSpriteFont16a (RLE16, CA16): декод кадра в atlas16 с clut = clr16 (16
// цветов текстовой палитры) и premultiplied инстанс (CPU BlitRle16). У глифов
// alpha_level определяет затемнение dst: dst' = clr[clut] + dst*(15-al)/16,
// что в шейдере = blend ONE/ONE_MINUS_SRC_ALPHA с a=(al+1)/16.
void SpriteGL3::DrawGlyph16(int32_t x, int32_t y, int32_t frame, CA16* spr,
                            const uint16_t* clr16) {
    if (!spr || !clr16) return;

    DecodedKey16 key{spr, clr16, frame};
    auto it = decoded_cache_16_.find(key);
    DecodedEntry16* entry = nullptr;
    if (it == decoded_cache_16_.end()) {
        // RLE16-палитра font4 (CSpriteFont16a) — 16 блоков яркости × 256 = 4096
        // записей; clut_index = (alpha_level << 8) | color_index ∈ [0, 4095].
        // Лимит 16 отклонял все пиксели с alpha_level > 0 (clr565=0) → чёрный
        // текст. 4096 соответствует неограниченному clr[clut_index] на CPU.
        DecodedFrame16 fr = DecodeRle16ToRgba(spr, frame, clr16, 4096u);
        if (fr.width <= 0 || fr.height <= 0) return;
        int32_t ax, ay, aw, ah;
        UploadFrame16ToAtlas(fr, &ax, &ay, &aw, &ah);
        if (aw <= 0) return;
        auto [it2, inserted] = decoded_cache_16_.emplace(key, DecodedEntry16{ax, ay, aw, ah});
        entry = &it2->second;
    } else {
        entry = &it->second;
    }

    float u0 = (float)entry->atlas_x / (float)atlas16_w_;
    float v0 = (float)entry->atlas_y / (float)atlas16_h_;
    float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas16_w_;
    float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas16_h_;

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
    inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
    inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
    inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)SPRITE_BLEND_PREMULT;
    inst.sprite_type = (float)SPRITE_16BIT_RGBA;
    inst.palette_id = 0.0f;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

void SpriteGL3::DrawRect(int32_t x, int32_t y, int32_t w, int32_t h,
                         uint16_t rgb565, float alpha) {
    if (w <= 0 || h <= 0) return;
    uint32_t r5 = (rgb565 >> 11) & 31u;
    uint32_t g6 = (rgb565 >> 5)  & 63u;
    uint32_t b5 =  rgb565        & 31u;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g6 << 2) | (g6 >> 4);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)w; inst.h = (float)h;
    inst.u0 = inst.v0 = inst.u1 = inst.v1 = 0.0f;
    inst.r = (float)r8 / 255.0f;
    inst.g = (float)g8 / 255.0f;
    inst.b = (float)b8 / 255.0f;
    inst.a = alpha;
    inst.shadow_level = 1.0f;
    inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)SPRITE_BLEND_ALPHA;
    inst.sprite_type = (float)SPRITE_SOLID_COLOR;
    inst.palette_id = 0.0f;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

void SpriteGL3::DrawRectAdd(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t rgb565) {
    if (w <= 0 || h <= 0) return;
    uint32_t r5 = (rgb565 >> 11) & 31u;
    uint32_t g6 = (rgb565 >> 5)  & 63u;
    uint32_t b5 =  rgb565        & 31u;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g6 << 2) | (g6 >> 4);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)w; inst.h = (float)h;
    inst.u0 = inst.v0 = inst.u1 = inst.v1 = 0.0f;
    inst.r = (float)r8 / 255.0f;
    inst.g = (float)g8 / 255.0f;
    inst.b = (float)b8 / 255.0f;
    inst.a = 1.0f;
    inst.shadow_level = 1.0f;
    inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)SPRITE_BLEND_ADD;
    inst.sprite_type = (float)SPRITE_SOLID_COLOR;
    inst.palette_id = 0.0f;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

void SpriteGL3::DrawBrightnessRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t level) {
    if (w <= 0 || h <= 0 || level <= 0) return;
    DrawDarkenRect(x, y, w, h, level);
    uint16_t add = (uint16_t)(((((level << 4) - 1) >> (8 - g_RBits)) << g_RBitShift)
                            | ((((level << 4) - 1) >> (8 - g_GBits)) << g_GBitShift)
                            | ((((level << 4) - 1) >> (8 - g_BBits)) << g_BBitShift));
    DrawRectAdd(x, y, w, h, add);
}

void SpriteGL3::DrawDarkenRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t level) {
    if (w <= 0 || h <= 0 || level <= 0) return;
    float shadow_level = (16 - level) / 16.0f;
    if (shadow_level < 0.0f) shadow_level = 0.0f;
    if (shadow_level > 1.0f) shadow_level = 1.0f;

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)w; inst.h = (float)h;
    inst.u0 = inst.v0 = inst.u1 = inst.v1 = 0.0f;
    inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
    inst.shadow_level = shadow_level;
    inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_RECT_SHADOW;
    inst.blend_mode = (float)SPRITE_BLEND_DST_MUL;
    inst.sprite_type = (float)SPRITE_SOLID_COLOR;
    inst.palette_id = 0.0f;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

void SpriteGL3::DrawBmpSubRectMasked(CBmp64* bmp, int32_t x, int32_t y,
                                     int32_t l, int32_t t, int32_t r, int32_t b) {
    DrawBmpSubRectInternal(bmp, x, y, l, t, r, b, true);
}

void SpriteGL3::DrawBmpSubRect(CBmp64* bmp, int32_t x, int32_t y,
                               int32_t l, int32_t t, int32_t r, int32_t b) {
    DrawBmpSubRectInternal(bmp, x, y, l, t, r, b, false);
}

void SpriteGL3::DrawBmpSubRectAdd(CBmp64* bmp, int32_t x, int32_t y,
                                  int32_t l, int32_t t, int32_t r, int32_t b) {
    DrawBmpSubRectInternal(bmp, x, y, l, t, r, b, false, false, true);
}

void SpriteGL3::DrawBmpSubRectRefreshed(CBmp64* bmp, int32_t x, int32_t y,
                                        int32_t l, int32_t t, int32_t r, int32_t b) {
    DrawBmpSubRectInternal(bmp, x, y, l, t, r, b, false, true);
}

void SpriteGL3::InvalidateBmp(CBmp64* bmp) {
    for (auto it = decoded_cache_16_.begin(); it != decoded_cache_16_.end(); ) {
        if (it->first.spr == bmp) {
            AddFreeSlot16(AtlasFreeRect{it->second.atlas_x,
                                         it->second.atlas_y,
                                         it->second.atlas_w,
                                         it->second.atlas_h});
            it = decoded_cache_16_.erase(it);
        } else {
            ++it;
        }
    }
}

void SpriteGL3::InvalidateSprite(CGameBitmap* spr) {
    for (auto it = decoded_cache_8_.begin(); it != decoded_cache_8_.end(); ) {
        if (it->first.spr == spr) {
            AddFreeSlot8(AtlasFreeRect{it->second.atlas_x,
                                        it->second.atlas_y,
                                        it->second.atlas_w,
                                        it->second.atlas_h});
            it = decoded_cache_8_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = decoded_cache_16_.begin(); it != decoded_cache_16_.end(); ) {
        if (it->first.spr == spr) {
            AddFreeSlot16(AtlasFreeRect{it->second.atlas_x,
                                         it->second.atlas_y,
                                         it->second.atlas_w,
                                         it->second.atlas_h});
            it = decoded_cache_16_.erase(it);
        } else {
            ++it;
        }
    }
    if (CBmp256* bmp256 = dynamic_cast<CBmp256*>(spr)) {
        // CBmp256-кадры также грузятся в atlas8.
        auto it = decoded_cache_bmp256_.find(bmp256);
        if (it != decoded_cache_bmp256_.end()) {
            AddFreeSlot8(AtlasFreeRect{it->second.atlas_x,
                                        it->second.atlas_y,
                                        it->second.atlas_w,
                                        it->second.atlas_h});
            decoded_cache_bmp256_.erase(it);
        }
    }
}

SpriteGL3::DecodedFrame8 SpriteGL3::DecodeBmp256ToIndex(CBmp256* bmp) {
    DecodedFrame8 out;
    if (!bmp || !bmp->pdata) return out;
    const BmpFrame* frm = reinterpret_cast<const BmpFrame*>(bmp->pdata);
    const int32_t bw = (int32_t)frm->width;
    const int32_t bh = (int32_t)frm->height;
    if (bw <= 0 || bh <= 0) return out;
    out.width = bw;
    out.height = bh;
    out.idx.assign((size_t)bw * (size_t)bh * 2u, 0);
    // CBmp256 после FlipVertical в конструкторе хранит строки top-down.
    const uint8_t* src = frm->data;
    for (int32_t yy = 0; yy < bh; yy++) {
        for (int32_t xx = 0; xx < bw; xx++) {
            const size_t off = ((size_t)yy * (size_t)bw + (size_t)xx) * 2u;
            out.idx[off + 0] = src[(size_t)yy * (size_t)bw + (size_t)xx];
            out.idx[off + 1] = 255;
        }
    }
    return out;
}

void SpriteGL3::DrawBmp256(CBmp256* bmp, int32_t x, int32_t y,
                           int32_t l, int32_t t, int32_t r, int32_t b,
                           int32_t light, bool additive) {
    if (!bmp || !bmp->pdata) return;
    const BmpFrame* frm = reinterpret_cast<const BmpFrame*>(bmp->pdata);
    const int32_t bw = (int32_t)frm->width;
    const int32_t bh = (int32_t)frm->height;
    if (bw <= 0 || bh <= 0) return;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > bw) r = bw;
    if (b > bh) b = bh;
    const int32_t sw = r - l;
    const int32_t sh = b - t;
    if (sw <= 0 || sh <= 0) return;

    const int32_t pal_row = RegisterPalette(&bmp->palette, light);
    if (pal_row < 0) return;

    auto it = decoded_cache_bmp256_.find(bmp);
    DecodedEntry8* entry = nullptr;
    if (it == decoded_cache_bmp256_.end()) {
        DecodedFrame8 fr = DecodeBmp256ToIndex(bmp);
        if (fr.width <= 0 || fr.height <= 0) return;
        int32_t ax, ay, aw, ah;
        UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
        if (aw <= 0) return;
        auto [it2, inserted] = decoded_cache_bmp256_.emplace(bmp, DecodedEntry8{ax, ay, aw, ah});
        entry = &it2->second;
    } else {
        entry = &it->second;
    }

    const float u0 = (float)(entry->atlas_x + l) / (float)atlas8_w_;
    const float u1 = (float)(entry->atlas_x + l + sw) / (float)atlas8_w_;
    float v0, v1;
    if (!additive) {
        v0 = (float)(entry->atlas_y + t) / (float)atlas8_h_;
        v1 = (float)(entry->atlas_y + t + sh) / (float)atlas8_h_;
    } else {
        // CPU BlitFlipPalettedAdd: аддитивный блит с вертикальным переворотом.
        v0 = (float)(entry->atlas_y + (bh - t)) / (float)atlas8_h_;
        v1 = (float)(entry->atlas_y + (bh - b)) / (float)atlas8_h_;
    }

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)sw; inst.h = (float)sh;
    inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
    inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
    inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)(additive ? SPRITE_BLEND_ADD : SPRITE_BLEND_ALPHA);
    inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
    inst.palette_id = (float)pal_row;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

SpriteGL3::DecodedFrame16 SpriteGL3::DecodeBmp64ToRgba(CBmp64* bmp, bool masked) {
    // CBmp64 хранится в BMP-порядке (нижняя строка первой); атлас —
    // сверху вниз. masked: пиксель 0 — ключ прозрачности (Blit16Masked);
    // opaque: пиксель 0 — обычный чёрный цвет (Blit16).
    DecodedFrame16 fr;
    const BmpFrame* frm = reinterpret_cast<const BmpFrame*>(bmp->pdata);
    const int32_t bw = (int32_t)frm->width;
    const int32_t bh = (int32_t)frm->height;
    fr.width = bw;
    fr.height = bh;
    fr.rgba.assign((size_t)bw * (size_t)bh * 4u, 0);
    const uint16_t* src = reinterpret_cast<const uint16_t*>(frm->data);
    for (int32_t yy = 0; yy < bh; yy++) {
        const uint16_t* srow = src + (size_t)(bh - 1 - yy) * (size_t)bw;
        uint8_t* drow = fr.rgba.data() + (size_t)yy * (size_t)bw * 4u;
        for (int32_t xx = 0; xx < bw; xx++) {
            const uint16_t px = srow[xx];
            if (masked && px == 0) continue;
            uint8_t* dp = drow + (size_t)xx * 4u;
            dp[0] = (uint8_t)(px & 0xFFu);
            dp[1] = (uint8_t)(px >> 8);
            // alpha_level = 15 => a = 1.0, opaque = 1
            dp[2] = (uint8_t)((15u << 1) | 1u);
            dp[3] = 255;
        }
    }
    return fr;
}

void SpriteGL3::DrawBmpSubRectInternal(CBmp64* bmp, int32_t x, int32_t y,
                                       int32_t l, int32_t t, int32_t r, int32_t b,
                                       bool masked, bool refresh, bool additive) {
    if (!bmp || !bmp->pdata) return;
    const BmpFrame* frm = reinterpret_cast<const BmpFrame*>(bmp->pdata);
    const int32_t bw = (int32_t)frm->width;
    const int32_t bh = (int32_t)frm->height;
    if (bw <= 0 || bh <= 0) return;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > bw) r = bw;
    if (b > bh) b = bh;
    const int32_t sw = r - l;
    const int32_t sh = b - t;
    if (sw <= 0 || sh <= 0) return;

    DecodedKey16 key{bmp, nullptr, 0, !masked};
    auto it = decoded_cache_16_.find(key);
    DecodedEntry16* entry = nullptr;
    if (it != decoded_cache_16_.end()) {
        entry = &it->second;
        if (refresh) {
            DecodedFrame16 fr = DecodeBmp64ToRgba(bmp, masked);
            if (fr.width > 0 && fr.height > 0 && !fr.rgba.empty()) {
                OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
                OpenGL3::glTexSubImage2D_(GL_TEXTURE_2D, 0, entry->atlas_x, entry->atlas_y,
                                 fr.width, fr.height, GL_RGBA, GL_UNSIGNED_BYTE, fr.rgba.data());
                OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
            }
        }
    } else {
        DecodedFrame16 fr = DecodeBmp64ToRgba(bmp, masked);
        int32_t ax, ay, aw, ah;
        UploadFrame16ToAtlas(fr, &ax, &ay, &aw, &ah);
        if (aw <= 0) return;
        auto [it2, inserted] = decoded_cache_16_.emplace(key, DecodedEntry16{ax, ay, aw, ah});
        entry = &it2->second;
    }

    float u0 = (float)(entry->atlas_x + l) / (float)atlas16_w_;
    float v0 = (float)(entry->atlas_y + t) / (float)atlas16_h_;
    float u1 = (float)(entry->atlas_x + l + sw) / (float)atlas16_w_;
    float v1 = (float)(entry->atlas_y + t + sh) / (float)atlas16_h_;

    SpriteInstance inst;
    inst.x = (float)x; inst.y = (float)y;
    inst.w = (float)sw; inst.h = (float)sh;
    inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
    inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
    inst.shadow_level = 1.0f;
    inst.bright_level = 1.0f;
    inst.mode = (float)SPRITE_MODE_NORMAL;
    inst.blend_mode = (float)(additive ? SPRITE_BLEND_ADD : SPRITE_BLEND_PREMULT);
    inst.sprite_type = (float)SPRITE_16BIT_RGBA;
    inst.palette_id = 0.0f;
    inst.tilt = 0.0f;
    PushInstance(inst);
}

void SpriteGL3::DrawShadow(int32_t x, int32_t y, int32_t frame,
                           CGameBitmap* sprite, CGamePalette* palette,
                           int32_t blevel, int32_t tilt, int32_t mode, bool flipX) {
    (void)mode;
    if (!sprite) return;

    CSprite16* spr16 = dynamic_cast<CSprite16*>(sprite);
    CA16* ca16 = dynamic_cast<CA16*>(sprite);
    CSprite256* spr8 = dynamic_cast<CSprite256*>(sprite);
    const bool is16 = (spr16 != nullptr || ca16 != nullptr);
    if (!is16 && !spr8) return;

    // CPU: BlitLightRle8/Tilt молча выходит при blvl <= 0.
    if (blevel <= 0) return;
    const bool mirror = flipX || (mode != 0);

    // Shadow level: br = (16 - blevel) / 16
    float shadow_level = (16 - blevel) / 16.0f;
    if (shadow_level < 0.0f) shadow_level = 0.0f;
    if (shadow_level > 1.0f) shadow_level = 1.0f;

    if (is16) {
        // Для тени важен только силуэт (маска OP_PIXELS), цвет заменяется
        // в шейдере; CLUT нужен только для декодирования.
        CGamePalette* pal = palette ? palette : &sprite->palette;
        const uint16_t* clut = pal ? pal->GetPalette(0) : nullptr;
        if (!clut) {
            pal = &sprite->palette;
            clut = pal->GetPalette(0);
        }
        uint32_t clut_entries = (pal && pal->count > 0) ? pal->count * 256u : 0u;

        DecodedKey16 key{sprite, clut, frame};
        auto it = decoded_cache_16_.find(key);
        DecodedEntry16* entry = nullptr;
        if (it == decoded_cache_16_.end()) {
            DecodedFrame16 fr = DecodeRle16ToRgba(sprite, frame, clut, clut_entries);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame16ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_16_.emplace(key, DecodedEntry16{ax, ay, aw, ah});
            entry = &it2->second;
        } else {
            entry = &it->second;
        }

        float u0 = (float)entry->atlas_x / (float)atlas16_w_;
        float v0 = (float)entry->atlas_y / (float)atlas16_h_;
        float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas16_w_;
        float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas16_h_;
        if (mirror) { std::swap(u0, u1); }

        SpriteInstance inst;
        inst.x = (float)x; inst.y = (float)y;
        inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
        inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
        inst.shadow_level = shadow_level;
        inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_SHADOW_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_DST_MUL;
        inst.sprite_type = (float)SPRITE_16BIT_RGBA;
        inst.palette_id = 0.0f;
        inst.tilt = (float)tilt / 65536.0f;
        PushInstance(inst);
    } else {
        // spr8 is guaranteed non-null here; тень/силуэт использует только
        // маску непрозрачности из атласа, палитра не нужна (как в CPU
        // BlitLightRle8*, который не принимает clr).
        DecodedKey8 key{spr8, frame};
        auto it = decoded_cache_8_.find(key);
        DecodedEntry8* entry = nullptr;
        if (it == decoded_cache_8_.end()) {
            DecodedFrame8 fr = DecodeRle8ToIndex(spr8, frame);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_8_.emplace(key, DecodedEntry8{ax, ay, aw, ah});
            entry = &it2->second;
        } else {
            entry = &it->second;
        }

        float u0 = (float)entry->atlas_x / (float)atlas8_w_;
        float v0 = (float)entry->atlas_y / (float)atlas8_h_;
        float u1 = (float)(entry->atlas_x + entry->atlas_w) / (float)atlas8_w_;
        float v1 = (float)(entry->atlas_y + entry->atlas_h) / (float)atlas8_h_;
        if (mirror) { std::swap(u0, u1); }

        SpriteInstance inst;
        inst.x = (float)x; inst.y = (float)y;
        inst.w = (float)entry->atlas_w; inst.h = (float)entry->atlas_h;
        inst.u0 = u0; inst.v0 = v0; inst.u1 = u1; inst.v1 = v1;
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
        inst.shadow_level = shadow_level;
        inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_SHADOW_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_DST_MUL;
        inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
        inst.palette_id = 0.0f;
        inst.tilt = (float)tilt / 65536.0f;
        PushInstance(inst);
    }
}

// ---------------------------------------------------------------------------
// BeginFrame
// ---------------------------------------------------------------------------
void SpriteGL3::BeginFrame(int32_t screen_w, int32_t screen_h) {
    screen_w_ = screen_w;
    screen_h_ = screen_h;
    ++frame_id_;
    instances_.clear();
}

// ---------------------------------------------------------------------------
// EndFrame: render all instances, batched by blend mode
// ---------------------------------------------------------------------------
void SpriteGL3::EndFrame() {
    if (!initialized_ || instances_.empty() || !program_) {
        instances_.clear();
        return;
    }

    // Рендер-таргет: terrain FBO (по умолчанию) либо внешний FBO, заданный
    // через SetRenderTarget (например GUI-слой). Внешний FBO вызывающий биндит
    // и настраивает сам, поэтому здесь только вьюпорт.
    if (render_fbo_ != 0) {
        OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, render_fbo_);
    } else {
        GetTerrainGL3().BindFramebuffer();
    }

    OpenGL3::glUseProgram_(program_);
    OpenGL3::glBindVertexArray_(vao_);

    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    if (u_atlas16_ >= 0) OpenGL3::glUniform1i_(u_atlas16_, 0);

    OpenGL3::glActiveTexture_(GL_TEXTURE1);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    if (u_atlas8_ >= 0) OpenGL3::glUniform1i_(u_atlas8_, 1);

    OpenGL3::glActiveTexture_(GL_TEXTURE2);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    if (u_palette_ >= 0) OpenGL3::glUniform1i_(u_palette_, 2);

    if (u_screen_ >= 0) {
        OpenGL3::glUniform2f_(u_screen_, (float)screen_w_, (float)screen_h_);
    }

    // Загружаем буфер инстансов один раз.
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, vbo_inst_);
    size_t inst_bytes = instances_.size() * sizeof(SpriteInstance);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, inst_bytes, instances_.data(), GL_STREAM_DRAW);

    glViewport(0, 0, screen_w_, screen_h_);

    // Рижём партиями по blend_mode, чтобы минимизировать переключения blend-функций.
    size_t i = 0;
    while (i < instances_.size()) {
        float cur_blend = instances_[i].blend_mode;
        size_t j = i;
        while (j < instances_.size() && instances_[j].blend_mode == cur_blend) {
            j++;
        }
        size_t count = j - i;

        if (cur_blend == (float)SPRITE_BLEND_ALPHA) {
            glEnable(GL_BLEND);
            OpenGL3::glBlendFunc_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else if (cur_blend == (float)SPRITE_BLEND_DST_MUL) {
            glEnable(GL_BLEND);
            OpenGL3::glBlendFunc_(GL_DST_COLOR, GL_ZERO);
        } else if (cur_blend == (float)SPRITE_BLEND_SCREEN) {
            glEnable(GL_BLEND);
            OpenGL3::glBlendFunc_(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        } else if (cur_blend == (float)SPRITE_BLEND_PREMULT) {
            // 16-bit BlitRle16: dst' = premult_src.rgb + dst.rgb * (1 - src.a)
            glEnable(GL_BLEND);
            OpenGL3::glBlendFunc_(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        } else if (cur_blend == (float)SPRITE_BLEND_ADD) {
            glEnable(GL_BLEND);
            OpenGL3::glBlendFunc_(GL_ONE, GL_ONE);
        }

        if (OpenGL3::glDrawArraysInstancedBaseInstance_) {
            OpenGL3::glDrawArraysInstancedBaseInstance_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count, (GLuint)i);
        } else {
            // GL 3.3: base-instance недоступен. Перезаливаем только текущий
            // прогон, чтобы сохранить порядок и правильный blend для теней.
            OpenGL3::glBufferData_(GL_ARRAY_BUFFER, count * sizeof(SpriteInstance),
                          instances_.data() + i, GL_STREAM_DRAW);
            OpenGL3::glDrawArraysInstanced_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count);
        }
        i = j;
    }

    glDisable(GL_BLEND);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);          // unit 2 (палитры)
    OpenGL3::glActiveTexture_(GL_TEXTURE1);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);          // unit 1 (8-бит атлас)
    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);          // unit 0 (16-бит атлас)
    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glUseProgram_(0);

    instances_.clear();
}

// ---------------------------------------------------------------------------
// Raw-RGBA8 путь (Tangar-меню): PatchImage / menu_avatars блинтят сырые
// пиксели (0xAABBGGRR) напрямую, минуя render-пайплайн. Здесь буфер
// загружается в RGBA8-текстуру (кэш по указателю) и рисуется квадом во
// внешний render-таргет (GUI-FBO) с alpha-блендингом — паритет с CPU-блитом
// в back surface (src-over-dst).
// ---------------------------------------------------------------------------
GLuint SpriteGL3::FindRgbaTexture(const uint32_t* pixels, int32_t w, int32_t h) {
    if (!OpenGL3::glGenTextures_ || !OpenGL3::glTexImage2D_ || !OpenGL3::glTexParameteri_) return 0;
    for (size_t i = 0; i < rgba_tex_cache_.size(); i++) {
        const RgbaTexEntry& e = rgba_tex_cache_[i];
        if (e.pixels == pixels && e.w == w && e.h == h) {
            return e.tex;
        }
    }
    GLuint tex = 0;
    OpenGL3::glGenTextures_(1, &tex);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, tex);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // dword 0xAABBGGRR в little-endian памяти = байты [R,G,B,A] => GL_RGBA.
    OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
    rgba_tex_cache_.push_back(RgbaTexEntry{pixels, w, h, tex});
    return tex;
}

void SpriteGL3::InvalidateRgbaTexture(const uint32_t* pixels) {
    for (size_t i = 0; i < rgba_tex_cache_.size(); i++) {
        if (rgba_tex_cache_[i].pixels == pixels) {
            if (rgba_tex_cache_[i].tex != 0 && OpenGL3::glDeleteTextures_ != nullptr) {
                OpenGL3::glDeleteTextures_(1, &rgba_tex_cache_[i].tex);
            }
            rgba_tex_cache_.erase(rgba_tex_cache_.begin() + (ptrdiff_t)i);
            return;
        }
    }
}

void SpriteGL3::DrawStreamRgbaTexture(const void* key, const uint32_t* pixels,
                                      int32_t w, int32_t h,
                                      int32_t dst_x, int32_t dst_y, bool update) {
    if (!initialized_ || raw_program_ == 0 || !OpenGL3::glDrawArrays_) return;
    if (key == nullptr || pixels == nullptr || w <= 0 || h <= 0) return;
    const GLuint gui_fbo = GetTerrainGL3().gui_fbo_id();
    if (gui_fbo == 0) return;

    int idx = -1;
    for (size_t i = 0; i < stream_tex_cache_.size(); i++) {
        if (stream_tex_cache_[i].key == key) {
            idx = (int)i;
            break;
        }
    }
    GLuint tex = 0;
    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    if (idx < 0) {
        OpenGL3::glGenTextures_(1, &tex);
        OpenGL3::glBindTexture_(GL_TEXTURE_2D, tex);
        OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
        stream_tex_cache_.push_back(StreamTexEntry{key, w, h, tex});
    } else {
        StreamTexEntry& e = stream_tex_cache_[idx];
        if (e.w != w || e.h != h) {
            if (e.tex != 0) OpenGL3::glDeleteTextures_(1, &e.tex);
            OpenGL3::glGenTextures_(1, &e.tex);
            OpenGL3::glBindTexture_(GL_TEXTURE_2D, e.tex);
            OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            OpenGL3::glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            OpenGL3::glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
            e.w = w;
            e.h = h;
        } else if (update) {
            OpenGL3::glBindTexture_(GL_TEXTURE_2D, e.tex);
            OpenGL3::glTexSubImage2D_(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
        }
        tex = e.tex;
    }
    if (tex == 0) return;

    OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, gui_fbo);
    glViewport(0, 0, screen_w_, screen_h_);
    OpenGL3::glUseProgram_(raw_program_);
    OpenGL3::glBindVertexArray_(raw_vao_);
    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, tex);
    if (u_raw_tex_ >= 0) OpenGL3::glUniform1i_(u_raw_tex_, 0);
    if (u_raw_screen_ >= 0) OpenGL3::glUniform2f_(u_raw_screen_, (float)screen_w_, (float)screen_h_);
    if (u_raw_pos_ >= 0) OpenGL3::glUniform2f_(u_raw_pos_, (float)dst_x, (float)dst_y);
    if (u_raw_size_ >= 0) OpenGL3::glUniform2f_(u_raw_size_, (float)w, (float)h);
    // Непрозрачный блит (как 16-битный CBmp64 путь): alpha-тест + alpha=1.
    if (u_raw_alpha_test_ >= 0) OpenGL3::glUniform1f_(u_raw_alpha_test_, 1.0f);

    glEnable(GL_BLEND);
    OpenGL3::glBlendFunc_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    OpenGL3::glDrawArrays_(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);

    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
    OpenGL3::glUseProgram_(0);
}

void SpriteGL3::ReleaseStreamRgbaTexture(const void* key) {
    for (size_t i = 0; i < stream_tex_cache_.size(); i++) {
        if (stream_tex_cache_[i].key == key) {
            if (stream_tex_cache_[i].tex != 0 && OpenGL3::glDeleteTextures_ != nullptr) {
                OpenGL3::glDeleteTextures_(1, &stream_tex_cache_[i].tex);
            }
            stream_tex_cache_.erase(stream_tex_cache_.begin() + (ptrdiff_t)i);
            return;
        }
    }
}

void SpriteGL3::DrawRgbaBuffer(const uint32_t* pixels, int32_t tex_w, int32_t tex_h,
                               int32_t x, int32_t y,
                               int32_t src_x, int32_t src_y, int32_t src_w, int32_t src_h,
                               bool no_alpha) {
    if (!initialized_ || raw_program_ == 0 || !OpenGL3::glDrawArrays_) return;
    if (pixels == nullptr || tex_w <= 0 || tex_h <= 0) return;
    if (src_x < 0) src_x = 0;
    if (src_y < 0) src_y = 0;
    if (src_x + src_w > tex_w) src_w = tex_w - src_x;
    if (src_y + src_h > tex_h) src_h = tex_h - src_y;
    if (src_w <= 0 || src_h <= 0) return;

    const GLuint gui_fbo = GetTerrainGL3().gui_fbo_id();
    if (gui_fbo == 0) return;

    GLuint tex = FindRgbaTexture(pixels, tex_w, tex_h);
    if (tex == 0) return;

    OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, gui_fbo);
    glViewport(0, 0, screen_w_, screen_h_);

    OpenGL3::glUseProgram_(raw_program_);
    OpenGL3::glBindVertexArray_(raw_vao_);

    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, tex);
    if (u_raw_tex_ >= 0) OpenGL3::glUniform1i_(u_raw_tex_, 0);
    if (u_raw_screen_ >= 0) OpenGL3::glUniform2f_(u_raw_screen_, (float)screen_w_, (float)screen_h_);
    if (u_raw_pos_ >= 0) OpenGL3::glUniform2f_(u_raw_pos_, (float)x, (float)y);
    if (u_raw_size_ >= 0) OpenGL3::glUniform2f_(u_raw_size_, (float)src_w, (float)src_h);
    if (u_raw_alpha_test_ >= 0) OpenGL3::glUniform1f_(u_raw_alpha_test_, no_alpha ? 1.0f : 0.0f);

    glEnable(GL_BLEND);
    OpenGL3::glBlendFunc_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    OpenGL3::glDrawArrays_(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);

    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glBindTexture_(GL_TEXTURE_2D, 0);
    OpenGL3::glUseProgram_(0);
}
