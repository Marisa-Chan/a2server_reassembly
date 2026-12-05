#include "gfx_presenter.h"

#include "main_window.h"
#ifdef A2CLIENT
#include "patch/client_config.h"
#endif

#include <windows.h>
#include <ddraw.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace {

int32_t LowBitIndex(uint32_t bm) {
    for (int32_t i = 0; i < 32; ++i) {
        if (bm & (1u << i)) {
            return i;
        }
    }
    return -1;
}

int32_t HighBitIndex(uint32_t bm) {
    for (int32_t i = 31; i >= 0; --i) {
        if (bm & (1u << i)) {
            return i;
        }
    }
    return -1;
}

uint32_t Scale8ToMaskBits(uint32_t v8, int32_t bits, int32_t shift) {
    if (bits <= 0 || shift < 0) {
        return 0;
    }
    const uint32_t scaled = bits <= 8 ? (v8 >> (8 - bits)) : (v8 << (bits - 8));
    return scaled << shift;
}

class DirectDrawPresenter final : public IGfxPresenter {
public:
    ~DirectDrawPresenter() override {
        Shutdown();
    }

    const char* Name() const override {
        return "ddraw";
    }

    bool Init(HWND hwnd) override {
        if (hwnd == nullptr) {
            return false;
        }
        Shutdown();

        ddraw_module_ = ::LoadLibraryA("ddraw.dll");
        if (ddraw_module_ == nullptr) {
            return false;
        }

        using DirectDrawCreateFn = HRESULT(WINAPI*)(GUID*, LPDIRECTDRAW*, IUnknown*);
        auto fn = reinterpret_cast<DirectDrawCreateFn>(::GetProcAddress(ddraw_module_, "DirectDrawCreate"));
        if (fn == nullptr) {
            Shutdown();
            return false;
        }

        if (FAILED(fn(nullptr, &ddraw_, nullptr)) || ddraw_ == nullptr) {
            Shutdown();
            return false;
        }

        if (FAILED(ddraw_->SetCooperativeLevel(hwnd, DDSCL_NORMAL))) {
            Shutdown();
            return false;
        }

        DDSURFACEDESC tmp = {};
        tmp.dwSize = sizeof(DDSURFACEDESC);
        tmp.dwFlags = DDSD_CAPS;
        tmp.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
        tmp.dwBackBufferCount = 0;

        if (FAILED(ddraw_->CreateSurface(&tmp, &surface_, nullptr)) || surface_ == nullptr) {
            Shutdown();
            return false;
        }

        is_fullscreen_ = false;
        needs_exclusive_mode_ = !InitDisplayPixelFormat();
        return true;
    }

    bool NeedsSetVideoMode() const override {
        return needs_exclusive_mode_;
    }

    bool SetVideoMode(HWND hwnd, const CRect& disp_size) override {
        if (!needs_exclusive_mode_ && surface_ != nullptr) {
            return true;
        }
        if (ddraw_ == nullptr || hwnd == nullptr) {
            return false;
        }

        if (surface_ != nullptr) {
            IDirectDrawSurface* old_surf = surface_;
            surface_ = nullptr;
            old_surf->Release();
        }

        if (FAILED(ddraw_->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN))) {
            return false;
        }

        if (SUCCEEDED(ddraw_->SetDisplayMode(disp_size.right, disp_size.bottom, 32))) {
            display_bpp_ = 32;
        } else if (SUCCEEDED(ddraw_->SetDisplayMode(disp_size.right, disp_size.bottom, 16))) {
            display_bpp_ = 16;
        } else {
            return false;
        }

        DDSURFACEDESC primary_desc = {};
        primary_desc.dwSize = sizeof(DDSURFACEDESC);
        primary_desc.dwFlags = DDSD_CAPS;
        primary_desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
        primary_desc.dwBackBufferCount = 0;

        if (FAILED(ddraw_->CreateSurface(&primary_desc, &surface_, nullptr)) || surface_ == nullptr) {
            return false;
        }

