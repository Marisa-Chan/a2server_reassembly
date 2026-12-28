#include "gfx_presenter.h"

#include "sdl_platform.h"
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include "patch/client_config.h"
#include "patch/tangar_log.h"

#include <cstring>
#include <vector>

#include "gfx_terrain_gl3.h"
#include "gfx_sprite_gl3.h"
#include "gfx_gl_static.h"

namespace OpenGL3 {
PFNGLACTIVETEXTUREPROC glActiveTexture_;
PFNGLATTACHSHADERPROC glAttachShader_;
PFNGLBINDBUFFERPROC glBindBuffer_;
PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer_;
PFNGLBINDTEXTUREPROC_T glBindTexture_;
PFNGLBINDVERTEXARRAYPROC glBindVertexArray_;
PFNGLBLENDFUNCPROC_T glBlendFunc_;
PFNGLBUFFERDATAPROC glBufferData_;
PFNGLBUFFERSUBDATAPROC glBufferSubData_;
PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus_;
PFNGLCOMPILESHADERPROC glCompileShader_;
PFNGLCREATEPROGRAMPROC glCreateProgram_;
PFNGLCREATESHADERPROC glCreateShader_;
PFNGLDELETEBUFFERSPROC glDeleteBuffers_;
PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers_;
PFNGLDELETEPROGRAMPROC glDeleteProgram_;
PFNGLDELETESHADERPROC glDeleteShader_;
PFNGLDELETETEXTURESPROC_T glDeleteTextures_;
PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays_;
PFNGLDISABLEPROC_T glDisable_;
PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T glDrawArraysInstancedBaseInstance_;
PFNGLDRAWARRAYSINSTANCEDPROC_T glDrawArraysInstanced_;
PFNGLDRAWARRAYSPROC_T glDrawArrays_;
PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray_;
PFNGLENABLEPROC_T glEnable_;
PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D_;
PFNGLGENBUFFERSPROC glGenBuffers_;
PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers_;
PFNGLGENTEXTURESPROC_T glGenTextures_;
PFNGLGENVERTEXARRAYSPROC glGenVertexArrays_;
PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog_;
PFNGLGETPROGRAMIVPROC glGetProgramiv_;
PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog_;
PFNGLGETSHADERIVPROC glGetShaderiv_;
PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation_;
PFNGLLINKPROGRAMPROC glLinkProgram_;
PFNGLPIXELSTOREIPROC_T glPixelStorei_;
PFNGLREADPIXELSPROC_T glReadPixels_;
PFNGLSHADERSOURCEPROC glShaderSource_;
PFNGLTEXIMAGE2DPROC_T glTexImage2D_;
PFNGLTEXPARAMETERIPROC_T glTexParameteri_;
PFNGLTEXSUBIMAGE2DPROC_T glTexSubImage2D_;
PFNGLUNIFORM1FPROC glUniform1f_;
PFNGLUNIFORM1IPROC glUniform1i_;
PFNGLUNIFORM2FPROC glUniform2f_;
PFNGLUNIFORM3FPROC glUniform3f_;
PFNGLUNIFORM4FPROC glUniform4f_;
PFNGLUSEPROGRAMPROC glUseProgram_;
PFNGLVERTEXATTRIBDIVISORPROC_T glVertexAttribDivisor_;
PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer_;
}

// OpenGL 3.3 Presenter (shader-based, PBO + GPU RGB565 conversion).
// Uses SDL to create the OpenGL 3.3 core context.
class OpenGL3Presenter final : public IGfxPresenter {
public:
    explicit OpenGL3Presenter();
    ~OpenGL3Presenter() override;

    const char* Name() const override {return "rawgl3";};
    // rawgl3 composites terrain FBO + GUI FBO + video + cursor on the GPU and
    // does not consume the CPU RGB565 compose buffer.
    bool RequiresComposeBuffer() const override { return false; }
    bool Init() override;
    void Shutdown() override;
    bool CanPresent(MainWindow* mwnd) const override;
    void Present(const Vector2D<uint16_t>& compose_buf,
                 const Rect& screen_size,
                 const Rect& display_size,
                 const Rect& dirty_rect,
                 bool upload_frame,
                 const GpuCursorOverlay* cursor) override;
    bool CaptureFrame(int32_t width, int32_t height, std::vector<uint8_t>& out_rgba) override;

private:
    void DrawScene(int32_t src_w, int32_t src_h, const GpuCursorOverlay* cursor);
    void DrawCursorOverlay(int32_t src_w, int32_t src_h, int32_t dst_w, int32_t dst_h, const GpuCursorOverlay* cursor);
    void DrawVideoOverlay(int32_t src_w, int32_t src_h);
    bool EnsureCursorAtlasEntry(const GpuCursorOverlay* cursor, int32_t* out_x, int32_t* out_y);
    void ResizeCursorAtlas(int32_t new_size);
    GLuint CompileVideoProgram();

    SDL_GLContext sdl_gl_context_ = nullptr;

    bool initialized_ = false;
    GLuint cursor_program_ = 0;
    GLuint terrain_program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint terrain_vao_ = 0;
    GLuint terrain_vbo_ = 0;
    // Отдельный атлас курсоров (premultiplied RGBA8): каждый кадр курсора
    // загружается в него один раз (по image_id) и больше не перезаливается.
    GLuint cursor_atlas_tex_ = 0;
    int32_t cursor_atlas_size_ = 0;
    int32_t cursor_atlas_x_ = 0;
    int32_t cursor_atlas_y_ = 0;
    int32_t cursor_atlas_row_h_ = 0;
    struct CursorAtlasEntry {
        uint64_t image_id = 0;
        int32_t x = 0;
        int32_t y = 0;
        int32_t w = 0;
        int32_t h = 0;
        std::vector<uint32_t> pixels; // для перепаковки при росте атласа
    };
    std::vector<CursorAtlasEntry> cursor_atlas_entries_;
    GLuint cursor_vao_ = 0;
    GLuint cursor_vbo_ = 0;
    GLint cursor_tex_loc_ = -1;
    GLint cursor_rect_loc_ = -1;
    GLint cursor_screen_loc_ = -1;
    GLint cursor_uv_loc_ = -1;

    GLint terrain_tex_loc_ = -1;
    GLint gui_tex_loc_ = -1;
    GLuint gui_program_ = 0;   // композитинг GUI-слоя (RGBA8, настоящий alpha)

    // Smacker video overlay (topmost opaque pass): R8 index texture + 256x1
    // palette texture, palette lookup in the fragment shader.
    GLuint video_program_ = 0;
    GLuint video_vao_ = 0;
    GLuint video_vbo_ = 0;
    GLuint video_idx_tex_ = 0;
    GLuint video_pal_tex_ = 0;

};

