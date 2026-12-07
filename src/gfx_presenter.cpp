#include "gfx_presenter.h"

#include "sdl_platform.h"
#ifdef A2CLIENT
#include "patch/tangar_log.h"
#endif

#include <cctype>
#include <string>

bool ParseGfxPresenterType(const char* name, GfxPresenterType* out) {
    if (name == nullptr || name[0] == '\0' || out == nullptr) {
        return false;
    }

    std::string lower;
    for (const char* p = name; *p != '\0'; ++p) {
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
    }

    if (lower == "auto" || lower == "sdl" || lower == "ddraw" || lower == "directdraw") {
        *out = GfxPresenterType::Auto;
        return true;
    }
    if (lower == "opengl" || lower == "gl") {
        *out = GfxPresenterType::OpenGL;
        return true;
    }
    if (lower == "d3d11" || lower == "direct3d11") {
        *out = GfxPresenterType::Direct3D11;
        return true;
    }
    if (lower == "d3d12" || lower == "direct3d12") {
        *out = GfxPresenterType::Direct3D12;
        return true;
    }
    if (lower == "vulkan") {
        *out = GfxPresenterType::Vulkan;
        return true;
    }
    if (lower == "software" || lower == "gdi") {
        *out = GfxPresenterType::Software;
        return true;
    }
    if (lower == "rawgl12") {
        *out = GfxPresenterType::RawOpenGL12;
        return true;
    }
    if (lower == "rawgl3") {
        *out = GfxPresenterType::RawOpenGL3;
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
    case GfxPresenterType::Direct3D11:
        return "direct3d11";
    case GfxPresenterType::Direct3D12:
        return "direct3d12";
    case GfxPresenterType::Vulkan:
        return "vulkan";
    case GfxPresenterType::Software:
        return "software";
    case GfxPresenterType::RawOpenGL12:
        return "rawgl12";
    case GfxPresenterType::RawOpenGL3:
        return "rawgl3";
    }
    return "auto";
}

IGfxPresenter* CreateAndInitGfxPresenter(GfxPresenterType requested) {
    IGfxPresenter* presenter = nullptr;

    if (requested == GfxPresenterType::RawOpenGL12) {
        presenter = CreateOpenGL12Presenter();
    } else if (requested == GfxPresenterType::RawOpenGL3) {
        presenter = CreateOpenGL3Presenter();
    } else {

        const char* driver_hint = nullptr;
        switch (requested) {
        case GfxPresenterType::OpenGL:
            driver_hint = "opengl";
            break;
        case GfxPresenterType::Direct3D11:
            driver_hint = "direct3d11";
            break;
        case GfxPresenterType::Direct3D12:
            driver_hint = "direct3d12";
            break;
        case GfxPresenterType::Vulkan:
            driver_hint = "vulkan";
            break;
        case GfxPresenterType::Software:
            driver_hint = "software";
            break;
        case GfxPresenterType::Auto:
        default:
            driver_hint = nullptr;
            break;
        }

        presenter = CreateSDLPresenter(driver_hint);
    }

    if (presenter != nullptr && !presenter->Init()) {
        presenter->Shutdown();
        delete presenter;
        presenter = nullptr;
    }

#ifdef A2CLIENT
    if (presenter != nullptr) {
        log_format("Presenter: active '%s' (requested '%s')\n",
                   presenter->Name(), GfxPresenterTypeName(requested));
    } else {
        log_format("Presenter: failed to initialize SDL3 presenter (requested '%s')\n",
                   GfxPresenterTypeName(requested));
    }
#endif
    return presenter;
}
