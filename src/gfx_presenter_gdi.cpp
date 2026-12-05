#include "gfx_presenter.h"
#include "gfx_simd.h"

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
        return hwnd != nullptr;
    }

    void Shutdown() override {
        dib_buf_.clear();
        dib_buf_.shrink_to_fit();
    }

    void Present(HWND hwnd,
                 const Vector2D<uint16_t>& compose_buf,
                 const Rect& screen_size,
                 const Rect& display_size,
                 const Rect& dirty_rect) override {
        if (compose_buf.IsNull() || hwnd == nullptr || ::IsIconic(hwnd)) {
            return;
        }

        Rect r;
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

                gfx_simd::ConvertRgb565ToBgrx32Rect(
                    &compose_buf.At(r.left, r.top),
                    compose_buf.Width(),
                    reinterpret_cast<uint8_t*>(dib_buf_.data()),
                    w * 4,
                    w,
                    h);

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

            gfx_simd::ConvertRgb565ToBgrx32Rect(
                compose_buf.data(),
                compose_buf.Width(),
                reinterpret_cast<uint8_t*>(dib_buf_.data()),
                src_w * 4,
                src_w,
                src_h);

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
    std::vector<uint32_t> dib_buf_;
};

} // namespace

IGfxPresenter* CreateGDIPresenter() {
    return new GDIPresenter();
}
