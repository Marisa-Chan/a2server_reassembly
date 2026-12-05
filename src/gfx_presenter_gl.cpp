#include "gfx_presenter.h"

#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <windows.h>
#include <GL/gl.h>
#include <cstring>

// OpenGL 1.2+ constants that may be missing from older SDK <GL/gl.h>.
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace {

class OpenGLPresenter final : public IGfxPresenter {
public:
    explicit OpenGLPresenter(bool allow_software)
        : allow_software_(allow_software) {}

    ~OpenGLPresenter() override {
        Shutdown();
    }

    const char* Name() const override {
        return "opengl";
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

        if (!allow_software_) {
            PIXELFORMATDESCRIPTOR actual_pfd = {};
            actual_pfd.nSize = sizeof(actual_pfd);
            if (::DescribePixelFormat(dc_, pf, sizeof(actual_pfd), &actual_pfd) != 0) {
                const bool is_generic_sw =
                    (actual_pfd.dwFlags & PFD_GENERIC_FORMAT) != 0 &&
                    (actual_pfd.dwFlags & PFD_GENERIC_ACCELERATED) == 0;
                if (is_generic_sw) {
#ifdef A2CLIENT
                    log_format("Presenter: skipping software OpenGL pixel format (PFD_GENERIC_FORMAT)\n");
#endif
                    // Reject before SetPixelFormat so hwnd stays clean for fallback backends.
                    Shutdown();
                    return false;
                }
            }
        }

        if (!::SetPixelFormat(dc_, pf, &pfd)) {
            Shutdown();
            return false;
        }

        rc_ = ::wglCreateContext(dc_);
        if (rc_ == nullptr) {
            Shutdown();
            return false;
        }
        if (!::wglMakeCurrent(dc_, rc_)) {
            Shutdown();
            return false;
        }

        const char* gl_renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* gl_version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
#ifdef A2CLIENT
        log_format("Presenter: OpenGL device='%s', version='%s'\n",
                   gl_renderer != nullptr ? gl_renderer : "(null)",
                   gl_version != nullptr ? gl_version : "(null)");
#endif
        if (!allow_software_ &&
            (gl_renderer == nullptr || strstr(gl_renderer, "GDI Generic") != nullptr)) {
            Shutdown();
            return false;
        }

        EnsureRgb565Lut();

        // Fixed-function pipeline: two streaming textures + fullscreen textured quad.
        glEnable(GL_TEXTURE_2D);
        glGenTextures(2, texture_);
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, texture_[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        }
        glShadeModel(GL_FLAT);
        glDisable(GL_TEXTURE_2D);

        // Detach from the main thread so the GfxPresenter thread can bind it.
        ::wglMakeCurrent(nullptr, nullptr);
        return true;
    }

    void Shutdown() override {
        if (rc_ != nullptr) {
            if (dc_ != nullptr && (texture_[0] != 0 || texture_[1] != 0)) {
                if (::wglMakeCurrent(dc_, rc_)) {
                    glDeleteTextures(2, texture_);
                }
            }
            texture_[0] = 0;
            texture_[1] = 0;
            ::wglMakeCurrent(nullptr, nullptr);
            ::wglDeleteContext(rc_);
            rc_ = nullptr;
        } else {
            texture_[0] = 0;
            texture_[1] = 0;
        }

        if (dc_ != nullptr && hwnd_ != nullptr) {
            ::ReleaseDC(hwnd_, dc_);
        }
        dc_ = nullptr;
        hwnd_ = nullptr;

        delete[] rgba_buf_;
        rgba_buf_ = nullptr;
        rgba_buf_w_ = 0;
        rgba_buf_h_ = 0;
        tex_w_ = 0;
        tex_h_ = 0;
        surf_w_ = 0;
        surf_h_ = 0;
        cur_tex_ = 0;
    }

    void OnPresenterThreadExit() override {
        if (::wglGetCurrentContext() != nullptr) {
            ::wglMakeCurrent(nullptr, nullptr);
        }
    }

    void Present(HWND hwnd,
                 const Vector2D<uint16_t>& compose_buf,
                 const CRect& screen_size,
                 const CRect& display_size,
                 const CRect& dirty_rect) override {
        if (compose_buf.IsNull() || hwnd == nullptr || ::IsIconic(hwnd)) {
            return;
        }

        CRect r;
        if (!r.IntersectRect(&dirty_rect, &screen_size)) {
            return;
        }

        const int32_t src_w = screen_size.right;
        const int32_t src_h = screen_size.bottom;
        if (src_w <= 0 || src_h <= 0) {
            return;
        }

        if (rc_ == nullptr && !Init(hwnd)) {
            return;
        }

        if (::wglGetCurrentContext() != rc_ && !::wglMakeCurrent(dc_, rc_)) {
            return;
        }

        EnsureTexture(src_w, src_h);
        EnsureRgb565Lut();

        if (src_w > rgba_buf_w_ || src_h > rgba_buf_h_) {
            delete[] rgba_buf_;
            rgba_buf_ = nullptr;
            rgba_buf_w_ = 0;
            rgba_buf_h_ = 0;
        }
        if (rgba_buf_ == nullptr) {
            rgba_buf_ = new uint32_t[static_cast<size_t>(src_w) * static_cast<size_t>(src_h)];
            rgba_buf_w_ = src_w;
            rgba_buf_h_ = src_h;
        }

        const uint16_t* src565 = compose_buf.data();
        uint32_t* rgba = rgba_buf_;
        const uint32_t* lut = rgb565_to_rgba_;
        const int32_t pixel_count = src_w * src_h;
        for (int32_t i = 0; i < pixel_count; ++i) {
            rgba[i] = lut[src565[i]];
        }

        // Ping-pong texture upload to avoid stalling on the texture currently being drawn.
        const int32_t upload_tex = 1 - cur_tex_;
        glBindTexture(GL_TEXTURE_2D, texture_[upload_tex]);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, src_w, src_h, GL_RGBA,
                        GL_UNSIGNED_BYTE, rgba_buf_);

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
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, dst_w, dst_h, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);

        glBindTexture(GL_TEXTURE_2D, texture_[upload_tex]);
        if (dst_w == src_w && dst_h == src_h) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        } else {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }

        glEnable(GL_TEXTURE_2D);
        glColor3f(1, 1, 1);

        const float tx2 = static_cast<float>(src_w) / static_cast<float>(tex_w_);
        const float ty2 = static_cast<float>(src_h) / static_cast<float>(tex_h_);

        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f);
        glVertex2i(0, 0);
        glTexCoord2f(tx2, 0.0f);
        glVertex2i(dst_w, 0);
        glTexCoord2f(tx2, ty2);
        glVertex2i(dst_w, dst_h);
        glTexCoord2f(0.0f, ty2);
        glVertex2i(0, dst_h);
        glEnd();

        glDisable(GL_TEXTURE_2D);
        glFlush();
        ::SwapBuffers(dc_);

        cur_tex_ = upload_tex;
    }