// -------------------------------------------------------------------
// OpenGL 3.3 Presenter (shader-based, PBO + GPU RGB565 conversion)
// Uses SDL to create the OpenGL 3.3 core context.
// -------------------------------------------------------------------

OpenGL3Presenter::OpenGL3Presenter()
    : IGfxPresenter()
    , vao_(0)
    , vbo_(0)
    , terrain_vao_(0)
    , terrain_vbo_(0)
    , initialized_(false)
{
}

// OpenGL 3.3 Presenter destructor - clean up all OpenGL resources.
OpenGL3Presenter::~OpenGL3Presenter() {
    Shutdown();
}

bool OpenGL3Presenter::Init() {
    if (initialized_) {
        return true; // Already initialized.
    }
    if (g_sdl_window == nullptr) {
        return false;
    }

    // Set OpenGL attributes before creating context.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    // Create an OpenGL context using SDL.
    // On Windows, SDL_GL_CreateContext will use wglCreateContext internally.
    sdl_gl_context_ = SDL_GL_CreateContext(reinterpret_cast<SDL_Window*>(g_sdl_window));
    if (sdl_gl_context_ == nullptr) {
        log_format("Presenter: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return false;
    }

    // Make the context current on the main thread initially.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), sdl_gl_context_)) {
        log_format("Presenter: SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
        Shutdown();
        return false;
    }

    // Match SDL presenter vsync policy: enable vsync only when max_fps is
    // explicitly capped at <= 60; otherwise disable it so WGL/driver default
    // swap interval (1) doesn't cap rawgl3 to the monitor refresh rate.
    const bool want_vsync = (tangar_cfg::max_fps > 0 && tangar_cfg::max_fps <= 60);
    SDL_GL_SetSwapInterval(want_vsync ? 1 : 0);

    // Check OpenGL version >= 3.3.
    int gl_major = 0, gl_minor = 0;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &gl_major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &gl_minor);
    if (gl_major < 3 || (gl_major == 3 && gl_minor < 3)) {
        log_format("Presenter: OpenGL 3.3+ context required, got %d.%d\n", gl_major, gl_minor);
        Shutdown();
        return false;
    }

    // Initialize OpenGL function pointers via SDL_GL_GetProcAddress.
    OpenGL3::glActiveTexture_ = (PFNGLACTIVETEXTUREPROC) SDL_GL_GetProcAddress("glActiveTexture");
    OpenGL3::glAttachShader_ = (PFNGLATTACHSHADERPROC) SDL_GL_GetProcAddress("glAttachShader");
    OpenGL3::glBindBuffer_ = (PFNGLBINDBUFFERPROC) SDL_GL_GetProcAddress("glBindBuffer");
    OpenGL3::glBindFramebuffer_ = (PFNGLBINDFRAMEBUFFERPROC) SDL_GL_GetProcAddress("glBindFramebuffer");
    OpenGL3::glBindTexture_ = (PFNGLBINDTEXTUREPROC_T) SDL_GL_GetProcAddress("glBindTexture");
    OpenGL3::glBindVertexArray_ = (PFNGLBINDVERTEXARRAYPROC) SDL_GL_GetProcAddress("glBindVertexArray");
    OpenGL3::glBlendFunc_ = (PFNGLBLENDFUNCPROC_T) SDL_GL_GetProcAddress("glBlendFunc");
    OpenGL3::glBufferData_ = (PFNGLBUFFERDATAPROC) SDL_GL_GetProcAddress("glBufferData");
    OpenGL3::glBufferSubData_ = (PFNGLBUFFERSUBDATAPROC) SDL_GL_GetProcAddress("glBufferSubData");
    OpenGL3::glCheckFramebufferStatus_ = (PFNGLCHECKFRAMEBUFFERSTATUSPROC) SDL_GL_GetProcAddress("glCheckFramebufferStatus");
    OpenGL3::glCompileShader_ = (PFNGLCOMPILESHADERPROC) SDL_GL_GetProcAddress("glCompileShader");
    OpenGL3::glCreateProgram_ = (PFNGLCREATEPROGRAMPROC) SDL_GL_GetProcAddress("glCreateProgram");
    OpenGL3::glCreateShader_ = (PFNGLCREATESHADERPROC) SDL_GL_GetProcAddress("glCreateShader");
    OpenGL3::glDeleteBuffers_ = (PFNGLDELETEBUFFERSPROC) SDL_GL_GetProcAddress("glDeleteBuffers");
    OpenGL3::glDeleteFramebuffers_ = (PFNGLDELETEFRAMEBUFFERSPROC) SDL_GL_GetProcAddress("glDeleteFramebuffers");
    OpenGL3::glDeleteProgram_ = (PFNGLDELETEPROGRAMPROC) SDL_GL_GetProcAddress("glDeleteProgram");
    OpenGL3::glDeleteShader_ = (PFNGLDELETESHADERPROC) SDL_GL_GetProcAddress("glDeleteShader");
    OpenGL3::glDeleteTextures_ = (PFNGLDELETETEXTURESPROC_T) SDL_GL_GetProcAddress("glDeleteTextures");
    OpenGL3::glDeleteVertexArrays_ = (PFNGLDELETEVERTEXARRAYSPROC) SDL_GL_GetProcAddress("glDeleteVertexArrays");
    OpenGL3::glDisable_ = (PFNGLDISABLEPROC_T) SDL_GL_GetProcAddress("glDisable");
    OpenGL3::glDrawArraysInstancedBaseInstance_ = (PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T) SDL_GL_GetProcAddress("glDrawArraysInstancedBaseInstance");
    OpenGL3::glDrawArraysInstanced_ = (PFNGLDRAWARRAYSINSTANCEDPROC_T) SDL_GL_GetProcAddress("glDrawArraysInstanced");
    OpenGL3::glDrawArrays_ = (PFNGLDRAWARRAYSPROC_T) SDL_GL_GetProcAddress("glDrawArrays");
    OpenGL3::glEnableVertexAttribArray_ = (PFNGLENABLEVERTEXATTRIBARRAYPROC) SDL_GL_GetProcAddress("glEnableVertexAttribArray");
    OpenGL3::glEnable_ = (PFNGLENABLEPROC_T) SDL_GL_GetProcAddress("glEnable");
    OpenGL3::glFramebufferTexture2D_ = (PFNGLFRAMEBUFFERTEXTURE2DPROC) SDL_GL_GetProcAddress("glFramebufferTexture2D");
    OpenGL3::glGenBuffers_ = (PFNGLGENBUFFERSPROC) SDL_GL_GetProcAddress("glGenBuffers");
    OpenGL3::glGenFramebuffers_ = (PFNGLGENFRAMEBUFFERSPROC) SDL_GL_GetProcAddress("glGenFramebuffers");
    OpenGL3::glGenTextures_ = (PFNGLGENTEXTURESPROC_T) SDL_GL_GetProcAddress("glGenTextures");
    OpenGL3::glGenVertexArrays_ = (PFNGLGENVERTEXARRAYSPROC) SDL_GL_GetProcAddress("glGenVertexArrays");
    OpenGL3::glGetProgramInfoLog_ = (PFNGLGETPROGRAMINFOLOGPROC) SDL_GL_GetProcAddress("glGetProgramInfoLog");
    OpenGL3::glGetProgramiv_ = (PFNGLGETPROGRAMIVPROC) SDL_GL_GetProcAddress("glGetProgramiv");
    OpenGL3::glGetShaderInfoLog_ = (PFNGLGETSHADERINFOLOGPROC) SDL_GL_GetProcAddress("glGetShaderInfoLog");
    OpenGL3::glGetShaderiv_ = (PFNGLGETSHADERIVPROC) SDL_GL_GetProcAddress("glGetShaderiv");
    OpenGL3::glGetUniformLocation_ = (PFNGLGETUNIFORMLOCATIONPROC) SDL_GL_GetProcAddress("glGetUniformLocation");
    OpenGL3::glLinkProgram_ = (PFNGLLINKPROGRAMPROC) SDL_GL_GetProcAddress("glLinkProgram");
    OpenGL3::glPixelStorei_ = (PFNGLPIXELSTOREIPROC_T) SDL_GL_GetProcAddress("glPixelStorei");
    OpenGL3::glReadPixels_ = (PFNGLREADPIXELSPROC_T) SDL_GL_GetProcAddress("glReadPixels");
    OpenGL3::glShaderSource_ = (PFNGLSHADERSOURCEPROC) SDL_GL_GetProcAddress("glShaderSource");
    OpenGL3::glTexImage2D_ = (PFNGLTEXIMAGE2DPROC_T) SDL_GL_GetProcAddress("glTexImage2D");
    OpenGL3::glTexParameteri_ = (PFNGLTEXPARAMETERIPROC_T) SDL_GL_GetProcAddress("glTexParameteri");
    OpenGL3::glTexSubImage2D_ = (PFNGLTEXSUBIMAGE2DPROC_T) SDL_GL_GetProcAddress("glTexSubImage2D");
    OpenGL3::glUniform1f_ = (PFNGLUNIFORM1FPROC) SDL_GL_GetProcAddress("glUniform1f");
    OpenGL3::glUniform1i_ = (PFNGLUNIFORM1IPROC) SDL_GL_GetProcAddress("glUniform1i");
    OpenGL3::glUniform2f_ = (PFNGLUNIFORM2FPROC) SDL_GL_GetProcAddress("glUniform2f");
    OpenGL3::glUniform3f_ = (PFNGLUNIFORM3FPROC) SDL_GL_GetProcAddress("glUniform3f");
    OpenGL3::glUniform4f_ = (PFNGLUNIFORM4FPROC) SDL_GL_GetProcAddress("glUniform4f");
    OpenGL3::glUseProgram_ = (PFNGLUSEPROGRAMPROC) SDL_GL_GetProcAddress("glUseProgram");
    OpenGL3::glVertexAttribDivisor_ = (PFNGLVERTEXATTRIBDIVISORPROC_T) SDL_GL_GetProcAddress("glVertexAttribDivisor");
    OpenGL3::glVertexAttribPointer_ = (PFNGLVERTEXATTRIBPOINTERPROC) SDL_GL_GetProcAddress("glVertexAttribPointer");

    GLint ok = 0;

    // ----- Terrain background shader (RGBA8 -> RGB) -----
    static const char* kTerrainVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 pos;\n"
        "layout(location = 1) in vec2 uv;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    gl_Position = vec4(pos, 0.0, 1.0);\n"
        "    v_uv = uv;\n"
        "}\n";

    static const char* kTerrainFragmentShader =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D tex;\n"
        "void main() {\n"
        // Terrain FBO row 0 = bottom (rendered via gl_Position), but the shared
        // quad maps v=0 to the top of the screen (compose_buf convention).
        // Flip V so the terrain is not upside-down.
        "    fragColor = vec4(texture(tex, vec2(v_uv.x, 1.0 - v_uv.y)).rgb, 1.0);\n"
        "}\n";

    GLuint tvs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
    OpenGL3::glShaderSource_(tvs, 1, &kTerrainVertexShader, nullptr);
    OpenGL3::glCompileShader_(tvs);
    ok = 0;
    OpenGL3::glGetShaderiv_(tvs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(tvs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1, '\0');
        OpenGL3::glGetShaderInfoLog_(tvs, static_cast<GLsizei>(log.size()), nullptr, log.data());
        log_format("Presenter: terrain vertex shader compile log:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(tvs);
        Shutdown();
        return false;
    }

    GLuint tfs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
    OpenGL3::glShaderSource_(tfs, 1, &kTerrainFragmentShader, nullptr);
    OpenGL3::glCompileShader_(tfs);
    ok = 0;
    OpenGL3::glGetShaderiv_(tfs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetShaderiv_(tfs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1, '\0');
        OpenGL3::glGetShaderInfoLog_(tfs, static_cast<GLsizei>(log.size()), nullptr, log.data());
        log_format("Presenter: terrain fragment shader compile log:\n%s\n", log.data());
        OpenGL3::glDeleteShader_(tvs);
        OpenGL3::glDeleteShader_(tfs);
        Shutdown();
        return false;
    }

    terrain_program_ = OpenGL3::glCreateProgram_();
    if (terrain_program_ == 0) {
#ifdef A2CLIENT
        log_format("Presenter: glCreateProgram (terrain) failed\n");
#endif
        OpenGL3::glDeleteShader_(tvs);
        OpenGL3::glDeleteShader_(tfs);
        Shutdown();
        return false;
    }

    OpenGL3::glAttachShader_(terrain_program_, tvs);
    OpenGL3::glAttachShader_(terrain_program_, tfs);
    OpenGL3::glLinkProgram_(terrain_program_);
    ok = 0;
    OpenGL3::glGetProgramiv_(terrain_program_, GL_LINK_STATUS, &ok);
    OpenGL3::glDeleteShader_(tvs);
    OpenGL3::glDeleteShader_(tfs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        OpenGL3::glGetProgramiv_(terrain_program_, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        OpenGL3::glGetProgramInfoLog_(terrain_program_, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: terrain program link log:\n%s\n", log.data());
#endif
        OpenGL3::glDeleteProgram_(terrain_program_);
        terrain_program_ = 0;
        Shutdown();
        return false;
    }

    terrain_tex_loc_ = OpenGL3::glGetUniformLocation_(terrain_program_, "tex");

    // ----- GUI-layer shader (RGBA8, premultiplied alpha over terrain) -----
    // GUI рисуется в gui_fbo через SpriteGL3 (та же ориентация, что у terrain
    // FBO: строка 0 = низ), поэтому V переворачивается, как и для terrain.
    // Blend = ONE, ONE_MINUS_SRC_ALPHA (premultiplied): альфа=0 => прозрачно.
    static const char* kGuiVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 pos;\n"
        "layout(location = 1) in vec2 uv;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    gl_Position = vec4(pos, 0.0, 1.0);\n"
        "    v_uv = uv;\n"
        "}\n";

    static const char* kGuiFragmentShader =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D tex;\n"
        "void main() {\n"
        "    fragColor = texture(tex, vec2(v_uv.x, 1.0 - v_uv.y));\n"
        "}\n";

    gui_program_ = OpenGL3::glCreateProgram_();
    if (gui_program_ != 0) {
        GLuint gvs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
        OpenGL3::glShaderSource_(gvs, 1, &kGuiVertexShader, nullptr);
        OpenGL3::glCompileShader_(gvs);
        GLuint gfs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
        OpenGL3::glShaderSource_(gfs, 1, &kGuiFragmentShader, nullptr);
        OpenGL3::glCompileShader_(gfs);
        GLint gvs_ok = 0, gfs_ok = 0;
        OpenGL3::glGetShaderiv_(gvs, GL_COMPILE_STATUS, &gvs_ok);
        OpenGL3::glGetShaderiv_(gfs, GL_COMPILE_STATUS, &gfs_ok);
        if (gvs_ok == GL_TRUE && gfs_ok == GL_TRUE) {
            OpenGL3::glAttachShader_(gui_program_, gvs);
            OpenGL3::glAttachShader_(gui_program_, gfs);
            OpenGL3::glLinkProgram_(gui_program_);
            GLint link_ok = 0;
            OpenGL3::glGetProgramiv_(gui_program_, GL_LINK_STATUS, &link_ok);
            if (link_ok != GL_TRUE) {
                OpenGL3::glDeleteProgram_(gui_program_);
                gui_program_ = 0;
            }
        } else {
            OpenGL3::glDeleteProgram_(gui_program_);
            gui_program_ = 0;
        }
        OpenGL3::glDeleteShader_(gvs);
        OpenGL3::glDeleteShader_(gfs);
    }
    this->gui_tex_loc_ = -1;
    if (gui_program_ != 0) {
        this->gui_tex_loc_ = OpenGL3::glGetUniformLocation_(gui_program_, "tex");
    }

    // ----- VAO for terrain fullscreen quad (a_cid at location 0) -----
    float terrain_quad_cid[] = { 0.0f, 1.0f, 2.0f, 3.0f };
    OpenGL3::glGenVertexArrays_(1, &terrain_vao_);
    OpenGL3::glBindVertexArray_(terrain_vao_);
    OpenGL3::glGenBuffers_(1, &terrain_vbo_);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, terrain_vbo_);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(terrain_quad_cid), terrain_quad_cid, GL_STATIC_DRAW);
    OpenGL3::glEnableVertexAttribArray_(0);
    OpenGL3::glVertexAttribPointer_(0, 1, GL_FLOAT, GL_FALSE, sizeof(float), reinterpret_cast<void*>(0));
    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, 0);

    // ----- Cursor overlay shader (premultiplied ARGB8888 / BGRA quad) -----
    // Квад статический (unit corners 0..1), позиция/размер/UV-подпрямоугольник
    // в атласе передаются через uniform'ы — VBO не перезаливается каждый кадр.
    static const char* kCursorVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 corner;\n"
        "out vec2 v_uv;\n"
        "uniform vec4 u_rect;\n"   // draw_x, draw_y, width, height (logical px)
        "uniform vec4 u_screen;\n" // screen_w, screen_h, -, -
        "uniform vec4 u_uv;\n"     // u0, v0, u1, v1
        "void main() {\n"
        "    float x = u_rect.x + corner.x * u_rect.z;\n"
        "    float y = u_rect.y + corner.y * u_rect.w;\n"
        "    gl_Position = vec4(2.0 * x / u_screen.x - 1.0, 1.0 - 2.0 * y / u_screen.y, 0.0, 1.0);\n"
        "    v_uv = mix(u_uv.xy, u_uv.zw, corner);\n"
        "}\n";

    static const char* kCursorFragmentShader =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D tex;\n"
        "void main() {\n"
        "    fragColor = texture(tex, v_uv);\n"
        "}\n";

    this->cursor_program_ = OpenGL3::glCreateProgram_();
    if (this->cursor_program_ != 0) {
        GLuint cvs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
        OpenGL3::glShaderSource_(cvs, 1, &kCursorVertexShader, nullptr);
        OpenGL3::glCompileShader_(cvs);
        GLint cvs_ok = 0;
        OpenGL3::glGetShaderiv_(cvs, GL_COMPILE_STATUS, &cvs_ok);

        GLuint cfs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
        OpenGL3::glShaderSource_(cfs, 1, &kCursorFragmentShader, nullptr);
        OpenGL3::glCompileShader_(cfs);
        GLint cfs_ok = 0;
        OpenGL3::glGetShaderiv_(cfs, GL_COMPILE_STATUS, &cfs_ok);

        if (cvs_ok == GL_TRUE && cfs_ok == GL_TRUE) {
            OpenGL3::glAttachShader_(this->cursor_program_, cvs);
            OpenGL3::glAttachShader_(this->cursor_program_, cfs);
            OpenGL3::glLinkProgram_(this->cursor_program_);
            GLint link_ok = 0;
            OpenGL3::glGetProgramiv_(this->cursor_program_, GL_LINK_STATUS, &link_ok);
            if (link_ok != GL_TRUE) {
                OpenGL3::glDeleteProgram_(this->cursor_program_);
                this->cursor_program_ = 0;
            }
        } else {
            OpenGL3::glDeleteProgram_(this->cursor_program_);
            this->cursor_program_ = 0;
        }
        OpenGL3::glDeleteShader_(cvs);
        OpenGL3::glDeleteShader_(cfs);
    }
    this->cursor_tex_loc_ = -1;
    this->cursor_rect_loc_ = -1;
    this->cursor_screen_loc_ = -1;
    this->cursor_uv_loc_ = -1;
    if (this->cursor_program_ != 0) {
        this->cursor_tex_loc_ = OpenGL3::glGetUniformLocation_(this->cursor_program_, "tex");
        this->cursor_rect_loc_ = OpenGL3::glGetUniformLocation_(this->cursor_program_, "u_rect");
        this->cursor_screen_loc_ = OpenGL3::glGetUniformLocation_(this->cursor_program_, "u_screen");
        this->cursor_uv_loc_ = OpenGL3::glGetUniformLocation_(this->cursor_program_, "u_uv");
    }

    // ----- Fullscreen quad: two triangles (4 vertices, triangle strip). -----
    float quad[] = {
        // pos        uv
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };
    OpenGL3::glGenVertexArrays_(1, &vao_);
    OpenGL3::glBindVertexArray_(vao_);
    OpenGL3::glGenBuffers_(1, &vbo_);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, vbo_);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    OpenGL3::glEnableVertexAttribArray_(0);
    OpenGL3::glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    OpenGL3::glEnableVertexAttribArray_(1);
    OpenGL3::glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    OpenGL3::glBindVertexArray_(0);

    // Initialize the shader-based terrain renderer (rawgl3).  It shares the
    // same OpenGL 3.3 context and loads its own shaders / VAO / FBO here.
    if (!GetTerrainGL3().Init()) {
        // Non-fatal: terrain falls back to the software renderer if GL init fails.
    }

    // Initialize the shader-based sprite renderer.  Must be called before any
    // DrawSprite/DrawShadow calls, otherwise GL function pointers are null.
    if (!GetSpriteGL3().Init()) {
        // Non-fatal: sprites fall back to the software renderer if GL init fails.
    }

    initialized_ = true;
    return true;
}

