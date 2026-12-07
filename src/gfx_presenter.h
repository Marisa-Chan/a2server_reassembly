#pragma once

#include <cstdint>
#include "core/geom.h"
#include "2darray.h"

class MainWindow;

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

    // Present compose_buf (logical screen_size, 16-bit RGB565).
    virtual void Present(const Vector2D<uint16_t>& compose_buf,
                         const Rect& screen_size,
                         const Rect& display_size,
                         const Rect& dirty_rect) = 0;
};

// Parse a presenter/renderer driver name ("auto"/"sdl", "opengl"/"gl", "d3d11", "d3d12", "vulkan", "software"/"gdi", legacy "ddraw").
// Case-insensitive. Returns true if recognized.
bool ParseGfxPresenterType(const char* name, GfxPresenterType* out);
const char* GfxPresenterTypeName(GfxPresenterType type);

// Create and initialize an SDL3 presenter for the requested driver (with automatic fallback).
IGfxPresenter* CreateAndInitGfxPresenter(GfxPresenterType requested);


IGfxPresenter* CreateOpenGL12Presenter();
IGfxPresenter* CreateOpenGL3Presenter();