private:
    void EnsureRgb565Lut() {
        if (lut_ready_) {
            return;
        }
        for (uint32_t c = 0; c < 65536; ++c) {
            const uint32_t r5 = (c >> 11) & 0x1Fu;
            const uint32_t g6 = (c >> 5) & 0x3Fu;
            const uint32_t b5 = c & 0x1Fu;
            const uint32_t r8 = (r5 << 3) | (r5 >> 2);
            const uint32_t g8 = (g6 << 2) | (g6 >> 4);
            const uint32_t b8 = (b5 << 3) | (b5 >> 2);
            // Little-endian RGBA8888 (bytes: R, G, B, 0xFF) for GL_RGBA + GL_UNSIGNED_BYTE.
            rgb565_to_rgba_[c] = 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
        }
        lut_ready_ = true;
    }

    void EnsureTexture(int32_t w, int32_t h) {
        if (texture_[0] != 0 && texture_[1] != 0 &&
            tex_w_ >= w && tex_h_ >= h &&
            surf_w_ == w && surf_h_ == h) {
            return;
        }

        if (texture_[0] != 0 || texture_[1] != 0) {
            glDeleteTextures(2, texture_);
            texture_[0] = 0;
            texture_[1] = 0;
        }

        int32_t tw = 1;
        while (tw < w) {
            tw <<= 1;
        }
        int32_t th = 1;
        while (th < h) {
            th <<= 1;
        }

        glGenTextures(2, texture_);
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, texture_[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        }
        tex_w_ = tw;
        tex_h_ = th;
        surf_w_ = w;
        surf_h_ = h;
        cur_tex_ = 0;
    }

    bool allow_software_ = true;
    HDC dc_ = nullptr;
    HGLRC rc_ = nullptr;
    HWND hwnd_ = nullptr;
    GLuint texture_[2] = { 0, 0 };
    int32_t cur_tex_ = 0;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    int32_t surf_w_ = 0;
    int32_t surf_h_ = 0;
    uint32_t* rgba_buf_ = nullptr;
    int32_t rgba_buf_w_ = 0;
    int32_t rgba_buf_h_ = 0;
    uint32_t rgb565_to_rgba_[65536] = {};
    bool lut_ready_ = false;
};

} // namespace

IGfxPresenter* CreateOpenGLPresenter(bool allow_software) {
    return new OpenGLPresenter(allow_software);
}
