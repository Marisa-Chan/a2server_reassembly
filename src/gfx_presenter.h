#pragma once

#include <windows.h>
#include "core/geom.h"
#include <cstdint>
#include "2darray.h"

class MainWindow;

enum class GfxPresenterType {
    Auto,
    OpenGL,
    GDI,
    DirectDraw,
};

class IGfxPresenter {
public:
    virtual ~IGfxPresenter() = default;

    // Short lowercase identifier for logs/diagnostics ("opengl", "gdi", "ddraw").
    virtual const char* Name() const = 0;

    // Initialize backend resources for hwnd on the main thread (called from InitVideo).
    virtual bool Init(HWND hwnd) = 0;

    // Whether SetVideoMode() needs to stop the presenter thread and switch display mode.
    virtual bool NeedsSetVideoMode() const { return false; }

    // Optional exclusive fullscreen fallback on the main thread (called from SetVideoMode).
    virtual bool SetVideoMode(HWND hwnd, const Rect& disp_size) { return true; }

    // Release all backend resources on the main thread (called after StopGfxPresenter).
    virtual void Shutdown() = 0;

    // Frame pacing / vertical blank synchronization on the presenter thread.
    virtual void WaitForVBlank();

    // Whether the presenter should render this frame given the current window state.
    virtual bool CanPresent(MainWindow* mwnd) const;

    // Called once on the presenter thread right before it exits.
    virtual void OnPresenterThreadExit() {}

    // Present compose_buf (logical screen_size, 16-bit RGB565) to hwnd.
    virtual void Present(HWND hwnd,
                         const Vector2D<uint16_t>& compose_buf,
                         const Rect& screen_size,
                         const Rect& display_size,
                         const Rect& dirty_rect) = 0;
};

// Default DwmFlush() / Sleep(16) frame pacing helper reusable by backends.
void WaitForDwmOrSleep();

// Parse a presenter name ("auto", "opengl"/"gl", "gdi", "ddraw"/"directdraw").
// Case-insensitive. Returns true if recognized.
bool ParseGfxPresenterType(const char* name, GfxPresenterType* out);
const char* GfxPresenterTypeName(GfxPresenterType type);

// Individual backend factories (implemented in gfx_presenter_*.cpp).
IGfxPresenter* CreateOpenGLPresenter(bool allow_software);
IGfxPresenter* CreateOpenGL3Presenter(bool allow_software);
IGfxPresenter* CreateGDIPresenter();
IGfxPresenter* CreateDirectDrawPresenter();

// Create and initialize a presenter for the requested type (with fallback).
IGfxPresenter* CreateAndInitGfxPresenter(GfxPresenterType requested, HWND hwnd);
