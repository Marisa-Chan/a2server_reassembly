#include "gfx_presenter.h"

#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <windows.h>
#include <GL/gl.h>
#include <cstring>
#include <cstdint>
#include <vector>

// ===========================================================================
// Self-contained OpenGL 3.3 / WGL_ARB declarations.
// No glext.h required: everything is declared here so the file compiles on
// Windows with just the stock <GL/gl.h> (OpenGL 1.1 headers).
// ===========================================================================

// ---------------- WGL_ARB pixel format / context creation ----------------

#ifndef WGL_DRAW_TO_WINDOW_ARB
#define WGL_DRAW_TO_WINDOW_ARB 0x2001
#endif
#ifndef WGL_SUPPORT_OPENGL_ARB
#define WGL_SUPPORT_OPENGL_ARB 0x2010
#endif
#ifndef WGL_DOUBLE_BUFFER_ARB
#define WGL_DOUBLE_BUFFER_ARB 0x2011
#endif
#ifndef WGL_PIXEL_TYPE_ARB
#define WGL_PIXEL_TYPE_ARB 0x2013
#endif
#ifndef WGL_TYPE_RGBA_ARB
#define WGL_TYPE_RGBA_ARB 0x202B
#endif
#ifndef WGL_COLOR_BITS_ARB
#define WGL_COLOR_BITS_ARB 0x2014
#endif
#ifndef WGL_DEPTH_BITS_ARB
#define WGL_DEPTH_BITS_ARB 0x2022
#endif
#ifndef WGL_CONTEXT_MAJOR_VERSION_ARB
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#endif
#ifndef WGL_CONTEXT_MINOR_VERSION_ARB
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#endif
#ifndef WGL_CONTEXT_PROFILE_MASK_ARB
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#endif
#ifndef WGL_CONTEXT_CORE_PROFILE_BIT_ARB
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
#endif

typedef BOOL (WINAPI *PFNWGLCHOOSEPIXELFORMATARBPROC)(
    HDC hdc, const int *piAttribIList, const FLOAT *pfAttribFList,
    UINT nMaxFormats, int *piFormats, UINT *pnNumFormats);
typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(
    HDC hDC, HGLRC hShareContext, const int *attribList);

typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);

// ---------------- OpenGL 3.3+ core functions ----------------

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_PIXEL_UNPACK_BUFFER
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#endif
#ifndef GL_STREAM_DRAW
#define GL_STREAM_DRAW 0x88E0
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_MAP_WRITE_BIT
#define GL_MAP_WRITE_BIT 0x0002
#endif
#ifndef GL_MAP_INVALIDATE_BUFFER_BIT
#define GL_MAP_INVALIDATE_BUFFER_BIT 0x0008
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_R16
#define GL_R16 0x822A
#endif
#ifndef GL_UNSIGNED_SHORT_5_6_5
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_INFO_LOG_LENGTH
#define GL_INFO_LOG_LENGTH 0x8B84
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TRIANGLE_STRIP
#define GL_TRIANGLE_STRIP 0x0005
#endif
#ifndef GL_NEAREST
#define GL_NEAREST 0x2600
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_RGBA
#define GL_RGBA 0x1908
#endif
#ifndef GL_RGB
#define GL_RGB 0x1907
#endif
#ifndef GL_UNSIGNED_BYTE
#define GL_UNSIGNED_BYTE 0x1401
#endif
#ifndef GL_R16UI
#define GL_R16UI 0x8234
#endif
#ifndef GL_RED_INTEGER
#define GL_RED_INTEGER 0x8D94
#endif

#ifndef GLchar
#define GLchar char
#endif

#ifndef GLintptr
#define GLintptr intptr_t
#endif

#ifndef GLsizeiptr
#define GLsizeiptr size_t
#endif

