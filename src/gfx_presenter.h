#pragma once

#include <cstdint>
#include <vector>
#include "core/geom.h"
#include "2darray.h"

class MainWindow;

struct GpuCursorOverlay {
    const uint32_t* pixels = nullptr; // Premultiplied-alpha ARGB8888 (0xAARRGGBB)
    int32_t width = 0;
    int32_t height = 0;
    int32_t draw_x = 0; // Logical top-left X (pos.x - offset.x)
    int32_t draw_y = 0; // Logical top-left Y (pos.y - offset.y)
    uint64_t image_id = 0;
    bool visible = false;
};

// GPU video overlay (Smacker .smk playback, rawgl3 presenter). Filled by
// SmackerPlayer::RenderFrame once per video frame and consumed synchronously by
// OpenGL3Presenter::Present, which draws it as a topmost opaque pass: the frame
// is uploaded as an R8 index texture and the 256-color palette as a 256x1
// texture, with the palette lookup done in the fragment shader (no CPU pixel
// loop). `frame`/`pal16` point at live decoder data that is only valid until
// the next smk_next()/Close(), so the overlay MUST be invalidated when the
// video ends (SmackerPlayer::Close).
struct GpuVideoOverlay {
    const uint8_t* frame = nullptr;  // 8-bit palette indices, frame_w*frame_h, top-down
    int32_t frame_w = 0;
    int32_t frame_h = 0;
    const uint16_t* pal16 = nullptr; // 256 RGB565 palette entries
    int32_t rect_x = 0;   // clipped destination rect on screen (top-left + size)
    int32_t rect_y = 0;
    int32_t rect_w = 0;
    int32_t rect_h = 0;
    int32_t dest_x = 0;   // unclipped destination origin (screen px)
    int32_t dest_y = 0;
    int32_t src_x = 0;    // source crop offset inside the frame (pane_l / pane_t)
    int32_t src_y = 0;
    int32_t scale = 1;    // 1 or 2 (SMACKBLIT2X half-mode upscale)
    bool valid = false;
};

extern GpuVideoOverlay g_gpu_video_overlay;

enum class GfxPresenterType {
    Auto,
    OpenGL,
    RawOpenGL12,
    RawOpenGL3,
    Direct3D11,
    Direct3D12,
    Vulkan,
    Software,
};

class IGfxPresenter {
public:
    virtual ~IGfxPresenter() = default;

    // Short lowercase identifier for logs/diagnostics (e.g. "sdl:direct3d11", "sdl:opengl").
    virtual const char* Name() const = 0;

    // Initialize backend resources on the main thread (called from InitVideo).
    virtual bool Init() = 0;

    // Release all backend resources on the main thread.
    virtual void Shutdown() = 0;

    // Whether the presenter should render this frame given the current window state.
    virtual bool CanPresent(MainWindow* mwnd) const = 0;

    // Whether Present consumes the CPU RGB565 compose buffer. Presenters that
    // composite GPU layers directly (rawgl3) return false so PresentFrameIfDirty
    // can skip ComposePresentBuffer entirely. CPU presenters keep the old path.
    virtual bool RequiresComposeBuffer() const { return true; }

    // Capture the current frame as top-down RGBA8 (width*height*4 bytes). GPU
    // presenters read back their composed scene; CPU presenters return false and
    // callers keep using the CPU surfaces.
    virtual bool CaptureFrame(int32_t width, int32_t height, std::vector<uint8_t>& out_rgba) {
        (void)width;
        (void)height;
        (void)out_rgba;
        return false;
    }

    // Present compose_buf (logical screen_size, 16-bit RGB565), optionally skipping the screen
    // texture upload when only the GPU cursor overlay changed.
    virtual void Present(const Vector2D<uint16_t>& compose_buf,
                         const Rect& screen_size,
                         const Rect& display_size,
                         const Rect& dirty_rect,
                         bool upload_frame,
                         const GpuCursorOverlay* cursor) = 0;
};

// Parse a presenter/renderer driver name ("auto"/"sdl", "opengl"/"gl", "d3d11", "d3d12", "vulkan", "software"/"gdi", legacy "ddraw").
// Case-insensitive. Returns true if recognized.
bool ParseGfxPresenterType(const char* name, GfxPresenterType* out);
const char* GfxPresenterTypeName(GfxPresenterType type);

// Create and initialize an SDL3 presenter for the requested driver (with automatic fallback).
IGfxPresenter* CreateAndInitGfxPresenter(GfxPresenterType requested);


IGfxPresenter* CreateOpenGL12Presenter();
IGfxPresenter* CreateOpenGL3Presenter();
