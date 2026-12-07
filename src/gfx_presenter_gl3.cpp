#include "gfx_presenter.h"

#include "sdl_platform.h"
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <cstring>
#include <vector>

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

    SDL_GLContext sdl_gl_context_ = nullptr;

    bool initialized_ = false;
    GLuint program_ = 0;
    GLuint cursor_program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint texture_ = 0;
    GLuint cursor_tex_ = 0;
    int32_t cursor_tex_w_ = 0;
    int32_t cursor_tex_h_ = 0;
    uint64_t cursor_tex_id_ = 0;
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
    PFNGLUNIFORM4FPROC               glUniform4f_               = nullptr;
    PFNGLDELETESHADERPROC            glDeleteShader_            = nullptr;
    PFNGLDELETEPROGRAMPROC           glDeleteProgram_           = nullptr;
    PFNGLACTIVETEXTUREPROC           glActiveTexture_           = nullptr;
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
    glUniform4f_               = (PFNGLUNIFORM4FPROC)           SDL_GL_GetProcAddress("glUniform4f");
    glDeleteShader_            = (PFNGLDELETESHADERPROC)       SDL_GL_GetProcAddress("glDeleteShader");
    glDeleteProgram_           = (PFNGLDELETEPROGRAMPROC)      SDL_GL_GetProcAddress("glDeleteProgram");
    glActiveTexture_           = (PFNGLACTIVETEXTUREPROC)      SDL_GL_GetProcAddress("glActiveTexture");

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
        "void main() {\n"
        "    float raw = texture(tex, v_uv).r * 65535.0;\n"
        "    int p = int(raw + 0.5);\n"
        "    int r = (p >> 11) & 31;\n"
        "    int g = (p >> 5)  & 63;\n"
        "    int b = p         & 31;\n"
        "    fragColor = vec4(float(r) / 31.0, float(g) / 63.0, float(b) / 31.0, 1.0);\n"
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

    // ----- Cursor overlay shader (premultiplied ARGB8888 / BGRA quad) -----
    static const char* kCursorVertexShader =
        "#version 330 core\n"
        "layout(location = 0) in vec2 pos;\n"
        "layout(location = 1) in vec2 uv;\n"
        "uniform vec4 u_rect;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    vec2 p = vec2(mix(u_rect.x, u_rect.z, uv.x), mix(u_rect.y, u_rect.w, uv.y));\n"
        "    gl_Position = vec4(p, 0.0, 1.0);\n"
        "    v_uv = uv;\n"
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

    initialized_ = true;
    return true;
}

void OpenGL3Presenter::Shutdown() {
    if (!this->initialized_) {
        return;
    }

    if (g_sdl_window != nullptr && this->sdl_gl_context_ != nullptr &&
        SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
        if (this->vao_ != 0) {
            this->glDeleteVertexArrays_(1, &this->vao_);
        }
        if (this->vbo_ != 0) {
            this->glDeleteBuffers_(1, &this->vbo_);
        }
        if (this->texture_ != 0) {
            glDeleteTextures(1, &this->texture_);
        }
        if (this->cursor_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_tex_);
        }
        if (this->pbos_[0] != 0 || this->pbos_[1] != 0) {
            this->glDeleteBuffers_(2, this->pbos_);
        }
        if (this->program_ != 0) {
            this->glDeleteProgram_(this->program_);
        }
        if (this->cursor_program_ != 0) {
            this->glDeleteProgram_(this->cursor_program_);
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
    this->texture_ = 0;
    this->cursor_tex_ = 0;
    this->cursor_tex_w_ = 0;
    this->cursor_tex_h_ = 0;
    this->cursor_tex_id_ = 0;
    this->pbos_[0] = this->pbos_[1] = 0;
    this->program_ = 0;
    this->cursor_program_ = 0;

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

    this->glUseProgram_(this->program_);
    GLint tex_loc = this->glGetUniformLocation_(this->program_, "tex");
    if (tex_loc >= 0) {
        this->glUniform1i_(tex_loc, 0);
    }

    this->glBindVertexArray_(this->vao_);
    this->glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, this->texture_);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    this->DrawCursorOverlay(src_w, src_h, dst_w, dst_h, cursor);

    glBindTexture(GL_TEXTURE_2D, 0);
    this->glBindVertexArray_(0);
    this->glUseProgram_(0);

    // Swap buffers to present.
    SDL_GL_SwapWindow(reinterpret_cast<SDL_Window*>(g_sdl_window));
}

