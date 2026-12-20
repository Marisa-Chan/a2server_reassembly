#include "gfx_sprite_gl3.h"
#include "gfx.h"
#include "gfx_terrain_gl3.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cmath>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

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

#define SPRITE_GL_LOAD(member, procname, ptype) \
    member = (ptype)SDL_GL_GetProcAddress(procname);

void SpriteGL3::LoadGLFunctions() {
    SPRITE_GL_LOAD(glBindFramebuffer_,         "glBindFramebuffer",         PFNGLBINDFRAMEBUFFERPROC);
    SPRITE_GL_LOAD(glGenVertexArrays_,         "glGenVertexArrays",         PFNGLGENVERTEXARRAYSPROC);
    SPRITE_GL_LOAD(glBindVertexArray_,         "glBindVertexArray",         PFNGLBINDVERTEXARRAYPROC);
    SPRITE_GL_LOAD(glDeleteVertexArrays_,      "glDeleteVertexArrays",      PFNGLDELETEVERTEXARRAYSPROC);
    SPRITE_GL_LOAD(glGenBuffers_,              "glGenBuffers",              PFNGLGENBUFFERSPROC);
    SPRITE_GL_LOAD(glDeleteBuffers_,           "glDeleteBuffers",           PFNGLDELETEBUFFERSPROC);
    SPRITE_GL_LOAD(glBindBuffer_,              "glBindBuffer",              PFNGLBINDBUFFERPROC);
    SPRITE_GL_LOAD(glBufferData_,              "glBufferData",              PFNGLBUFFERDATAPROC);
    SPRITE_GL_LOAD(glBufferSubData_,           "glBufferSubData",           PFNGLBUFFERSUBDATAPROC);
    SPRITE_GL_LOAD(glEnableVertexAttribArray_, "glEnableVertexAttribArray", PFNGLENABLEVERTEXATTRIBARRAYPROC);
    SPRITE_GL_LOAD(glVertexAttribPointer_,     "glVertexAttribPointer",     PFNGLVERTEXATTRIBPOINTERPROC);
    SPRITE_GL_LOAD(glVertexAttribDivisor_,     "glVertexAttribDivisor",     PFNGLVERTEXATTRIBDIVISORPROC_T);
    SPRITE_GL_LOAD(glCreateShader_,            "glCreateShader",            PFNGLCREATESHADERPROC);
    SPRITE_GL_LOAD(glShaderSource_,            "glShaderSource",            PFNGLSHADERSOURCEPROC);
    SPRITE_GL_LOAD(glCompileShader_,           "glCompileShader",           PFNGLCOMPILESHADERPROC);
    SPRITE_GL_LOAD(glGetShaderiv_,             "glGetShaderiv",             PFNGLGETSHADERIVPROC);
    SPRITE_GL_LOAD(glGetShaderInfoLog_,        "glGetShaderInfoLog",        PFNGLGETSHADERINFOLOGPROC);
    SPRITE_GL_LOAD(glDeleteShader_,            "glDeleteShader",            PFNGLDELETESHADERPROC);
    SPRITE_GL_LOAD(glCreateProgram_,           "glCreateProgram",           PFNGLCREATEPROGRAMPROC);
    SPRITE_GL_LOAD(glAttachShader_,            "glAttachShader",            PFNGLATTACHSHADERPROC);
    SPRITE_GL_LOAD(glLinkProgram_,             "glLinkProgram",             PFNGLLINKPROGRAMPROC);
    SPRITE_GL_LOAD(glGetProgramiv_,            "glGetProgramiv",            PFNGLGETPROGRAMIVPROC);
    SPRITE_GL_LOAD(glGetProgramInfoLog_,       "glGetProgramInfoLog",       PFNGLGETPROGRAMINFOLOGPROC);
    SPRITE_GL_LOAD(glDeleteProgram_,           "glDeleteProgram",           PFNGLDELETEPROGRAMPROC);
    SPRITE_GL_LOAD(glUseProgram_,              "glUseProgram",              PFNGLUSEPROGRAMPROC);
    SPRITE_GL_LOAD(glGetUniformLocation_,      "glGetUniformLocation",      PFNGLGETUNIFORMLOCATIONPROC);
    SPRITE_GL_LOAD(glUniform1i_,               "glUniform1i",               PFNGLUNIFORM1IPROC);
    SPRITE_GL_LOAD(glUniform1f_,               "glUniform1f",               PFNGLUNIFORM1FPROC);
    SPRITE_GL_LOAD(glUniform4f_,               "glUniform4f",               PFNGLUNIFORM4FPROC);
    SPRITE_GL_LOAD(glUniform2f_,               "glUniform2f",               PFNGLUNIFORM2FPROC);
    SPRITE_GL_LOAD(glGenTextures_,             "glGenTextures",             PFNGLGENTEXTURESPROC_T);
    SPRITE_GL_LOAD(glDeleteTextures_,          "glDeleteTextures",          PFNGLDELETETEXTURESPROC_T);
    SPRITE_GL_LOAD(glBindTexture_,             "glBindTexture",             PFNGLBINDTEXTUREPROC_T);
    SPRITE_GL_LOAD(glTexParameteri_,           "glTexParameteri",           PFNGLTEXPARAMETERIPROC_T);
    SPRITE_GL_LOAD(glTexImage2D_,              "glTexImage2D",              PFNGLTEXIMAGE2DPROC_T);
    SPRITE_GL_LOAD(glTexSubImage2D_,           "glTexSubImage2D",           PFNGLTEXSUBIMAGE2DPROC_T);
    SPRITE_GL_LOAD(glActiveTexture_,           "glActiveTexture",           PFNGLACTIVETEXTUREPROC);
    SPRITE_GL_LOAD(glDrawArraysInstanced_,     "glDrawArraysInstanced",     PFNGLDRAWARRAYSINSTANCEDPROC_T);
    SPRITE_GL_LOAD(glDrawArraysInstancedBaseInstance_, "glDrawArraysInstancedBaseInstance", PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T);
    SPRITE_GL_LOAD(glEnable_,                  "glEnable",                  PFNGLENABLEPROC_T);
    SPRITE_GL_LOAD(glDisable_,                 "glDisable",                 PFNGLDISABLEPROC_T);
    SPRITE_GL_LOAD(glBlendFunc_,               "glBlendFunc",               PFNGLBLENDFUNCPROC_T);
}

