#include "sdl_platform.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "SDL3/SDL_video.h"
#include "game_app.h"
#include "gfx.h"
#include "gfx_presenter.h"
#include "main_window.h"
#include "mouse.h"
#include "res/app_icon_rgba.h"
#ifdef A2CLIENT
#include "patch/client_config.h"
#include "patch/tangar_log.h"
#endif

SDL_Window* g_sdl_window = nullptr;

namespace {

bool g_sdl_initialized = false;
uint32_t g_sdl_wake_event_type = 0;
SDL_MouseButtonFlags g_sdl_dispatched_mouse_buttons = 0;
std::atomic<bool> g_sdl_window_has_focus{false};
std::atomic<bool> g_sdl_window_minimized{false};

// Encode a single Unicode codepoint to a Windows-1251 byte (returns 0 if unmappable).
uint8_t UnicodeToCp1251(uint32_t cp) {
    if (cp >= 0x20 && cp <= 0x7E) {
        return static_cast<uint8_t>(cp);
    }
    if (cp >= 0x0410 && cp <= 0x044F) {
        return static_cast<uint8_t>(0xC0 + (cp - 0x0410));
    }
    switch (cp) {
    case 0x0401: return 0xA8; // CYRILLIC CAPITAL LETTER IO
    case 0x0451: return 0xB8; // CYRILLIC SMALL LETTER IO
    case 0x2116: return 0xB9; // NUMERO SIGN
    case 0x0402: return 0x80;
    case 0x0403: return 0x81;
    case 0x201A: return 0x82;
    case 0x0453: return 0x83;
    case 0x201E: return 0x84;
    case 0x2026: return 0x85;
    case 0x2020: return 0x86;
    case 0x2021: return 0x87;
    case 0x20AC: return 0x88;
    case 0x2030: return 0x89;
    case 0x0409: return 0x8A;
    case 0x2039: return 0x8B;
    case 0x040A: return 0x8C;
    case 0x040C: return 0x8D;
    case 0x040B: return 0x8E;
    case 0x040F: return 0x8F;
    case 0x0452: return 0x90;
    case 0x2018: return 0x91;
    case 0x2019: return 0x92;
    case 0x201C: return 0x93;
    case 0x201D: return 0x94;
    case 0x2022: return 0x95;
    case 0x2013: return 0x96;
    case 0x2014: return 0x97;
    case 0x2122: return 0x99;
    case 0x0459: return 0x9A;
    case 0x203A: return 0x9B;
    case 0x045A: return 0x9C;
    case 0x045C: return 0x9D;
    case 0x045B: return 0x9E;
    case 0x045F: return 0x9F;
    case 0x00A0: return 0xA0;
    case 0x040E: return 0xA1;
    case 0x045E: return 0xA2;
    case 0x0408: return 0xA3;
    case 0x00A4: return 0xA4;
    case 0x0490: return 0xA5;
    case 0x00A6: return 0xA6;
    case 0x00A7: return 0xA7;
    case 0x00A9: return 0xA9;
    case 0x0404: return 0xAA;
    case 0x00AB: return 0xAB;
    case 0x00AC: return 0xAC;
    case 0x00AD: return 0xAD;
    case 0x00AE: return 0xAE;
    case 0x0407: return 0xAF;
    case 0x00B0: return 0xB0;
    case 0x00B1: return 0xB1;
    case 0x0406: return 0xB2;
    case 0x0456: return 0xB3;
    case 0x0491: return 0xB4;
    case 0x00B5: return 0xB5;
    case 0x00B6: return 0xB6;
    case 0x00B7: return 0xB7;
    case 0x0454: return 0xBA;
    case 0x00BB: return 0xBB;
    case 0x0458: return 0xBC;
    case 0x0405: return 0xBD;
    case 0x0455: return 0xBE;
    case 0x0457: return 0xBF;
    default: return 0;
    }
}

// Convert a Windows-1251 string to UTF-8 for SDL3 APIs (e.g. window titles).
std::string Cp1251ToUtf8(const char* text) {
    static const uint16_t kCp1251Table[64] = {
        0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
        0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
        0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0xFFFD, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
        0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
        0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
        0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
        0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    };

    std::string out;
    if (text == nullptr) {
        return out;
    }
    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; ++p) {
        uint32_t cp = *p;
        if (cp >= 0xC0) {
            cp = 0x0410u + (cp - 0xC0u);
        } else if (cp >= 0x80) {
            cp = kCp1251Table[cp - 0x80u];
        }
        if (cp < 0x80u) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800u) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
    return out;
}