void OpenGL3Presenter::DrawCursorOverlay(int32_t src_w, int32_t src_h, int32_t dst_w, int32_t dst_h, const GpuCursorOverlay* cursor) {
    if (cursor == nullptr || !cursor->visible || cursor->pixels == nullptr ||
        cursor->width <= 0 || cursor->height <= 0 ||
        this->cursor_program_ == 0 || this->glUniform4f_ == nullptr) {
        return;
    }

    this->glActiveTexture_(GL_TEXTURE0);
    bool upload_cursor = false;
    if (this->cursor_tex_ == 0 || this->cursor_tex_w_ != cursor->width || this->cursor_tex_h_ != cursor->height) {
        if (this->cursor_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_tex_);
            this->cursor_tex_ = 0;
        }
        glGenTextures(1, &this->cursor_tex_);
        glBindTexture(GL_TEXTURE_2D, this->cursor_tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, cursor->width, cursor->height, 0, GL_BGRA, GL_UNSIGNED_BYTE, cursor->pixels);
        this->cursor_tex_w_ = cursor->width;
        this->cursor_tex_h_ = cursor->height;
        this->cursor_tex_id_ = cursor->image_id;
        upload_cursor = true;
    } else {
        glBindTexture(GL_TEXTURE_2D, this->cursor_tex_);
    }

    const GLint filter = (dst_w == src_w && dst_h == src_h) ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

    if (!upload_cursor && this->cursor_tex_id_ != cursor->image_id) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cursor->width, cursor->height, GL_BGRA, GL_UNSIGNED_BYTE, cursor->pixels);
        this->cursor_tex_id_ = cursor->image_id;
    }

    const float ndc_l = (2.0f * static_cast<float>(cursor->draw_x)) / static_cast<float>(src_w) - 1.0f;
    const float ndc_r = (2.0f * static_cast<float>(cursor->draw_x + cursor->width)) / static_cast<float>(src_w) - 1.0f;
    const float ndc_t = 1.0f - (2.0f * static_cast<float>(cursor->draw_y)) / static_cast<float>(src_h);
    const float ndc_b = 1.0f - (2.0f * static_cast<float>(cursor->draw_y + cursor->height)) / static_cast<float>(src_h);

    this->glUseProgram_(this->cursor_program_);
    GLint tex_loc = this->glGetUniformLocation_(this->cursor_program_, "tex");
    if (tex_loc >= 0) {
        this->glUniform1i_(tex_loc, 0);
    }
    GLint rect_loc = this->glGetUniformLocation_(this->cursor_program_, "u_rect");
    if (rect_loc >= 0) {
        this->glUniform4f_(rect_loc, ndc_l, ndc_t, ndc_r, ndc_b);
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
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
// (GL_R16UI); color conversion happens in the fragment shader.
void OpenGL3Presenter::UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect) {
    const size_t full_bytes =
        static_cast<size_t>(surf_w_) * static_cast<size_t>(surf_h_) * sizeof(uint16_t);

    // Ensure PBO is big enough for a full-screen upload (row-stride layout).
    if (pbo_size_ < full_bytes) {
        if (pbos_[0] != 0) glDeleteBuffers_(2, pbos_);
        glGenBuffers_(2, pbos_);
        for (int i = 0; i < 2; ++i) {
            glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, pbos_[i]);
            glBufferData_(GL_PIXEL_UNPACK_BUFFER, full_bytes, nullptr, GL_STREAM_DRAW);
        }
        glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, 0);
        pbo_size_ = full_bytes;
    }

    const int32_t cur_pbo = cur_pbo_;
    glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, pbos_[cur_pbo]);

    // Orphan the buffer so the driver can hand us fresh memory while the GPU
    // may still be reading the previous upload.
    glBufferData_(GL_PIXEL_UNPACK_BUFFER, full_bytes, nullptr, GL_STREAM_DRAW);

    uint8_t* pbo_ptr = static_cast<uint8_t*>(glMapBufferRange_(
        GL_PIXEL_UNPACK_BUFFER, 0, full_bytes,
        GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT));
    if (pbo_ptr != nullptr) {
        // Compose buffer is full-screen RGB565 with pitch = surf_w_ pixels.
        // Copy only the dirty rows into the PBO at their full-screen offsets.
        const int32_t pitch = surf_w_;
        const uint16_t* src_row = &compose_buf.At(rect.left, rect.top);
        uint16_t* dst_row = reinterpret_cast<uint16_t*>(pbo_ptr + rect.top * pitch * sizeof(uint16_t) +
                                                         rect.left * sizeof(uint16_t));
        for (int32_t y = 0; y < rect.Height(); ++y) {
            std::memcpy(dst_row, src_row, static_cast<size_t>(rect.Width()) * sizeof(uint16_t));
            src_row += pitch;
            dst_row += pitch;
        }
        glUnmapBuffer_(GL_PIXEL_UNPACK_BUFFER);
    }

    // Upload from PBO into the texture.
    // PBO data was written starting at offset 0 with full-screen pitch (surf_w_ pixels/row).
    // Set row length so OpenGL knows the stride, and use destination offset in
    // glTexSubImage2D to position the dirty rect in the texture.
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, surf_w_);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, rect.left);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, rect.top);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rect.Width(), rect.Height(),
                    GL_RED, GL_UNSIGNED_SHORT, nullptr);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, 0);
}

// ============================================================================
// Factory
// ============================================================================

IGfxPresenter* CreateOpenGL3Presenter() {
    return new OpenGL3Presenter();
}
