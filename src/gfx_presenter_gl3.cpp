#include "gfx_presenter.h"

#include "sdl_platform.h"
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <cstring>
#include <vector>

#include "gfx_terrain_gl3.h"
#include "gfx_sprite_gl3.h"

// OpenGL 3.3 Presenter (shader-based, PBO + GPU RGB565 conversion).
// Uses SDL to create the OpenGL 3.3 core context.
class OpenGL3Presenter final : public IGfxPresenter {
public:
    explicit OpenGL3Presenter();
    ~OpenGL3Presenter() override;

    const char* Name() const override {return "rawgl3";};
    bool Init() override;
    void Shutdown() override;
    bool CanPresent(MainWindow* mwnd) const override;
    void Present(const Vector2D<uint16_t>& compose_buf,
                 const Rect& screen_size,
                 const Rect& display_size,
                 const Rect& dirty_rect,
                 bool upload_frame,
                 const GpuCursorOverlay* cursor) override;

private:
    bool CompileAndLinkShaders();
    void RecreateTexture(int32_t w, int32_t h);
    void UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect);
    void DrawCursorOverlay(int32_t src_w, int32_t src_h, int32_t dst_w, int32_t dst_h, const GpuCursorOverlay* cursor);
    void DrawVideoOverlay(int32_t src_w, int32_t src_h);
    bool EnsureCursorAtlasEntry(const GpuCursorOverlay* cursor, int32_t* out_x, int32_t* out_y);
    void ResizeCursorAtlas(int32_t new_size);
    GLuint CompileVideoProgram();

    SDL_GLContext sdl_gl_context_ = nullptr;

    bool initialized_ = false;
    GLuint program_ = 0;
    GLuint cursor_program_ = 0;
    GLuint terrain_program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint terrain_vao_ = 0;
    GLuint terrain_vbo_ = 0;
    GLuint texture_ = 0;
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
    GLuint pbos_[2] = { 0, 0 };
    int32_t cur_pbo_ = 0;
    size_t pbo_size_ = 0;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    int32_t surf_w_ = 0;
    int32_t surf_h_ = 0;
    int32_t rgba_buf_w_ = 0;
    int32_t rgba_buf_h_ = 0;
    uint8_t* rgba_buf_ = nullptr;

    GLint terrain_tex_loc_ = -1;
    GLint opacity_loc_ = -1;
    GLuint gui_program_ = 0;   // композитинг GUI-слоя (RGBA8, настоящий alpha)

    // Smacker video overlay (topmost opaque pass): R8 index texture + 256x1
    // palette texture, palette lookup in the fragment shader.
    GLuint video_program_ = 0;
    GLuint video_vao_ = 0;
    GLuint video_vbo_ = 0;
    GLuint video_idx_tex_ = 0;
    GLuint video_pal_tex_ = 0;

    static const char* kVertexShader;
    static const char* kFragmentShader;

    // OpenGL 3.3 function pointers (loaded at Init time).
    PFNGLGENBUFFERSPROC              glGenBuffers_              = nullptr;
    PFNGLBINDBUFFERPROC              glBindBuffer_              = nullptr;
    PFNGLBUFFERDATAPROC              glBufferData_              = nullptr;
    PFNGLMAPBUFFERRANGEPROC          glMapBufferRange_          = nullptr;
    PFNGLUNMAPBUFFERPROC             glUnmapBuffer_             = nullptr;
    PFNGLDELETEBUFFERSPROC           glDeleteBuffers_           = nullptr;

    PFNGLGENVERTEXARRAYSPROC         glGenVertexArrays_         = nullptr;
    PFNGLBINDVERTEXARRAYPROC         glBindVertexArray_         = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC      glDeleteVertexArrays_      = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray_ = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC     glVertexAttribPointer_     = nullptr;

    PFNGLCREATESHADERPROC            glCreateShader_            = nullptr;
    PFNGLSHADERSOURCEPROC            glShaderSource_            = nullptr;
    PFNGLCOMPILESHADERPROC           glCompileShader_           = nullptr;
    PFNGLGETSHADERIVPROC             glGetShaderiv_             = nullptr;
    PFNGLGETSHADERINFOLOGPROC        glGetShaderInfoLog_        = nullptr;
    PFNGLCREATEPROGRAMPROC           glCreateProgram_           = nullptr;
    PFNGLATTACHSHADERPROC            glAttachShader_            = nullptr;
    PFNGLLINKPROGRAMPROC             glLinkProgram_             = nullptr;
    PFNGLGETPROGRAMIVPROC            glGetProgramiv_            = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC       glGetProgramInfoLog_       = nullptr;
    PFNGLUSEPROGRAMPROC              glUseProgram_              = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC      glGetUniformLocation_      = nullptr;
    PFNGLUNIFORM1IPROC               glUniform1i_               = nullptr;
    PFNGLUNIFORM1FPROC               glUniform1f_               = nullptr;
    PFNGLUNIFORM4FPROC               glUniform4f_               = nullptr;
    PFNGLDELETESHADERPROC            glDeleteShader_            = nullptr;
    PFNGLDELETEPROGRAMPROC           glDeleteProgram_           = nullptr;
    PFNGLACTIVETEXTUREPROC           glActiveTexture_           = nullptr;
    PFNGLBINDFRAMEBUFFERPROC         glBindFramebuffer_         = nullptr;

};