        is_fullscreen_ = true;
        needs_exclusive_mode_ = !InitDisplayPixelFormat();
        return !needs_exclusive_mode_;
    }

    void Shutdown() override {
        IDirectDrawSurface* surf = surface_;
        surface_ = nullptr;
        if (surf != nullptr) {
            surf->Release();
        }

        IDirectDraw* dd = ddraw_;
        ddraw_ = nullptr;
        if (dd != nullptr) {
            dd->Release();
        }

        if (ddraw_module_ != nullptr) {
            ::FreeLibrary(ddraw_module_);
            ddraw_module_ = nullptr;
        }

        FreeScaleTables();
        dib_buf_.clear();
        dib_buf_.shrink_to_fit();
        is_fullscreen_ = false;
        needs_exclusive_mode_ = false;
    }

    void WaitForVBlank() override {
        if (ddraw_ != nullptr) {
            using clock = std::chrono::steady_clock;
            auto start = clock::now();
            HRESULT hr = ddraw_->WaitForVerticalBlank(DDWAITVB_BLOCKBEGIN, nullptr);
            if (SUCCEEDED(hr)) {
                auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(clock::now() - start).count();
                if (elapsed_us >= 1000) {
                    return;
                }
            }
        }
        WaitForDwmOrSleep();
    }

    bool CanPresent(MainWindow* mwnd) const override {
        if (mwnd == nullptr || mwnd->m_hWnd == nullptr || ::IsIconic(mwnd->m_hWnd)) {
            return false;
        }
#ifdef A2CLIENT
        if (tangar_cfg::IsWindowed()) {
            return true;
        }
#endif
        return mwnd->has_focus != 0 && surface_ != nullptr && !needs_exclusive_mode_;
    }

    void Present(HWND hwnd,
                 const Vector2D<uint16_t>& compose_buf,
                 const CRect& screen_size,
                 const CRect& display_size,
                 const CRect& dirty_rect) override {
        if (compose_buf.IsNull() || hwnd == nullptr || ::IsIconic(hwnd)) {
            return;
        }

        CRect r;
        if (!r.IntersectRect(&dirty_rect, &screen_size)) {
            return;
        }

        const int32_t src_w = screen_size.right;
        const int32_t src_h = screen_size.bottom;
        if (src_w <= 0 || src_h <= 0) {
            return;
        }

#ifdef A2CLIENT
        if (tangar_cfg::IsWindowed()) {
            PresentWindowedGdiRect(hwnd, compose_buf, r);
            return;
        }
#endif

        if (surface_ == nullptr || needs_exclusive_mode_) {
            return;
        }

        const int32_t dst_w = (display_size.right > 0 && display_size.bottom > 0) ? display_size.right : src_w;
        const int32_t dst_h = (display_size.right > 0 && display_size.bottom > 0) ? display_size.bottom : src_h;
        if (dst_w <= 0 || dst_h <= 0) {
            return;
        }

        if (dst_w == src_w && dst_h == src_h) {
            PresentUnscaled(hwnd, compose_buf, screen_size, r, dst_w, dst_h);
        } else {
            PresentScaled(hwnd, compose_buf, r, src_w, src_h, dst_w, dst_h);
        }
    }

