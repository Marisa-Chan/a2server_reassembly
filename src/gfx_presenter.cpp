#include "gfx_presenter.h"

#include "main_window.h"
#include "sdl_platform.h"
#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <windows.h>
#include <cctype>
#include <chrono>
#include <cstring>
#include <string>

void WaitForDwmOrSleep() {
    using clock = std::chrono::steady_clock;

    using DwmFlushFn = HRESULT(WINAPI*)();
    static DwmFlushFn s_dwm_flush = []() -> DwmFlushFn {
        HMODULE mod = LoadLibraryA("dwmapi.dll");
        return mod ? reinterpret_cast<DwmFlushFn>(GetProcAddress(mod, "DwmFlush")) : nullptr;
    }();

    if (s_dwm_flush != nullptr) {
        auto start = clock::now();
        if (SUCCEEDED(s_dwm_flush())) {
            auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(clock::now() - start).count();
            if (elapsed_us >= 1000) {
                return;
            }
        }
    }

    Sleep(16);
}

void IGfxPresenter::WaitForVBlank() {
    WaitForDwmOrSleep();
}

bool IGfxPresenter::CanPresent(MainWindow* mwnd) const {
    return mwnd != nullptr && mwnd->m_hWnd != nullptr && !::IsIconic(mwnd->m_hWnd);
}

bool ParseGfxPresenterType(const char* name, GfxPresenterType* out) {
    if (name == nullptr || name[0] == '\0' || out == nullptr) {
        return false;
    }

    std::string lower;
    for (const char* p = name; *p != '\0'; ++p) {
        lower += static_cast<char>(tolower(static_cast<unsigned char>(*p)));
    }

    if (lower == "auto") {
        *out = GfxPresenterType::Auto;
        return true;
    }
    if (lower == "opengl" || lower == "gl") {
        *out = GfxPresenterType::OpenGL;
        return true;
    }
    if (lower == "gdi") {
        *out = GfxPresenterType::GDI;
        return true;
    }
    if (lower == "ddraw" || lower == "directdraw") {
        *out = GfxPresenterType::DirectDraw;
        return true;
    }
    return false;
}

const char* GfxPresenterTypeName(GfxPresenterType type) {
    switch (type) {
    case GfxPresenterType::Auto:
        return "auto";
    case GfxPresenterType::OpenGL:
        return "opengl";
    case GfxPresenterType::GDI:
        return "gdi";
    case GfxPresenterType::DirectDraw:
        return "ddraw";
    }
    return "auto";
}

static IGfxPresenter* TryInitPresenter(IGfxPresenter* presenter, HWND hwnd) {
    if (presenter == nullptr) {
        return nullptr;
    }
    if (presenter->Init(hwnd)) {
        return presenter;
    }
    presenter->Shutdown();
    delete presenter;
    return nullptr;
}

IGfxPresenter* CreateAndInitGfxPresenter(GfxPresenterType requested, HWND hwnd) {
    if (SdlPlatformIsActive()) {
        const char* driver_hint = nullptr;
        switch (requested) {
        case GfxPresenterType::OpenGL:
            driver_hint = "opengl";
            break;
        case GfxPresenterType::GDI:
            driver_hint = "software";
            break;
        case GfxPresenterType::Auto:
        case GfxPresenterType::DirectDraw:
        default:
            driver_hint = nullptr;
            break;
        }
        IGfxPresenter* active = TryInitPresenter(CreateSDLPresenter(driver_hint), hwnd);
#ifdef A2CLIENT
        if (active != nullptr) {
            log_format("Presenter: active '%s' (requested '%s')\n",
                       active->Name(), GfxPresenterTypeName(requested));
        } else {
            log_format("Presenter: failed to initialize SDL3 presenter (requested '%s')\n",
                       GfxPresenterTypeName(requested));
        }
#endif
        return active;
    }

    IGfxPresenter* active = nullptr;

    switch (requested) {
    case GfxPresenterType::Auto:
        active = TryInitPresenter(CreateOpenGLPresenter(/*allow_software=*/false), hwnd);
        if (active == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: hardware OpenGL unavailable, falling back to GDI\n");
#endif
            active = TryInitPresenter(CreateGDIPresenter(), hwnd);
        }
        break;

    case GfxPresenterType::OpenGL:
        active = TryInitPresenter(CreateOpenGLPresenter(/*allow_software=*/true), hwnd);
        if (active == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: OpenGL init failed, falling back to GDI\n");
#endif
            active = TryInitPresenter(CreateGDIPresenter(), hwnd);
        }
        break;

    case GfxPresenterType::GDI:
        active = TryInitPresenter(CreateGDIPresenter(), hwnd);
        break;

    case GfxPresenterType::DirectDraw:
        active = TryInitPresenter(CreateDirectDrawPresenter(), hwnd);
        if (active == nullptr) {
#ifdef A2CLIENT
            log_format("Presenter: DirectDraw init failed, falling back to GDI\n");
#endif
            active = TryInitPresenter(CreateGDIPresenter(), hwnd);
        }
        break;
    }

#ifdef A2CLIENT
    if (active != nullptr) {
        log_format("Presenter: active '%s' (requested '%s')\n",
                   active->Name(), GfxPresenterTypeName(requested));
    } else {
        log_format("Presenter: failed to initialize any presenter (requested '%s')\n",
                   GfxPresenterTypeName(requested));
    }
#endif

    return active;
}
