#include "gfx_presenter.h"

#include "sdl_platform.h"
#include <SDL3/SDL_opengl.h>
#include "gfx_simd.h"
#include "patch/client_config.h"
#include "patch/tangar_log.h"

#include <cstring>
#include <vector>

#define A2_OPENGL_USE_BGRA
#ifdef A2_OPENGL_USE_BGRA
#define A2_OPENGL_TEXTURE_FORMAT GL_BGRA
#else
#define A2_OPENGL_TEXTURE_FORMAT GL_RGBA
#endif

// OpenGL 1.2 Presenter (fixed-function pipeline, RGBA streaming texture).
// Uses SDL to create the OpenGL context (on Windows this uses wgl under the hood).
class OpenGL12Presenter final : public IGfxPresenter {
public:
    explicit OpenGL12Presenter();
    ~OpenGL12Presenter() override;

    const char* Name() const override {return "rawgl12";};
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
    void EnsureTexture(int32_t w, int32_t h);
    void UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect);
    void DrawCursorOverlay(const Rect& screen_size, const Rect& display_size, const GpuCursorOverlay* cursor);

    SDL_GLContext sdl_gl_context_ = nullptr;

    GLuint texture_ = 0;
    const GLenum texture_format_ = A2_OPENGL_TEXTURE_FORMAT;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    int32_t surf_w_ = 0;
    int32_t surf_h_ = 0;
    uint32_t* rgba_buf_ = nullptr;
    size_t rgba_buf_cap_ = 0;
    GLuint cursor_tex_ = 0;
    int32_t cursor_tex_w_ = 0;
    int32_t cursor_tex_h_ = 0;
    uint64_t cursor_tex_id_ = 0;
};

// -------------------------------------------------------------------
// OpenGL 1.2 Presenter (fixed-function pipeline, RGBA streaming texture)
// Uses SDL to create the OpenGL context (on Windows this uses wgl under the hood)
// -------------------------------------------------------------------

OpenGL12Presenter::OpenGL12Presenter()
    : IGfxPresenter()
    , sdl_gl_context_(nullptr)
    , texture_(0)
    , tex_w_(0)
    , tex_h_(0)
    , surf_w_(0)
    , surf_h_(0)
    , rgba_buf_(nullptr)
    , rgba_buf_cap_(0)
{
}

// OpenGL 1.2 Presenter destructor - clean up OpenGL resources.
OpenGL12Presenter::~OpenGL12Presenter() {
    Shutdown();
}

bool OpenGL12Presenter::Init() {
    if (sdl_gl_context_ != nullptr) {
        return true; // Already initialized.
    }
    if (g_sdl_window == nullptr) {
        return false;
    }

    // Create an OpenGL context using SDL.
    // On Windows, SDL_GL_CreateContext will use wglCreateContext internally.
    sdl_gl_context_ = SDL_GL_CreateContext(reinterpret_cast<SDL_Window*>(g_sdl_window));
    if (sdl_gl_context_ == nullptr) {
        log_format("Presenter: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return false;
    }

    // Make the context current on the main thread.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), sdl_gl_context_)) {
        log_format("Presenter: SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
        Shutdown();
        return false;
    }

    // Match SDL presenter vsync policy: enable vsync only when max_fps is
    // explicitly capped at <= 60; otherwise disable it so WGL/driver default
    // swap interval (1) doesn't cap rawgl12 to the monitor refresh rate.
    const bool want_vsync = (tangar_cfg::max_fps > 0 && tangar_cfg::max_fps <= 60);
    SDL_GL_SetSwapInterval(want_vsync ? 1 : 0);

    // Initialize OpenGL state for the fixed-function pipeline.
    glViewport(0, 0, 1, 1);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 1, 1, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, texture_format_, GL_UNSIGNED_BYTE, nullptr);

    tex_w_ = 1;
    tex_h_ = 1;
    surf_w_ = 1;
    surf_h_ = 1;

    // Allocate the RGBA conversion buffer lazily in EnsureTexture / UploadDirtyRect.
    this->rgba_buf_cap_ = 0;
    this->rgba_buf_ = nullptr;

    // Detach from the main thread so the GfxPresenter thread can bind it.
    // SDL_GL_MakeCurrent(NULL, NULL) will release the context from the current thread.
    SDL_GL_MakeCurrent(nullptr, nullptr);

    return true;
}

