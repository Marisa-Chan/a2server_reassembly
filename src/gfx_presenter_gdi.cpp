#include "gfx_presenter.h"

#include <windows.h>
#include <cstring>
#include <vector>

namespace {

class GDIPresenter final : public IGfxPresenter {
public:
    ~GDIPresenter() override {
        Shutdown();
    }

    const char* Name() const override {
        return "gdi";
    }

    bool Init(HWND hwnd) override {
        if (hwnd == nullptr) {
            return false;
        }
        EnsureDib32Lut();
        return true;
    }

    void Shutdown() override {
        dib_buf_.clear();
        dib_buf_.shrink_to_fit();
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

        int32_t dst_w = (display_size.right > 0 && display_size.bottom > 0) ? display_size.right : src_w;
        int32_t dst_h = (display_size.right > 0 && display_size.bottom > 0) ? display_size.bottom : src_h;
        RECT win_rc = {};
        if (::GetClientRect(hwnd, &win_rc)) {
            const int32_t cw = win_rc.right - win_rc.left;
            const int32_t ch = win_rc.bottom - win_rc.top;
            if (cw > 0 && ch > 0) {
                dst_w = cw;
                dst_h = ch;
            }
        }
        if (dst_w <= 0 || dst_h <= 0) {
            return;
        }

        EnsureDib32Lut();

        HDC hdc = ::GetDC(hwnd);
        if (hdc == nullptr) {
            return;
        }

        if (dst_w == src_w && dst_h == src_h) {
            const int32_t w = r.Width();
            const int32_t h = r.Height();
            if (w > 0 && h > 0) {
                const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);
                if (dib_buf_.size() < pixel_count) {
                    dib_buf_.resize(pixel_count);
                }

                const int32_t src_stride = compose_buf.Width();
                const uint16_t* src_row = &compose_buf.At(r.left, r.top);
                uint32_t* dst_row = dib_buf_.data();
                const uint32_t* lut = dib32_lut_;
                for (int32_t y = 0; y < h; ++y) {
                    for (int32_t x = 0; x < w; ++x) {
                        dst_row[x] = lut[src_row[x]];
                    }
                    src_row += src_stride;
                    dst_row += w;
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
            }
        } else {
            const size_t pixel_count = static_cast<size_t>(src_w) * static_cast<size_t>(src_h);
            if (dib_buf_.size() < pixel_count) {
                dib_buf_.resize(pixel_count);
            }

            const int32_t src_stride = compose_buf.Width();
            const uint16_t* src_row = compose_buf.data();
            uint32_t* dst_row = dib_buf_.data();
            const uint32_t* lut = dib32_lut_;
            for (int32_t y = 0; y < src_h; ++y) {
                for (int32_t x = 0; x < src_w; ++x) {
                    dst_row[x] = lut[src_row[x]];
                }
                src_row += src_stride;
                dst_row += src_w;
            }

            BITMAPINFO bmi = {};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = src_w;
            bmi.bmiHeader.biHeight = -src_h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            ::SetStretchBltMode(hdc, COLORONCOLOR);
            ::StretchDIBits(
                hdc,
                0, 0, dst_w, dst_h,
                0, 0, src_w, src_h,
                dib_buf_.data(),
                &bmi,
                DIB_RGB_COLORS,
                SRCCOPY);
        }

        ::ReleaseDC(hwnd, hdc);
    }

private:
    void EnsureDib32Lut() {
        if (lut_ready_) {
            return;
        }
        for (uint32_t c = 0; c < 65536; ++c) {
            const uint32_t r5 = (c >> 11) & 0x1Fu;
            const uint32_t g6 = (c >> 5) & 0x3Fu;
            const uint32_t b5 = c & 0x1Fu;
            const uint32_t r8 = (r5 << 3) | (r5 >> 2);
            const uint32_t g8 = (g6 << 2) | (g6 >> 4);
            const uint32_t b8 = (b5 << 3) | (b5 >> 2);
            // BI_RGB 32-bit DIB pixel: 0x00RRGGBB (bytes B, G, R, 0).
            dib32_lut_[c] = (r8 << 16) | (g8 << 8) | b8;
        }
        lut_ready_ = true;
    }

    uint32_t dib32_lut_[65536] = {};
    bool lut_ready_ = false;
    std::vector<uint32_t> dib_buf_;
};

} // namespace

IGfxPresenter* CreateGDIPresenter() {
    return new GDIPresenter();
}