// -------------------------------------------------------------------
// OpenGL 3.3 Presenter (shader-based, PBO + GPU RGB565 conversion)
// Uses SDL to create the OpenGL 3.3 core context.
// -------------------------------------------------------------------

OpenGL3Presenter::OpenGL3Presenter()
    : IGfxPresenter()
    , program_(0)
    , vao_(0)
    , vbo_(0)
    , terrain_vao_(0)
    , terrain_vbo_(0)
    , texture_(0)
    , cur_pbo_(0)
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
#ifdef A2CLIENT
        log_format("Presenter: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
#endif
        return false;
    }

    // Make the context current on the main thread initially.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), sdl_gl_context_)) {
#ifdef A2CLIENT
        log_format("Presenter: SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
#endif
        Shutdown();
        return false;
    }

    // Check OpenGL version >= 3.3.
    int gl_major = 0, gl_minor = 0;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &gl_major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &gl_minor);
    if (gl_major < 3 || (gl_major == 3 && gl_minor < 3)) {
#ifdef A2CLIENT
        log_format("Presenter: OpenGL 3.3+ context required, got %d.%d\n", gl_major, gl_minor);
#endif
        Shutdown();
        return false;
    }

    // Initialize OpenGL function pointers via SDL_GL_GetProcAddress.
    glGenBuffers_              = (PFNGLGENBUFFERSPROC)          SDL_GL_GetProcAddress("glGenBuffers");
    glBindBuffer_              = (PFNGLBINDBUFFERPROC)          SDL_GL_GetProcAddress("glBindBuffer");
    glBufferData_              = (PFNGLBUFFERDATAPROC)          SDL_GL_GetProcAddress("glBufferData");
    glMapBufferRange_          = (PFNGLMAPBUFFERRANGEPROC)      SDL_GL_GetProcAddress("glMapBufferRange");
    glUnmapBuffer_             = (PFNGLUNMAPBUFFERPROC)         SDL_GL_GetProcAddress("glUnmapBuffer");
    glDeleteBuffers_           = (PFNGLDELETEBUFFERSPROC)      SDL_GL_GetProcAddress("glDeleteBuffers");
    glGenVertexArrays_         = (PFNGLGENVERTEXARRAYSPROC)    SDL_GL_GetProcAddress("glGenVertexArrays");
    glBindVertexArray_         = (PFNGLBINDVERTEXARRAYPROC)    SDL_GL_GetProcAddress("glBindVertexArray");
    glDeleteVertexArrays_      = (PFNGLDELETEVERTEXARRAYSPROC) SDL_GL_GetProcAddress("glDeleteVertexArrays");
    glEnableVertexAttribArray_ = (PFNGLENABLEVERTEXATTRIBARRAYPROC) SDL_GL_GetProcAddress("glEnableVertexAttribArray");
    glVertexAttribPointer_     = (PFNGLVERTEXATTRIBPOINTERPROC) SDL_GL_GetProcAddress("glVertexAttribPointer");
    glCreateShader_            = (PFNGLCREATESHADERPROC)       SDL_GL_GetProcAddress("glCreateShader");
    glShaderSource_            = (PFNGLSHADERSOURCEPROC)       SDL_GL_GetProcAddress("glShaderSource");
    glCompileShader_           = (PFNGLCOMPILESHADERPROC)      SDL_GL_GetProcAddress("glCompileShader");
    glGetShaderiv_             = (PFNGLGETSHADERIVPROC)        SDL_GL_GetProcAddress("glGetShaderiv");
    glGetShaderInfoLog_        = (PFNGLGETSHADERINFOLOGPROC)   SDL_GL_GetProcAddress("glGetShaderInfoLog");
    glCreateProgram_           = (PFNGLCREATEPROGRAMPROC)      SDL_GL_GetProcAddress("glCreateProgram");
    glAttachShader_            = (PFNGLATTACHSHADERPROC)        SDL_GL_GetProcAddress("glAttachShader");
    glLinkProgram_             = (PFNGLLINKPROGRAMPROC)        SDL_GL_GetProcAddress("glLinkProgram");
    glGetProgramiv_            = (PFNGLGETPROGRAMIVPROC)       SDL_GL_GetProcAddress("glGetProgramiv");
    glGetProgramInfoLog_       = (PFNGLGETPROGRAMINFOLOGPROC)  SDL_GL_GetProcAddress("glGetProgramInfoLog");
    glUseProgram_              = (PFNGLUSEPROGRAMPROC)         SDL_GL_GetProcAddress("glUseProgram");
    glGetUniformLocation_      = (PFNGLGETUNIFORMLOCATIONPROC) SDL_GL_GetProcAddress("glGetUniformLocation");
    glUniform1i_               = (PFNGLUNIFORM1IPROC)           SDL_GL_GetProcAddress("glUniform1i");
    glUniform1f_               = (PFNGLUNIFORM1FPROC)           SDL_GL_GetProcAddress("glUniform1f");
    glUniform4f_               = (PFNGLUNIFORM4FPROC)           SDL_GL_GetProcAddress("glUniform4f");
    glDeleteShader_            = (PFNGLDELETESHADERPROC)       SDL_GL_GetProcAddress("glDeleteShader");
    glDeleteProgram_           = (PFNGLDELETEPROGRAMPROC)      SDL_GL_GetProcAddress("glDeleteProgram");
    glActiveTexture_           = (PFNGLACTIVETEXTUREPROC)      SDL_GL_GetProcAddress("glActiveTexture");
    glBindFramebuffer_         = (PFNGLBINDFRAMEBUFFERPROC)    SDL_GL_GetProcAddress("glBindFramebuffer");

    // ----- Vertex shader source (fullscreen quad) -----
    static const char* kVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 pos;\n"
        "layout(location = 1) in vec2 uv;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    gl_Position = vec4(pos, 0.0, 1.0);\n"
        "    v_uv = uv;\n"
        "}\n";

    // ----- Fragment shader source (RGB565 -> 8-bit per channel) -----
    static const char* kFragmentShader =
        "#version 330 core\n"
        "in vec2 v_uv;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D tex;\n"
        "uniform float u_opacity;\n"
        "void main() {\n"
        "    float raw = texture(tex, v_uv).r * 65535.0;\n"
        "    int p = int(raw + 0.5);\n"
        "    int r = (p >> 11) & 31;\n"
        "    int g = (p >> 5)  & 63;\n"
        "    int b = p         & 31;\n"
        "    vec3 c = vec3(float(r) / 31.0, float(g) / 63.0, float(b) / 31.0);\n"
        // Key-color transparency: pure black = empty background -> transparent,
        // so the GPU terrain below shows through. Units/UI stay opaque.
        "    float a = (r == 0 && g == 0 && b == 0) ? 0.0 : 1.0;\n"
        "    fragColor = vec4(c, a);\n"
        "}\n";

    // ----- Compile and link shaders -----
    program_ = glCreateProgram_();
    if (program_ == 0) {
#ifdef A2CLIENT
        log_format("Presenter: glCreateProgram failed\n");
#endif
        Shutdown();
        return false;
    }

    GLuint vs = glCreateShader_(GL_VERTEX_SHADER);
    glShaderSource_(vs, 1, &kVertexShader, nullptr);
    glCompileShader_(vs);
    GLint ok = 0;
    glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(vs, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: vertex shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(vs);
        glDeleteProgram_(program_);
        program_ = 0;
        Shutdown();
        return false;
    }

    GLuint fs = glCreateShader_(GL_FRAGMENT_SHADER);
    glShaderSource_(fs, 1, &kFragmentShader, nullptr);
    glCompileShader_(fs);
    ok = 0;
    glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(fs, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: fragment shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(vs);
        glDeleteShader_(fs);
        glDeleteProgram_(program_);
        program_ = 0;
        Shutdown();
        return false;
    }

    glAttachShader_(program_, vs);
    glAttachShader_(program_, fs);
    glLinkProgram_(program_);
    ok = 0;
    glGetProgramiv_(program_, GL_LINK_STATUS, &ok);
    glDeleteShader_(vs);
    glDeleteShader_(fs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        std::vector<char> log(len > 0 ? len : 1);
        glGetProgramInfoLog_(program_, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: program link log:\n%s\n", log.data());
#endif
        glDeleteProgram_(program_);
        program_ = 0;
        Shutdown();
        return false;
    }

    // ----- Get uniform locations for program_ -----
    opacity_loc_ = glGetUniformLocation_(program_, "u_opacity");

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

    GLuint tvs = glCreateShader_(GL_VERTEX_SHADER);
    glShaderSource_(tvs, 1, &kTerrainVertexShader, nullptr);
    glCompileShader_(tvs);
    ok = 0;
    glGetShaderiv_(tvs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv_(tvs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(tvs, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: terrain vertex shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(tvs);
        Shutdown();
        return false;
    }

    GLuint tfs = glCreateShader_(GL_FRAGMENT_SHADER);
    glShaderSource_(tfs, 1, &kTerrainFragmentShader, nullptr);
    glCompileShader_(tfs);
    ok = 0;
    glGetShaderiv_(tfs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv_(tfs, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetShaderInfoLog_(tfs, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: terrain fragment shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(tvs);
        glDeleteShader_(tfs);
        Shutdown();
        return false;
    }

    terrain_program_ = glCreateProgram_();
    if (terrain_program_ == 0) {
#ifdef A2CLIENT
        log_format("Presenter: glCreateProgram (terrain) failed\n");
#endif
        glDeleteShader_(tvs);
        glDeleteShader_(tfs);
        Shutdown();
        return false;
    }

    glAttachShader_(terrain_program_, tvs);
    glAttachShader_(terrain_program_, tfs);
    glLinkProgram_(terrain_program_);
    ok = 0;
    glGetProgramiv_(terrain_program_, GL_LINK_STATUS, &ok);
    glDeleteShader_(tvs);
    glDeleteShader_(tfs);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetProgramiv_(terrain_program_, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? len : 1);
        glGetProgramInfoLog_(terrain_program_, len > 0 ? len : 1, nullptr, log.data());
#ifdef A2CLIENT
        log_format("Presenter: terrain program link log:\n%s\n", log.data());
#endif
        glDeleteProgram_(terrain_program_);
        terrain_program_ = 0;
        Shutdown();
        return false;
    }

    terrain_tex_loc_ = glGetUniformLocation_(terrain_program_, "tex");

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

    gui_program_ = glCreateProgram_();
    if (gui_program_ != 0) {
        GLuint gvs = glCreateShader_(GL_VERTEX_SHADER);
        glShaderSource_(gvs, 1, &kGuiVertexShader, nullptr);
        glCompileShader_(gvs);
        GLuint gfs = glCreateShader_(GL_FRAGMENT_SHADER);
        glShaderSource_(gfs, 1, &kGuiFragmentShader, nullptr);
        glCompileShader_(gfs);
        GLint gvs_ok = 0, gfs_ok = 0;
        glGetShaderiv_(gvs, GL_COMPILE_STATUS, &gvs_ok);
        glGetShaderiv_(gfs, GL_COMPILE_STATUS, &gfs_ok);
        if (gvs_ok == GL_TRUE && gfs_ok == GL_TRUE) {
            glAttachShader_(gui_program_, gvs);
            glAttachShader_(gui_program_, gfs);
            glLinkProgram_(gui_program_);
            GLint link_ok = 0;
            glGetProgramiv_(gui_program_, GL_LINK_STATUS, &link_ok);
            if (link_ok != GL_TRUE) {
                glDeleteProgram_(gui_program_);
                gui_program_ = 0;
            }
        } else {
            glDeleteProgram_(gui_program_);
            gui_program_ = 0;
        }
        glDeleteShader_(gvs);
        glDeleteShader_(gfs);
    }

    // ----- VAO for terrain fullscreen quad (a_cid at location 0) -----
    float terrain_quad_cid[] = { 0.0f, 1.0f, 2.0f, 3.0f };
    glGenVertexArrays_(1, &terrain_vao_);
    glBindVertexArray_(terrain_vao_);
    glGenBuffers_(1, &terrain_vbo_);
    glBindBuffer_(GL_ARRAY_BUFFER, terrain_vbo_);
    glBufferData_(GL_ARRAY_BUFFER, sizeof(terrain_quad_cid), terrain_quad_cid, GL_STATIC_DRAW);
    glEnableVertexAttribArray_(0);
    glVertexAttribPointer_(0, 1, GL_FLOAT, GL_FALSE, sizeof(float), reinterpret_cast<void*>(0));
    glBindVertexArray_(0);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);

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

    this->cursor_program_ = this->glCreateProgram_();
    if (this->cursor_program_ != 0) {
        GLuint cvs = this->glCreateShader_(GL_VERTEX_SHADER);
        this->glShaderSource_(cvs, 1, &kCursorVertexShader, nullptr);
        this->glCompileShader_(cvs);
        GLint cvs_ok = 0;
        this->glGetShaderiv_(cvs, GL_COMPILE_STATUS, &cvs_ok);

        GLuint cfs = this->glCreateShader_(GL_FRAGMENT_SHADER);
        this->glShaderSource_(cfs, 1, &kCursorFragmentShader, nullptr);
        this->glCompileShader_(cfs);
        GLint cfs_ok = 0;
        this->glGetShaderiv_(cfs, GL_COMPILE_STATUS, &cfs_ok);

        if (cvs_ok == GL_TRUE && cfs_ok == GL_TRUE) {
            this->glAttachShader_(this->cursor_program_, cvs);
            this->glAttachShader_(this->cursor_program_, cfs);
            this->glLinkProgram_(this->cursor_program_);
            GLint link_ok = 0;
            this->glGetProgramiv_(this->cursor_program_, GL_LINK_STATUS, &link_ok);
            if (link_ok != GL_TRUE) {
                this->glDeleteProgram_(this->cursor_program_);
                this->cursor_program_ = 0;
            }
        } else {
            this->glDeleteProgram_(this->cursor_program_);
            this->cursor_program_ = 0;
        }
        this->glDeleteShader_(cvs);
        this->glDeleteShader_(cfs);
    }
    this->cursor_tex_loc_ = -1;
    this->cursor_rect_loc_ = -1;
    this->cursor_screen_loc_ = -1;
    this->cursor_uv_loc_ = -1;
    if (this->cursor_program_ != 0) {
        this->cursor_tex_loc_ = this->glGetUniformLocation_(this->cursor_program_, "tex");
        this->cursor_rect_loc_ = this->glGetUniformLocation_(this->cursor_program_, "u_rect");
        this->cursor_screen_loc_ = this->glGetUniformLocation_(this->cursor_program_, "u_screen");
        this->cursor_uv_loc_ = this->glGetUniformLocation_(this->cursor_program_, "u_uv");
    }

    // ----- Fullscreen quad: two triangles (4 vertices, triangle strip). -----
    float quad[] = {
        // pos        uv
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };
    glGenVertexArrays_(1, &vao_);
    glBindVertexArray_(vao_);
    glGenBuffers_(1, &vbo_);
    glBindBuffer_(GL_ARRAY_BUFFER, vbo_);
    glBufferData_(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray_(0);
    glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray_(1);
    glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glBindVertexArray_(0);

    // ----- Single persistent NPOT texture storing raw RGB565 (16-bit per pixel).
    // Color conversion happens in the fragment shader.
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, 1, 1, 0, GL_RED, GL_UNSIGNED_SHORT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);

    // ----- Double PBOs for async upload (CPU fills one while GPU reads the other). -----
    glGenBuffers_(2, pbos_);
    cur_pbo_ = 0;
    pbo_size_ = 0;

    // Allocate RGBA conversion buffer.
    rgba_buf_w_ = 0;
    rgba_buf_h_ = 0;
    rgba_buf_ = nullptr;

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
    if (!this->initialized_) {
        return;
    }

    if (g_sdl_window != nullptr && this->sdl_gl_context_ != nullptr &&
        SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
        GetSpriteGL3().Shutdown();
        GetTerrainGL3().Shutdown();
        if (this->vao_ != 0) {
            this->glDeleteVertexArrays_(1, &this->vao_);
        }
        if (this->vbo_ != 0) {
            this->glDeleteBuffers_(1, &this->vbo_);
        }
        if (this->terrain_vao_ != 0) {
            this->glDeleteVertexArrays_(1, &this->terrain_vao_);
        }
        if (this->terrain_vbo_ != 0) {
            this->glDeleteBuffers_(1, &this->terrain_vbo_);
        }
        if (this->texture_ != 0) {
            glDeleteTextures(1, &this->texture_);
        }
        if (this->cursor_atlas_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_atlas_tex_);
        }
        if (this->cursor_vao_ != 0) {
            this->glDeleteVertexArrays_(1, &this->cursor_vao_);
        }
        if (this->cursor_vbo_ != 0) {
            this->glDeleteBuffers_(1, &this->cursor_vbo_);
        }
        if (this->pbos_[0] != 0 || this->pbos_[1] != 0) {
            this->glDeleteBuffers_(2, this->pbos_);
        }
        if (this->program_ != 0) {
            this->glDeleteProgram_(this->program_);
        }
        if (this->terrain_program_ != 0) {
            this->glDeleteProgram_(this->terrain_program_);
        }
        if (this->cursor_program_ != 0) {
            this->glDeleteProgram_(this->cursor_program_);
        }
        if (this->gui_program_ != 0) {
            this->glDeleteProgram_(this->gui_program_);
        }
        if (this->video_program_ != 0) {
            this->glDeleteProgram_(this->video_program_);
        }
        if (this->video_vao_ != 0) {
            this->glDeleteVertexArrays_(1, &this->video_vao_);
        }
        if (this->video_vbo_ != 0) {
            this->glDeleteBuffers_(1, &this->video_vbo_);
        }
        if (this->video_idx_tex_ != 0) {
            glDeleteTextures(1, &this->video_idx_tex_);
        }
        if (this->video_pal_tex_ != 0) {
            glDeleteTextures(1, &this->video_pal_tex_);
        }
    }

    // Release the context.
    SDL_GL_MakeCurrent(nullptr, nullptr);
    SDL_GL_DestroyContext(this->sdl_gl_context_);
    this->sdl_gl_context_ = nullptr;

    if (this->rgba_buf_ != nullptr) {
        delete[] this->rgba_buf_;
        this->rgba_buf_ = nullptr;
    }

    this->vao_ = 0;
    this->vbo_ = 0;
    this->terrain_vao_ = 0;
    this->terrain_vbo_ = 0;
    this->texture_ = 0;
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
    this->pbos_[0] = this->pbos_[1] = 0;
    this->program_ = 0;
    this->terrain_program_ = 0;
    this->cursor_program_ = 0;
    this->gui_program_ = 0;
    this->video_program_ = 0;
    this->video_vao_ = 0;
    this->video_vbo_ = 0;
    this->video_idx_tex_ = 0;
    this->video_pal_tex_ = 0;

    this->tex_w_ = 0;
    this->tex_h_ = 0;
    this->surf_w_ = 0;
    this->surf_h_ = 0;
    this->pbo_size_ = 0;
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
    if (!this->initialized_ || compose_buf.IsNull()) {
        return;
    }

    const int32_t src_w = screen_size.right;
    const int32_t src_h = screen_size.bottom;
    if (src_w <= 0 || src_h <= 0) {
        return;
    }

    // Make sure the context is current on the presenting thread.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
        return;
    }

    // Recreate texture if the screen size changed.
    bool force_upload = false;
    if (this->surf_w_ != src_w || this->surf_h_ != src_h || this->texture_ == 0) {
        this->RecreateTexture(src_w, src_h);
        force_upload = true;
    }

    if (upload_frame || force_upload) {
        Rect r;
        const Rect src_rect = force_upload ? screen_size : dirty_rect;
        if (r.IntersectRect(&src_rect, &screen_size) && r.Width() > 0 && r.Height() > 0) {
            this->UploadDirtyRect(compose_buf, r);
            // Flip PBO: next frame CPU fills the other PBO while GPU may still consume the previous upload.
            this->cur_pbo_ = 1 - this->cur_pbo_;
        }
    }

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

    // Clear the entire screen to black at the start of each frame so UI elements
    // don't leave traces when they don't cover the full screen.
    this->glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Pass 1: draw terrain_texture (RGBA8) as background.
    GLuint terrain_tex = GetTerrainGL3().terrain_texture();
    bool terrain_ready = (terrain_tex != 0 && GetTerrainGL3().initialized() && this->terrain_program_ != 0);
    if (terrain_ready) {
        this->glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        this->glUseProgram_(this->terrain_program_);
        GLint t_tex_loc = this->glGetUniformLocation_(this->terrain_program_, "tex");
        if (t_tex_loc >= 0) {
            this->glUniform1i_(t_tex_loc, 0);
        }
        this->glBindVertexArray_(this->vao_);
        this->glActiveTexture_(GL_TEXTURE0);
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
        this->glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        this->glUseProgram_(this->gui_program_);
        GLint g_tex_loc = this->glGetUniformLocation_(this->gui_program_, "tex");
        if (g_tex_loc >= 0) {
            this->glUniform1i_(g_tex_loc, 0);
        }
        this->glBindVertexArray_(this->vao_);
        this->glActiveTexture_(GL_TEXTURE0);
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

    this->DrawCursorOverlay(src_w, src_h, dst_w, dst_h, cursor);

    this->glBindVertexArray_(0);
    this->glUseProgram_(0);

    // Swap buffers to present.
    SDL_GL_SwapWindow(reinterpret_cast<SDL_Window*>(g_sdl_window));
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
        glGenVertexArrays_(1, &this->cursor_vao_);
        glBindVertexArray_(this->cursor_vao_);
        glGenBuffers_(1, &this->cursor_vbo_);
        glBindBuffer_(GL_ARRAY_BUFFER, this->cursor_vbo_);
        glBufferData_(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
        glEnableVertexAttribArray_(0);
        glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glBindVertexArray_(0);
        glBindBuffer_(GL_ARRAY_BUFFER, 0);
    }

    /* Draw on the default framebuffer (screen). */
    this->glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);

    this->glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, this->cursor_atlas_tex_);
    glBindVertexArray_(this->cursor_vao_);

    this->glUseProgram_(this->cursor_program_);
    if (this->cursor_tex_loc_ >= 0) {
        this->glUniform1i_(this->cursor_tex_loc_, 0);
    }
    if (this->cursor_rect_loc_ >= 0) {
        this->glUniform4f_(this->cursor_rect_loc_,
                           (float)cursor->draw_x, (float)cursor->draw_y,
                           (float)cursor->width, (float)cursor->height);
    }
    if (this->cursor_screen_loc_ >= 0) {
        this->glUniform4f_(this->cursor_screen_loc_, (float)src_w, (float)src_h, 0.0f, 0.0f);
    }
    if (this->cursor_uv_loc_ >= 0) {
        const float inv = 1.0f / (float)this->cursor_atlas_size_;
        this->glUniform4f_(this->cursor_uv_loc_,
                           (float)ax * inv, (float)ay * inv,
                           (float)(ax + cursor->width) * inv,
                           (float)(ay + cursor->height) * inv);
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);

    glBindVertexArray_(0);
    glBindBuffer_(GL_ARRAY_BUFFER, 0);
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
    GLuint vs = glCreateShader_(GL_VERTEX_SHADER);
    glShaderSource_(vs, 1, &kVideoVS, nullptr);
    glCompileShader_(vs);
    glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        std::vector<char> log(1);
        GLint len = 0;
        glGetShaderiv_(vs, GL_INFO_LOG_LENGTH, &len);
        log.resize(len > 0 ? (size_t)len : 1);
        glGetShaderInfoLog_(vs, len, nullptr, log.data());
        log_format("Presenter: video vertex shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(vs);
        return 0;
    }

    GLuint fs = glCreateShader_(GL_FRAGMENT_SHADER);
    glShaderSource_(fs, 1, &kVideoFS, nullptr);
    glCompileShader_(fs);
    glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        std::vector<char> log(1);
        GLint len = 0;
        glGetShaderiv_(fs, GL_INFO_LOG_LENGTH, &len);
        log.resize(len > 0 ? (size_t)len : 1);
        glGetShaderInfoLog_(fs, len, nullptr, log.data());
        log_format("Presenter: video fragment shader compile log:\n%s\n", log.data());