void OpenGL12Presenter::Shutdown() {
    if (this->sdl_gl_context_ != nullptr) {
        if (g_sdl_window != nullptr &&
            SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
            if (this->cursor_tex_ != 0) {
                glDeleteTextures(1, &this->cursor_tex_);
                this->cursor_tex_ = 0;
            }
            if (this->texture_ != 0) {
                glDeleteTextures(1, &this->texture_);
                this->texture_ = 0;
            }
        }
        // Release the context from any thread.
        SDL_GL_MakeCurrent(nullptr, nullptr);
        SDL_GL_DestroyContext(this->sdl_gl_context_);
        this->sdl_gl_context_ = nullptr;
    } else {
        // If already cleaned up, just reset textures.
        if (this->cursor_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_tex_);
            this->cursor_tex_ = 0;
        }
        if (this->texture_ != 0) {
            glDeleteTextures(1, &this->texture_);
            this->texture_ = 0;
        }
    }

    if (this->rgba_buf_ != nullptr) {
        delete[] this->rgba_buf_;
        this->rgba_buf_ = nullptr;
    }

    this->rgba_buf_cap_ = 0;
    this->tex_w_ = 0;
    this->tex_h_ = 0;
    this->surf_w_ = 0;
    this->surf_h_ = 0;
    this->cursor_tex_w_ = 0;
    this->cursor_tex_h_ = 0;
    this->cursor_tex_id_ = 0;
}

bool OpenGL12Presenter::CanPresent(MainWindow* mwnd) const {
    // Always present if the window is valid and the composer/compose buffer exists.
    if (mwnd == nullptr || sdl_gl_context_ == nullptr) {
        return false;
    }
    return true;
}

void OpenGL12Presenter::Present(const Vector2D<uint16_t>& compose_buf,
                                const Rect& screen_size,
                                const Rect& display_size,
                                const Rect& dirty_rect,
                                bool upload_frame,
                                const GpuCursorOverlay* cursor) {
    if (compose_buf.IsNull() || this->sdl_gl_context_ == nullptr) {
        return;
    }

    // Make the context current on the presenting thread.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), this->sdl_gl_context_)) {
        return;
    }

    // Recreate texture if the screen size changed.
    bool force_upload = false;
    if (this->surf_w_ != screen_size.Width() || this->surf_h_ != screen_size.Height() || this->texture_ == 0) {
        this->EnsureTexture(screen_size.Width(), screen_size.Height());
        force_upload = true;
    }

    if (upload_frame || force_upload) {
        const Rect src_rect = force_upload ? screen_size : dirty_rect;
        Rect upload_rect;
        if (upload_rect.IntersectRect(&src_rect, &screen_size) && upload_rect.Width() > 0 && upload_rect.Height() > 0) {
            this->UploadDirtyRect(compose_buf, upload_rect);
        }
    }

    // Set up the viewport and render a fullscreen textured quad.
    glViewport(0, 0, display_size.Width(), display_size.Height());

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, screen_size.Width(), screen_size.Height(), 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glColor4ub(255, 255, 255, 255);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, this->texture_);

    // Disable color clearing: the fullscreen quad below completely covers the viewport,
    // so clearing the color buffer is a wasted fullscreen pass on large resolutions.
    // The texture already holds the previous frame contents outside the dirty rectangle.

    const GLfloat u_max = static_cast<GLfloat>(this->surf_w_) / static_cast<GLfloat>(this->tex_w_);
    const GLfloat v_max = static_cast<GLfloat>(this->surf_h_) / static_cast<GLfloat>(this->tex_h_);

    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(0, 0);
    glTexCoord2f(u_max, 0); glVertex2f(static_cast<GLfloat>(screen_size.Width()), 0);
    glTexCoord2f(u_max, v_max); glVertex2f(static_cast<GLfloat>(screen_size.Width()), static_cast<GLfloat>(screen_size.Height()));
    glTexCoord2f(0, v_max); glVertex2f(0, static_cast<GLfloat>(screen_size.Height()));
    glEnd();

    this->DrawCursorOverlay(screen_size, display_size, cursor);

    glDisable(GL_TEXTURE_2D);

    // Swap buffers to present.
    SDL_GL_SwapWindow(reinterpret_cast<SDL_Window*>(g_sdl_window));
}