uint32_t NextUtf8Codepoint(const char*& p) {
    const uint8_t b0 = static_cast<uint8_t>(*p);
    if (b0 == 0) {
        return 0;
    }
    if ((b0 & 0x80) == 0) {
        ++p;
        return b0;
    }
    if ((b0 & 0xE0) == 0xC0 && p[1] != 0) {
        uint32_t cp = ((b0 & 0x1Fu) << 6) | (static_cast<uint8_t>(p[1]) & 0x3Fu);
        p += 2;
        return cp;
    }
    if ((b0 & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
        uint32_t cp = ((b0 & 0x0Fu) << 12) |
                      ((static_cast<uint8_t>(p[1]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(p[2]) & 0x3Fu);
        p += 3;
        return cp;
    }
    if ((b0 & 0xF8) == 0xF0 && p[1] != 0 && p[2] != 0 && p[3] != 0) {
        uint32_t cp = ((b0 & 0x07u) << 18) |
                      ((static_cast<uint8_t>(p[1]) & 0x3Fu) << 12) |
                      ((static_cast<uint8_t>(p[2]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(p[3]) & 0x3Fu);
        p += 4;
        return cp;
    }
    ++p;
    return 0;
}

// Convert SDL_Scancode to the Windows VK_* key code expected by game UI and hotkeys.
uint32_t ScancodeToVk(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
        return static_cast<uint32_t>('A' + (sc - SDL_SCANCODE_A));
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
        return static_cast<uint32_t>('1' + (sc - SDL_SCANCODE_1));
    }
    if (sc == SDL_SCANCODE_0) {
        return '0';
    }
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) {
        return static_cast<uint32_t>(VK_F1 + (sc - SDL_SCANCODE_F1));
    }
    if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) {
        return static_cast<uint32_t>(VK_NUMPAD1 + (sc - SDL_SCANCODE_KP_1));
    }
    switch (sc) {
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_ESCAPE: return VK_ESCAPE;
    case SDL_SCANCODE_BACKSPACE: return VK_BACK;
    case SDL_SCANCODE_TAB: return VK_TAB;
    case SDL_SCANCODE_SPACE: return VK_SPACE;
    case SDL_SCANCODE_MINUS: return VK_OEM_MINUS;
    case SDL_SCANCODE_EQUALS: return VK_OEM_PLUS;
    case SDL_SCANCODE_LEFTBRACKET: return VK_OEM_4;
    case SDL_SCANCODE_RIGHTBRACKET: return VK_OEM_6;
    case SDL_SCANCODE_BACKSLASH:
    case SDL_SCANCODE_NONUSHASH: return VK_OEM_5;
    case SDL_SCANCODE_SEMICOLON: return VK_OEM_1;
    case SDL_SCANCODE_APOSTROPHE: return VK_OEM_7;
    case SDL_SCANCODE_GRAVE: return VK_OEM_3;
    case SDL_SCANCODE_COMMA: return VK_OEM_COMMA;
    case SDL_SCANCODE_PERIOD: return VK_OEM_PERIOD;
    case SDL_SCANCODE_SLASH: return VK_OEM_2;
    case SDL_SCANCODE_CAPSLOCK: return VK_CAPITAL;
    case SDL_SCANCODE_PRINTSCREEN: return VK_SNAPSHOT;
    case SDL_SCANCODE_SCROLLLOCK: return VK_SCROLL;
    case SDL_SCANCODE_PAUSE: return VK_PAUSE;
    case SDL_SCANCODE_INSERT: return VK_INSERT;
    case SDL_SCANCODE_HOME: return VK_HOME;
    case SDL_SCANCODE_PAGEUP: return VK_PRIOR;
    case SDL_SCANCODE_DELETE: return VK_DELETE;
    case SDL_SCANCODE_END: return VK_END;
    case SDL_SCANCODE_PAGEDOWN: return VK_NEXT;
    case SDL_SCANCODE_RIGHT: return VK_RIGHT;
    case SDL_SCANCODE_LEFT: return VK_LEFT;
    case SDL_SCANCODE_DOWN: return VK_DOWN;
    case SDL_SCANCODE_UP: return VK_UP;
    case SDL_SCANCODE_NUMLOCKCLEAR: return VK_NUMLOCK;
    case SDL_SCANCODE_KP_DIVIDE: return VK_DIVIDE;
    case SDL_SCANCODE_KP_MULTIPLY: return VK_MULTIPLY;
    case SDL_SCANCODE_KP_MINUS: return VK_SUBTRACT;
    case SDL_SCANCODE_KP_PLUS: return VK_ADD;
    case SDL_SCANCODE_KP_0: return VK_NUMPAD0;
    case SDL_SCANCODE_KP_PERIOD: return VK_DECIMAL;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL: return VK_CONTROL;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT: return VK_SHIFT;
    case SDL_SCANCODE_LALT:
    case SDL_SCANCODE_RALT: return VK_MENU;
    default: return 0;
    }
}

uintptr_t BuildMouseWParam(SDL_MouseButtonFlags buttons) {
    uintptr_t wp = 0;
    if ((buttons & SDL_BUTTON_LMASK) != 0) {
        wp |= MK_LBUTTON;
    }
    if ((buttons & SDL_BUTTON_RMASK) != 0) {
        wp |= MK_RBUTTON;
    }
    if ((buttons & SDL_BUTTON_MMASK) != 0) {
        wp |= MK_MBUTTON;
    }
    const SDL_Keymod mods = SDL_GetModState();
    if ((mods & SDL_KMOD_SHIFT) != 0) {
        wp |= MK_SHIFT;
    }
    if ((mods & SDL_KMOD_CTRL) != 0) {
        wp |= MK_CONTROL;
    }
    return wp;
}

intptr_t PackPointLParam(float x, float y) {
    const int32_t ix = static_cast<int32_t>(std::lround(x));
    const int32_t iy = static_cast<int32_t>(std::lround(y));
    return static_cast<intptr_t>((ix & 0xFFFF) | ((iy & 0xFFFF) << 16));
}

bool IsInterruptMessage(uint32_t message) {
    return message == WM_QUIT || message == WM_CLOSE ||
           message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN ||
           message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
}

void SyncNativeWindowState() {
    if (g_sdl_window == nullptr) {
        return;
    }
    const SDL_WindowFlags win_flags = SDL_GetWindowFlags(g_sdl_window);
    const bool has_focus = (win_flags & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool minimized = (win_flags & SDL_WINDOW_MINIMIZED) != 0;
    g_sdl_window_has_focus.store(has_focus, std::memory_order_release);
    g_sdl_window_minimized.store(minimized, std::memory_order_release);

#ifdef _WIN32
    MainWindow* mwnd = GetMainWindow();
    if (mwnd != nullptr) {
        mwnd->m_hWnd = static_cast<HWND>(SdlPlatformGetNativeHwnd());
        mwnd->has_focus = has_focus ? 1 : 0;
    }
#endif
}

class SdlPresenter final : public IGfxPresenter {
public:
    explicit SdlPresenter(const char* driver_hint)
        : driver_hint_(driver_hint != nullptr ? driver_hint : "") {}

    ~SdlPresenter() override {
        this->Shutdown();
    }

    const char* Name() const override {
        return this->active_name_.empty() ? "sdl" : this->active_name_.c_str();
    }

    bool Init() override {
        if (this->renderer_ != nullptr) {
            return true;
        }
        if (g_sdl_window == nullptr) {
            return false;
        }

        const char* hint = this->driver_hint_.empty() ? nullptr : this->driver_hint_.c_str();
        this->renderer_ = SDL_CreateRenderer(g_sdl_window, hint);
        if (this->renderer_ == nullptr && hint != nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: SDL renderer '%s' unavailable (%s), falling back to default\n",
                       hint, SDL_GetError());
#endif
            this->renderer_ = SDL_CreateRenderer(g_sdl_window, nullptr);
        }
        if (this->renderer_ == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: SDL_CreateRenderer failed: %s\n", SDL_GetError());
#endif
            return false;
        }

    // OpenGL renderer creation may recreate the underlying native HWND on Windows;
    // refresh MainWindow::m_hWnd and focus state.
    SyncNativeWindowState();

        const char* rname = SDL_GetRendererName(this->renderer_);
        this->active_name_ = (rname != nullptr && rname[0] != '\0') ? std::string("sdl:") + rname : "sdl";

        // Enable vsync only when max_fps is explicitly capped at <= 60;
        // max_fps == 0 means uncapped (matches pre-SDL3 behavior).
        bool want_vsync = false;
#ifdef A2CLIENT
        if (tangar_cfg::max_fps > 0 && tangar_cfg::max_fps <= 60) {
            want_vsync = true;
        }
#else
        want_vsync = true;
#endif
        SDL_SetRenderVSync(this->renderer_, want_vsync ? 1 : 0);

#ifdef A2CLIENT
        log_format("Presenter: SDL3 renderer='%s', vsync=%d\n",
                   rname != nullptr ? rname : "(null)", want_vsync ? 1 : 0);
#endif
        return true;
    }

    void Shutdown() override {
        if (this->cursor_tex_ != nullptr) {
            SDL_DestroyTexture(this->cursor_tex_);
            this->cursor_tex_ = nullptr;
        }
        this->cursor_tex_w_ = 0;
        this->cursor_tex_h_ = 0;
        this->cursor_tex_id_ = 0;
        if (this->texture_ != nullptr) {
            SDL_DestroyTexture(this->texture_);
            this->texture_ = nullptr;
        }
        this->tex_w_ = 0;
        this->tex_h_ = 0;
        if (this->renderer_ != nullptr) {
            SDL_DestroyRenderer(this->renderer_);
            this->renderer_ = nullptr;
        }
    }

    bool CanPresent(MainWindow* mwnd) const override {
        return mwnd != nullptr && g_sdl_window != nullptr && !g_sdl_window_minimized.load(std::memory_order_acquire);
    }

    void Present(const Vector2D<uint16_t>& compose_buf,
                 const Rect& screen_size,
                 const Rect& /*display_size*/,
                 const Rect& dirty_rect,
                 bool upload_frame,
                 const GpuCursorOverlay* cursor) override {
        if (this->renderer_ == nullptr || g_sdl_window == nullptr || compose_buf.IsNull()) {
            return;
        }
        const int32_t src_w = screen_size.right;
        const int32_t src_h = screen_size.bottom;
        if (src_w <= 0 || src_h <= 0) {
            return;
        }

        bool full_upload = false;
        if (this->texture_ == nullptr || this->tex_w_ != src_w || this->tex_h_ != src_h) {
            if (this->texture_ != nullptr) {
                SDL_DestroyTexture(this->texture_);
                this->texture_ = nullptr;
            }
            this->texture_ = SDL_CreateTexture(this->renderer_, SDL_PIXELFORMAT_RGB565,
                                               SDL_TEXTUREACCESS_STREAMING, src_w, src_h);
            if (this->texture_ == nullptr) {
                return;
            }
            SDL_SetTextureBlendMode(this->texture_, SDL_BLENDMODE_NONE);
            this->tex_w_ = src_w;
            this->tex_h_ = src_h;
            upload_frame = true;
            full_upload = true;
        }

        int out_w = src_w;
        int out_h = src_h;
        SDL_GetRenderOutputSize(this->renderer_, &out_w, &out_h);
        const SDL_ScaleMode scale_mode =
            (out_w == src_w && out_h == src_h) ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR;
        SDL_SetTextureScaleMode(this->texture_, scale_mode);

        if (upload_frame) {
            const int pitch = src_w * static_cast<int>(sizeof(uint16_t));
            if (full_upload) {
                SDL_UpdateTexture(this->texture_, nullptr, compose_buf.data(), pitch);
            } else {
                Rect r;
                if (r.IntersectRect(&dirty_rect, &screen_size) && r.Width() > 0 && r.Height() > 0) {
                    if (r.left == 0 && r.top == 0 && r.right == src_w && r.bottom == src_h) {
                        SDL_UpdateTexture(this->texture_, nullptr, compose_buf.data(), pitch);
                    } else {
                        SDL_Rect sdl_r{ r.left, r.top, r.Width(), r.Height() };
                        SDL_UpdateTexture(this->texture_, &sdl_r, &compose_buf.At(r.left, r.top), pitch);
                    }
                }
            }
        }

        SDL_RenderTexture(this->renderer_, this->texture_, nullptr, nullptr);

        if (cursor != nullptr && cursor->visible && cursor->pixels != nullptr &&
            cursor->width > 0 && cursor->height > 0) {
            bool upload_cursor = false;
            if (this->cursor_tex_ == nullptr ||
                this->cursor_tex_w_ != cursor->width ||
                this->cursor_tex_h_ != cursor->height) {
                if (this->cursor_tex_ != nullptr) {
                    SDL_DestroyTexture(this->cursor_tex_);
                    this->cursor_tex_ = nullptr;
                }
                this->cursor_tex_ = SDL_CreateTexture(this->renderer_, SDL_PIXELFORMAT_ARGB8888,
                                                      SDL_TEXTUREACCESS_STREAMING,
                                                      cursor->width, cursor->height);
                if (this->cursor_tex_ != nullptr) {
                    SDL_SetTextureBlendMode(this->cursor_tex_, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
                    this->cursor_tex_w_ = cursor->width;
                    this->cursor_tex_h_ = cursor->height;
                    upload_cursor = true;
                }
            }
            if (this->cursor_tex_ != nullptr) {
                if (upload_cursor || this->cursor_tex_id_ != cursor->image_id) {
                    SDL_UpdateTexture(this->cursor_tex_, nullptr, cursor->pixels,
                                      cursor->width * static_cast<int>(sizeof(uint32_t)));
                    this->cursor_tex_id_ = cursor->image_id;
                }
                SDL_SetTextureScaleMode(this->cursor_tex_, scale_mode);
                const float sx = static_cast<float>(out_w) / static_cast<float>(src_w);
                const float sy = static_cast<float>(out_h) / static_cast<float>(src_h);
                SDL_FRect dst{};
                dst.x = static_cast<float>(cursor->draw_x) * sx;
                dst.y = static_cast<float>(cursor->draw_y) * sy;
                dst.w = static_cast<float>(cursor->width) * sx;
                dst.h = static_cast<float>(cursor->height) * sy;
                SDL_RenderTexture(this->renderer_, this->cursor_tex_, nullptr, &dst);
            }
        }

        SDL_RenderPresent(this->renderer_);
    }

private:
    std::string driver_hint_;
    std::string active_name_;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    SDL_Texture* cursor_tex_ = nullptr;
    int32_t cursor_tex_w_ = 0;
    int32_t cursor_tex_h_ = 0;
    uint64_t cursor_tex_id_ = 0;
};

} // namespace

bool SdlPlatformInitWindow(int32_t width, int32_t height, bool fullscreen, const char* title, uint32_t wflags) {
    if (!g_sdl_initialized) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
#ifdef A2CLIENT
            log_format("SDL_Init(SDL_INIT_VIDEO) failed: %s\n", SDL_GetError());
#endif
            return false;
        }
        g_sdl_initialized = true;
        g_sdl_wake_event_type = SDL_RegisterEvents(1);
    }

    if (g_sdl_window != nullptr) {
        SDL_DestroyWindow(g_sdl_window);
        g_sdl_window = nullptr;
    }

    int32_t create_w = width;
    int32_t create_h = height;
    SDL_WindowFlags flags = 0;
    if (fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
        const SDL_DisplayID display_id = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display_id);
        if (mode != nullptr && mode->w > 0 && mode->h > 0) {
            create_w = mode->w;
            create_h = mode->h;
        }
    }

    if (wflags & 1) {
        flags |= SDL_WINDOW_OPENGL;
    }

    const std::string utf8_title = Cp1251ToUtf8(title != nullptr ? title : "Allods");
    g_sdl_window = SDL_CreateWindow(utf8_title.c_str(), create_w, create_h, flags);
    if (g_sdl_window == nullptr) {
#ifdef A2CLIENT
        log_format("SDL_CreateWindow failed: %s\n", SDL_GetError());
#endif
        return false;
    }

    if (!fullscreen) {
        SDL_SetWindowPosition(g_sdl_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }

    SDL_Surface* icon_surf = SDL_CreateSurfaceFrom(
        kAppIconWidth, kAppIconHeight, SDL_PIXELFORMAT_RGBA32,
        const_cast<uint8_t*>(kAppIconRgba), kAppIconWidth * 4);
    if (icon_surf != nullptr) {
        SDL_SetWindowIcon(g_sdl_window, icon_surf);
        SDL_DestroySurface(icon_surf);
    }

    int actual_w = create_w;
    int actual_h = create_h;
    SDL_GetWindowSize(g_sdl_window, &actual_w, &actual_h);
    g_DisplaySize.SetRect(0, 0, actual_w > 0 ? actual_w : width, actual_h > 0 ? actual_h : height);

    SyncNativeWindowState();

    SDL_StartTextInput(g_sdl_window);
    SDL_HideCursor();

    return true;
}