#endif
        glDeleteShader_(fs);
        glDeleteShader_(vs);
        return 0;
    }

    GLuint prog = glCreateProgram_();
    glAttachShader_(prog, vs);
    glAttachShader_(prog, fs);
    glLinkProgram_(prog);
    glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
    glDeleteShader_(vs);
    glDeleteShader_(fs);
    if (ok != GL_TRUE) {
#ifdef A2CLIENT
        GLint len = 0;
        glGetProgramiv_(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 0 ? (size_t)len : 1);
        glGetProgramInfoLog_(prog, len, nullptr, log.data());
        log_format("Presenter: video program link log:\n%s\n", log.data());
#endif
        glDeleteProgram_(prog);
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

    this->glBindFramebuffer_(GL_FRAMEBUFFER, 0);
    this->glUseProgram_(this->video_program_);

    if (this->video_vao_ == 0) {
        this->glGenVertexArrays_(1, &this->video_vao_);
        this->glGenBuffers_(1, &this->video_vbo_);
        this->glBindVertexArray_(this->video_vao_);
        this->glBindBuffer_(GL_ARRAY_BUFFER, this->video_vbo_);
        this->glEnableVertexAttribArray_(0);
        this->glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
        this->glEnableVertexAttribArray_(1);
        this->glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
        this->glBindVertexArray_(0);
    }
    this->glBindVertexArray_(this->video_vao_);
    this->glBindBuffer_(GL_ARRAY_BUFFER, this->video_vbo_);
    this->glBufferData_(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);

    GLint loc = this->glGetUniformLocation_(this->video_program_, "idx_tex");
    if (loc >= 0) {
        this->glUniform1i_(loc, 0);
    }
    loc = this->glGetUniformLocation_(this->video_program_, "pal_tex");
    if (loc >= 0) {
        this->glUniform1i_(loc, 1);
    }
    loc = this->glGetUniformLocation_(this->video_program_, "frame_size");
    if (loc >= 0) {
        this->glUniform4f_(loc, (float)v.frame_w, (float)v.frame_h, 0.0f, 0.0f);
    }
    loc = this->glGetUniformLocation_(this->video_program_, "mapping");
    if (loc >= 0) {
        this->glUniform4f_(loc, (float)v.src_x, (float)v.src_y, (float)v.dest_x, (float)v.dest_y);
    }
    loc = this->glGetUniformLocation_(this->video_program_, "scale");
    if (loc >= 0) {
        this->glUniform1f_(loc, (float)v.scale);
    }

    this->glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, this->video_idx_tex_);
    this->glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, this->video_pal_tex_);

    glDisable(GL_BLEND);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    this->glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    this->glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    this->glBindVertexArray_(this->vao_);
    this->glUseProgram_(0);
}