void OpenGL3Presenter::Shutdown() {
    if (!this->initialized_ && this->sdl_gl_context_ == nullptr) {
        return;
    }

    if (g_sdl_window != nullptr && this->sdl_gl_context_ != nullptr &&
        SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
        GetSpriteGL3().Shutdown();
        GetTerrainGL3().Shutdown();
        if (this->vao_ != 0) {
            OpenGL3::glDeleteVertexArrays_(1, &this->vao_);
        }
        if (this->vbo_ != 0) {
            OpenGL3::glDeleteBuffers_(1, &this->vbo_);
        }
        if (this->terrain_vao_ != 0) {
            OpenGL3::glDeleteVertexArrays_(1, &this->terrain_vao_);
        }
        if (this->terrain_vbo_ != 0) {
            OpenGL3::glDeleteBuffers_(1, &this->terrain_vbo_);
        }
        if (this->cursor_atlas_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_atlas_tex_);
        }
        if (this->cursor_vao_ != 0) {
            OpenGL3::glDeleteVertexArrays_(1, &this->cursor_vao_);
        }
        if (this->cursor_vbo_ != 0) {
            OpenGL3::glDeleteBuffers_(1, &this->cursor_vbo_);
        }
        if (this->terrain_program_ != 0) {
            OpenGL3::glDeleteProgram_(this->terrain_program_);
        }
        if (this->cursor_program_ != 0) {
            OpenGL3::glDeleteProgram_(this->cursor_program_);
        }
        if (this->gui_program_ != 0) {
            OpenGL3::glDeleteProgram_(this->gui_program_);
        }
        if (this->video_program_ != 0) {
            OpenGL3::glDeleteProgram_(this->video_program_);
        }
        if (this->video_vao_ != 0) {
            OpenGL3::glDeleteVertexArrays_(1, &this->video_vao_);
        }
        if (this->video_vbo_ != 0) {
            OpenGL3::glDeleteBuffers_(1, &this->video_vbo_);
        }
        if (this->video_idx_tex_ != 0) {
            glDeleteTextures(1, &this->video_idx_tex_);
        }
        if (this->video_pal_tex_ != 0) {
            glDeleteTextures(1, &this->video_pal_tex_);
        }
    }

    // Release the context.
    if (this->sdl_gl_context_ != nullptr) {
        SDL_GL_MakeCurrent(nullptr, nullptr);
        SDL_GL_DestroyContext(this->sdl_gl_context_);
        this->sdl_gl_context_ = nullptr;
    }

    this->vao_ = 0;
    this->vbo_ = 0;
    this->terrain_vao_ = 0;
    this->terrain_vbo_ = 0;
    this->cursor_atlas_tex_ = 0;
    this->cursor_atlas_size_ = 0;
    this->cursor_atlas_x_ = 0;
    this->cursor_atlas_y_ = 0;
    this->cursor_atlas_row_h_ = 0;
    this->cursor_atlas_entries_.clear();
    this->cursor_vao_ = 0;
    this->cursor_vbo_ = 0;
    this->cursor_tex_loc_ = -1;
    this->cursor_rect_loc_ = -1;
    this->cursor_screen_loc_ = -1;
    this->cursor_uv_loc_ = -1;
    this->terrain_tex_loc_ = -1;
    this->gui_tex_loc_ = -1;
    this->terrain_program_ = 0;
    this->cursor_program_ = 0;
    this->gui_program_ = 0;
    this->video_program_ = 0;
    this->video_vao_ = 0;
    this->video_vbo_ = 0;
    this->video_idx_tex_ = 0;
    this->video_pal_tex_ = 0;
    OpenGL3::glReadPixels_ = nullptr;

    this->initialized_ = false;
}