void SdlPlatformDestroyWindow() {
    if (g_sdl_window != nullptr) {
        SDL_SetWindowMouseRect(g_sdl_window, nullptr);
        SDL_SetWindowMouseGrab(g_sdl_window, false);
        SDL_ShowCursor();
        SDL_StopTextInput(g_sdl_window);
        SDL_DestroyWindow(g_sdl_window);
        g_sdl_window = nullptr;
    }
    g_sdl_dispatched_mouse_buttons = 0;
    g_sdl_window_has_focus.store(false, std::memory_order_release);
    g_sdl_window_minimized.store(false, std::memory_order_release);
}

void SdlPlatformShutdown() {
    SdlPlatformDestroyWindow();
    if (g_sdl_initialized) {
        SDL_Quit();
        g_sdl_initialized = false;
    }
}

bool SdlPlatformIsActive() {
    return g_sdl_window != nullptr;
}

void* SdlPlatformGetNativeHwnd() {
    if (g_sdl_window == nullptr) {
        return nullptr;
    }
#ifdef _WIN32
    return SDL_GetPointerProperty(SDL_GetWindowProperties(g_sdl_window),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#else
    return nullptr;
#endif
}

void SdlPlatformSetTitle(const char* title) {
    if (g_sdl_window != nullptr && title != nullptr) {
        const std::string utf8_title = Cp1251ToUtf8(title);
        SDL_SetWindowTitle(g_sdl_window, utf8_title.c_str());
    }
}

bool SdlPlatformShowMessageBox(const char* title, const char* message, uint32_t mb_flags) {
    SDL_MessageBoxFlags sdl_flags = SDL_MESSAGEBOX_INFORMATION;
    const uint32_t icon_bits = mb_flags & 0xF0u;
    if (icon_bits == MB_ICONERROR) {
        sdl_flags = SDL_MESSAGEBOX_ERROR;
    } else if (icon_bits == MB_ICONWARNING) {
        sdl_flags = SDL_MESSAGEBOX_WARNING;
    }
    const std::string utf8_title = Cp1251ToUtf8(title != nullptr ? title : "Allods 2");
    const std::string utf8_msg = Cp1251ToUtf8(message != nullptr ? message : "");
    return SDL_ShowSimpleMessageBox(sdl_flags, utf8_title.c_str(), utf8_msg.c_str(), g_sdl_window);
}

bool SdlPlatformIsMinimized() {
    return g_sdl_window_minimized.load(std::memory_order_acquire);
}

bool SdlPlatformHasFocus() {
    return g_sdl_window_has_focus.load(std::memory_order_acquire);
}

void SdlPlatformGetWindowSize(int32_t* out_w, int32_t* out_h) {
    int w = 0;
    int h = 0;
    if (g_sdl_window != nullptr) {
        SDL_GetWindowSize(g_sdl_window, &w, &h);
    }
    if (out_w != nullptr) {
        *out_w = w;
    }
    if (out_h != nullptr) {
        *out_h = h;
    }
}

void SdlPlatformShowWindow(bool show) {
    if (g_sdl_window == nullptr) {
        return;
    }
    if (show) {
        SDL_ShowWindow(g_sdl_window);
        SDL_RaiseWindow(g_sdl_window);
    } else {
        SDL_HideWindow(g_sdl_window);
    }
}

void SdlPlatformSetMouseGrab(bool grab) {
    if (g_sdl_window != nullptr) {
        SDL_SetWindowMouseGrab(g_sdl_window, grab);
    }
}

void SdlPlatformSetMouseRect(const Rect* logical_rect) {
    if (g_sdl_window == nullptr) {
        return;
    }
    if (logical_rect == nullptr) {
        SDL_SetWindowMouseRect(g_sdl_window, nullptr);
        return;
    }
    Rect phys = LogicalToPhysicalRect(*logical_rect);
    SDL_Rect r{};
    r.x = phys.left;
    r.y = phys.top;
    r.w = phys.right - phys.left;
    r.h = phys.bottom - phys.top;
    if (r.w > 0 && r.h > 0) {
        SDL_SetWindowMouseRect(g_sdl_window, &r);
    } else {
        SDL_SetWindowMouseRect(g_sdl_window, nullptr);
    }
}

void SdlPlatformSetCursorVisible(bool visible) {
    if (visible) {
        SDL_ShowCursor();
    } else {
        SDL_HideCursor();
    }
}

bool SdlPlatformGetLogicalCursorPos(int32_t* out_x, int32_t* out_y) {
    if (g_sdl_window == nullptr || out_x == nullptr || out_y == nullptr) {
        return false;
    }
    float mx = 0.0f;
    float my = 0.0f;
    SDL_GetMouseState(&mx, &my);

    POINT pt{};
    pt.x = static_cast<int32_t>(std::lround(mx));
    pt.y = static_cast<int32_t>(std::lround(my));
    Point lpt = PhysicalToLogicalPoint(pt);
    *out_x = lpt.x;
    *out_y = lpt.y;
    return true;
}

bool SdlPlatformSetLogicalCursorPos(int32_t x, int32_t y) {
    if (g_sdl_window == nullptr) {
        return false;
    }
    Point ppt = LogicalToPhysicalPoint(x, y);
    SDL_WarpMouseInWindow(g_sdl_window, static_cast<float>(ppt.x), static_cast<float>(ppt.y));
    return true;
}

bool SdlPlatformIsKeyDown(uint32_t vk) {
    if (!g_sdl_initialized) {
        return false;
    }
    if (vk == VK_LBUTTON) {
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
    }
    if (vk == VK_RBUTTON) {
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0;
    }
    if (vk == VK_MBUTTON) {
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MMASK) != 0;
    }
    int num_keys = 0;
    const bool* state = SDL_GetKeyboardState(&num_keys);
    if (state == nullptr) {
        return false;
    }
    auto down = [&](SDL_Scancode sc) -> bool {
        return static_cast<int>(sc) < num_keys && state[sc];
    };
    switch (vk) {
    case VK_RSHIFT: return down(SDL_SCANCODE_RSHIFT);
    case VK_LSHIFT: return down(SDL_SCANCODE_LSHIFT);
    case VK_SHIFT: return down(SDL_SCANCODE_LSHIFT) || down(SDL_SCANCODE_RSHIFT);
    case VK_CONTROL: return down(SDL_SCANCODE_LCTRL) || down(SDL_SCANCODE_RCTRL);
    case VK_MENU: return down(SDL_SCANCODE_LALT) || down(SDL_SCANCODE_RALT);
    case VK_ESCAPE: return down(SDL_SCANCODE_ESCAPE);
    default: return false;
    }
}