bool OpenGL3Presenter::CompileAndLinkShaders() {
    // This is now handled in Init(), kept for compatibility.
    return program_ != 0;
}

void OpenGL3Presenter::RecreateTexture(int32_t w, int32_t h) {
    if (texture_ != 0) {
        glDeleteTextures(1, &texture_);
    }
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // NPOT texture storing raw RGB565 (16-bit per pixel).
    // Color conversion happens in the fragment shader.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, w, h, 0, GL_RED, GL_UNSIGNED_SHORT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    tex_w_ = w;
    tex_h_ = h;
    surf_w_ = w;
    surf_h_ = h;
}

// Upload RGB565 dirty rect via PBO. Raw 16-bit RGB565 is stored in the texture
// (GL_R16); color conversion happens in the fragment shader.
void OpenGL3Presenter::UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect) {
    const int32_t up_w = rect.Width();
    const int32_t up_h = rect.Height();
    if (up_w <= 0 || up_h <= 0) {
        return;
    }

    const size_t dirty_bytes =
        static_cast<size_t>(up_w) * static_cast<size_t>(up_h) * sizeof(uint16_t);

    if (this->pbos_[0] == 0) {
        this->glGenBuffers_(2, this->pbos_);
    }

    const int32_t cur_pbo = this->cur_pbo_;
    this->glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, this->pbos_[cur_pbo]);

    // Orphan only the dirty rect size so partial updates don't allocate/map a full-screen buffer.
    this->glBufferData_(GL_PIXEL_UNPACK_BUFFER, dirty_bytes, nullptr, GL_STREAM_DRAW);

    uint8_t* pbo_ptr = static_cast<uint8_t*>(this->glMapBufferRange_(
        GL_PIXEL_UNPACK_BUFFER, 0, dirty_bytes,
        GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT));
    if (pbo_ptr != nullptr) {
        const int32_t src_pitch = this->surf_w_;
        const uint16_t* src_row = &compose_buf.At(rect.left, rect.top);
        uint16_t* dst_row = reinterpret_cast<uint16_t*>(pbo_ptr);
        if (up_w == src_pitch) {
            std::memcpy(dst_row, src_row, dirty_bytes);
        } else {
            const size_t row_bytes = static_cast<size_t>(up_w) * sizeof(uint16_t);
            for (int32_t y = 0; y < up_h; ++y) {
                std::memcpy(dst_row, src_row, row_bytes);
                src_row += src_pitch;
                dst_row += up_w;
            }
        }
        this->glUnmapBuffer_(GL_PIXEL_UNPACK_BUFFER);
    }

    // Tightly packed dirty rect starting at offset 0 of the PBO, uploaded to (rect.left, rect.top).
    glBindTexture(GL_TEXTURE_2D, this->texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, rect.left, rect.top, up_w, up_h,
                    GL_RED, GL_UNSIGNED_SHORT, nullptr);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    this->glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, 0);
}

// ============================================================================
// Factory
// ============================================================================

IGfxPresenter* CreateOpenGL3Presenter() {
    return new OpenGL3Presenter();
}