GLuint SpriteGL3::CompileShaders() {
    if (!glCreateShader_ || !glCreateProgram_) return 0;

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
        "    float sy = mix(i_pos.y, i_pos.y + i_size.y, wh.y);\n"
        "    float nx = (sx / u_screen.x) * 2.0 - 1.0;\n"
        "    float ny = 1.0 - (sy / u_screen.y) * 2.0; // top-down screen Y -> NDC\n"
        "    gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
        "    // UV: u interpolates by wh.x, v by wh.y (v0=top, v1=bottom)\n"
        "    v_uv = vec2(mix(i_uv.x, i_uv.z, wh.x),\n"
        "                mix(i_uv.w, i_uv.y, wh.y));\n"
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
        "uniform sampler2D u_atlas16;\n"   // RGBA8  (16-bit sprites)\n"
        "uniform sampler2D u_atlas8;\n"    // R8   (8-bit palette indices)\n"
        "uniform sampler2D u_palette;\n"   // RGBA8 256x256 (row = palette)\n"
        "void main() {\n"
        "    vec4 color;\n"
        "    if (v_spr_type > 0.5) {\n"
        "        // 16-bit: full RGBA from atlas\n"
        "        color = texture(u_atlas16, v_uv);\n"
        "    } else {\n"
        "        // 8-bit: palette index from atlas -> palette texture lookup\n"
        "        float idx = texture(u_atlas8, v_uv).r * 255.0;\n"
        "        float row = v_pal_id / 255.0;\n"
        "        float ti = (floor(idx + 0.5) + 0.5) / 256.0;\n"
        "        float tr = row + 0.5 / 256.0;\n"
        "        color = texture(u_palette, vec2(ti, tr));\n"
        "    }\n"
        "\n"
        "    // Режимы 3,4 (тень/свет на ландшафте): прозрачные пиксели отбрасываем,\n"
        "    // чтобы не портить destination там, где спрайта нет.\n"
        "    if (v_mode == 3.0 || v_mode == 4.0) {\n"
        "        if (color.a < 0.5) discard;\n"
        "    }\n"
        "\n"
        "    if      (v_mode == 0.0) { /* normal: color из атласа/палитры */ }\n"
        "    else if (v_mode == 1.0) color.rgb *= v_shadow;   // затемнение самого спрайта\n"
        "    else if (v_mode == 2.0) color.rgb *= v_bright;   // осветление самого спрайта\n"
        "    else if (v_mode == 3.0) color.rgb = vec3(v_shadow); // тень на ландшафте (серый)\n"
        "    else if (v_mode == 4.0) color.rgb = vec3(v_bright); // свет на ландшафте (серый)\n"
        "    else if (v_mode == 5.0) color.rgb = vec3(0.0);  // чёрный силуэт\n"
        "    else if (v_mode == 6.0) color.rgb = vec3(1.0);  // белый силуэт\n"
        "\n"
        "    if (v_mode < 3.0) {\n"
        "        if (color.a < 0.5) discard;  // индекс 0 / alpha 0 = прозрачно\n"
        "    }\n"
        "    color.a = 1.0;  // для режимов 3,4 alpha всегда 1 (blend функция управляет)\n"
        "\n"
        "    color.rgb *= v_color.rgb;\n"
        "    color.a   *= v_color.a;\n"
        "    fragColor = color;\n"
        "}\n";

    GLuint vs = glCreateShader_(GL_VERTEX_SHADER);
    glShaderSource_(vs, 1, &kVert, nullptr);
    glCompileShader_(vs);
    GLint ok = 0;
    glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv_(vs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(vs, len, nullptr, log.data());
        fprintf(stderr, "[SpriteGL3] VS compile:\n%s\n", log.data());
        glDeleteShader_(vs);
        return 0;
    }

    GLuint fs = glCreateShader_(GL_FRAGMENT_SHADER);
    glShaderSource_(fs, 1, &kFrag, nullptr);
    glCompileShader_(fs);
    ok = 0;
    glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv_(fs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(fs, len, nullptr, log.data());
        fprintf(stderr, "[SpriteGL3] FS compile:\n%s\n", log.data());
        glDeleteShader_(vs);
        glDeleteShader_(fs);
        return 0;
    }

    GLuint prog = glCreateProgram_();
    glAttachShader_(prog, vs);
    glAttachShader_(prog, fs);
    glLinkProgram_(prog);
    ok = 0;
    glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
    glDeleteShader_(vs);
    glDeleteShader_(fs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetProgramiv_(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetProgramInfoLog_(prog, len, nullptr, log.data());
        fprintf(stderr, "[SpriteGL3] Link:\n%s\n", log.data());
        glDeleteProgram_(prog);
        return 0;
    }
    return prog;
}

void SpriteGL3::EnsureAtlas16() {
    if (!glGenTextures_ || !glBindTexture_ || !glTexImage2D_ || !glTexParameteri_) return;
    if (atlas16_tex_ != 0) return;
    glGenTextures_(1, &atlas16_tex_);
    glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlas16_w_ = MAX_ATLAS_DIM;
    atlas16_h_ = MAX_ATLAS_DIM;
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, atlas16_w_, atlas16_h_, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::EnsureAtlas8() {
    if (!glGenTextures_ || !glBindTexture_ || !glTexImage2D_ || !glTexParameteri_) return;
    if (atlas8_tex_ != 0) return;
    glGenTextures_(1, &atlas8_tex_);
    glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlas8_w_ = MAX_ATLAS_DIM;
    atlas8_h_ = MAX_ATLAS_DIM;
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_R8, atlas8_w_, atlas8_h_, 0,
                  GL_RED, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::EnsurePaletteTex() {
    if (!glGenTextures_ || !glBindTexture_ || !glTexImage2D_ || !glTexParameteri_) return;
    if (palette_tex_ != 0) return;
    glGenTextures_(1, &palette_tex_);
    glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri_(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // 256 rows x 256 columns, RGBA8
    glTexImage2D_(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 256, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::UploadPalette(int32_t palette_id, const uint16_t* rgb565, int32_t count) {
    if (!glBindTexture_ || !glTexSubImage2D_ || !glActiveTexture_) return;
    EnsurePaletteTex();
    if (palette_id < 0 || palette_id >= 256) return;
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
        uint32_t a8 = (i == 0) ? 0u : 255u;  // index 0 = transparent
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

    glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    // Row = palette_id, each texel = one palette index.  y = row.
    glTexSubImage2D_(GL_TEXTURE_2D, 0, 0, palette_id, 256, 1,
                     GL_RGBA, GL_UNSIGNED_BYTE, row_data);
    glBindTexture_(GL_TEXTURE_2D, 0);
}

void SpriteGL3::UploadPalette(int32_t palette_id, CGamePalette* palette, int32_t light_idx) {
    if (!palette || !palette->colors) return;
    const uint16_t* rgb565 = palette->GetPalette(light_idx);
    UploadPalette(palette_id, rgb565, 256);
}

int32_t SpriteGL3::RegisterPalette(CGamePalette* palette, int32_t light_idx) {
    if (!palette) return -1;
    PaletteKey key{palette, light_idx};
    auto it = palette_rows_.find(key);
    if (it != palette_rows_.end()) {
        return it->second;
    }
    int32_t row = next_palette_row_++;
    if (row >= 256) row = 0;  // wrap if we run out of rows
    palette_rows_[key] = row;
    UploadPalette(row, palette, light_idx);
    return row;
}

bool SpriteGL3::Init() {
    if (initialized_) return true;

    LoadGLFunctions();
    if (!glBindFramebuffer_ || !glCreateProgram_ || !glGenTextures_ ||
        !glGenVertexArrays_ || !glGenBuffers_ || !glDrawArraysInstanced_) {
        return false;
    }

    program_ = CompileShaders();
    if (program_ == 0) return false;

    // Get uniform locations.
    u_atlas16_ = glGetUniformLocation_(program_, "u_atlas16");
    u_atlas8_  = glGetUniformLocation_(program_, "u_atlas8");
    u_palette_ = glGetUniformLocation_(program_, "u_palette");
    u_screen_  = glGetUniformLocation_(program_, "u_screen");

    // ---------- Quad VAO ----------
    float quad[] = {
        // pos        uv
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };
    glGenVertexArrays_(1, &vao_);
    glBindVertexArray_(vao_);

    glGenBuffers_(1, &vbo_quad_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_quad_);
    glBufferData_(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray_(0);
    glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray_(1);
    glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glVertexAttribDivisor_(0, 0);
    glVertexAttribDivisor_(1, 0);

    glGenBuffers_(1, &vbo_inst_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_inst_);
    glBufferData_(GL_ARRAY_BUFFER, 4096 * sizeof(SpriteInstance), nullptr, GL_STREAM_DRAW);
    const size_t stride = sizeof(SpriteInstance);
    // location 2: i_pos (vec2)
    glEnableVertexAttribArray_(2);
    glVertexAttribPointer_(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, x)));
    glVertexAttribDivisor_(2, 1);
    // location 3: i_size (vec2)
    glEnableVertexAttribArray_(3);
    glVertexAttribPointer_(3, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, w)));
    glVertexAttribDivisor_(3, 1);
    // location 4: i_uv (vec4)
    glEnableVertexAttribArray_(4);
    glVertexAttribPointer_(4, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, u0)));
    glVertexAttribDivisor_(4, 1);
    // location 5: i_color (vec4)
    glEnableVertexAttribArray_(5);
    glVertexAttribPointer_(5, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, r)));
    glVertexAttribDivisor_(5, 1);
    // location 6: i_shadow
    glEnableVertexAttribArray_(6);
    glVertexAttribPointer_(6, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, shadow_level)));
    glVertexAttribDivisor_(6, 1);
    // location 7: i_bright
    glEnableVertexAttribArray_(7);
    glVertexAttribPointer_(7, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, bright_level)));
    glVertexAttribDivisor_(7, 1);
    // location 8: i_mode
    glEnableVertexAttribArray_(8);
    glVertexAttribPointer_(8, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, mode)));
    glVertexAttribDivisor_(8, 1);
    // location 9: i_blend
    glEnableVertexAttribArray_(9);
    glVertexAttribPointer_(9, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, blend_mode)));
    glVertexAttribDivisor_(9, 1);
    // location 10: i_spr_type
    glEnableVertexAttribArray_(10);
    glVertexAttribPointer_(10, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, sprite_type)));
    glVertexAttribDivisor_(10, 1);
    // location 11: i_pal_id
    glEnableVertexAttribArray_(11);
    glVertexAttribPointer_(11, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, palette_id)));
    glVertexAttribDivisor_(11, 1);
    // location 12: i_tilt
    glEnableVertexAttribArray_(12);
    glVertexAttribPointer_(12, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteInstance, tilt)));
    glVertexAttribDivisor_(12, 1);

    glBindVertexArray_(0);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);

    // Create empty atlases + palette texture (lazily, but ensure objects exist).
    EnsureAtlas16();
    EnsureAtlas8();
    EnsurePaletteTex();

    initialized_ = true;
    return true;
}