bool OpenGL3Presenter::CanPresent(MainWindow* mwnd) const {
    if (mwnd == nullptr || !initialized_) {
        return false;
    }
    return true;
}

void OpenGL3Presenter::Present(const Vector2D<uint16_t>& compose_buf,
                               const Rect& screen_size,
                               const Rect& display_size,
                               const Rect& dirty_rect,
                               bool upload_frame,
                               const GpuCursorOverlay* cursor) {
    (void)compose_buf;
    (void)dirty_rect;
    (void)upload_frame;
    if (!this->initialized_) {
        return;
    }

    const int32_t src_w = screen_size.right;
    const int32_t src_h = screen_size.bottom;
    if (src_w <= 0 || src_h <= 0) {
        return;
    }

    // Make sure the context is current on the presenting thread (skip redundant
    // wglMakeCurrent overhead when it is already bound).
    if (SDL_GL_GetCurrentContext() != this->sdl_gl_context_) {
        if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
            return;
        }
    }

    // No CPU compose-buffer upload here: rawgl3 presents GPU layers directly.

    // Set up the viewport.
    int32_t dst_w = (display_size.right > 0 && display_size.bottom > 0) ? display_size.right : src_w;
    int32_t dst_h = (display_size.right > 0 && display_size.bottom > 0) ? display_size.bottom : src_h;

    // Get window size from SDL for proper viewport.
    int actual_w = 0;
    int actual_h = 0;
    SDL_GetWindowSize(reinterpret_cast<SDL_Window*>(g_sdl_window), &actual_w, &actual_h);
    if (actual_w > 0 && actual_h > 0) {
        dst_w = actual_w;
        dst_h = actual_h;
    }

    glViewport(0, 0, dst_w, dst_h);
    this->DrawScene(src_w, src_h, cursor);

    // Swap buffers to present.
    SDL_GL_SwapWindow(reinterpret_cast<SDL_Window*>(g_sdl_window));
}

