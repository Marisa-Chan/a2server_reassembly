#ifndef SDL_PLATFORM_H
#define SDL_PLATFORM_H

#include <cstdint>

#include <SDL3/SDL_video.h>

extern SDL_Window* g_sdl_window;

struct Rect;
class IGfxPresenter;
enum class PumpEventResult;

// SDL3 window, event/input, cursor, and renderer platform layer (used for interactive/client mode).
bool SdlPlatformInitWindow(int32_t width, int32_t height, bool fullscreen, const char* title, uint32_t flags = 0);
void SdlPlatformDestroyWindow();
void SdlPlatformShutdown();
bool SdlPlatformIsActive();

// Returns the underlying native Win32 HWND on Windows, or nullptr elsewhere.
void* SdlPlatformGetNativeHwnd();

void SdlPlatformSetTitle(const char* title);
bool SdlPlatformShowMessageBox(const char* title, const char* message, uint32_t mb_flags);
bool SdlPlatformIsMinimized();
bool SdlPlatformHasFocus();
void SdlPlatformGetWindowSize(int32_t* out_w, int32_t* out_h);
bool SdlPlatformGetDesktopSize(int32_t* out_w, int32_t* out_h);
bool SdlPlatformSetFullscreen(bool fullscreen, int32_t windowed_w, int32_t windowed_h);
void SdlPlatformShowWindow(bool show);
void SdlPlatformSetMouseGrab(bool grab);
void SdlPlatformSetMouseRect(const Rect* logical_rect);
void SdlPlatformSetCursorVisible(bool visible);

bool SdlPlatformGetLogicalCursorPos(int32_t* out_x, int32_t* out_y);
bool SdlPlatformSetLogicalCursorPos(int32_t x, int32_t y);
bool SdlPlatformIsKeyDown(uint32_t vk);

void SdlPlatformWakeEventLoop();
bool SdlPlatformHasPendingEvent();
bool SdlPlatformNextEventIsMouseMove();
PumpEventResult SdlPlatformPumpOneEvent(uint32_t* out_message, bool wait, bool dispatch_interrupt, bool* out_interrupted);

// Create an SDL3 renderer-backed presenter (driver_hint may be nullptr or "opengl"/"direct3d11"/"vulkan"/"software"/etc.).
IGfxPresenter* CreateSDLPresenter(const char* driver_hint);

#endif
