#include "gfx_presenter.h"

#include "sdl_platform.h"
#include <SDL3/SDL_opengl.h>
#include "gfx_simd.h"
#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <cstring>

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
                 const Rect& dirty_rect) override;

private:
    void EnsureTexture(int32_t w, int32_t h);
    void UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect);

    SDL_GLContext sdl_gl_context_ = nullptr;

    GLuint texture_ = 0;
    const GLenum texture_format_ = A2_OPENGL_TEXTURE_FORMAT;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    int32_t surf_w_ = 0;
    int32_t surf_h_ = 0;
    uint32_t* rgba_buf_ = nullptr;
    int32_t rgba_buf_w_ = 0;
    int32_t rgba_buf_h_ = 0;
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
    , rgba_buf_w_(0)
    , rgba_buf_h_(0)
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
#ifdef A2CLIENT
        log_format("Presenter: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
#endif
        return false;
    }

    // Make the context current on the main thread.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), sdl_gl_context_)) {
#ifdef A2CLIENT
        log_format("Presenter: SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
#endif
        Shutdown();
        return false;
    }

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

    // Allocate the RGBA conversion buffer.
    rgba_buf_w_ = 0;
    rgba_buf_h_ = 0;
    rgba_buf_ = nullptr;

    // Detach from the main thread so the GfxPresenter thread can bind it.
    // SDL_GL_MakeCurrent(NULL, NULL) will release the context from the current thread.
    SDL_GL_MakeCurrent(nullptr, nullptr);

    return true;
}

void OpenGL12Presenter::Shutdown() {
    if (sdl_gl_context_ != nullptr) {
        // Release the context from any thread.
        SDL_GL_MakeCurrent(nullptr, nullptr);
        SDL_GL_DestroyContext(sdl_gl_context_);
        sdl_gl_context_ = nullptr;
    } else {
        // If already cleaned up, just reset textures.
        if (texture_ != 0) {
            glDeleteTextures(1, &texture_);
            texture_ = 0;
        }
    }

    if (rgba_buf_ != nullptr) {
        delete[] rgba_buf_;
        rgba_buf_ = nullptr;
    }

    rgba_buf_w_ = 0;
    rgba_buf_h_ = 0;
    tex_w_ = 0;
    tex_h_ = 0;
    surf_w_ = 0;
    surf_h_ = 0;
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
                                const Rect& dirty_rect) {
    if (compose_buf.IsNull() || sdl_gl_context_ == nullptr) {
        return;
    }

    // Make the context current on the presenting thread.
    if (!SDL_GL_MakeCurrent(reinterpret_cast<SDL_Window*>(g_sdl_window), sdl_gl_context_)) {
        return;
    }

    // Recreate texture if the screen size changed.
    if (surf_w_ != screen_size.Width() || surf_h_ != screen_size.Height() || texture_ == 0) {
        EnsureTexture(screen_size.Width(), screen_size.Height());
    }

    const int32_t up_w = dirty_rect.Width();
    const int32_t up_h = dirty_rect.Height();
    if (up_w > 0 && up_h > 0) {
        UploadDirtyRect(compose_buf, dirty_rect);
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
    glBindTexture(GL_TEXTURE_2D, texture_);

    // Disable color clearing: the fullscreen quad below completely covers the viewport,
    // so clearing the color buffer is a wasted fullscreen pass on large resolutions.
    // The texture already holds the previous frame contents outside the dirty rectangle.

    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(0, 0);
    glTexCoord2f(1, 0); glVertex2f(screen_size.Width(), 0);
    glTexCoord2f(1, 1); glVertex2f(screen_size.Width(), screen_size.Height());
    glTexCoord2f(0, 1); glVertex2f(0, screen_size.Height());
    glEnd();

    glDisable(GL_TEXTURE_2D);

    // Swap buffers to present.
    SDL_GL_SwapWindow(reinterpret_cast<SDL_Window*>(g_sdl_window));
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

    tex_w_ = tw;
    tex_h_ = th;
    surf_w_ = w;
    surf_h_ = h;
}

void OpenGL12Presenter::UploadDirtyRect(const Vector2D<uint16_t>& compose_buf, const Rect& rect) {
    const int32_t up_w = rect.Width();
    const int32_t up_h = rect.Height();
    if (up_w > 0 && up_h > 0) {
        if (up_w > rgba_buf_w_ || up_h > rgba_buf_h_) {
            delete[] rgba_buf_;
            rgba_buf_ = nullptr;
            rgba_buf_w_ = 0;
            rgba_buf_h_ = 0;
        }
        if (rgba_buf_ == nullptr) {
            rgba_buf_ = new uint32_t[static_cast<size_t>(up_w) * static_cast<size_t>(up_h)];
            rgba_buf_w_ = up_w;
            rgba_buf_h_ = up_h;
        }

        const uint16_t* src565 = &compose_buf.At(rect.left, rect.top);
        uint32_t* rgba = rgba_buf_;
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

        glBindTexture(GL_TEXTURE_2D, texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, rect.left, rect.top, up_w, up_h, texture_format_, GL_UNSIGNED_BYTE, rgba_buf_);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

// ============================================================================
// Factory
// ============================================================================

IGfxPresenter* CreateOpenGL12Presenter() {
    return new OpenGL12Presenter();
}