bool OpenGL3Presenter::CaptureFrame(int32_t width, int32_t height, std::vector<uint8_t>& out_rgba) {
    if (!this->initialized_ || width <= 0 || height <= 0 || OpenGL3::glReadPixels_ == nullptr) {
        return false;
    }
    if (SDL_GL_GetCurrentContext() != this->sdl_gl_context_) {
        if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
            return false;
        }
    }
    // Composite the current GPU layers into the back buffer at the logical
    // screen resolution (no window swap) and read it back. Cursor is omitted,
    // matching the CPU screenshot path (ComposePresentBuffer draw_cursor=false).
    glViewport(0, 0, width, height);
    this->DrawScene(width, height, nullptr);

    std::vector<uint8_t> bottom_up(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    OpenGL3::glReadPixels_(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, bottom_up.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    out_rgba.resize(bottom_up.size());
    const size_t row_bytes = static_cast<size_t>(width) * 4u;
    for (int32_t y = 0; y < height; y++) {
        const uint8_t* src = bottom_up.data() + static_cast<size_t>(height - 1 - y) * row_bytes;
        uint8_t* dst = out_rgba.data() + static_cast<size_t>(y) * row_bytes;
        std::memcpy(dst, src, row_bytes);
        for (int32_t x = 0; x < width; x++) {
            dst[static_cast<size_t>(x) * 4u + 3u] = 255u;
        }
    }
    return true;
}

void OpenGL3Presenter::DrawScene(int32_t src_w, int32_t src_h, const GpuCursorOverlay* cursor) {
    // Clear the entire screen to black at the start of each frame so UI elements
    // don't leave traces when they don't cover the full screen.
    OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Pass 1: draw terrain_texture (RGBA8) as background.
    GLuint terrain_tex = GetTerrainGL3().terrain_texture();
    bool terrain_ready = (terrain_tex != 0 && GetTerrainGL3().initialized() && this->terrain_program_ != 0);
    if (terrain_ready) {
        OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        OpenGL3::glUseProgram_(this->terrain_program_);
        if (this->terrain_tex_loc_ >= 0) {
            OpenGL3::glUniform1i_(this->terrain_tex_loc_, 0);
        }
        OpenGL3::glBindVertexArray_(this->vao_);
        OpenGL3::glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, terrain_tex);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // Pass 1b: draw the GUI layer (separate RGBA8 FBO) over terrain with real
    // alpha (premultiplied). Empty GUI regions have alpha=0, so terrain shows
    // through — no key-color. GUI is rendered by SpriteGL3 into gui_fbo.
    GetTerrainGL3().EnsureGuiFramebuffer(src_w, src_h);
    GLuint gui_tex = GetTerrainGL3().gui_texture();
    bool gui_ready = (gui_tex != 0 && this->gui_program_ != 0);
    if (gui_ready) {
        OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        OpenGL3::glUseProgram_(this->gui_program_);
        if (this->gui_tex_loc_ >= 0) {
            OpenGL3::glUniform1i_(this->gui_tex_loc_, 0);
        }
        OpenGL3::glBindVertexArray_(this->vao_);
        OpenGL3::glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gui_tex);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // Pass 3: Smacker video overlay (topmost, opaque). Set by
    // SmackerPlayer::RenderFrame each video frame; a no-op when no video runs.
    this->DrawVideoOverlay(src_w, src_h);

    this->DrawCursorOverlay(src_w, src_h, src_w, src_h, cursor);

    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glUseProgram_(0);
}

void OpenGL3Presenter::ResizeCursorAtlas(int32_t new_size) {
    if (new_size < 64) new_size = 64;
    int32_t size = 256;
    while (size < new_size) size <<= 1;
    if (size == this->cursor_atlas_size_ && this->cursor_atlas_tex_ != 0) {
        return;
    }
    GLuint new_tex = 0;
    glGenTextures(1, &new_tex);
    glBindTexture(GL_TEXTURE_2D, new_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    for (size_t i = 0; i < this->cursor_atlas_entries_.size(); i++) {
        const CursorAtlasEntry& e = this->cursor_atlas_entries_[i];
        if (e.w > 0 && e.h > 0 && !e.pixels.empty()) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, e.x, e.y, e.w, e.h,
                            GL_BGRA, GL_UNSIGNED_BYTE, e.pixels.data());
        }
    }
    if (this->cursor_atlas_tex_ != 0) {
        glDeleteTextures(1, &this->cursor_atlas_tex_);
    }
    this->cursor_atlas_tex_ = new_tex;
    this->cursor_atlas_size_ = size;
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool OpenGL3Presenter::EnsureCursorAtlasEntry(const GpuCursorOverlay* cursor, int32_t* out_x, int32_t* out_y) {
    if (cursor == nullptr || cursor->pixels == nullptr ||
        cursor->width <= 0 || cursor->height <= 0) {
        return false;
    }
    for (size_t i = 0; i < this->cursor_atlas_entries_.size(); i++) {
        if (this->cursor_atlas_entries_[i].image_id == cursor->image_id) {
            *out_x = this->cursor_atlas_entries_[i].x;
            *out_y = this->cursor_atlas_entries_[i].y;
            return true;
        }
    }
    const int32_t w = cursor->width;
    const int32_t h = cursor->height;
    int32_t needed = (w > h) ? w : h;
    if (this->cursor_atlas_tex_ == 0 || this->cursor_atlas_size_ < needed) {
        this->ResizeCursorAtlas(needed);
    }
    // Полка (shelf) упаковка: если кадр не влезает по ширине/высоте — новая полка/рост атласа.
    if (this->cursor_atlas_x_ + w > this->cursor_atlas_size_) {
        this->cursor_atlas_x_ = 0;
        this->cursor_atlas_y_ += this->cursor_atlas_row_h_;
        this->cursor_atlas_row_h_ = 0;
    }
    if (this->cursor_atlas_y_ + h > this->cursor_atlas_size_) {
        int32_t grow_to = this->cursor_atlas_y_ + h;
        if (grow_to < this->cursor_atlas_size_ * 2) {
            grow_to = this->cursor_atlas_size_ * 2;
        }
        this->ResizeCursorAtlas(grow_to);
        this->cursor_atlas_x_ = 0;
        if (this->cursor_atlas_y_ + h > this->cursor_atlas_size_) {
            // Атлас вырос: старые полки остались на прежних местах, начинаем новую.
            this->cursor_atlas_y_ = this->cursor_atlas_size_ - h;
        }
    }
    const int32_t px = this->cursor_atlas_x_;
    const int32_t py = this->cursor_atlas_y_;
    glBindTexture(GL_TEXTURE_2D, this->cursor_atlas_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, px, py, w, h, GL_BGRA, GL_UNSIGNED_BYTE, cursor->pixels);
    glBindTexture(GL_TEXTURE_2D, 0);

    CursorAtlasEntry e;
    e.image_id = cursor->image_id;
    e.x = px;
    e.y = py;
    e.w = w;
    e.h = h;
    e.pixels.assign(cursor->pixels, cursor->pixels + (size_t)w * (size_t)h);
    this->cursor_atlas_entries_.push_back(std::move(e));

    this->cursor_atlas_x_ += w;
    if (h > this->cursor_atlas_row_h_) {
        this->cursor_atlas_row_h_ = h;
    }
    *out_x = px;
    *out_y = py;
    return true;
}

void OpenGL3Presenter::DrawCursorOverlay(int32_t src_w, int32_t src_h, int32_t dst_w, int32_t dst_h, const GpuCursorOverlay* cursor) {
    (void)dst_w;
    (void)dst_h;
    if (cursor == nullptr || !cursor->visible || cursor->pixels == nullptr ||
        cursor->width <= 0 || cursor->height <= 0 ||
        this->cursor_program_ == 0) {
        return;
    }

    int32_t ax = 0;
    int32_t ay = 0;
    if (!this->EnsureCursorAtlasEntry(cursor, &ax, &ay)) {
        return;
    }

    // Статический VAO курсора: unit-квад 0..1 (создаётся один раз).
    if (this->cursor_vao_ == 0) {
        static const float corners[8] = {
            0.0f, 0.0f,
            1.0f, 0.0f,
            0.0f, 1.0f,
            1.0f, 1.0f,
        };
        OpenGL3::glGenVertexArrays_(1, &this->cursor_vao_);
        OpenGL3::glBindVertexArray_(this->cursor_vao_);
        OpenGL3::glGenBuffers_(1, &this->cursor_vbo_);
        OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, this->cursor_vbo_);
        OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
        OpenGL3::glEnableVertexAttribArray_(0);
        OpenGL3::glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        OpenGL3::glBindVertexArray_(0);
        OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, 0);
    }

    /* Draw on the default framebuffer (screen). */
    OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);

    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, this->cursor_atlas_tex_);
    OpenGL3::glBindVertexArray_(this->cursor_vao_);

    OpenGL3::glUseProgram_(this->cursor_program_);
    if (this->cursor_tex_loc_ >= 0) {
        OpenGL3::glUniform1i_(this->cursor_tex_loc_, 0);
    }
    if (this->cursor_rect_loc_ >= 0) {
        OpenGL3::glUniform4f_(this->cursor_rect_loc_,
                           (float)cursor->draw_x, (float)cursor->draw_y,
                           (float)cursor->width, (float)cursor->height);
    }
    if (this->cursor_screen_loc_ >= 0) {
        OpenGL3::glUniform4f_(this->cursor_screen_loc_, (float)src_w, (float)src_h, 0.0f, 0.0f);
    }
    if (this->cursor_uv_loc_ >= 0) {
        const float inv = 1.0f / (float)this->cursor_atlas_size_;
        OpenGL3::glUniform4f_(this->cursor_uv_loc_,
                           (float)ax * inv, (float)ay * inv,
                           (float)(ax + cursor->width) * inv,
                           (float)(ay + cursor->height) * inv);
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);

    OpenGL3::glBindVertexArray_(0);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}