void OpenGL12Presenter::DrawCursorOverlay(const Rect& screen_size, const Rect& display_size, const GpuCursorOverlay* cursor) {
    if (cursor == nullptr || !cursor->visible || cursor->pixels == nullptr ||
        cursor->width <= 0 || cursor->height <= 0) {
        return;
    }

    int32_t ctw = 1;
    while (ctw < cursor->width) {
        ctw <<= 1;
    }
    int32_t cth = 1;
    while (cth < cursor->height) {
        cth <<= 1;
    }

    bool upload_cursor = false;
    if (this->cursor_tex_ == 0 || this->cursor_tex_w_ != ctw || this->cursor_tex_h_ != cth) {
        if (this->cursor_tex_ != 0) {
            glDeleteTextures(1, &this->cursor_tex_);
            this->cursor_tex_ = 0;
        }
        glGenTextures(1, &this->cursor_tex_);
        glBindTexture(GL_TEXTURE_2D, this->cursor_tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        std::vector<uint32_t> empty(static_cast<size_t>(ctw) * static_cast<size_t>(cth), 0u);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ctw, cth, 0, GL_BGRA, GL_UNSIGNED_BYTE, empty.data());
        this->cursor_tex_w_ = ctw;
        this->cursor_tex_h_ = cth;
        upload_cursor = true;
    } else {
        glBindTexture(GL_TEXTURE_2D, this->cursor_tex_);
    }

    const GLint filter = (display_size.Width() == screen_size.Width() && display_size.Height() == screen_size.Height())
                             ? GL_NEAREST
                             : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

    if (upload_cursor || this->cursor_tex_id_ != cursor->image_id) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cursor->width, cursor->height, GL_BGRA, GL_UNSIGNED_BYTE, cursor->pixels);
        this->cursor_tex_id_ = cursor->image_id;
    }

    const GLfloat u_max = static_cast<GLfloat>(cursor->width) / static_cast<GLfloat>(this->cursor_tex_w_);
    const GLfloat v_max = static_cast<GLfloat>(cursor->height) / static_cast<GLfloat>(this->cursor_tex_h_);
    const GLfloat x0 = static_cast<GLfloat>(cursor->draw_x);
    const GLfloat y0 = static_cast<GLfloat>(cursor->draw_y);
    const GLfloat x1 = static_cast<GLfloat>(cursor->draw_x + cursor->width);
    const GLfloat y1 = static_cast<GLfloat>(cursor->draw_y + cursor->height);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glColor4ub(255, 255, 255, 255);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u_max, 0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u_max, v_max); glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v_max); glVertex2f(x0, y1);
    glEnd();

    glDisable(GL_BLEND);
}


void OpenGL12Presenter::EnsureTexture(int32_t w, int32_t h) {
    if (texture_ != 0 && tex_w_ >= w && tex_h_ >= h && surf_w_ == w && surf_h_ == h) {
        return;
    }

    if (texture_ != 0) {
        glDeleteTextures(1, &texture_);
        texture_ = 0;
    }

    int32_t tw = 1;
    while (tw < w) tw <<= 1;
    int32_t th = 1;
    while (th < h) th <<= 1;

    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    this->tex_w_ = tw;
    this->tex_h_ = th;
    this->surf_w_ = w;
    this->surf_h_ = h;

    const size_t full_pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (full_pixels > this->rgba_buf_cap_) {
        delete[] this->rgba_buf_;
        this->rgba_buf_ = new uint32_t[full_pixels];
        this->rgba_buf_cap_ = full_pixels;
    }
}

void OpenGL12Presenter::UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect) {
    const int32_t up_w = rect.Width();
    const int32_t up_h = rect.Height();
    if (up_w > 0 && up_h > 0) {
        const size_t needed = static_cast<size_t>(up_w) * static_cast<size_t>(up_h);
        if (needed > this->rgba_buf_cap_ || this->rgba_buf_ == nullptr) {
            delete[] this->rgba_buf_;
            this->rgba_buf_ = new uint32_t[needed];
            this->rgba_buf_cap_ = needed;
        }

        const uint16_t* src565 = &compose_buf.At(rect.left, rect.top);
        uint32_t* rgba = this->rgba_buf_;
        const int32_t src_stride = static_cast<int32_t>(compose_buf.Width());
        for (int32_t y = 0; y < up_h; ++y) {
#ifdef A2_OPENGL_USE_BGRA
            gfx_simd::ConvertRgb565ToBgrx32Row(src565, rgba, up_w);
#else
            gfx_simd::ConvertRgb565ToRgba32Row(src565, rgba, up_w);
#endif
            src565 += src_stride;
            rgba += up_w;
        }

        glBindTexture(GL_TEXTURE_2D, this->texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, rect.left, rect.top, up_w, up_h, this->texture_format_, GL_UNSIGNED_BYTE, this->rgba_buf_);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

// ============================================================================
// Factory
// ============================================================================

IGfxPresenter* CreateOpenGL12Presenter() {
    return new OpenGL12Presenter();
}