void SdlPlatformWakeEventLoop() {
    if (g_sdl_initialized && g_sdl_wake_event_type != 0) {
        SDL_Event ev{};
        ev.type = g_sdl_wake_event_type;
        SDL_PushEvent(&ev);
    }
}

bool SdlPlatformHasPendingEvent() {
    if (!g_sdl_initialized) {
        return false;
    }
    SDL_PumpEvents();
    return SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

bool SdlPlatformNextEventIsMouseMove() {
    if (!g_sdl_initialized) {
        return false;
    }
    SDL_PumpEvents();
    SDL_Event ev{};
    if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0) {
        return ev.type == SDL_EVENT_MOUSE_MOTION;
    }
    return false;
}

PumpEventResult SdlPlatformPumpOneEvent(uint32_t* out_message, bool wait, bool dispatch_interrupt, bool* out_interrupted) {
    if (out_interrupted != nullptr) {
        *out_interrupted = false;
    }
    if (!g_sdl_initialized) {
        return PumpEventResult::kNone;
    }

    SDL_Event ev{};
    bool got = false;
    if (wait) {
        got = SDL_WaitEventTimeout(&ev, 16);
    } else {
        got = SDL_PollEvent(&ev);
    }
    if (!got) {
        return PumpEventResult::kNone;
    }

    if (ev.type == g_sdl_wake_event_type) {
        if (out_message != nullptr) {
            *out_message = WM_NULL;
        }
        return PumpEventResult::kDispatched;
    }

    MainWindow* mwnd = GetMainWindow();

    auto dispatch = [&](uint32_t msg, uintptr_t wp, intptr_t lp) -> PumpEventResult {
        if (out_message != nullptr) {
            *out_message = msg;
        }
        const bool interrupted = IsInterruptMessage(msg);
        if (out_interrupted != nullptr && interrupted) {
            *out_interrupted = true;
        }
        if (interrupted && !dispatch_interrupt && msg != WM_CLOSE) {
            return PumpEventResult::kDispatched;
        }
        if (mwnd != nullptr && !mwnd->IsDestroyed()) {
            mwnd->DispatchAppMessage(msg, wp, lp);
        }
        return IsAppQuitting() ? PumpEventResult::kQuit : PumpEventResult::kDispatched;
    };

    switch (ev.type) {
    case SDL_EVENT_QUIT:
        PostAppQuit(0);
        if (out_message != nullptr) {
            *out_message = WM_QUIT;
        }
        return PumpEventResult::kQuit;

    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return dispatch(WM_CLOSE, 0, 0);

    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        g_sdl_window_has_focus.store(true, std::memory_order_release);
        SDL_HideCursor();
        return dispatch(WM_SETFOCUS, 0, 0);

    case SDL_EVENT_WINDOW_FOCUS_LOST:
        g_sdl_dispatched_mouse_buttons = 0;
        g_sdl_window_has_focus.store(false, std::memory_order_release);
        SDL_ShowCursor();
        return dispatch(WM_KILLFOCUS, 0, 0);

    case SDL_EVENT_WINDOW_MINIMIZED:
        g_sdl_dispatched_mouse_buttons = 0;
        g_sdl_window_minimized.store(true, std::memory_order_release);
        g_sdl_window_has_focus.store(false, std::memory_order_release);
        return dispatch(WM_KILLFOCUS, 0, 0);

    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_SHOWN:
        g_sdl_window_minimized.store(false, std::memory_order_release);
        MarkFrameDirty();
        return PumpEventResult::kDispatched;

    case SDL_EVENT_WINDOW_EXPOSED:
        MarkFrameDirty();
        return PumpEventResult::kDispatched;

    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
        int w = 0;
        int h = 0;
        if (g_sdl_window != nullptr) {
            SDL_GetWindowSize(g_sdl_window, &w, &h);
            if (w > 0 && h > 0) {
                g_DisplaySize.SetRect(0, 0, w, h);
            }
        }
        MarkFrameDirty();
        return dispatch(WM_SIZE, 0, static_cast<intptr_t>((w & 0xFFFF) | ((h & 0xFFFF) << 16)));
    }

    case SDL_EVENT_MOUSE_MOTION:
        g_sdl_dispatched_mouse_buttons = ev.motion.state;
        return dispatch(WM_MOUSEMOVE, BuildMouseWParam(ev.motion.state), PackPointLParam(ev.motion.x, ev.motion.y));

    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        g_sdl_dispatched_mouse_buttons |= SDL_BUTTON_MASK(ev.button.button);
        uint32_t msg = 0;
        const bool is_dblclk = (ev.button.clicks > 0 && (ev.button.clicks % 2) == 0);
        if (ev.button.button == SDL_BUTTON_LEFT) {
            msg = is_dblclk ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN;
        } else if (ev.button.button == SDL_BUTTON_RIGHT) {
            msg = is_dblclk ? WM_RBUTTONDBLCLK : WM_RBUTTONDOWN;
        } else {
            return PumpEventResult::kDispatched;
        }
        return dispatch(msg, BuildMouseWParam(g_sdl_dispatched_mouse_buttons), PackPointLParam(ev.button.x, ev.button.y));
    }

    case SDL_EVENT_MOUSE_BUTTON_UP: {
        g_sdl_dispatched_mouse_buttons &= ~SDL_BUTTON_MASK(ev.button.button);
        uint32_t msg = 0;
        if (ev.button.button == SDL_BUTTON_LEFT) {
            msg = WM_LBUTTONUP;
        } else if (ev.button.button == SDL_BUTTON_RIGHT) {
            msg = WM_RBUTTONUP;
        } else {
            return PumpEventResult::kDispatched;
        }
        return dispatch(msg, BuildMouseWParam(g_sdl_dispatched_mouse_buttons), PackPointLParam(ev.button.x, ev.button.y));
    }

    case SDL_EVENT_MOUSE_WHEEL: {
        const int16_t delta = static_cast<int16_t>(std::lround(ev.wheel.y * 120.0f));
        const uintptr_t wp = (static_cast<uintptr_t>(static_cast<uint16_t>(delta)) << 16) | BuildMouseWParam(g_sdl_dispatched_mouse_buttons);
        return dispatch(WM_MOUSEWHEEL, wp, PackPointLParam(ev.wheel.mouse_x, ev.wheel.mouse_y));
    }

    case SDL_EVENT_KEY_DOWN: {
        const uint32_t vk = ScancodeToVk(ev.key.scancode);
        if (vk == 0) {
            return PumpEventResult::kDispatched;
        }
        const bool alt_down = (ev.key.mod & SDL_KMOD_ALT) != 0 || vk == VK_MENU;
        const bool is_sys = alt_down || vk == VK_F10;
        const uint32_t msg = is_sys ? WM_SYSKEYDOWN : WM_KEYDOWN;
        const uint32_t lparam = 1u | (ev.key.repeat ? 0x40000000u : 0u) | (alt_down ? 0x20000000u : 0u);
        PumpEventResult res = dispatch(msg, vk, static_cast<intptr_t>(lparam));
        if (res == PumpEventResult::kQuit) {
            return res;
        }
        // Match Win32 TranslateMessage: queue WM_CHAR('\r') on Enter (used by MenuButton::OnChar).
        if ((vk == VK_RETURN) && mwnd != nullptr && !mwnd->IsDestroyed() &&
            (!out_interrupted || !*out_interrupted || dispatch_interrupt)) {
            PostMainWindowMessage(WM_CHAR, '\r', 1);
        }
        return IsAppQuitting() ? PumpEventResult::kQuit : PumpEventResult::kDispatched;
    }

    case SDL_EVENT_KEY_UP: {
        const uint32_t vk = ScancodeToVk(ev.key.scancode);
        if (vk == 0) {
            return PumpEventResult::kDispatched;
        }
        const bool alt_down = (ev.key.mod & SDL_KMOD_ALT) != 0;
        const bool is_sys = alt_down || vk == VK_MENU || vk == VK_F10;
        const uint32_t msg = is_sys ? WM_SYSKEYUP : WM_KEYUP;
        const uint32_t lparam = 0xC0000001u | (alt_down ? 0x20000000u : 0u);
        return dispatch(msg, vk, static_cast<intptr_t>(lparam));
    }

    case SDL_EVENT_TEXT_INPUT: {
        const char* p = ev.text.text;
        while (p != nullptr && *p != '\0') {
            const uint32_t cp = NextUtf8Codepoint(p);
            const uint8_t ch = UnicodeToCp1251(cp);
            if (ch != 0 && mwnd != nullptr && !mwnd->IsDestroyed()) {
                mwnd->DispatchAppMessage(WM_CHAR, ch, 1);
                if (out_message != nullptr) {
                    *out_message = WM_CHAR;
                }
            }
        }
        return IsAppQuitting() ? PumpEventResult::kQuit : PumpEventResult::kDispatched;
    }

    default:
        return PumpEventResult::kDispatched;
    }
}

IGfxPresenter* CreateSDLPresenter(const char* driver_hint) {
    return new SdlPresenter(driver_hint);
}