typedef void (APIENTRY *PFNGLGENBUFFERSPROC)(GLsizei n, GLuint *buffers);
typedef void (APIENTRY *PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void (APIENTRY *PFNGLBUFFERDATAPROC)(GLenum target, GLsizeiptr size, const GLvoid *data, GLenum usage);
typedef void* (APIENTRY *PFNGLMAPBUFFERRANGEPROC)(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
typedef void (APIENTRY *PFNGLUNMAPBUFFERPROC)(GLenum target);
typedef void (APIENTRY *PFNGLDELETEBUFFERSPROC)(GLsizei n, const GLuint *buffers);

typedef void (APIENTRY *PFNGLGENVERTEXARRAYSPROC)(GLsizei n, GLuint *arrays);
typedef void (APIENTRY *PFNGLBINDVERTEXARRAYPROC)(GLuint array);
typedef void (APIENTRY *PFNGLDELETEVERTEXARRAYSPROC)(GLsizei n, const GLuint *arrays);
typedef void (APIENTRY *PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint index);
typedef void (APIENTRY *PFNGLVERTEXATTRIBPOINTERPROC)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer);

typedef GLuint (APIENTRY *PFNGLCREATESHADERPROC)(GLenum type);
typedef void (APIENTRY *PFNGLSHADERSOURCEPROC)(GLuint shader, GLsizei count, const GLchar **string, const GLint *length);
typedef void (APIENTRY *PFNGLCOMPILESHADERPROC)(GLuint shader);
typedef void (APIENTRY *PFNGLGETSHADERIVPROC)(GLuint shader, GLenum pname, GLint *params);
typedef void (APIENTRY *PFNGLGETSHADERINFOLOGPROC)(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
typedef GLuint (APIENTRY *PFNGLCREATEPROGRAMPROC)(void);
typedef void (APIENTRY *PFNGLATTACHSHADERPROC)(GLuint program, GLuint shader);
typedef void (APIENTRY *PFNGLLINKPROGRAMPROC)(GLuint program);
typedef void (APIENTRY *PFNGLGETPROGRAMIVPROC)(GLuint program, GLenum pname, GLint *params);
typedef void (APIENTRY *PFNGLGETPROGRAMINFOLOGPROC)(GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
typedef void (APIENTRY *PFNGLUSEPROGRAMPROC)(GLuint program);
typedef GLint (APIENTRY *PFNGLGETUNIFORMLOCATIONPROC)(GLuint program, const GLchar *name);
typedef void (APIENTRY *PFNGLUNIFORM1IPROC)(GLint location, GLint v0);
typedef void (APIENTRY *PFNGLDELETESHADERPROC)(GLuint shader);
typedef void (APIENTRY *PFNGLDELETEPROGRAMPROC)(GLuint program);

// ===========================================================================

class OpenGL3Presenter final : public IGfxPresenter {
public:
    explicit OpenGL3Presenter(bool allow_software)
        : allow_software_(allow_software) {}

    ~OpenGL3Presenter() override {
        Shutdown();
    }

    const char* Name() const override {
        return "opengl3";
    }

    bool Init(HWND hwnd) override {
        if (rc_ != nullptr) {
            return true;
        }
        if (hwnd == nullptr) {
            return false;
        }

        hwnd_ = hwnd;
        dc_ = ::GetDC(hwnd);
        if (dc_ == nullptr) {
            hwnd_ = nullptr;
            return false;
        }

        // ------------------------------------------------------------------
        // Step 1: Choose a pixel format and set it ONCE (SetPixelFormat can
        // only be called once per HWND).
        // ------------------------------------------------------------------
        PIXELFORMATDESCRIPTOR pfd = {};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 16;
        pfd.iLayerType = PFD_MAIN_PLANE;

        int pf = ::ChoosePixelFormat(dc_, &pfd);
        if (pf == 0) {
            Shutdown();
            return false;
        }
        if (!::SetPixelFormat(dc_, pf, &pfd)) {
            Shutdown();
            return false;
        }

        // ------------------------------------------------------------------
        // Step 2: Create a dummy legacy context so we can query wglGetProcAddress
        // for the ARB extension functions. wglGetProcAddress returns NULL for
        // extension functions without a current context.
        // ------------------------------------------------------------------
        HGLRC dummy_rc = ::wglCreateContext(dc_);
        if (dummy_rc == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: can't create dummy_rc, OpenGL3 path disabled\n");
#endif
            Shutdown();
            return false;
        }
        if (!::wglMakeCurrent(dc_, dummy_rc)) {
            ::wglDeleteContext(dummy_rc);
#ifdef A2CLIENT
            log_format("Presenter: can't make current dummy_rc, OpenGL3 path disabled\n");
#endif
            Shutdown();
            return false;
        }

        auto wglChoosePixelFormatARB =
            reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(::wglGetProcAddress("wglChoosePixelFormatARB"));
        auto wglCreateContextAttribsARB =
            reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(::wglGetProcAddress("wglCreateContextAttribsARB"));

        if (wglChoosePixelFormatARB == nullptr || wglCreateContextAttribsARB == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: wgl ARB extensions unavailable, OpenGL3 path disabled\n");
#endif
            ::wglMakeCurrent(nullptr, nullptr);
            ::wglDeleteContext(dummy_rc);
            Shutdown();
            return false;
        }

        // ------------------------------------------------------------------
        // Step 3: Destroy the dummy context; we no longer need it.
        // ------------------------------------------------------------------
        ::wglMakeCurrent(nullptr, nullptr);
        ::wglDeleteContext(dummy_rc);

        // ------------------------------------------------------------------
        // Step 4: Create the real OpenGL 3.3 core context using the already-set
        // pixel format (SetPixelFormat was called once above).
        // ------------------------------------------------------------------
        int ctx_attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };
        rc_ = wglCreateContextAttribsARB(dc_, nullptr, ctx_attribs);
        if (rc_ == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: wglCreateContextAttribsARB failed, falling back to OpenGL 1.2\n");
#endif
            Shutdown();
            return false;
        }
        if (!::wglMakeCurrent(dc_, rc_)) {
#ifdef A2CLIENT
            log_format("Presenter: can't make current rc_, OpenGL3 path disabled\n");
#endif
            Shutdown();
            return false;
        }

        // ------------------------------------------------------------------
        // Step 5: Load core OpenGL 3.3 function pointers now that we have a context.
        // ------------------------------------------------------------------
        glGenBuffers_ = reinterpret_cast<PFNGLGENBUFFERSPROC>(::wglGetProcAddress("glGenBuffers"));
        glBindBuffer_ = reinterpret_cast<PFNGLBINDBUFFERPROC>(::wglGetProcAddress("glBindBuffer"));
        glBufferData_ = reinterpret_cast<PFNGLBUFFERDATAPROC>(::wglGetProcAddress("glBufferData"));
        glMapBufferRange_ = reinterpret_cast<PFNGLMAPBUFFERRANGEPROC>(::wglGetProcAddress("glMapBufferRange"));
        glUnmapBuffer_ = reinterpret_cast<PFNGLUNMAPBUFFERPROC>(::wglGetProcAddress("glUnmapBuffer"));
        glDeleteBuffers_ = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(::wglGetProcAddress("glDeleteBuffers"));

        glGenVertexArrays_ = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(::wglGetProcAddress("glGenVertexArrays"));
        glBindVertexArray_ = reinterpret_cast<PFNGLBINDVERTEXARRAYPROC>(::wglGetProcAddress("glBindVertexArray"));
        glDeleteVertexArrays_ = reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(::wglGetProcAddress("glDeleteVertexArrays"));
        glEnableVertexAttribArray_ =
            reinterpret_cast<PFNGLENABLEVERTEXATTRIBARRAYPROC>(::wglGetProcAddress("glEnableVertexAttribArray"));
        glVertexAttribPointer_ =
            reinterpret_cast<PFNGLVERTEXATTRIBPOINTERPROC>(::wglGetProcAddress("glVertexAttribPointer"));

        glCreateShader_ = reinterpret_cast<PFNGLCREATESHADERPROC>(::wglGetProcAddress("glCreateShader"));
        glShaderSource_ = reinterpret_cast<PFNGLSHADERSOURCEPROC>(::wglGetProcAddress("glShaderSource"));
        glCompileShader_ = reinterpret_cast<PFNGLCOMPILESHADERPROC>(::wglGetProcAddress("glCompileShader"));
        glGetShaderiv_ = reinterpret_cast<PFNGLGETSHADERIVPROC>(::wglGetProcAddress("glGetShaderiv"));
        glGetShaderInfoLog_ =
            reinterpret_cast<PFNGLGETSHADERINFOLOGPROC>(::wglGetProcAddress("glGetShaderInfoLog"));
        glCreateProgram_ = reinterpret_cast<PFNGLCREATEPROGRAMPROC>(::wglGetProcAddress("glCreateProgram"));
        glAttachShader_ = reinterpret_cast<PFNGLATTACHSHADERPROC>(::wglGetProcAddress("glAttachShader"));
        glLinkProgram_ = reinterpret_cast<PFNGLLINKPROGRAMPROC>(::wglGetProcAddress("glLinkProgram"));
        glGetProgramiv_ = reinterpret_cast<PFNGLGETPROGRAMIVPROC>(::wglGetProcAddress("glGetProgramiv"));
        glGetProgramInfoLog_ =
            reinterpret_cast<PFNGLGETPROGRAMINFOLOGPROC>(::wglGetProcAddress("glGetProgramInfoLog"));
        glUseProgram_ = reinterpret_cast<PFNGLUSEPROGRAMPROC>(::wglGetProcAddress("glUseProgram"));
        glGetUniformLocation_ =
            reinterpret_cast<PFNGLGETUNIFORMLOCATIONPROC>(::wglGetProcAddress("glGetUniformLocation"));
        glUniform1i_ = reinterpret_cast<PFNGLUNIFORM1IPROC>(::wglGetProcAddress("glUniform1i"));
        glDeleteShader_ = reinterpret_cast<PFNGLDELETESHADERPROC>(::wglGetProcAddress("glDeleteShader"));
        glDeleteProgram_ = reinterpret_cast<PFNGLDELETEPROGRAMPROC>(::wglGetProcAddress("glDeleteProgram"));
        glActiveTexture_ = reinterpret_cast<PFNGLACTIVETEXTUREPROC>(::wglGetProcAddress("glActiveTexture"));

        if (!glGenBuffers_ || !glBindBuffer_ || !glBufferData_ || !glMapBufferRange_ || !glUnmapBuffer_ ||
            !glDeleteBuffers_ || !glGenVertexArrays_ || !glBindVertexArray_ || !glDeleteVertexArrays_ ||
            !glEnableVertexAttribArray_ || !glVertexAttribPointer_ || !glCreateShader_ || !glShaderSource_ ||
            !glCompileShader_ || !glGetShaderiv_ || !glGetShaderInfoLog_ || !glCreateProgram_ ||
            !glAttachShader_ || !glLinkProgram_ || !glGetProgramiv_ || !glGetProgramInfoLog_ ||
            !glUseProgram_ || !glGetUniformLocation_ || !glUniform1i_ ||
            !glDeleteShader_ || !glDeleteProgram_ || !glActiveTexture_) {
#ifdef A2CLIENT
            log_format("Presenter: OpenGL 3 functions unavailable\n");
#endif
            Shutdown();
            return false;
        }

        const char* gl_version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
#ifdef A2CLIENT
        log_format("Presenter: OpenGL3 device='%s', version='%s'\n",
                   reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
                   gl_version);
#endif

        if (!CompileAndLinkShaders()) {
#ifdef A2CLIENT
            log_format("Presenter: Can't compile shaders\n");
#endif
            Shutdown();
            return false;
        }

        // Fullscreen quad: two triangles (4 vertices, triangle strip).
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

        // Single persistent NPOT texture storing raw RGB565 (16-bit per pixel).
        // Color conversion happens in the fragment shader.
        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, 1, 1, 0, GL_RED, GL_UNSIGNED_SHORT, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);

        // Double PBOs for async upload (CPU fills one while GPU reads the other).
        glGenBuffers_(2, pbos_);
        pbo_size_ = 0;

        // Detach from the main thread so the GfxPresenter thread can bind it.
        ::wglMakeCurrent(nullptr, nullptr);
        initialized_ = true;
        return true;
    }

    void Shutdown() override {
        if (rc_ != nullptr) {
            if (dc_ != nullptr && ::wglMakeCurrent(dc_, rc_)) {
                if (vao_ != 0) glDeleteVertexArrays_(1, &vao_);
                if (vbo_ != 0) glDeleteBuffers_(1, &vbo_);
                if (texture_ != 0) glDeleteTextures(1, &texture_);
                if (pbos_[0] != 0 || pbos_[1] != 0) glDeleteBuffers_(2, pbos_);
                if (program_ != 0) glDeleteProgram_(program_);
            }
            ::wglMakeCurrent(nullptr, nullptr);
            ::wglDeleteContext(rc_);
            rc_ = nullptr;
        }
        vao_ = 0;
        vbo_ = 0;
        texture_ = 0;
        pbos_[0] = pbos_[1] = 0;
        program_ = 0;

        if (dc_ != nullptr && hwnd_ != nullptr) {
            ::ReleaseDC(hwnd_, dc_);
        }
        dc_ = nullptr;
        hwnd_ = nullptr;

        tex_w_ = 0;
        tex_h_ = 0;
        surf_w_ = 0;
        surf_h_ = 0;
        pbo_size_ = 0;
        initialized_ = false;
    }

    void OnPresenterThreadExit() override {
        if (::wglGetCurrentContext() != nullptr) {
            ::wglMakeCurrent(nullptr, nullptr);
        }
    }

    void Present(HWND hwnd,
                 const Vector2D<uint16_t>& compose_buf,
                 const Rect& screen_size,
                 const Rect& display_size,
                 const Rect& dirty_rect) override {
        if (!initialized_ || compose_buf.IsNull() || hwnd == nullptr || ::IsIconic(hwnd)) {
            return;
        }

        Rect r;
        if (!r.IntersectRect(&dirty_rect, &screen_size)) {
            return;
        }

        const int32_t src_w = screen_size.right;
        const int32_t src_h = screen_size.bottom;
        if (src_w <= 0 || src_h <= 0) {
            return;
        }

        if (::wglGetCurrentContext() != rc_ && !::wglMakeCurrent(dc_, rc_)) {
            return;
        }

        // Recreate texture if the screen size changed.
        if (surf_w_ != src_w || surf_h_ != src_h || texture_ == 0) {
            RecreateTexture(src_w, src_h);
        }

        const int32_t up_w = r.Width();
        const int32_t up_h = r.Height();
        if (up_w > 0 && up_h > 0) {
            UploadDirtyRect(compose_buf, r);
        }

        int32_t dst_w = (display_size.right > 0 && display_size.bottom > 0) ? display_size.right : src_w;
        int32_t dst_h = (display_size.right > 0 && display_size.bottom > 0) ? display_size.bottom : src_h;
        RECT win_rc = {};
        if (::GetClientRect(hwnd, &win_rc)) {
            const int32_t cw = win_rc.right - win_rc.left;
            const int32_t ch = win_rc.bottom - win_rc.top;
            if (cw > 0 && ch > 0) {
                dst_w = cw;
                dst_h = ch;
            }
        }
        if (dst_w <= 0 || dst_h <= 0) {
            return;
        }

        glViewport(0, 0, dst_w, dst_h);

        glUseProgram_(program_);
        glUniform1i_(glGetUniformLocation_(program_, "tex"), 0);

        glBindVertexArray_(vao_);
        glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture_);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray_(0);
        glUseProgram_(0);

        ::SwapBuffers(dc_);

        // Flip PBO: next frame CPU fills the other PBO while GPU may still
        // consume the previous upload.
        cur_pbo_ = 1 - cur_pbo_;
    }

private:
    bool CompileAndLinkShaders() {
        auto shader_info_log = [this](GLuint shader, const char* stage) {
            GLint len = 0;
            glGetShaderiv_(shader, GL_INFO_LOG_LENGTH, &len);
            if (len > 1) {
                std::vector<char> log(static_cast<size_t>(len));
                glGetShaderInfoLog_(shader, len, nullptr, log.data());
#ifdef A2CLIENT
                log_format("Presenter: %s shader compile log:\n%s\n", stage, log.data());
#endif
            }
        };
        auto program_info_log = [this](GLuint program) {
            GLint len = 0;
            glGetProgramiv_(program, GL_INFO_LOG_LENGTH, &len);
            if (len > 1) {
                std::vector<char> log(static_cast<size_t>(len));
                glGetProgramInfoLog_(program, len, nullptr, log.data());
#ifdef A2CLIENT
                log_format("Presenter: program link log:\n%s\n", log.data());
#endif
            }
        };

        GLuint vs = glCreateShader_(GL_VERTEX_SHADER);
        glShaderSource_(vs, 1, &kVertexShader, nullptr);
        glCompileShader_(vs);
        GLint ok = 0;
        glGetShaderiv_(vs, GL_COMPILE_STATUS, &ok);
        if (ok != GL_TRUE) {
            shader_info_log(vs, "vertex");
            glDeleteShader_(vs);
            return false;
        }

        GLuint fs = glCreateShader_(GL_FRAGMENT_SHADER);
        glShaderSource_(fs, 1, &kFragmentShader, nullptr);
        glCompileShader_(fs);
        ok = 0;
        glGetShaderiv_(fs, GL_COMPILE_STATUS, &ok);
        if (ok != GL_TRUE) {
            shader_info_log(fs, "fragment");
            glDeleteShader_(vs);
            glDeleteShader_(fs);
            return false;
        }

        program_ = glCreateProgram_();
        glAttachShader_(program_, vs);
        glAttachShader_(program_, fs);
        glLinkProgram_(program_);
        ok = 0;
        glGetProgramiv_(program_, GL_LINK_STATUS, &ok);
        glDeleteShader_(vs);
        glDeleteShader_(fs);
        if (ok != GL_TRUE) {
            program_info_log(program_);
            glDeleteProgram_(program_);
            program_ = 0;
            return false;
        }
        return true;
    }

    void RecreateTexture(int32_t w, int32_t h) {
        if (texture_ != 0) {
            glDeleteTextures(1, &texture_);
        }
        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        // Use linear filtering for minification to avoid staircase/aliasing artifacts.
        // Mag filter keeps NEAREST for pixel-perfect display when enlarged.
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
    void UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect) {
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
            // Copy only the dirty rows into the PBO starting at offset 0 with full
            // screen pitch so the data layout matches what the texture expects.
            const int32_t pitch = surf_w_;
            const uint16_t* src_row = &compose_buf.At(rect.left, rect.top);
            uint16_t* dst_row = reinterpret_cast<uint16_t*>(pbo_ptr);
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
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        glTexSubImage2D(GL_TEXTURE_2D, 0, rect.left, rect.top, rect.Width(), rect.Height(),
                        GL_RED, GL_UNSIGNED_SHORT, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);

        glBindBuffer_(GL_PIXEL_UNPACK_BUFFER, 0);
    }

    bool allow_software_ = true;
    HWND hwnd_ = nullptr;
    HDC dc_ = nullptr;
    HGLRC rc_ = nullptr;

    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint texture_ = 0;
    GLuint pbos_[2] = {0, 0};
    int32_t cur_pbo_ = 0;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    int32_t surf_w_ = 0;
    int32_t surf_h_ = 0;
    size_t pbo_size_ = 0;
    bool initialized_ = false;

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
    PFNGLDELETESHADERPROC            glDeleteShader_            = nullptr;
    PFNGLDELETEPROGRAMPROC           glDeleteProgram_           = nullptr;
    PFNGLACTIVETEXTUREPROC           glActiveTexture_           = nullptr;

    static const char* kVertexShader;
    static const char* kFragmentShader;
};

const char* OpenGL3Presenter::kVertexShader = R"glsl(
#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec2 uv;
out vec2 v_uv;
void main() {
    gl_Position = vec4(pos, 0.0, 1.0);
    v_uv = uv;
}
)glsl";

const char* OpenGL3Presenter::kFragmentShader = R"glsl(
#version 330 core
in vec2 v_uv;
out vec4 fragColor;
uniform sampler2D tex;
void main() {
    // Unpack RGB565 stored in the texture, convert to 8-bit per channel.
    float raw = texture(tex, v_uv).r * 65535.0;
    int p = int(raw + 0.5);
    int r = (p >> 11) & 31;
    int g = (p >> 5)  & 63;
    int b = p         & 31;
    fragColor = vec4(float(r) / 31.0, float(g) / 63.0, float(b) / 31.0, 1.0);
}
)glsl";

IGfxPresenter* CreateOpenGL3Presenter(bool allow_software) {
    return new OpenGL3Presenter(allow_software);
}