// Compile the Smacker video overlay program: samples an R8 index texture and a
// 256x1 palette texture, doing the palette lookup (and the SMACKBLIT2X source
// mapping) per fragment so no CPU pixel loop is needed.
GLuint OpenGL3Presenter::CompileVideoProgram() {
    static const char* kVideoVS =
        "#version 330 core\n"
        "layout(location = 0) in vec2 pos;\n"        // NDC
        "layout(location = 1) in vec2 screen_pos;\n" // screen pixel coords (top-down)
        "out vec2 v_screen;\n"
        "void main() {\n"
        "    gl_Position = vec4(pos, 0.0, 1.0);\n"
        "    v_screen = screen_pos;\n"
        "}\n";

    static const char* kVideoFS =
        "#version 330 core\n"
        "in vec2 v_screen;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D idx_tex;\n"   // R8: palette index per source texel
        "uniform sampler2D pal_tex;\n"   // 256x1 RGBA8: RGB565 palette -> RGB8
        "uniform vec4 frame_size;\n"     // (frame_w, frame_h, -, -)
        "uniform vec4 mapping;\n"        // (src_x, src_y, dest_x, dest_y)
        "uniform float scale;\n"
        "void main() {\n"
        // Replicate the CPU blit's integer source mapping:
        //   sx = pane_l + (screenX - dest_x) / scale   (integer division)
        "    float sx = mapping.x + floor((v_screen.x - mapping.z) / scale);\n"
        "    float sy = mapping.y + floor((v_screen.y - mapping.w) / scale);\n"
        "    sx = clamp(sx, 0.0, frame_size.x - 1.0);\n"
        "    sy = clamp(sy, 0.0, frame_size.y - 1.0);\n"
        "    vec2 uv = vec2((sx + 0.5) / frame_size.x, (sy + 0.5) / frame_size.y);\n"
        "    float idx_f = texture(idx_tex, uv).r * 255.0;\n"
        "    int idx = int(idx_f + 0.5);\n"
        "    vec3 pal = texture(pal_tex, vec2((float(idx) + 0.5) / 256.0, 0.5)).rgb;\n"
        "    fragColor = vec4(pal, 1.0);\n"
        "}\n";

    GLint ok = GL_TRUE;
    GLuint vs = OpenGL3::glCreateShader_(GL_VERTEX_SHADER);
    OpenGL3::glShaderSource_(vs, 1, &kVideoVS, nullptr);
    OpenGL3::glCompileShader_(vs);
    OpenGL3::glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        std::vector<char> log(1);
        GLint len = 0;
        OpenGL3::glGetShaderiv_(vs, GL_INFO_LOG_LENGTH, &len);
        log.resize(len > 0 ? (size_t)len : 1);
        OpenGL3::glGetShaderInfoLog_(vs, len, nullptr, log.data());
        log_format("Presenter: video vertex shader compile log:\n%s\n", log.data());
#endif
        OpenGL3::glDeleteShader_(vs);
        return 0;
    }

    GLuint fs = OpenGL3::glCreateShader_(GL_FRAGMENT_SHADER);
    OpenGL3::glShaderSource_(fs, 1, &kVideoFS, nullptr);
    OpenGL3::glCompileShader_(fs);
    OpenGL3::glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        std::vector<char> log(1);
        GLint len = 0;
        OpenGL3::glGetShaderiv_(fs, GL_INFO_LOG_LENGTH, &len);
        log.resize(len > 0 ? (size_t)len : 1);
        OpenGL3::glGetShaderInfoLog_(fs, len, nullptr, log.data());
        log_format("Presenter: video fragment shader compile log:\n%s\n", log.data());