void SpriteGL3::Shutdown() {
    instances_.clear();
    ClearDecodedCache();
    palette_rows_.clear();
    next_palette_row_ = 0;

    if (initialized_) {
        if (vao_) { glDeleteVertexArrays_(1, &vao_); vao_ = 0; }
        if (vbo_quad_) { glDeleteBuffers_(1, &vbo_quad_); vbo_quad_ = 0; }
        if (vbo_inst_) { glDeleteBuffers_(1, &vbo_inst_); vbo_inst_ = 0; }
        if (program_) { glDeleteProgram_(program_); program_ = 0; }
        if (atlas16_tex_) { glDeleteTextures_(1, &atlas16_tex_); atlas16_tex_ = 0; }
        if (atlas8_tex_)  { glDeleteTextures_(1, &atlas8_tex_);  atlas8_tex_  = 0; }
        if (palette_tex_) { glDeleteTextures_(1, &palette_tex_); palette_tex_ = 0; }
        initialized_ = false;
    }
    atlas16_w_ = atlas16_h_ = 0;
    atlas8_w_ = atlas8_h_ = 0;
    atlas16_cursor_x_ = atlas16_cursor_y_ = atlas16_row_h_ = 0;
    atlas8_cursor_x_ = atlas8_cursor_y_ = atlas8_row_h_ = 0;
}