private:
    bool InitDisplayPixelFormat() {
        if (surface_ == nullptr) {
            return false;
        }
        DDPIXELFORMAT pfmt = {};
        pfmt.dwSize = sizeof(DDPIXELFORMAT);
        if (FAILED(surface_->GetPixelFormat(&pfmt))) {
            return false;
        }

        if ((pfmt.dwFlags & DDPF_RGB) == 0 || pfmt.dwRBitMask == 0 ||
            (pfmt.dwRGBBitCount != 16 && pfmt.dwRGBBitCount != 32)) {
            return false;
        }

        display_bpp_ = static_cast<int32_t>(pfmt.dwRGBBitCount);
        const int32_t disp_r_shift = LowBitIndex(pfmt.dwRBitMask);
        const int32_t disp_g_shift = LowBitIndex(pfmt.dwGBitMask);
        const int32_t disp_b_shift = LowBitIndex(pfmt.dwBBitMask);
        const int32_t disp_r_bits = HighBitIndex(pfmt.dwRBitMask) - disp_r_shift + 1;
        const int32_t disp_g_bits = HighBitIndex(pfmt.dwGBitMask) - disp_g_shift + 1;
        const int32_t disp_b_bits = HighBitIndex(pfmt.dwBBitMask) - disp_b_shift + 1;

        if (display_bpp_ == 32) {
            display_is_rgb565_ = false;
            for (uint32_t c = 0; c < 65536; ++c) {
                const uint32_t r5 = (c >> 11) & 0x1Fu;
                const uint32_t g6 = (c >> 5) & 0x3Fu;
                const uint32_t b5 = c & 0x1Fu;
                const uint32_t r8 = (r5 << 3) | (r5 >> 2);
                const uint32_t g8 = (g6 << 2) | (g6 >> 4);
                const uint32_t b8 = (b5 << 3) | (b5 >> 2);
                rgb565_to_32_[c] =
                    Scale8ToMaskBits(r8, disp_r_bits, disp_r_shift) |
                    Scale8ToMaskBits(g8, disp_g_bits, disp_g_shift) |
                    Scale8ToMaskBits(b8, disp_b_bits, disp_b_shift);
            }
        } else {
            display_is_rgb565_ = (pfmt.dwRBitMask == 0xF800 && pfmt.dwGBitMask == 0x07E0 && pfmt.dwBBitMask == 0x001F);
            if (!display_is_rgb565_) {
                for (uint32_t c = 0; c < 65536; ++c) {
                    const uint32_t r5 = (c >> 11) & 0x1Fu;
                    const uint32_t g6 = (c >> 5) & 0x3Fu;
                    const uint32_t b5 = c & 0x1Fu;
                    const uint32_t r8 = (r5 << 3) | (r5 >> 2);
                    const uint32_t g8 = (g6 << 2) | (g6 >> 4);
                    const uint32_t b8 = (b5 << 3) | (b5 >> 2);
                    rgb565_to_16_[c] = static_cast<uint16_t>(
                        Scale8ToMaskBits(r8, disp_r_bits, disp_r_shift) |
                        Scale8ToMaskBits(g8, disp_g_bits, disp_g_shift) |
                        Scale8ToMaskBits(b8, disp_b_bits, disp_b_shift));
                }
            }
        }
        return true;
    }

    void EnsureDib32Lut() {
        if (dib_lut_ready_) {
            return;
        }
        for (uint32_t c = 0; c < 65536; ++c) {
            const uint32_t r5 = (c >> 11) & 0x1Fu;
            const uint32_t g6 = (c >> 5) & 0x3Fu;
            const uint32_t b5 = c & 0x1Fu;
            const uint32_t r8 = (r5 << 3) | (r5 >> 2);
            const uint32_t g8 = (g6 << 2) | (g6 >> 4);
            const uint32_t b8 = (b5 << 3) | (b5 >> 2);
            dib32_lut_[c] = (r8 << 16) | (g8 << 8) | b8;
        }
        dib_lut_ready_ = true;
    }

    void PresentWindowedGdiRect(HWND hwnd, const Vector2D<uint16_t>& compose_buf, const CRect& r) {
        const int32_t w = r.Width();
        const int32_t h = r.Height();
        if (w <= 0 || h <= 0) {
            return;
        }

        EnsureDib32Lut();

        const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);
        if (dib_buf_.size() < pixel_count) {
            dib_buf_.resize(pixel_count);
        }

        const int32_t src_stride = compose_buf.Width();
        const uint16_t* src_row = &compose_buf.At(r.left, r.top);
        uint32_t* dst_row = dib_buf_.data();
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                dst_row[x] = dib32_lut_[src_row[x]];
            }
            src_row += src_stride;
            dst_row += w;
        }

        HDC hdc = ::GetDC(hwnd);
        if (hdc == nullptr) {
            return;
        }

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        ::SetDIBitsToDevice(
            hdc,
            r.left, r.top,
            static_cast<DWORD>(w), static_cast<DWORD>(h),
            0, 0,
            0, static_cast<UINT>(h),
            dib_buf_.data(),
            &bmi,
            DIB_RGB_COLORS);

        ::ReleaseDC(hwnd, hdc);
    }

    bool RestoreSurfaceIfLost(HWND hwnd, int32_t dst_w, int32_t dst_h) {
        if (is_fullscreen_) {
            ddraw_->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
            ddraw_->SetDisplayMode(dst_w, dst_h, static_cast<DWORD>(display_bpp_));
        }
        return SUCCEEDED(surface_->Restore());
    }

    void PresentUnscaled(HWND hwnd, const Vector2D<uint16_t>& compose_buf,
                         const CRect& screen_size, CRect r, int32_t dst_w, int32_t dst_h) {
        DDSURFACEDESC ddsd = {};
        ddsd.dwSize = sizeof(DDSURFACEDESC);
        RECT lock_rc = r;
        HRESULT hr = surface_->Lock(&lock_rc, &ddsd, DDLOCK_WAIT, nullptr);
        if (hr == DDERR_SURFACELOST) {
            if (!RestoreSurfaceIfLost(hwnd, dst_w, dst_h)) {
                return;
            }
            r = screen_size;
            lock_rc = r;
            ddsd = {};
            ddsd.dwSize = sizeof(DDSURFACEDESC);
            hr = surface_->Lock(&lock_rc, &ddsd, DDLOCK_WAIT, nullptr);
        }
        if (FAILED(hr) || ddsd.lpSurface == nullptr) {
            return;
        }

        const int32_t w = r.Width();
        const int32_t h = r.Height();
        const int32_t src_stride = compose_buf.Width();
        const uint16_t* src_row = &compose_buf.At(r.left, r.top);
        uint8_t* dst_row = static_cast<uint8_t*>(ddsd.lpSurface);

        if (display_bpp_ == 32) {
            for (int32_t y = 0; y < h; ++y) {
                uint32_t* dst32 = reinterpret_cast<uint32_t*>(dst_row);
                for (int32_t x = 0; x < w; ++x) {
                    dst32[x] = rgb565_to_32_[src_row[x]];
                }
                src_row += src_stride;
                dst_row += ddsd.lPitch;
            }
        } else if (display_is_rgb565_) {
            for (int32_t y = 0; y < h; ++y) {
                memcpy(dst_row, src_row, static_cast<size_t>(w) * 2);
                src_row += src_stride;
                dst_row += ddsd.lPitch;
            }
        } else {
            for (int32_t y = 0; y < h; ++y) {
                uint16_t* dst16 = reinterpret_cast<uint16_t*>(dst_row);
                for (int32_t x = 0; x < w; ++x) {
                    dst16[x] = rgb565_to_16_[src_row[x]];
                }
                src_row += src_stride;
                dst_row += ddsd.lPitch;
            }
        }

        surface_->Unlock(ddsd.lpSurface);
    }

    void FreeScaleTables() {
        delete[] scale_sx0_;
        scale_sx0_ = nullptr;
        delete[] scale_sx1_;
        scale_sx1_ = nullptr;
        delete[] scale_wx_;
        scale_wx_ = nullptr;
        delete[] scale_sy0_;
        scale_sy0_ = nullptr;
        delete[] scale_sy1_;
        scale_sy1_ = nullptr;
        delete[] scale_wy_;
        scale_wy_ = nullptr;
        delete[] scale_row0_;
        scale_row0_ = nullptr;
        delete[] scale_row1_;
        scale_row1_ = nullptr;
        scale_src_w_ = 0;
        scale_src_h_ = 0;
        scale_dst_w_ = 0;
        scale_dst_h_ = 0;
    }

    void EnsureScaleTables(int32_t src_w, int32_t src_h, int32_t dst_w, int32_t dst_h) {
        if (scale_src_w_ == src_w && scale_src_h_ == src_h &&
            scale_dst_w_ == dst_w && scale_dst_h_ == dst_h &&
            scale_sx0_ != nullptr) {
            return;
        }

        FreeScaleTables();
        scale_src_w_ = src_w;
        scale_src_h_ = src_h;
        scale_dst_w_ = dst_w;
        scale_dst_h_ = dst_h;

        scale_sx0_ = new int32_t[dst_w];
        scale_sx1_ = new int32_t[dst_w];
        scale_wx_ = new uint32_t[dst_w];
        scale_sy0_ = new int32_t[dst_h];
        scale_sy1_ = new int32_t[dst_h];
        scale_wy_ = new uint32_t[dst_h];
        scale_row0_ = new uint32_t[dst_w];
        scale_row1_ = new uint32_t[dst_w];

        for (int32_t dx = 0; dx < dst_w; ++dx) {
            int64_t num = static_cast<int64_t>(2 * dx + 1) * src_w * 128 - static_cast<int64_t>(dst_w) * 128;
            if (num <= 0 || src_w <= 1) {
                scale_sx0_[dx] = 0;
                scale_sx1_[dx] = 0;
                scale_wx_[dx] = 0;
            } else {
                int32_t fp = static_cast<int32_t>(num / dst_w);
                int32_t sx0 = fp >> 8;
                if (sx0 >= src_w - 1) {
                    scale_sx0_[dx] = src_w - 1;
                    scale_sx1_[dx] = src_w - 1;
                    scale_wx_[dx] = 0;
                } else {
                    scale_sx0_[dx] = sx0;
                    scale_sx1_[dx] = sx0 + 1;
                    scale_wx_[dx] = static_cast<uint32_t>(fp & 0xFF);
                }
            }
        }

        for (int32_t dy = 0; dy < dst_h; ++dy) {
            int64_t num = static_cast<int64_t>(2 * dy + 1) * src_h * 128 - static_cast<int64_t>(dst_h) * 128;
            if (num <= 0 || src_h <= 1) {
                scale_sy0_[dy] = 0;
                scale_sy1_[dy] = 0;
                scale_wy_[dy] = 0;
            } else {
                int32_t fp = static_cast<int32_t>(num / dst_h);
                int32_t sy0 = fp >> 8;
                if (sy0 >= src_h - 1) {
                    scale_sy0_[dy] = src_h - 1;
                    scale_sy1_[dy] = src_h - 1;
                    scale_wy_[dy] = 0;
                } else {
                    scale_sy0_[dy] = sy0;
                    scale_sy1_[dy] = sy0 + 1;
                    scale_wy_[dy] = static_cast<uint32_t>(fp & 0xFF);
                }
            }
        }
    }

    void SampleRowBilinear32(const uint16_t* srow, int32_t dst_left, int32_t width, uint32_t* out_row) const {
        for (int32_t x = 0; x < width; ++x) {
            const int32_t dx = dst_left + x;
            const uint32_t c0 = rgb565_to_32_[srow[scale_sx0_[dx]]];
            const uint32_t wx = scale_wx_[dx];
            if (wx == 0) {
                out_row[x] = c0;
                continue;
            }
            const uint32_t c1 = rgb565_to_32_[srow[scale_sx1_[dx]]];
            if (c0 == c1) {
                out_row[x] = c0;
                continue;
            }
            const uint32_t inv_wx = 256 - wx;
            const uint32_t rb = (((c0 & 0x00FF00FFu) * inv_wx + (c1 & 0x00FF00FFu) * wx) >> 8) & 0x00FF00FFu;
            const uint32_t g = (((c0 & 0x0000FF00u) * inv_wx + (c1 & 0x0000FF00u) * wx) >> 8) & 0x0000FF00u;
            out_row[x] = rb | g;
        }
    }

    void PresentScaled(HWND hwnd, const Vector2D<uint16_t>& compose_buf,
                       const CRect& r, int32_t src_w, int32_t src_h,
                       int32_t dst_w, int32_t dst_h) {
        EnsureScaleTables(src_w, src_h, dst_w, dst_h);

        const int32_t pad_x = dst_w / src_w + 2;
        const int32_t pad_y = dst_h / src_h + 2;
        const int32_t dl = static_cast<int32_t>((static_cast<int64_t>(r.left) * dst_w) / src_w) - pad_x;
        const int32_t dt = static_cast<int32_t>((static_cast<int64_t>(r.top) * dst_h) / src_h) - pad_y;
        const int32_t dr = static_cast<int32_t>((static_cast<int64_t>(r.right) * dst_w + src_w - 1) / src_w) + pad_x;
        const int32_t db = static_cast<int32_t>((static_cast<int64_t>(r.bottom) * dst_h + src_h - 1) / src_h) + pad_y;
        CRect dst_r((std::max)(0, dl), (std::max)(0, dt), (std::min)(dst_w, dr), (std::min)(dst_h, db));
        if (dst_r.IsRectEmpty()) {
            return;
        }

        DDSURFACEDESC ddsd = {};
        ddsd.dwSize = sizeof(DDSURFACEDESC);
        RECT lock_rc = dst_r;
        HRESULT hr = surface_->Lock(&lock_rc, &ddsd, DDLOCK_WAIT, nullptr);
        if (hr == DDERR_SURFACELOST) {
            if (!RestoreSurfaceIfLost(hwnd, dst_w, dst_h)) {
                return;
            }
            dst_r.SetRect(0, 0, dst_w, dst_h);
            lock_rc = dst_r;
            ddsd = {};
            ddsd.dwSize = sizeof(DDSURFACEDESC);
            hr = surface_->Lock(&lock_rc, &ddsd, DDLOCK_WAIT, nullptr);
        }
        if (FAILED(hr) || ddsd.lpSurface == nullptr) {
            return;
        }

        const int32_t w = dst_r.Width();
        const int32_t h = dst_r.Height();
        uint8_t* dst_row = static_cast<uint8_t*>(ddsd.lpSurface);

        if (display_bpp_ == 32) {
            uint32_t* hrow0 = scale_row0_;
            uint32_t* hrow1 = scale_row1_;
            int32_t cached_sy0 = -1;
            int32_t cached_sy1 = -1;

            for (int32_t y = 0; y < h; ++y) {
                const int32_t dy = dst_r.top + y;
                const int32_t sy0 = scale_sy0_[dy];
                const int32_t sy1 = scale_sy1_[dy];
                const uint32_t wy = scale_wy_[dy];

                if (sy0 != cached_sy0) {
                    if (sy0 == cached_sy1) {
                        std::swap(hrow0, hrow1);
                        cached_sy1 = cached_sy0;
                        cached_sy0 = sy0;
                    } else {
                        SampleRowBilinear32(&compose_buf.At(0, sy0), dst_r.left, w, hrow0);
                        cached_sy0 = sy0;
                    }
                }

                uint32_t* dst32 = reinterpret_cast<uint32_t*>(dst_row);
                if (wy == 0 || sy0 == sy1) {
                    memcpy(dst32, hrow0, static_cast<size_t>(w) * sizeof(uint32_t));
                } else {
                    if (sy1 != cached_sy1) {
                        SampleRowBilinear32(&compose_buf.At(0, sy1), dst_r.left, w, hrow1);
                        cached_sy1 = sy1;
                    }
                    const uint32_t inv_wy = 256 - wy;
                    for (int32_t x = 0; x < w; ++x) {
                        const uint32_t r0 = hrow0[x];
                        const uint32_t r1 = hrow1[x];
                        const uint32_t rb = (((r0 & 0x00FF00FFu) * inv_wy + (r1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
                        const uint32_t g = (((r0 & 0x0000FF00u) * inv_wy + (r1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
                        dst32[x] = rb | g;
                    }
                }

                dst_row += ddsd.lPitch;
            }
        } else {
            for (int32_t y = 0; y < h; ++y) {
                const int32_t sy = scale_sy0_[dst_r.top + y];
                const uint16_t* srow = &compose_buf.At(0, sy);
                uint16_t* dst16 = reinterpret_cast<uint16_t*>(dst_row);
                if (display_is_rgb565_) {
                    for (int32_t x = 0; x < w; ++x) {
                        dst16[x] = srow[scale_sx0_[dst_r.left + x]];
                    }
                } else {
                    for (int32_t x = 0; x < w; ++x) {
                        dst16[x] = rgb565_to_16_[srow[scale_sx0_[dst_r.left + x]]];
                    }
                }
                dst_row += ddsd.lPitch;
            }
        }

        surface_->Unlock(ddsd.lpSurface);
    }

    HMODULE ddraw_module_ = nullptr;
    IDirectDraw* ddraw_ = nullptr;
    IDirectDrawSurface* surface_ = nullptr;
    bool is_fullscreen_ = false;
    bool needs_exclusive_mode_ = false;
    int32_t display_bpp_ = 32;
    bool display_is_rgb565_ = false;
    uint32_t rgb565_to_32_[65536] = {};
    uint16_t rgb565_to_16_[65536] = {};

    uint32_t dib32_lut_[65536] = {};
    bool dib_lut_ready_ = false;
    std::vector<uint32_t> dib_buf_;

    int32_t scale_src_w_ = 0;
    int32_t scale_src_h_ = 0;
    int32_t scale_dst_w_ = 0;
    int32_t scale_dst_h_ = 0;
    int32_t* scale_sx0_ = nullptr;
    int32_t* scale_sx1_ = nullptr;
    uint32_t* scale_wx_ = nullptr;
    int32_t* scale_sy0_ = nullptr;
    int32_t* scale_sy1_ = nullptr;
    uint32_t* scale_wy_ = nullptr;
    uint32_t* scale_row0_ = nullptr;
    uint32_t* scale_row1_ = nullptr;
};

} // namespace

IGfxPresenter* CreateDirectDrawPresenter() {
    return new DirectDrawPresenter();
}
