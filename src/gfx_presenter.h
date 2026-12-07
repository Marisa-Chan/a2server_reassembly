#pragma once

#include <cstdint>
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