void SpriteGL3::ClearDecodedCache() {
    decoded_cache_8_.clear();
    decoded_cache_16_.clear();
    cache_bytes_ = 0;
}

// ---------------------------------------------------------------------------
// RLE8 decode -> palette indices (R8)
// ---------------------------------------------------------------------------
SpriteGL3::DecodedFrame8 SpriteGL3::DecodeRle8ToIndex(CSprite256* spr, int32_t frame) {
    DecodedFrame8 out;
    if (!spr || !spr->frames) return out;

    SpriteFrame* frm = ((SpriteFrame**)spr->frames)[frame];
    if (!frm || frm->width == 0 || frm->height == 0 || frm->datasize == 0) return out;

    out.width = (int32_t)frm->width;
    out.height = (int32_t)frm->height;
    out.idx.assign((size_t)out.width * (size_t)out.height, 0);

    const uint8_t* src = frm->data;
    const uint8_t* src_end = frm->data + frm->datasize;
    uint8_t* dst = out.idx.data();
    int32_t xx = 0;           // current absolute x (like CPU xx)
    int32_t yy = 0;           // current line
    int32_t line_end = out.width; // xx reaches this -> next line

    while (yy < out.height && src < src_end) {
        const Rle8Cmd cmd = *src++;
        const uint8_t count = cmd.count;

        if (cmd.op == Rle8Cmd::OP_PIXELS) {
            for (int i = 0; i < count && src < src_end; i++) {
                if (xx < line_end && yy < out.height) {
                    dst[(size_t)(xx)] = *src;
                }
                src++;
                xx++;
            }
        } else if (cmd.op == Rle8Cmd::OP_SKIP_LINES) {
            yy += count;
            if (yy >= out.height) break;
            dst = out.idx.data() + (size_t)yy * out.width;
        } else { // OP_SKIP_PIXELS
            xx += count;
        }

        if (xx >= line_end) {
            yy++;
            xx = 0;
            if (yy < out.height) {
                dst = out.idx.data() + (size_t)yy * out.width;
            }
            line_end = out.width;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// RLE16 decode -> RGBA8
//   clut16: 16-entry RGB565 palette.
//   alpha: j = alpha_level + 1 (1..16), opacity = j*255/16.
//   Color stored straight (not premultiplied).
// ---------------------------------------------------------------------------
SpriteGL3::DecodedFrame16 SpriteGL3::DecodeRle16ToRgba(CSprite16* spr, int32_t frame,
                                                       const uint16_t* clut16) {
    DecodedFrame16 out;
    if (!spr || !spr->frames) return out;

    SpriteFrame* frm = ((SpriteFrame**)spr->frames)[frame];
    if (!frm || frm->width == 0 || frm->height == 0) return out;

    out.width = (int32_t)frm->width;
    out.height = (int32_t)frm->height;
    out.rgba.assign((size_t)out.width * (size_t)out.height * 4, 0);

    const uint16_t* src = reinterpret_cast<const uint16_t*>(frm->data);
    const uint16_t* src_end = src + (frm->datasize / sizeof(uint16_t));
    uint8_t* dst = out.rgba.data();

    int32_t xx = 0;
    int32_t yy = 0;
    int32_t line_end = out.width;

    while (yy < out.height && src < src_end) {
        const Rle16Cmd cmd = *src++;
        const uint16_t count = cmd.count;

        if (cmd.op == Rle16Cmd::OP_PIXELS) {
            for (uint16_t i = 0; i < count && src < src_end; i++) {
                const Rle16Pixel px = *src++;
                if (xx < line_end && yy < out.height) {
                    uint32_t clr = 0;
                    if (clut16 && px.color_index < 256) {
                        clr = clut16[px.color_index];
                    }
                    uint32_t r5 = (clr >> 11) & 31u;
                    uint32_t g6 = (clr >> 5)  & 63u;
                    uint32_t b5 =  clr        & 31u;
                    uint32_t r8 = (r5 << 3) | (r5 >> 2);
                    uint32_t g8 = (g6 << 2) | (g6 >> 4);
                    uint32_t b8 = (b5 << 3) | (b5 >> 2);
                    // alpha: j = alpha_level+1, opacity = j*255/16
                    uint32_t j = px.alpha_level + 1u;
                    uint32_t a8 = (j * 255u + 8u) / 16u;
                    size_t off = (size_t)xx * 4;
                    dst[off + 0] = (uint8_t)r8;
                    dst[off + 1] = (uint8_t)g8;
                    dst[off + 2] = (uint8_t)b8;
                    dst[off + 3] = (uint8_t)a8;
                }
                xx++;
            }
        } else if (cmd.op == Rle16Cmd::OP_SKIP_LINES) {
            yy += count;
            if (yy >= out.height) break;
            dst = out.rgba.data() + (size_t)yy * out.width * 4;
        } else { // OP_SKIP_PIXELS
            xx += count;
        }

        if (xx >= line_end) {
            yy++;
            xx = 0;
            if (yy < out.height) {
                dst = out.rgba.data() + (size_t)yy * out.width * 4;
            }
            line_end = out.width;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Atlas upload helpers
// ---------------------------------------------------------------------------
void SpriteGL3::UploadFrame8ToAtlas(const DecodedFrame8& fr, int32_t* out_x,
                                    int32_t* out_y, int32_t* out_w, int32_t* out_h) {
    EnsureAtlas8();
    if (fr.width <= 0 || fr.height <= 0 || fr.idx.empty()) {
        *out_x = *out_y = *out_w = *out_h = 0;
        return;
    }

    // New row if doesn't fit.
    if (atlas8_cursor_x_ + fr.width > MAX_ATLAS_DIM) {
        atlas8_cursor_x_ = 0;
        atlas8_cursor_y_ += atlas8_row_h_;
        atlas8_row_h_ = 0;
    }
    if (atlas8_cursor_y_ + fr.height > MAX_ATLAS_DIM) {
        // Atlas full: reset cursor (simple approach).
        atlas8_cursor_x_ = 0;
        atlas8_cursor_y_ = 0;
        atlas8_row_h_ = 0;
    }

    glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D_(GL_TEXTURE_2D, 0, atlas8_cursor_x_, atlas8_cursor_y_,
                     fr.width, fr.height, GL_RED, GL_UNSIGNED_BYTE, fr.idx.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture_(GL_TEXTURE_2D, 0);

    *out_x = atlas8_cursor_x_;
    *out_y = atlas8_cursor_y_;
    *out_w = fr.width;
    *out_h = fr.height;

    atlas8_cursor_x_ += fr.width;
    atlas8_row_h_ = std::max(atlas8_row_h_, fr.height);
}

void SpriteGL3::UploadFrame16ToAtlas(const DecodedFrame16& fr, int32_t* out_x,
                                     int32_t* out_y, int32_t* out_w, int32_t* out_h) {
    EnsureAtlas16();
    if (fr.width <= 0 || fr.height <= 0 || fr.rgba.empty()) {
        *out_x = *out_y = *out_w = *out_h = 0;
        return;
    }

    if (atlas16_cursor_x_ + fr.width > MAX_ATLAS_DIM) {
        atlas16_cursor_x_ = 0;
        atlas16_cursor_y_ += atlas16_row_h_;
        atlas16_row_h_ = 0;
    }
    if (atlas16_cursor_y_ + fr.height > MAX_ATLAS_DIM) {
        atlas16_cursor_x_ = 0;
        atlas16_cursor_y_ = 0;
        atlas16_row_h_ = 0;
    }

    glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D_(GL_TEXTURE_2D, 0, atlas16_cursor_x_, atlas16_cursor_y_,
                     fr.width, fr.height, GL_RGBA, GL_UNSIGNED_BYTE, fr.rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture_(GL_TEXTURE_2D, 0);

    *out_x = atlas16_cursor_x_;
    *out_y = atlas16_cursor_y_;
    *out_w = fr.width;
    *out_h = fr.height;

    atlas16_cursor_x_ += fr.width;
    atlas16_row_h_ = std::max(atlas16_row_h_, fr.height);
}

// ---------------------------------------------------------------------------
// Draw entry points
// ---------------------------------------------------------------------------
void SpriteGL3::DrawSprite(int32_t x, int32_t y, int32_t frame,
                           CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                           bool flipX, float alpha) {
    if (!sprite) return;

    // Determine sprite type via RTTI.
    CSprite16* spr16 = dynamic_cast<CSprite16*>(sprite);
    CSprite256* spr8 = dynamic_cast<CSprite256*>(sprite);
    if (!spr16 && !spr8) return;  // unsupported bitmap type

    if (spr16) {
        const uint16_t* clut = nullptr;
        if (palette) {
            clut = palette->GetPalette(light);
        }
        if (!clut) clut = sprite->palette.GetPalette(0);

        DecodedKey16 key{spr16, clut, frame};
        auto it = decoded_cache_16_.find(key);
        DecodedEntry16* entry = nullptr;
        if (it == decoded_cache_16_.end()) {
            DecodedFrame16 fr = DecodeRle16ToRgba(spr16, frame, clut);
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
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = alpha;
        inst.shadow_level = 1.0f; inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_NORMAL;
        inst.blend_mode = (float)SPRITE_BLEND_ALPHA;
        inst.sprite_type = (float)SPRITE_16BIT_RGBA;
        inst.palette_id = 0.0f;
        inst.tilt = 0.0f;
        instances_.push_back(inst);
    } else {
        // spr8 is guaranteed non-null here
        int32_t pal_row = -1;
        if (palette) {
            pal_row = RegisterPalette(palette, light);
        }

        DecodedKey8 key{spr8, palette, frame, light};
        auto it = decoded_cache_8_.find(key);
        DecodedEntry8* entry = nullptr;
        if (it == decoded_cache_8_.end()) {
            DecodedFrame8 fr = DecodeRle8ToIndex(spr8, frame);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_8_.emplace(key, DecodedEntry8{ax, ay, aw, ah, pal_row});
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
        instances_.push_back(inst);
    }
}

void SpriteGL3::DrawShadow(int32_t x, int32_t y, int32_t frame,
                           CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                           int32_t blevel, int32_t tilt, bool flipX) {
    if (!sprite) return;

    CSprite16* spr16 = dynamic_cast<CSprite16*>(sprite);
    CSprite256* spr8 = dynamic_cast<CSprite256*>(sprite);
    if (!spr16 && !spr8) return;

    // Shadow level: br = (16 - blevel) / 16
    float shadow_level = (16 - blevel) / 16.0f;
    if (shadow_level < 0.0f) shadow_level = 0.0f;
    if (shadow_level > 1.0f) shadow_level = 1.0f;

    if (spr16) {
        const uint16_t* clut = nullptr;
        if (palette) clut = palette->GetPalette(light);
        if (!clut) clut = sprite->palette.GetPalette(0);

        DecodedKey16 key{spr16, clut, frame};
        auto it = decoded_cache_16_.find(key);
        DecodedEntry16* entry = nullptr;
        if (it == decoded_cache_16_.end()) {
            DecodedFrame16 fr = DecodeRle16ToRgba(spr16, frame, clut);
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
        inst.shadow_level = shadow_level;
        inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_SHADOW_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_DST_MUL;
        inst.sprite_type = (float)SPRITE_16BIT_RGBA;
        inst.palette_id = 0.0f;
        inst.tilt = (float)tilt / 65536.0f;
        instances_.push_back(inst);
    } else {
        // spr8 is guaranteed non-null here
        int32_t pal_row = -1;
        if (palette) pal_row = RegisterPalette(palette, light);

        DecodedKey8 key{spr8, palette, frame, light};
        auto it = decoded_cache_8_.find(key);
        DecodedEntry8* entry = nullptr;
        if (it == decoded_cache_8_.end()) {
            DecodedFrame8 fr = DecodeRle8ToIndex(spr8, frame);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_8_.emplace(key, DecodedEntry8{ax, ay, aw, ah, pal_row});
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
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
        inst.shadow_level = shadow_level;
        inst.bright_level = 1.0f;
        inst.mode = (float)SPRITE_MODE_SHADOW_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_DST_MUL;
        inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
        inst.palette_id = (pal_row >= 0) ? (float)pal_row : 0.0f;
        inst.tilt = (float)tilt / 65536.0f;
        instances_.push_back(inst);
    }
}

void SpriteGL3::DrawBrightened(int32_t x, int32_t y, int32_t frame,
                               CGameBitmap* sprite, CGamePalette* palette, int32_t light,
                               int32_t bright_level, bool flipX) {
    if (!sprite) return;

    CSprite16* spr16 = dynamic_cast<CSprite16*>(sprite);
    CSprite256* spr8 = dynamic_cast<CSprite256*>(sprite);
    if (!spr16 && !spr8) return;

    // Brighten multiplier: (16 + bright_level) / 16
    float bright_mult = (16.0f + (float)bright_level) / 16.0f;

    if (spr16) {
        const uint16_t* clut = nullptr;
        if (palette) clut = palette->GetPalette(light);
        if (!clut) clut = sprite->palette.GetPalette(0);

        DecodedKey16 key{spr16, clut, frame};
        auto it = decoded_cache_16_.find(key);
        DecodedEntry16* entry = nullptr;
        if (it == decoded_cache_16_.end()) {
            DecodedFrame16 fr = DecodeRle16ToRgba(spr16, frame, clut);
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
        inst.shadow_level = 1.0f;
        inst.bright_level = bright_mult;
        inst.mode = (float)SPRITE_MODE_LIGHT_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_SCREEN;
        inst.sprite_type = (float)SPRITE_16BIT_RGBA;
        inst.palette_id = 0.0f;
        inst.tilt = 0.0f;
        instances_.push_back(inst);
    } else {
        // spr8 is guaranteed non-null here
        int32_t pal_row = -1;
        if (palette) pal_row = RegisterPalette(palette, light);

        DecodedKey8 key{spr8, palette, frame, light};
        auto it = decoded_cache_8_.find(key);
        DecodedEntry8* entry = nullptr;
        if (it == decoded_cache_8_.end()) {
            DecodedFrame8 fr = DecodeRle8ToIndex(spr8, frame);
            if (fr.width <= 0 || fr.height <= 0) return;
            int32_t ax, ay, aw, ah;
            UploadFrame8ToAtlas(fr, &ax, &ay, &aw, &ah);
            if (aw <= 0) return;
            auto [it2, inserted] = decoded_cache_8_.emplace(key, DecodedEntry8{ax, ay, aw, ah, pal_row});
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
        inst.r = 1.0f; inst.g = 1.0f; inst.b = 1.0f; inst.a = 1.0f;
        inst.shadow_level = 1.0f;
        inst.bright_level = bright_mult;
        inst.mode = (float)SPRITE_MODE_LIGHT_MUL;
        inst.blend_mode = (float)SPRITE_BLEND_SCREEN;
        inst.sprite_type = (float)SPRITE_8BIT_INDEXED;
        inst.palette_id = (pal_row >= 0) ? (float)pal_row : 0.0f;
        inst.tilt = 0.0f;
        instances_.push_back(inst);
    }
}

// ---------------------------------------------------------------------------
// BeginFrame
// ---------------------------------------------------------------------------
void SpriteGL3::BeginFrame(int32_t screen_w, int32_t screen_h) {
    screen_w_ = screen_w;
    screen_h_ = screen_h;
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

    // Рендерим в тот же FBO, что и террейн ( caller вызывает
    // TerrainGL3::BindFramebuffer() перед BeginFrame, либо мы привязываем
    // terrain FBO здесь сами ).
    GetTerrainGL3().BindFramebuffer();

    glUseProgram_(program_);
    glBindVertexArray_(vao_);

    glActiveTexture_(GL_TEXTURE0);
    glBindTexture_(GL_TEXTURE_2D, atlas16_tex_);
    if (u_atlas16_ >= 0) glUniform1i_(u_atlas16_, 0);

    glActiveTexture_(GL_TEXTURE1);
    glBindTexture_(GL_TEXTURE_2D, atlas8_tex_);
    if (u_atlas8_ >= 0) glUniform1i_(u_atlas8_, 1);

    glActiveTexture_(GL_TEXTURE2);
    glBindTexture_(GL_TEXTURE_2D, palette_tex_);
    if (u_palette_ >= 0) glUniform1i_(u_palette_, 2);

    if (u_screen_ >= 0) {
        glUniform2f_(u_screen_, (float)screen_w_, (float)screen_h_);
    }

    // Загружаем буфер инстансов один раз.
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_inst_);
    size_t inst_bytes = instances_.size() * sizeof(SpriteInstance);
    glBufferData_(GL_ARRAY_BUFFER, inst_bytes, instances_.data(), GL_STREAM_DRAW);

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
            glBlendFunc_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else if (cur_blend == (float)SPRITE_BLEND_DST_MUL) {
            glEnable(GL_BLEND);
            glBlendFunc_(GL_DST_COLOR, GL_ZERO);
        } else if (cur_blend == (float)SPRITE_BLEND_SCREEN) {
            glEnable(GL_BLEND);
            glBlendFunc_(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        }

        if (glDrawArraysInstancedBaseInstance_) {
            glDrawArraysInstancedBaseInstance_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count, (GLuint)i);
        } else {
            // Fallback: без base_instance рисуем всё одной партией alpha-blend.
            glEnable(GL_BLEND);
            glBlendFunc_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArraysInstanced_(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)instances_.size());
            glDisable(GL_BLEND);
            break;
        }
        i = j;
    }

    glDisable(GL_BLEND);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glActiveTexture_(GL_TEXTURE1);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glActiveTexture_(GL_TEXTURE2);
    glBindTexture_(GL_TEXTURE_2D, 0);
    glActiveTexture_(GL_TEXTURE0);
    glBindVertexArray_(0);
    glUseProgram_(0);

    instances_.clear();
}