#endif
        OpenGL3::glDeleteShader_(fs);
        OpenGL3::glDeleteShader_(vs);
        return 0;
    }

    GLuint prog = OpenGL3::glCreateProgram_();
    OpenGL3::glAttachShader_(prog, vs);
    OpenGL3::glAttachShader_(prog, fs);
    OpenGL3::glLinkProgram_(prog);
    OpenGL3::glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
    OpenGL3::glDeleteShader_(vs);
    OpenGL3::glDeleteShader_(fs);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        GLint len = 0;
        OpenGL3::glGetProgramiv_(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? (size_t)len : 1);
        OpenGL3::glGetProgramInfoLog_(prog, len, nullptr, log.data());
        log_format("Presenter: video program link log:\n%s\n", log.data());
#endif
        OpenGL3::glDeleteProgram_(prog);
        return 0;
    }
    return prog;
}

// Draw the active Smacker video frame as a topmost opaque pass. The frame is an
// R8 index texture, the palette a 256x1 RGBA8 texture; the fragment shader maps
// each screen pixel back to its source texel (integer SMACKBLIT2X scaling) and
// looks the colour up in the palette.
void OpenGL3Presenter::DrawVideoOverlay(int32_t src_w, int32_t src_h) {
    const GpuVideoOverlay& v = g_gpu_video_overlay;
    if (!v.valid || v.frame == nullptr || v.pal16 == nullptr ||
        v.frame_w <= 0 || v.frame_h <= 0 || v.rect_w <= 0 || v.rect_h <= 0 ||
        src_w <= 0 || src_h <= 0) {
        return;
    }

    if (this->video_program_ == 0) {
        this->video_program_ = this->CompileVideoProgram();
        if (this->video_program_ == 0) {
            return;
        }
    }
    if (this->video_idx_tex_ == 0) {
        glGenTextures(1, &this->video_idx_tex_);
    }
    if (this->video_pal_tex_ == 0) {
        glGenTextures(1, &this->video_pal_tex_);
    }

    // Frame indices: R8, top-down, nearest (the shader does the mapping).
    glBindTexture(GL_TEXTURE_2D, this->video_idx_tex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, v.frame_w, v.frame_h, 0, GL_RED, GL_UNSIGNED_BYTE, v.frame);

    // Palette: RGB565 -> RGBA8 (256x1), matching the presenter's 565->888 split.
    uint8_t pal_rgba[1024];
    for (int32_t i = 0; i < 256; i++) {
        const uint32_t c = v.pal16[i];
        pal_rgba[i * 4 + 0] = (uint8_t)(((c >> 11) & 0x1fu) * 255u / 31u);
        pal_rgba[i * 4 + 1] = (uint8_t)(((c >> 5) & 0x3fu) * 255u / 63u);
        pal_rgba[i * 4 + 2] = (uint8_t)((c & 0x1fu) * 255u / 31u);
        pal_rgba[i * 4 + 3] = 255u;
    }
    glBindTexture(GL_TEXTURE_2D, this->video_pal_tex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pal_rgba);

    // Quad covering the clipped destination rect. Vertex order matches the
    // fullscreen quad (BL, BR, TL, TR as a triangle strip); attribute 1 carries
    // the screen-space position the fragment shader maps back to the source.
    const float inv_w = 1.0f / (float)src_w;
    const float inv_h = 1.0f / (float)src_h;
    const float x0 = (float)v.rect_x;
    const float x1 = (float)(v.rect_x + v.rect_w);
    const float y0 = (float)v.rect_y;
    const float y1 = (float)(v.rect_y + v.rect_h);
    const float nx0 = 2.0f * x0 * inv_w - 1.0f;
    const float nx1 = 2.0f * x1 * inv_w - 1.0f;
    const float ny0 = 1.0f - 2.0f * y0 * inv_h; // top
    const float ny1 = 1.0f - 2.0f * y1 * inv_h; // bottom
    float verts[16] = {
        nx0, ny1, x0, y1,  // BL
        nx1, ny1, x1, y1,  // BR
        nx0, ny0, x0, y0,  // TL
        nx1, ny0, x1, y0,  // TR
    };

    OpenGL3::glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    OpenGL3::glUseProgram_(this->video_program_);

    if (this->video_vao_ == 0) {
        OpenGL3::glGenVertexArrays_(1, &this->video_vao_);
        OpenGL3::glGenBuffers_(1, &this->video_vbo_);
        OpenGL3::glBindVertexArray_(this->video_vao_);
        OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, this->video_vbo_);
        OpenGL3::glEnableVertexAttribArray_(0);
        OpenGL3::glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
        OpenGL3::glEnableVertexAttribArray_(1);
        OpenGL3::glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
        OpenGL3::glBindVertexArray_(0);
    }
    OpenGL3::glBindVertexArray_(this->video_vao_);
    OpenGL3::glBindBuffer_(GL_ARRAY_BUFFER, this->video_vbo_);
    OpenGL3::glBufferData_(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);

    GLint loc = OpenGL3::glGetUniformLocation_(this->video_program_, "idx_tex");
    if (loc >= 0) {
        OpenGL3::glUniform1i_(loc, 0);
    }
    loc = OpenGL3::glGetUniformLocation_(this->video_program_, "pal_tex");
    if (loc >= 0) {
        OpenGL3::glUniform1i_(loc, 1);
    }
    loc = OpenGL3::glGetUniformLocation_(this->video_program_, "frame_size");
    if (loc >= 0) {
        OpenGL3::glUniform4f_(loc, (float)v.frame_w, (float)v.frame_h, 0.0f, 0.0f);
    }
    loc = OpenGL3::glGetUniformLocation_(this->video_program_, "mapping");
    if (loc >= 0) {
        OpenGL3::glUniform4f_(loc, (float)v.src_x, (float)v.src_y, (float)v.dest_x, (float)v.dest_y);
    }
    loc = OpenGL3::glGetUniformLocation_(this->video_program_, "scale");
    if (loc >= 0) {
        OpenGL3::glUniform1f_(loc, (float)v.scale);
    }

    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, this->video_idx_tex_);
    OpenGL3::glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, this->video_pal_tex_);

    glDisable(GL_BLEND);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    OpenGL3::glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    OpenGL3::glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    OpenGL3::glBindVertexArray_(this->vao_);
    OpenGL3::glUseProgram_(0);
}

// ============================================================================
// Factory
// ============================================================================

IGfxPresenter* CreateOpenGL3Presenter() {
    return new OpenGL3Presenter();
}
