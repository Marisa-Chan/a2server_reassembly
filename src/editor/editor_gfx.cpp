#include "editor_gfx.h"

#ifdef A2EDITOR_PATCH
#include <algorithm>
#include <vector>
#endif
#include <cstdlib>
#include <cstring>

#include "file.h"

IMPLEMENT_DYNAMIC(CGamePalette, CObject)
IMPLEMENT_DYNAMIC(CGameBitmap, CObject)
IMPLEMENT_DYNAMIC(CSprite16, CGameBitmap)
IMPLEMENT_DYNAMIC(CSprite256, CGameBitmap)
IMPLEMENT_DYNAMIC(CBmp64k, CGameBitmap)
IMPLEMENT_DYNAMIC(CBmp256, CGameBitmap)
IMPLEMENT_DYNAMIC(CA16, CSprite256)

DDSURFACEDESC g_selDrawBitmap = {}; // editor: 49c7c0
CRect g_clipRect(0, 0, 0, 0);       // editor: 49c5c0
#ifdef A2EDITOR_PATCH
uint32_t g_Rgb565To32[65536] = {};
#endif

uint16_t g_RBitMask = 0xF800; // editor: 47a484
uint16_t g_GBitMask = 0x07E0; // editor: 47a486
uint16_t g_BBitMask = 0x001F; // editor: 47a488
uint8_t g_RBitShift = 11;     // editor: 47a48a
uint8_t g_GBitShift = 5;      // editor: 47a48b
uint8_t g_BBitShift = 0;      // editor: 49f2e4
uint8_t g_RBits = 5;          // editor: 47a48c
uint8_t g_GBits = 6;          // editor: 47a48d
uint8_t g_BBits = 5;          // editor: 47a48e

uint16_t g_HalfMask = 0;          // editor: 49f2e6
uint32_t g_isLowMemory = 0;       // editor: 49f2e0
uint32_t g_BrightStride = 0x10000; // editor: 49c5b8
uint16_t* g_BrightLut = nullptr;  // editor: 49c83c
int8_t g_SlopeTable[128][128] = {}; // editor: 4985b8

uint32_t g_GfxFlags = 0;    // editor: 49f2f8
uint32_t g_CharsetMode = 0; // editor: 49f2e8

uint8_t g_DeltaR = 0; // editor: 49f278
uint8_t g_DeltaG = 0; // editor: 49f279
uint8_t g_DeltaB = 0; // editor: 49f27a

uint16_t g_ScratchRow[0x16800 / 2] = {}; // editor: 4819b4

uint16_t clrsh_Black[16] = {};          // editor: 49e034
uint16_t clrsh_ShockingBlack[16] = {};  // editor: 49e014
uint16_t clrsh_TechBlack[16] = {};      // editor: 49dff4
uint16_t clrsh_DullGold[16] = {};       // editor: 49dfd4
uint16_t clrsh_CoralRed[16] = {};       // editor: 49dfb4
uint16_t clrsh_ScreaminGreen[16] = {};  // editor: 49df94
uint16_t clrsh_Oxley[16] = {};          // editor: 49df74
uint16_t clrsh_GoldenFizz[16] = {};     // editor: 49df54
uint16_t clrsh_LuxorGold[16] = {};      // editor: 49df34
uint16_t clrsh_Cumin[16] = {};          // editor: 49df14
uint16_t clrsh_CharlieBrown[16] = {};   // editor: 49def4
uint16_t clrsh_CreteToRed[16] = {};     // editor: 49ded4
uint16_t clrsh_ScreamGreenToRed[16] = {}; // editor: 49deb4

static RGBQUAD g_pal_rgb_gold[256] = {};        // editor: 49d8b4
static RGBQUAD g_pal_rgb_paris_daisy[256] = {}; // editor: 49d4b4
static RGBQUAD g_pal_rgb_black[256] = {};       // editor: 49d0b4
static RGBQUAD g_pal_rgb_tawny_port[256] = {};  // editor: 49ccb4
static RGBQUAD g_pal_rgb_brown_derby[256] = {}; // editor: 49c8b4

CGamePalette* g_pal_gold = nullptr;        // editor: 49c8b0
CGamePalette* g_pal_paris_daisy = nullptr; // editor: 49c8ac
CGamePalette* g_pal_black = nullptr;       // editor: 49c8a8
CGamePalette* g_pal_tawny_port = nullptr;  // editor: 49c8a4
CGamePalette* g_pal_brown_derby = nullptr; // editor: 49c8a0

CGameFont* g_font1 = nullptr; // editor: 49c89c
CGameFont* g_font2 = nullptr; // editor: 49c898
CGameFont* g_font3 = nullptr; // editor: 49c894
CGameFont* g_font4 = nullptr; // editor: 49c890

static uint8_t DecodeFontChar(uint8_t ch) {
    if (g_CharsetMode == 1) {
        if (ch >= 0x80 && ch <= 0xAF) {
            return static_cast<uint8_t>(ch + 0x30);
        }
        if (ch >= 0xE0 && ch <= 0xEF) {
            return static_cast<uint8_t>(ch + 0x10);
        }
    }
    return ch;
}

static int16_t Clamp255(int32_t v) {
    if (v < 0) {
        return 0;
    }
    if (v > 255) {
        return 255;
    }
    return static_cast<int16_t>(v);
}

static void FatalLoadError(const char* fname) {
    char buf[256];
    strcpy(buf, "FATAL ERROR: can't load ");
    strcat(buf, fname);
    AfxMessageBox(buf, 0, 0);
    AfxAbort();
}

// editor: 405f60
void InitBrightnessLookup() {
    MEMORYSTATUS mem_stat = {};
    GlobalMemoryStatus(&mem_stat);
    g_isLowMemory = (mem_stat.dwTotalPhys < 24000000u) ? 1u : 0u;

    uint32_t max_r = (1u << g_RBits) - 1u;
    uint32_t max_g = (1u << g_GBits) - 1u;
    uint32_t max_b = (1u << g_BBits) - 1u;

    g_BrightStride = g_isLowMemory ? 0x2000u : 0x10000u;
    g_BrightLut = static_cast<uint16_t*>(malloc(g_BrightStride * 17u * sizeof(uint16_t)));

    uint32_t b_step = g_isLowMemory ? 8u : 1u;
    uint32_t b_start = g_isLowMemory ? 4u : 0u;

    uint8_t r_loss = static_cast<uint8_t>(8 - g_RBits);
    uint8_t g_loss = static_cast<uint8_t>(8 - g_GBits);
    uint8_t b_loss = static_cast<uint8_t>(8 - g_BBits);

    for (uint32_t idx = 0; idx <= 16; idx++) {
        uint32_t level = 16u - idx;
        uint32_t table_base = idx * g_BrightStride;

        for (uint32_t r = 0; r <= max_r; r++) {
            uint32_t scaled_r = ((r * level) >> 4) << r_loss;
            if (scaled_r > 255u) {
                scaled_r = 255u;
            }
            for (uint32_t g = 0; g <= max_g; g++) {
                uint32_t scaled_g = ((g * level) >> 4) << g_loss;
                if (scaled_g > 255u) {
                    scaled_g = 255u;
                }
                for (uint32_t b = b_start; b <= max_b; b += b_step) {
                    uint32_t scaled_b = ((b * level) >> 4) << b_loss;
                    if (scaled_b > 255u) {
                        scaled_b = 255u;
                    }
                    uint32_t pixel = (r << g_RBitShift) | (g << g_GBitShift) | (b << g_BBitShift);
                    if (g_isLowMemory != 0) {
                        pixel >>= 3;
                    }
                    g_BrightLut[table_base + pixel] = static_cast<uint16_t>(
                        ((scaled_r >> r_loss) << g_RBitShift) |
                        ((scaled_g >> g_loss) << g_GBitShift) |
                        ((scaled_b >> b_loss) << g_BBitShift));
                }
            }
        }
    }

    for (uint32_t row = 1; row < 128; row++) {
        int32_t acc = 0x8000;
        int32_t step = static_cast<int32_t>(0x200000ull / static_cast<uint64_t>(row + 1));
        for (uint32_t col = 0; col <= row; col++) {
            acc += step;
            g_SlopeTable[row][col] = static_cast<int8_t>(acc >> 16);
        }
    }

    g_HalfMask = MakeRgb16(0x7F, 0x7F, 0x7F);
}

// editor: 4062e0
void FreeBrightnessLookup() {
    if (g_BrightLut != nullptr) {
        free(g_BrightLut);
        g_BrightLut = nullptr;
    }
}

// editor: 406300
int32_t InitDirectDrawPixelFormat() {
#ifdef A2EDITOR_PATCH
    // Pin internal software rendering to RGB565 and build a 32-bit BGRA LUT
    // (same strategy as rea2cp), removing the 16-bit desktop & DirectDraw requirement.
    g_RBitMask = 0xF800;
    g_GBitMask = 0x07E0;
    g_BBitMask = 0x001F;
    g_RBitShift = 11;
    g_GBitShift = 5;
    g_BBitShift = 0;
    g_RBits = 5;
    g_GBits = 6;
    g_BBits = 5;

    for (uint32_t c = 0; c < 65536; ++c) {
        uint32_t r5 = (c >> 11) & 0x1Fu;
        uint32_t g6 = (c >> 5) & 0x3Fu;
        uint32_t b5 = c & 0x1Fu;
        uint32_t r8 = (r5 << 3) | (r5 >> 2);
        uint32_t g8 = (g6 << 2) | (g6 >> 4);
        uint32_t b8 = (b5 << 3) | (b5 >> 2);
        g_Rgb565To32[c] = 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
    }
    return 1;
#else
    IDirectDraw* lpDD = nullptr;
    if (DirectDrawCreate(nullptr, &lpDD, nullptr) != DD_OK) {
        return 0;
    }

    CWnd* main_wnd = AfxGetMainWnd();
    HWND hwnd = (main_wnd != nullptr) ? main_wnd->m_hWnd : nullptr;
    lpDD->SetCooperativeLevel(hwnd, DDSCL_NORMAL);

    DDSURFACEDESC ddsd = {};
    ddsd.dwSize = sizeof(DDSURFACEDESC);
    ddsd.dwFlags = DDSD_CAPS;
    ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;

    IDirectDrawSurface* lpPrimary = nullptr;
    if (lpDD->CreateSurface(&ddsd, &lpPrimary, nullptr) != DD_OK) {
        lpDD->Release();
        return 0;
    }

    DDPIXELFORMAT ddpf = {};
    ddpf.dwSize = sizeof(DDPIXELFORMAT);
    lpPrimary->GetPixelFormat(&ddpf);

    int32_t ok = 0;
    if (ddpf.dwRGBBitCount == 16) {
        g_RBitMask = static_cast<uint16_t>(ddpf.dwRBitMask);
        g_GBitMask = static_cast<uint16_t>(ddpf.dwGBitMask);
        g_BBitMask = static_cast<uint16_t>(ddpf.dwBBitMask);

        auto calc_shift_bits = [](uint16_t mask, uint8_t& out_shift, uint8_t& out_bits) {
            uint8_t shift = 0;
            uint32_t bit = 1;
            while ((bit & mask) == 0 && shift < 16) {
                bit <<= 1;
                shift++;
            }
            out_shift = shift;

            uint8_t high = 15;
            bit = 0x8000;
            while ((bit & mask) == 0 && high > 0) {
                bit >>= 1;
                high--;
            }
            out_bits = static_cast<uint8_t>((high - shift) + 1);
        };

        calc_shift_bits(g_RBitMask, g_RBitShift, g_RBits);
        calc_shift_bits(g_GBitMask, g_GBitShift, g_GBits);
        calc_shift_bits(g_BBitMask, g_BBitShift, g_BBits);
        ok = 1;
    }

    lpPrimary->Release();
    lpDD->Release();
    return ok;
#endif
}

#ifdef A2EDITOR_PATCH
void PresentRgb565ToDC(HDC hdc, const uint16_t* src, int32_t src_pitch_px,
                       int32_t src_w, int32_t src_h, const RECT& clip_rc) {
    if (hdc == nullptr || src == nullptr || src_pitch_px <= 0 || src_w <= 0 || src_h <= 0) {
        return;
    }

    int32_t x0 = (std::max)(static_cast<int32_t>(clip_rc.left), 0);
    int32_t y0 = (std::max)(static_cast<int32_t>(clip_rc.top), 0);
    int32_t x1 = (std::min)(static_cast<int32_t>(clip_rc.right), src_w);
    int32_t y1 = (std::min)(static_cast<int32_t>(clip_rc.bottom), src_h);
    int32_t w = x1 - x0;
    int32_t h = y1 - y0;
    if (w <= 0 || h <= 0) {
        return;
    }

    static std::vector<uint32_t> s_bgra;
    size_t needed = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (s_bgra.size() < needed) {
        s_bgra.resize(needed);
    }

    for (int32_t row = 0; row < h; ++row) {
        const uint16_t* srow = src + static_cast<size_t>(y0 + row) * static_cast<size_t>(src_pitch_px) + x0;
        uint32_t* drow = s_bgra.data() + static_cast<size_t>(row) * static_cast<size_t>(w);
        for (int32_t col = 0; col < w; ++col) {
            drow[col] = g_Rgb565To32[srow[col]];
        }
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    ::SetDIBitsToDevice(hdc, x0, y0, static_cast<DWORD>(w), static_cast<DWORD>(h),
                        0, 0, 0, static_cast<UINT>(h), s_bgra.data(), &bmi, DIB_RGB_COLORS);
}
#endif

// editor: 4064e0
void SetClipRect(int32_t l, int32_t t, int32_t r, int32_t b) {
    g_clipRect.left = l;
    g_clipRect.top = t;
    g_clipRect.right = r;
    g_clipRect.bottom = b;
}

// editor: 406510
void BlitBmp64k(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint16_t* src, int32_t sw, int32_t sh) {
    int32_t w = sx1 - sx0;
    int32_t h = sy1 - sy0;

#ifdef A2EDITOR_PATCH
    if (src == nullptr || g_selDrawBitmap.lpSurface == nullptr || sw <= 0 || sh <= 0) {
        return;
    }
    if (sx0 < 0) {
        dx -= sx0;
        w += sx0;
        sx0 = 0;
    }
    if (sy0 < 0) {
        dy -= sy0;
        h += sy0;
        sy0 = 0;
    }
#endif

    if (dx < g_clipRect.left) {
        w += dx - g_clipRect.left;
        sx0 += g_clipRect.left - dx;
        dx = g_clipRect.left;
    }
    if (dy < g_clipRect.top) {
        h += dy - g_clipRect.top;
        sy0 += g_clipRect.top - dy;
        dy = g_clipRect.top;
    }
    if (dx + w >= g_clipRect.right) {
        w = g_clipRect.right - dx;
    }
    if (dy + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - dy;
    }
#ifdef A2EDITOR_PATCH
    if (sx0 >= sw || sy0 >= sh) {
        return;
    }
    if (sx0 + w > sw) {
        w = sw - sx0;
    }
    if (sy0 + h > sh) {
        h = sh - sy0;
    }
#endif
    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + dy * g_selDrawBitmap.lPitch + dx * 2;
    const uint16_t* src_row = src + (sh - sy0 - 1) * sw + sx0;

    for (int32_t row = 0; row < h; row++) {
        memcpy(dst, src_row, static_cast<size_t>(w) * 2);
        dst += g_selDrawBitmap.lPitch;
        src_row -= sw;
    }
}

// editor: 406610
void BlitBmp64kMasked(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint16_t* src, int32_t sw, int32_t sh) {
    int32_t w = sx1 - sx0;
    int32_t h = sy1 - sy0;

#ifdef A2EDITOR_PATCH
    if (src == nullptr || g_selDrawBitmap.lpSurface == nullptr || sw <= 0 || sh <= 0) {
        return;
    }
    if (sx0 < 0) {
        dx -= sx0;
        w += sx0;
        sx0 = 0;
    }
    if (sy0 < 0) {
        dy -= sy0;
        h += sy0;
        sy0 = 0;
    }
#endif

    if (dx < g_clipRect.left) {
        w += dx - g_clipRect.left;
        sx0 += g_clipRect.left - dx;
        dx = g_clipRect.left;
    }
    if (dy < g_clipRect.top) {
        h += dy - g_clipRect.top;
        sy0 += g_clipRect.top - dy;
        dy = g_clipRect.top;
    }
    if (dx + w >= g_clipRect.right) {
        w = g_clipRect.right - dx;
    }
    if (dy + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - dy;
    }
#ifdef A2EDITOR_PATCH
    if (sx0 >= sw || sy0 >= sh) {
        return;
    }
    if (sx0 + w > sw) {
        w = sw - sx0;
    }
    if (sy0 + h > sh) {
        h = sh - sy0;
    }
#endif
    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst_row = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + dy * g_selDrawBitmap.lPitch + dx * 2;
    const uint16_t* src_row = src + (sh - sy0 - 1) * sw + sx0;

    for (int32_t row = 0; row < h; row++) {
        uint16_t* dst = reinterpret_cast<uint16_t*>(dst_row);
        for (int32_t col = 0; col < w; col++) {
            if (src_row[col] != 0) {
                dst[col] = src_row[col];
            }
        }
        dst_row += g_selDrawBitmap.lPitch;
        src_row -= sw;
    }
}

// editor: 406730
void BlitBmp256(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint8_t* src, int32_t sw, int32_t /*sh*/, const uint16_t* pal) {
    int32_t w = sx1 - sx0;
    int32_t h = sy1 - sy0;

    if (dx < g_clipRect.left) {
        w += dx - g_clipRect.left;
        sx0 += g_clipRect.left - dx;
        dx = g_clipRect.left;
    }
    if (dy < g_clipRect.top) {
        h += dy - g_clipRect.top;
        sy0 += g_clipRect.top - dy;
        dy = g_clipRect.top;
    }
    if (dx + w >= g_clipRect.right) {
        w = g_clipRect.right - dx;
    }
    if (dy + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - dy;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst_row = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + dy * g_selDrawBitmap.lPitch + dx * 2;
    const uint8_t* src_row = src + sy0 * sw + sx0;

    for (int32_t row = 0; row < h; row++) {
        uint16_t* dst = reinterpret_cast<uint16_t*>(dst_row);
        for (int32_t col = 0; col < w; col++) {
            dst[col] = pal[src_row[col]];
        }
        dst_row += g_selDrawBitmap.lPitch;
        src_row += sw;
    }
}

// editor: 406900
void BlitBmp256Add(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint8_t* src, int32_t sw, int32_t sh, const uint16_t* pal) {
    int32_t w = sx1 - sx0;
    int32_t h = sy1 - sy0;

    if (dx < g_clipRect.left) {
        w += dx - g_clipRect.left;
        sx0 += g_clipRect.left - dx;
        dx = g_clipRect.left;
    }
    if (dy < g_clipRect.top) {
        h += dy - g_clipRect.top;
        sy0 += g_clipRect.top - dy;
        dy = g_clipRect.top;
    }
    if (dx + w >= g_clipRect.right) {
        w = g_clipRect.right - dx;
    }
    if (dy + h >= g_clipRect.bottom) {
        h = g_clipRect.bottom - dy;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t* dst_row = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + dy * g_selDrawBitmap.lPitch + dx * 2;
    const uint8_t* src_row = src + (sh - sy0 - 1) * sw + sx0;

    for (int32_t row = 0; row < h; row++) {
        uint16_t* dst = reinterpret_cast<uint16_t*>(dst_row);
        for (int32_t col = 0; col < w; col++) {
            dst[col] = static_cast<uint16_t>(dst[col] + pal[src_row[col]]);
        }
        dst_row += g_selDrawBitmap.lPitch;
        src_row -= sw;
    }
}

// editor: 406a10
void BlitRle4(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x;
    uint8_t* row_ptr = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2;
    uint16_t* dst = reinterpret_cast<uint16_t*>(row_ptr);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                int32_t adv = count * 2;
                if ((data[-1] & 0xF0) == 0) {
                    adv--;
                }
                cur_x += adv;
                dst += adv;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint8_t px = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = pal[px & 0x0F];
                    }
                    cur_x++;
                    dst++;
                    if ((px & 0xF0) == 0) {
                        break;
                    }
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = pal[px >> 4];
                    }
                    cur_x++;
                    dst++;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            cur_x += count;
            dst += count;
        }

        if (cur_x - x >= w) {
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 406c80
void BlitRle8(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst += count;
                cur_x += count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint8_t idx = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = pal[idx];
                    }
                    dst++;
                    cur_x++;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst += count;
            cur_x += count;
        }

        if (cur_x - x >= w) {
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 406ec0
void BlitRle8Blend(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst += count;
                cur_x += count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint8_t idx = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = static_cast<uint16_t>(((pal[idx] >> 1) & g_HalfMask) + ((*dst >> 1) & g_HalfMask));
                    }
                    dst++;
                    cur_x++;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst += count;
            cur_x += count;
        }

        if (cur_x - x >= w) {
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 4070f0
void BlitRle8Bright(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    const uint16_t* lut = g_BrightLut + blevel * g_BrightStride;
    int32_t cur_y = y;
    int32_t cur_x = x;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            data += count;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                dst += count;
                cur_x += count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = lut[*dst];
                    }
                    dst++;
                    cur_x++;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst += count;
            cur_x += count;
        }

        if (cur_x - x >= w) {
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 407310
void BlitRle8Shadow(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel, int32_t tilt) {
    const uint16_t* lut = g_BrightLut + blevel * g_BrightStride;
    int32_t shift_x = (h * tilt) / 65536;
    int32_t abs_shift = (shift_x < 0) ? -shift_x : shift_x;

    if (x - abs_shift >= g_clipRect.right || x + abs_shift + w <= g_clipRect.left || y >= g_clipRect.bottom || y + h <= g_clipRect.top) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x;
    int32_t frac = 0;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + (x + shift_x) * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            data += count;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                dst += count;
                cur_x += count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    int32_t sx = cur_x + shift_x;
                    if (sx >= g_clipRect.left && sx < g_clipRect.right) {
                        *dst = lut[*dst];
                    }
                    dst++;
                    cur_x++;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            int32_t sum = frac + count * tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            shift_x -= delta;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch - delta * 2);
            h -= count;
        } else {
            dst += count;
            cur_x += count;
        }

        if (cur_x - x >= w) {
            int32_t sum = frac + tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            shift_x -= delta;
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch - delta * 2);
            cur_y++;
            h--;
        }
    }
}

// editor: 407600
void BlitRle8FlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x + w - 1;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + cur_x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst -= count;
                cur_x -= count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint8_t idx = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = pal[idx];
                    }
                    dst--;
                    cur_x--;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst -= count;
            cur_x -= count;
        }

        if (cur_x < x) {
            cur_x = x + w - 1;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 407860
void BlitRle8BlendFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x + w - 1;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + cur_x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst -= count;
                cur_x -= count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint8_t idx = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = static_cast<uint16_t>(((pal[idx] >> 1) & g_HalfMask) + ((*dst >> 1) & g_HalfMask));
                    }
                    dst--;
                    cur_x--;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst -= count;
            cur_x -= count;
        }

        if (cur_x < x) {
            cur_x = x + w - 1;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 407ab0
void BlitRle8BrightFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    const uint16_t* lut = g_BrightLut + blevel * g_BrightStride;
    int32_t cur_y = y;
    int32_t cur_x = x + w - 1;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + cur_x * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            data += count;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                dst -= count;
                cur_x -= count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        *dst = lut[*dst];
                    }
                    dst--;
                    cur_x--;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch);
        } else {
            dst -= count;
            cur_x -= count;
        }

        if (cur_x < x) {
            cur_x = x + w - 1;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 407cf0
void BlitRle8ShadowFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel, int32_t tilt) {
    const uint16_t* lut = g_BrightLut + blevel * g_BrightStride;
    int32_t shift_x = (h * tilt) / 65536;
    int32_t abs_shift = (shift_x < 0) ? -shift_x : shift_x;

    if (x - abs_shift >= g_clipRect.right || x + abs_shift + w <= g_clipRect.left || y >= g_clipRect.bottom || y + h <= g_clipRect.top) {
        return;
    }

    int32_t cur_y = y;
    int32_t cur_x = x + w - 1;
    int32_t frac = 0;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + (cur_x + shift_x) * 2);

    while (h > 0) {
        uint8_t cmd = *data++;
        uint8_t op = cmd & 0xC0;
        int32_t count = cmd & 0x3F;

        if (op == 0x00) {
            data += count;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                dst -= count;
                cur_x -= count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    int32_t sx = cur_x + shift_x;
                    if (sx >= g_clipRect.left && sx < g_clipRect.right) {
                        *dst = lut[*dst];
                    }
                    dst--;
                    cur_x--;
                }
            }
        } else if (op == 0x40) {
            cur_y += count;
            if (h <= count) {
                return;
            }
            int32_t sum = frac + count * tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            shift_x -= delta;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + count * g_selDrawBitmap.lPitch - delta * 2);
            h -= count;
        } else {
            dst -= count;
            cur_x -= count;
        }

        if (cur_x < x) {
            int32_t sum = frac + tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            shift_x -= delta;
            cur_x = x + w - 1;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + w * 2 + g_selDrawBitmap.lPitch - delta * 2);
            cur_y++;
            h--;
        }
    }
}

// editor: 407ff0
void FillRect16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) {
    if (x0 < g_clipRect.left) {
        x0 = g_clipRect.left;
    }
    if (x1 > g_clipRect.right) {
        x1 = g_clipRect.right;
    }
    int32_t w = x1 - x0;
    if (w <= 0) {
        return;
    }

    uint8_t* row = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y0 * g_selDrawBitmap.lPitch + x0 * 2;
    for (int32_t y = y0; y < y1; y++) {
        if (y >= g_clipRect.top && y < g_clipRect.bottom) {
            uint16_t* dst = reinterpret_cast<uint16_t*>(row);
            for (int32_t x = 0; x < w; x++) {
                dst[x] = color;
            }
        }
        row += g_selDrawBitmap.lPitch;
    }
}

// editor: 408090
void DrawLine16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) {
    int32_t dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int32_t dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
    int32_t sx = (x0 <= x1) ? 1 : -1;
    int32_t sy = (y0 <= y1) ? 1 : -1;

    uint16_t* base = static_cast<uint16_t*>(g_selDrawBitmap.lpSurface);
    int32_t pitch_px = g_selDrawBitmap.lPitch >> 1;

    auto plot = [&](int32_t x, int32_t y) {
        if (x >= g_clipRect.left && x < g_clipRect.right && y >= g_clipRect.top && y < g_clipRect.bottom) {
            base[y * pitch_px + x] = color;
        }
    };

    plot(x0, y0);
    if (dy < dx) {
        int32_t d = dy * 2 - dx;
        int32_t inc_straight = dy * 2;
        int32_t inc_diag = (dy - dx) * 2;
        while (x0 != x1) {
            x0 += sx;
            if (d >= 0) {
                y0 += sy;
                d += inc_diag;
            } else {
                d += inc_straight;
            }
            plot(x0, y0);
        }
    } else {
        int32_t d = dx * 2 - dy;
        int32_t inc_straight = dx * 2;
        int32_t inc_diag = (dx - dy) * 2;
        while (y0 != y1) {
            y0 += sy;
            if (d >= 0) {
                x0 += sx;
                d += inc_diag;
            } else {
                d += inc_straight;
            }
            plot(x0, y0);
        }
    }
}

// editor: 408250
void DrawRectOutline16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) {
    DrawLine16(x0, y0, x1, y0, color);
    DrawLine16(x0, y1, x1, y1, color);
    DrawLine16(x1, y0, x1, y1, color);
    DrawLine16(x0, y0, x0, y1, color);
}

// editor: 4082a0
void DrawFlatTile(int32_t x, int32_t y, int32_t l_tl, int32_t l_tr, int32_t l_bl, int32_t l_br, const uint8_t* tile_pixels, const uint16_t* pal) {
    if (x < g_clipRect.left || x + 32 > g_clipRect.right || y >= g_clipRect.bottom || y + 32 < g_clipRect.top) {
        return;
    }

    int32_t dl_top = l_tr - l_tl;
    int32_t dl_bot = l_br - l_bl;
    int32_t top_l = l_tl << 9;
    int32_t bot_l = l_bl << 9;
    uint8_t* col_dst = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2;

    for (int32_t col = 0; col < 32; col++) {
        int32_t rows = 32;
        int32_t dl_y = (bot_l - top_l) / 32;
        if (y + 32 > g_clipRect.bottom) {
            rows = g_clipRect.bottom - y;
            if (rows < 0) {
                rows = 0;
            }
        }

        const uint8_t* src = tile_pixels + col;
        uint32_t cur_l = static_cast<uint32_t>(top_l + 0x100);
        int32_t cur_y = y;
        uint8_t* dst = col_dst;

        for (int32_t r = 0; r < rows; r++) {
            if (cur_y >= g_clipRect.top) {
                uint32_t pal_off = (cur_l >> 9) * 256u;
                *reinterpret_cast<uint16_t*>(dst) = pal[pal_off + *src];
            }
            cur_l += dl_y;
            src += 32;
            cur_y++;
            dst += g_selDrawBitmap.lPitch;
        }

        top_l += dl_top * 16;
        bot_l += dl_bot * 16;
        col_dst += 2;
    }
}

// editor: 408410
void DrawSlopeTile(int32_t x0, int32_t x1, int32_t y_tl, int32_t y_tr, int32_t y_bl, int32_t y_br,
                   int32_t l_tl, int32_t l_tr, int32_t l_bl, int32_t l_br,
                   const uint8_t* tile_pixels, const uint16_t* pal) {
    if (x0 < g_clipRect.left || x1 > g_clipRect.right) {
        return;
    }
    if (y_tl >= g_clipRect.bottom && y_tr >= g_clipRect.bottom) {
        return;
    }
    if (y_bl < g_clipRect.top && y_br < g_clipRect.top) {
        return;
    }

    int32_t top_dy = (y_tr >= y_tl) ? (y_tr - y_tl) : (y_tl - y_tr);
    int32_t bot_dy = (y_br >= y_bl) ? (y_br - y_bl) : (y_bl - y_br);

    int32_t dl_top = l_tr - l_tl;
    int32_t dl_bot = l_br - l_bl;
    int32_t top_l = l_tl << 9;
    int32_t bot_l = l_bl << 9;

    int32_t top_idx = (y_tl < y_tr) ? 0 : (top_dy - 1);
    int32_t bot_idx = (y_bl < y_br) ? (bot_dy - 1) : 0;
    bool top_done = false;
    bool bot_done = false;

    for (int32_t col = 0; col < 32; col++) {
        if (!top_done) {
            if (y_tl < y_tr) {
                while (top_idx < top_dy && g_SlopeTable[top_dy][top_idx] <= col) {
                    y_tl++;
                    top_idx++;
                }
            } else {
                while (top_idx >= 0 && (32 - g_SlopeTable[top_dy][top_idx]) <= col) {
                    y_tl--;
                    top_idx--;
                }
            }
            if (top_idx < 0 || top_idx == top_dy) {
                top_done = true;
            }
        }

        if (!bot_done) {
            if (y_bl < y_br) {
                while (bot_idx >= 0 && (32 - g_SlopeTable[bot_dy][bot_idx]) <= col) {
                    y_bl++;
                    bot_idx--;
                }
            } else {
                while (bot_idx < bot_dy && g_SlopeTable[bot_dy][bot_idx] <= col) {
                    y_bl--;
                    bot_idx++;
                }
            }
            if (bot_idx < 0 || bot_idx == bot_dy) {
                bot_done = true;
            }
        }

        int32_t span_h = y_bl - y_tl;
        if (span_h > 0) {
            int32_t tex_step = static_cast<int32_t>(0x200000ll / span_h);
            int32_t dl_y = (bot_l - top_l) / span_h;
            int32_t draw_h = span_h;
            if (y_bl > g_clipRect.bottom) {
                draw_h = g_clipRect.bottom - y_tl;
            }
            if (draw_h < 0) {
                draw_h = 0;
            }

            uint32_t tex_acc = 0;
            uint32_t cur_l = static_cast<uint32_t>(top_l + 0x100);
            int32_t cur_y = y_tl;
            uint8_t* dst = static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y_tl * g_selDrawBitmap.lPitch + (x0 + col) * 2;
            const uint8_t* src_col = tile_pixels + col;

            for (int32_t r = 0; r < draw_h; r++) {
                if (cur_y >= g_clipRect.top) {
                    uint32_t tex_row = (tex_acc >> 11) & 0x1FFFE0u;
                    uint32_t pal_off = (cur_l >> 9) * 256u;
                    *reinterpret_cast<uint16_t*>(dst) = pal[pal_off + src_col[tex_row]];
                }
                cur_l += dl_y;
                tex_acc += tex_step;
                cur_y++;
                dst += g_selDrawBitmap.lPitch;
            }
        }

        top_l += dl_top * 16;
        bot_l += dl_bot * 16;
    }
}

// editor: 408720
void BlitRle16(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    const uint16_t* lut_base = g_BrightLut + g_BrightStride;
    int32_t cur_y = y;
    int32_t cur_x = x;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + x * 2);

    while (h > 0) {
        uint16_t cmd = *data++;
        if ((cmd & 0x4000) != 0) {
            int32_t skip_y = cmd & 0x3FFF;
            cur_y += skip_y;
            if (h <= skip_y) {
                return;
            }
            h -= skip_y;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + skip_y * g_selDrawBitmap.lPitch);
        } else if ((cmd & 0x8000) != 0) {
            int32_t skip_x = cmd & 0x3FFF;
            dst += skip_x;
            cur_x += skip_x;
        } else {
            int32_t count = cmd;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst += count;
                cur_x += count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint16_t px = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        uint16_t fg = pal[px >> 1];
                        uint16_t bg;
                        if (g_isLowMemory == 1) {
                            bg = g_BrightLut[((*dst) >> 3) + ((px & 0x1E00) << 4)];
                        } else {
                            bg = lut_base[*dst + ((px & 0x1E00) << 7)];
                        }
                        *dst = static_cast<uint16_t>(fg + bg);
                    }
                    dst++;
                    cur_x++;
                }
            }
        }

        if (cur_x - x >= w) {
            cur_x = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) - w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// editor: 408a90
void BlitRle16FlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data, const uint16_t* pal) {
    if (x + w <= g_clipRect.left || x >= g_clipRect.right || y + h <= g_clipRect.top || y >= g_clipRect.bottom) {
        return;
    }

    const uint16_t* lut_base = g_BrightLut + g_BrightStride;
    int32_t cur_y = y;
    int32_t cur_x = x + w - 1;
    uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(g_selDrawBitmap.lpSurface) + y * g_selDrawBitmap.lPitch + cur_x * 2);

    while (h > 0) {
        uint16_t cmd = *data++;
        if ((cmd & 0x4000) != 0) {
            int32_t skip_y = cmd & 0x3FFF;
            cur_y += skip_y;
            if (h <= skip_y) {
                return;
            }
            h -= skip_y;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + skip_y * g_selDrawBitmap.lPitch);
        } else if ((cmd & 0x8000) != 0) {
            int32_t skip_x = cmd & 0x3FFF;
            dst -= skip_x;
            cur_x -= skip_x;
        } else {
            int32_t count = cmd;
            if (cur_y < g_clipRect.top || cur_y >= g_clipRect.bottom) {
                data += count;
                dst -= count;
                cur_x -= count;
            } else {
                for (int32_t i = 0; i < count; i++) {
                    uint16_t px = *data++;
                    if (cur_x >= g_clipRect.left && cur_x < g_clipRect.right) {
                        uint16_t fg = pal[px >> 1];
                        uint16_t bg;
                        if (g_isLowMemory == 1) {
                            bg = g_BrightLut[((*dst) >> 3) + ((px & 0x1E00) << 4)];
                        } else {
                            bg = lut_base[*dst + ((px & 0x1E00) << 7)];
                        }
                        *dst = static_cast<uint16_t>(fg + bg);
                    }
                    dst--;
                    cur_x--;
                }
            }
        }

        if (cur_x < x) {
            cur_x = x + w - 1;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + w * 2 + g_selDrawBitmap.lPitch);
            cur_y++;
            h--;
        }
    }
}

// ---------------- CGamePalette ----------------

// editor: 4026d0
CGamePalette::CGamePalette() {
    this->colors = nullptr;
}

// editor: 402700
CGamePalette::~CGamePalette() {
    if (this->colors != nullptr) {
        free(this->colors);
    }
    this->colors = nullptr;
}

// editor: 402e00
void CGamePalette::Free() {
    if (this->colors != nullptr) {
        free(this->colors);
    }
    this->colors = nullptr;
}

// editor: 402e20
void CGamePalette::Dump(CDumpContext& dc) const {
    dc << "CGamePalette";
}

// editor: 402730
void CGamePalette::SetPalette(const RGBQUAD* rgb, uint32_t cnt, int32_t mode, int32_t use_delta) {
    this->count = cnt;
    this->colors = static_cast<uint16_t*>(malloc(cnt * 256u * sizeof(uint16_t)));

    uint8_t dr = use_delta ? g_DeltaR : 0;
    uint8_t dg = use_delta ? g_DeltaG : 0;
    uint8_t db = use_delta ? g_DeltaB : 0;

    uint16_t* dst = this->colors;
    switch (mode) {
    case 0:
        dst[0] = 0;
        for (int32_t i = 1; i < 256; i++) {
            dst[i] = 0xFFFF;
        }
        break;
    case 1:
        for (int32_t i = 0; i < 256; i++) {
            uint8_t r = static_cast<uint8_t>(Clamp255(rgb[i].rgbRed + dr));
            uint8_t g = static_cast<uint8_t>(Clamp255(rgb[i].rgbGreen + dg));
            uint8_t b = static_cast<uint8_t>(Clamp255(rgb[i].rgbBlue + db));
            dst[i] = MakeRgb16(r, g, b);
        }
        break;
    case 2:
        for (int32_t lvl = static_cast<int32_t>(this->count); lvl > 0; lvl--) {
            for (int32_t i = 0; i < 256; i++) {
                uint8_t r = static_cast<uint8_t>(Clamp255(((rgb[i].rgbRed + dr) * lvl * 2) / static_cast<int32_t>(this->count)));
                uint8_t g = static_cast<uint8_t>(Clamp255(((rgb[i].rgbGreen + dg) * lvl * 2) / static_cast<int32_t>(this->count)));
                uint8_t b = static_cast<uint8_t>(Clamp255(((rgb[i].rgbBlue + db) * lvl * 2) / static_cast<int32_t>(this->count)));
                *dst++ = MakeRgb16(r, g, b);
            }
        }
        break;
    case 3:
        for (int32_t lvl = static_cast<int32_t>(this->count); lvl > 0; lvl--) {
            for (int32_t i = 0; i < 256; i++) {
                uint8_t r = static_cast<uint8_t>(Clamp255(((rgb[i].rgbRed + dr) * lvl) / 32));
                uint8_t g = static_cast<uint8_t>(Clamp255(((rgb[i].rgbGreen + dg) * lvl) / 32));
                uint8_t b = static_cast<uint8_t>(Clamp255(((rgb[i].rgbBlue + db) * lvl) / 32));
                *dst++ = MakeRgb16(r, g, b);
            }
        }
        break;
    case 4:
        for (int32_t lvl = 1; lvl <= 16; lvl++) {
            for (int32_t i = 0; i < 256; i++) {
                int32_t div = (g_isLowMemory == 0) ? 16 : 18;
                uint8_t r = static_cast<uint8_t>(Clamp255((rgb[i].rgbRed * lvl) / div));
                uint8_t g = static_cast<uint8_t>(Clamp255((rgb[i].rgbGreen * lvl) / div));
                uint8_t b = static_cast<uint8_t>(Clamp255((rgb[i].rgbBlue * lvl) / div));
                *dst++ = MakeRgb16(r, g, b);
            }
        }
        break;
    case 5:
        for (int32_t lvl = static_cast<int32_t>(this->count); lvl > 0; lvl--) {
            for (int32_t i = 0; i < 256; i++) {
                int32_t gray = (((rgb[i].rgbRed + rgb[i].rgbGreen + rgb[i].rgbBlue) * lvl * 2) / 3) / static_cast<int32_t>(this->count);
                uint8_t c = static_cast<uint8_t>(Clamp255(gray));
                *dst++ = MakeRgb16(c, c, c);
            }
        }
        break;
    default:
        break;
    }
}

// ---------------- CGameBitmap ----------------

// editor: 402e40
CGameBitmap::CGameBitmap(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, CFile::modeRead, nullptr)) {
        FatalLoadError(fname);
    }

    f.Seek(-4, CFile::end);
    f.Read(&this->frames_count, 4);
    this->data_size = static_cast<uint32_t>(f.GetLength());
    f.Rewind();

    this->palette_data = nullptr;
    this->pdata = static_cast<uint8_t*>(malloc(this->data_size));
    f.Read(this->pdata, this->data_size);
    f.Close();

    this->frames = static_cast<void**>(malloc(this->frames_count * sizeof(void*)));
    uint8_t* ptr = this->pdata;
    for (uint32_t i = 0; i < this->frames_count; i++) {
        this->frames[i] = ptr;
        uint32_t frame_sz = *reinterpret_cast<uint32_t*>(ptr + 8);
        ptr += 12 + frame_sz;
    }
}

// editor: 403030
CGameBitmap::CGameBitmap(const CGameBitmap& source) {
    this->frames_count = source.frames_count;
    this->data_size = source.data_size;
    this->frames = static_cast<void**>(malloc(this->frames_count * sizeof(void*)));
    this->pdata = static_cast<uint8_t*>(malloc(this->data_size));
    memcpy(this->pdata, source.pdata, this->data_size);

    uint8_t* ptr = this->pdata;
    for (uint32_t i = 0; i < this->frames_count; i++) {
        this->frames[i] = ptr;
        uint32_t frame_sz = *reinterpret_cast<uint32_t*>(ptr + 8);
        ptr += 12 + frame_sz;
    }

    this->palette.count = source.palette.count;
    this->palette.colors = static_cast<uint16_t*>(malloc(this->palette.count * 256u * sizeof(uint16_t)));
    memcpy(this->palette.colors, source.palette.colors, this->palette.count * 256u * sizeof(uint16_t));
    this->palette_data = source.palette_data;
}

// editor: 4030f0
CGameBitmap::~CGameBitmap() {
    free(this->frames);
    free(this->pdata);
    this->palette.Free();
}

// editor: 402ff0
void CGameBitmap::DrawWithPalette(int32_t, int32_t, int32_t, int32_t, CGamePalette*, int32_t) {}

// editor: 402fe0
void CGameBitmap::Draw(int32_t, int32_t, int32_t, int32_t, int32_t) {}

// editor: 402fe0
void CGameBitmap::DrawBrightened(int32_t, int32_t, int32_t, int32_t, int32_t) {}

// editor: 4033f0
int32_t CGameBitmap::GetWidth(int32_t frame) {
    return *reinterpret_cast<int32_t*>(this->frames[frame]);
}

// editor: 403400
int32_t CGameBitmap::GetHeight(int32_t frame) {
    return *(reinterpret_cast<int32_t*>(this->frames[frame]) + 1);
}

// editor: 403410
void CGameBitmap::Dump(CDumpContext& dc) const {
    dc << "CGameBitmap";
}

// editor: 403430
void CGameBitmap::SelectBitmapForDraw() {
    g_selDrawBitmap.lpSurface = this->pdata + 8;
    g_selDrawBitmap.dwWidth = static_cast<DWORD>(this->GetWidth(0));
    g_selDrawBitmap.dwHeight = static_cast<DWORD>(this->GetHeight(0));
    g_selDrawBitmap.lPitch = this->GetWidth(0) * this->GetPixelSize();
}

// editor: 40a4d0
void CGameBitmap::FlipVertical() {}

// editor: 403000
int32_t CGameBitmap::GetPixelSize() {
    return 2;
}

// editor: 4033b0
void CGameBitmap::ResetPalette(uint32_t count, int32_t mode, int32_t use_delta) {
    this->palette.Free();
    this->palette.SetPalette(reinterpret_cast<const RGBQUAD*>(this->palette_data), count, mode, use_delta);
}

// editor: 403150
CBitmap* CGameBitmap::CreateCBitmap(int32_t width, int32_t height, int32_t start_frame, int32_t cols, int32_t rows, intptr_t pal_or_ptr) {
    size_t cb = static_cast<size_t>(width) * static_cast<size_t>(height) * 2;
    uint8_t* buf = new uint8_t[cb];

    DDSURFACEDESC saved = g_selDrawBitmap;
#ifdef A2EDITOR_PATCH
    CRect saved_clip = g_clipRect;
    SetClipRect(0, 0, width, height);
#endif
    memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
    g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
    g_selDrawBitmap.dwWidth = static_cast<DWORD>(width);
    g_selDrawBitmap.dwHeight = static_cast<DWORD>(height);
    g_selDrawBitmap.lPitch = width * 2;
    g_selDrawBitmap.lpSurface = buf;
    memset(buf, 0x0C, cb);

    int32_t x0 = width / 2 - (this->GetWidth(0) * cols) / 2;
    int32_t y0 = height / 2 - (this->GetHeight(0) * rows) / 2;

    if (pal_or_ptr <= 16) {
        int32_t x = x0;
        for (int32_t c = 0; c < cols; c++) {
            int32_t y = y0;
            int32_t frame = start_frame + c;
            for (int32_t r = 0; r < rows; r++) {
                this->Draw(x, y, frame, static_cast<int32_t>(pal_or_ptr), 0);
                frame += cols;
                y += 32;
            }
            x += 32;
        }
    } else {
        this->DrawWithPalette(x0, y0, start_frame, 8, reinterpret_cast<CGamePalette*>(pal_or_ptr), 0);
    }

    CBitmap* bmp = new CBitmap();
    CWnd* main_wnd = AfxGetMainWnd();
    CDC* dc = main_wnd->GetDC();
#ifdef A2EDITOR_PATCH
    size_t px_count = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint32_t> bgra(px_count);
    const uint16_t* src16 = reinterpret_cast<const uint16_t*>(buf);
    for (size_t i = 0; i < px_count; ++i) {
        bgra[i] = g_Rgb565To32[src16[i]];
    }
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    HBITMAP hbmp = ::CreateDIBitmap(dc->m_hDC, &bmi.bmiHeader, CBM_INIT, bgra.data(), &bmi, DIB_RGB_COLORS);
    if (hbmp != nullptr) {
        bmp->Attach(hbmp);
    }
    g_clipRect = saved_clip;
#else
    bmp->CreateCompatibleBitmap(dc, width, height);
    bmp->SetBitmapBits(static_cast<DWORD>(cb), buf);
#endif
    main_wnd->ReleaseDC(dc);

    g_selDrawBitmap = saved;
    delete[] buf;
    return bmp;
}

// ---------------- CSprite16 ----------------

// editor: 403480
CSprite16::CSprite16(const char* fname) : CGameBitmap(fname) {}

// editor: 4034a0
CSprite16::~CSprite16() {}

// editor: 403500
void CSprite16::DrawRle4(int32_t x, int32_t y, int32_t frame, const uint16_t* pal, int32_t /*flip*/) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    BlitRle4(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
}

// editor: 403530
void CSprite16::Dump(CDumpContext& dc) const {
    dc << "Spirtes(16 colors) Amount:" << this->frames_count << " Size:" << this->data_size;
}

// ---------------- CSprite256 ----------------

// editor: 403570
CSprite256::CSprite256(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, CFile::modeRead, nullptr)) {
        FatalLoadError(fname);
    }

    f.Seek(-4, CFile::end);
    uint32_t trailer = 0;
    f.Read(&trailer, 4);
    this->data_size = static_cast<uint32_t>(f.GetLength());
    f.Rewind();

    this->frames_count = trailer & 0x7FFFFFFFu;
    this->pdata = static_cast<uint8_t*>(malloc(this->data_size));
    this->palette_data = this->pdata + this->data_size - 0x400;

    if ((trailer & 0x80000000u) != 0) {
        f.Read(this->palette_data, 0x400);
        this->data_size -= 0x400;
    }

    f.Read(this->pdata, this->data_size);
    f.Close();

    this->frames = static_cast<void**>(malloc(this->frames_count * sizeof(void*)));
    uint8_t* ptr = this->pdata;
    for (uint32_t i = 0; i < this->frames_count; i++) {
        this->frames[i] = ptr;
        uint32_t frame_sz = *reinterpret_cast<uint32_t*>(ptr + 8);
        ptr += 12 + frame_sz;
    }
}

// editor: 403730
CSprite256::CSprite256(const CSprite256& source) : CGameBitmap(source) {}

// editor: 4040f0
CSprite256::~CSprite256() {}

// editor: 403750
void CSprite256::Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    const uint16_t* pal = this->palette.colors + palid * 256;
    if (flip != 0) {
        BlitRle8FlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    } else {
        BlitRle8(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    }
}

// editor: 4037c0
void CSprite256::DrawBlend(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    const uint16_t* pal = this->palette.colors + palid * 256;
    if (flip != 0) {
        BlitRle8BlendFlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    } else {
        BlitRle8Blend(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    }
}

// editor: 403830
void CSprite256::DrawWithPalette(int32_t x, int32_t y, int32_t frame, int32_t palid, CGamePalette* ppalette, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    const uint16_t* pal = ppalette->colors + palid * 256;
    if (flip != 0) {
        BlitRle8FlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    } else {
        BlitRle8(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    }
}

// editor: 4038b0
void CSprite256::DrawWithPaletteBlend(int32_t x, int32_t y, int32_t frame, int32_t palid, CGamePalette* ppalette, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    const uint16_t* pal = ppalette->colors + palid * 256;
    if (flip != 0) {
        BlitRle8BlendFlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    } else {
        BlitRle8Blend(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, pal);
    }
}

// editor: 403930
void CSprite256::DrawBrightened(int32_t x, int32_t y, int32_t frame, int32_t blevel, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    if (flip != 0) {
        BlitRle8BrightFlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, blevel);
    } else {
        BlitRle8Bright(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, blevel);
    }
}

// editor: 403990
void CSprite256::DrawShadowed(int32_t x, int32_t y, int32_t frame, int32_t blevel, int32_t tilt, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    if (flip != 0) {
        BlitRle8ShadowFlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, blevel, tilt);
    } else {
        BlitRle8Shadow(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), f->data, blevel, tilt);
    }
}

// editor: 4039e0
void CSprite256::DrawIndexMask(int32_t, int32_t, int32_t, uint32_t) {}

// editor: 4039f0
void CSprite256::Dump(CDumpContext& dc) const {
    dc << "Spirtes(256 colors) Amount:" << this->frames_count << " Size:" << this->data_size;
}

// ---------------- CBmp64k ----------------

// editor: 403a30
CBmp64k::CBmp64k(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, CFile::modeRead, nullptr)) {
        FatalLoadError(fname);
    }

    BITMAPFILEHEADER bfh = {};
    BITMAPINFOHEADER bih = {};
    f.Read(&bfh, sizeof(bfh));
    f.Read(&bih, sizeof(bih));

    int32_t w = bih.biWidth;
    int32_t h = bih.biHeight;
    this->data_size = static_cast<uint32_t>(w * h * 2 + 8);
    this->pdata = static_cast<uint8_t*>(malloc(this->data_size));
    this->palette_data = nullptr;

    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    hdr[0] = w;
    hdr[1] = h;

    uint16_t* dst = reinterpret_cast<uint16_t*>(this->pdata + 8);
    this->frames = static_cast<void**>(malloc(sizeof(void*)));
    this->frames[0] = dst;

    uint8_t* tmp = reinterpret_cast<uint8_t*>(g_ScratchRow);
    int32_t rem = w * h * 3;
    while (rem > 0) {
        int32_t chunk = (rem > 0x16800) ? 0x16800 : rem;
        f.Read(tmp, static_cast<UINT>(chunk));
        int32_t pixels = chunk / 3;
        const uint8_t* p = tmp;
        for (int32_t i = 0; i < pixels; i++) {
            uint8_t b = p[0];
            uint8_t g = p[1];
            uint8_t r = p[2];
            p += 3;
            *dst++ = MakeRgb16(r, g, b);
        }
        rem -= chunk;
    }

    f.Close();
}

// editor: 403c90
CBmp64k::CBmp64k(int32_t w, int32_t h) {
    this->pdata = static_cast<uint8_t*>(malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * 2 + 8));
    this->palette_data = nullptr;

    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    hdr[0] = w;
    hdr[1] = h;

    this->frames = static_cast<void**>(malloc(sizeof(void*)));
    this->frames[0] = this->pdata + 8;
}

// editor: 4040f0
CBmp64k::~CBmp64k() {}

// editor: 403cf0
void CBmp64k::FlipVertical() {
    int32_t w = this->GetWidth(0);
    int32_t h = this->GetHeight(0);
    size_t row_bytes = static_cast<size_t>(w) * 2;
    uint8_t* base = this->pdata + 8;

    for (int32_t y = 0; y < h / 2; y++) {
        uint8_t* top = base + y * row_bytes;
        uint8_t* bot = base + (h - y - 1) * row_bytes;
        memcpy(g_ScratchRow, top, row_bytes);
        memcpy(top, bot, row_bytes);
        memcpy(bot, g_ScratchRow, row_bytes);
    }
}

// editor: 403e10
void CBmp64k::Draw(int32_t x, int32_t y, int32_t, int32_t, int32_t) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp64k(x, y, 0, 0, hdr[0], hdr[1], reinterpret_cast<const uint16_t*>(hdr + 2), hdr[0], hdr[1]);
}

// editor: 403e40
void CBmp64k::DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp64k(x, y, l, t, r, b, reinterpret_cast<const uint16_t*>(hdr + 2), hdr[0], hdr[1]);
}

// editor: 403e80
void CBmp64k::DrawSubRectMasked(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp64kMasked(x, y, l, t, r, b, reinterpret_cast<const uint16_t*>(hdr + 2), hdr[0], hdr[1]);
}

// editor: 403ec0
void CBmp64k::DrawSubRectAdd(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}

// editor: 403ed0
void CBmp64k::Dump(CDumpContext& dc) const {
    dc << "Bitmap(64k colors)";
}

// editor: 404330
int32_t CBmp64k::GetWidth(int32_t) {
    return *reinterpret_cast<int32_t*>(this->pdata);
}

// editor: 403ef0
int32_t CBmp64k::GetHeight(int32_t) {
    return *(reinterpret_cast<int32_t*>(this->pdata) + 1);
}

// ---------------- CBmp256 ----------------

// editor: 403f00
CBmp256::CBmp256(const char* fname) {
    ResArchiveFile f;
    if (!f.Open(fname, CFile::modeRead, nullptr)) {
        FatalLoadError(fname);
    }

    BITMAPFILEHEADER bfh = {};
    BITMAPINFOHEADER bih = {};
    f.Read(&bfh, sizeof(bfh));
    f.Read(&bih, sizeof(bih));

    int32_t w = bih.biWidth;
    int32_t h = bih.biHeight;
    f.Seek(sizeof(BITMAPFILEHEADER) + bih.biSize, CFile::begin);

    this->data_size = static_cast<uint32_t>(w * h + 0x408);
    this->pdata = static_cast<uint8_t*>(malloc(this->data_size));
    this->palette_data = this->pdata + w * h + 8;
    memset(this->palette_data, 0, 0x400);

    uint32_t pal_count = (bih.biClrUsed != 0) ? bih.biClrUsed : 256u;
    f.Read(this->palette_data, pal_count * 4u);

    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    hdr[0] = w;
    hdr[1] = h;

    f.Seek(bfh.bfOffBits, CFile::begin);
    f.Read(this->pdata + 8, static_cast<UINT>(w * h));
    this->FlipVertical();
    f.Close();

    this->frames = static_cast<void**>(malloc(sizeof(void*)));
    this->frames[0] = this->pdata + 8;
}

// editor: 4040f0
CBmp256::~CBmp256() {}

// editor: 4040e0
int32_t CBmp256::GetPixelSize() {
    return 1;
}

// editor: 404110
void CBmp256::FlipVertical() {
    int32_t w = this->GetWidth(0);
    int32_t h = this->GetHeight(0);
    size_t row_bytes = static_cast<size_t>(w);
    uint8_t* base = this->pdata + 8;

    for (int32_t y = 0; y < h / 2; y++) {
        uint8_t* top = base + y * row_bytes;
        uint8_t* bot = base + (h - y - 1) * row_bytes;
        memcpy(g_ScratchRow, top, row_bytes);
        memcpy(top, bot, row_bytes);
        memcpy(bot, g_ScratchRow, row_bytes);
    }
}

// editor: 404230
void CBmp256::DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int32_t palid) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp256(x, y, l, t, r, b, reinterpret_cast<const uint8_t*>(hdr + 2), hdr[0], hdr[1], this->palette.colors + palid * 256);
}

// editor: 404280
void CBmp256::Draw(int32_t x, int32_t y, int32_t, int32_t palid, int32_t) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp256(x, y, 0, 0, hdr[0], hdr[1], reinterpret_cast<const uint8_t*>(hdr + 2), hdr[0], hdr[1], this->palette.colors + palid * 256);
}

// editor: 4042c0
void CBmp256::DrawSubRectAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int32_t palid) {
    int32_t* hdr = reinterpret_cast<int32_t*>(this->pdata);
    BlitBmp256Add(x, y, l, t, r, b, reinterpret_cast<const uint8_t*>(hdr + 2), hdr[0], hdr[1], this->palette.colors + palid * 256);
}

// editor: 404310
void CBmp256::Dump(CDumpContext& dc) const {
    dc << "Bitmap(256 colors) ";
}

// editor: 404330
int32_t CBmp256::GetWidth(int32_t) {
    return *reinterpret_cast<int32_t*>(this->pdata);
}

// editor: 403ef0
int32_t CBmp256::GetHeight(int32_t) {
    return *(reinterpret_cast<int32_t*>(this->pdata) + 1);
}

// ---------------- CA16 ----------------

// editor: 404340
CA16::CA16(const char* fname) : CSprite256(fname) {}

// editor: 4040f0
CA16::~CA16() {}

// editor: 404360
void CA16::Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) {
    EditorSpriteFrame* f = static_cast<EditorSpriteFrame*>(this->frames[frame]);
    const uint16_t* pal = (palid == 0) ? this->palette.colors : reinterpret_cast<const uint16_t*>(static_cast<uintptr_t>(palid));
    if (flip == 0) {
        BlitRle16(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), reinterpret_cast<const uint16_t*>(f->data), pal);
    } else {
        BlitRle16FlipX(x, y, static_cast<int32_t>(f->width), static_cast<int32_t>(f->height), reinterpret_cast<const uint16_t*>(f->data), pal);
    }
}

// ---------------- Fonts ----------------

// editor: 408e50
CGameFont::~CGameFont() {
    free(this->char_widths);
    if (this->bitmap != nullptr) {
        delete this->bitmap;
    }
}

// editor: 402fe0
void CGameFont::DrawTxt(int32_t, int32_t, const char*, uint32_t, uint16_t*) {}

// editor: 40a4b0
uint16_t* CGameFont::GetShadowColors() {
    return nullptr;
}

// editor: 408eb0
int32_t CGameFont::GetStrWidth(const char* str) {
    int32_t width = 0;
    int32_t len = static_cast<int32_t>(strlen(str));
    for (int32_t i = 0; i < len; i++) {
        uint8_t ch = static_cast<uint8_t>(str[i]);
        if (ch == '~') {
            if (str[i + 1] == '~') {
                i++;
                width += this->char_widths[0x5E] + this->space;
            }
        } else {
            uint8_t idx = static_cast<uint8_t>(DecodeFontChar(ch) - 0x20);
            width += this->char_widths[idx] + this->space;
            if (idx == 0) {
                width += this->bitmap->GetHeight(0) / 2;
            }
        }
    }
    return width;
}

// editor: 408f60
void CGameFont::DrawTextWithShadow(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors, int32_t shadow_dxy) {
    this->DrawTxt(x + shadow_dxy, y + shadow_dxy, txt, align, this->GetShadowColors());
    this->DrawTxt(x, y, txt, align, colors);
}

// editor: 408fb0
CSpriteFont16::CSpriteFont16(const char* fname, int32_t space_px) {
    char buf[256];
    strcpy(buf, fname);
    strcat(buf, ".16");
    this->bitmap = new CSprite16(buf);

    strcpy(buf, fname);
    strcat(buf, ".dat");
    ResArchiveFile f;
    f.Open(buf, CFile::modeRead, nullptr);
    size_t sz = static_cast<size_t>(f.GetLength());
    this->char_widths = static_cast<int32_t*>(malloc(sz));
    f.Read(this->char_widths, static_cast<UINT>(sz));
    f.Close();

    this->space = space_px;
}

// editor: 409180
CSpriteFont16::~CSpriteFont16() {}

// editor: 4091e0
void CSpriteFont16::DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors) {
    if ((align & ALIGN_RIGHT) != 0) {
        x -= this->GetStrWidth(txt);
    }
    if ((align & ALIGN_HCENTER) != 0) {
        x -= this->GetStrWidth(txt) / 2;
    }
    if ((align & ALIGN_BOTTOM) != 0) {
        y -= this->bitmap->GetWidth(0);
    }
    if ((align & ALIGN_VCENTER) != 0) {
        y -= this->bitmap->GetWidth(0) / 2;
    }

    int32_t len = static_cast<int32_t>(strlen(txt));
    for (int32_t i = 0; i < len; i++) {
        uint8_t ch1 = static_cast<uint8_t>(DecodeFontChar(static_cast<uint8_t>(txt[i])) - 0x20);
        uint8_t ch2 = static_cast<uint8_t>(DecodeFontChar(static_cast<uint8_t>(txt[i + 1])) - 0x20);

        if (ch1 == 0x5E && ch2 != 0x5E) {
            int32_t h = this->bitmap->GetHeight(0);
            DrawLine16(x, y + h, x + this->char_widths[ch2], y + h, colors[15]);
        } else {
            if (ch1 == 0) {
                x += this->bitmap->GetHeight(0) / 2;
            } else {
                static_cast<CSprite16*>(this->bitmap)->DrawRle4(x, y, ch1, colors, 0);
            }
            x += this->char_widths[ch1] + this->space;
            if (ch1 == 0x5E && ch2 == 0x5E) {
                i++;
            }
        }
    }
}

// editor: 4093a0
uint16_t* CSpriteFont16::GetShadowColors() {
    return clrsh_Black;
}

// editor: 4093b0
CSpriteFont16a::CSpriteFont16a(const char* fname, int32_t space_px) {
    char buf[256];
    strcpy(buf, fname);
    strcat(buf, ".16a");
    this->bitmap = new CA16(buf);

    strcpy(buf, fname);
    strcat(buf, ".dat");
    ResArchiveFile f;
    f.Open(buf, CFile::modeRead, nullptr);
    size_t sz = static_cast<size_t>(f.GetLength());
    this->char_widths = static_cast<int32_t*>(malloc(sz));
    f.Read(this->char_widths, static_cast<UINT>(sz));
    f.Close();

    this->space = space_px;
    this->bitmap->ResetPalette(16, 4, 0);
}

// editor: 409590
CSpriteFont16a::~CSpriteFont16a() {}

// editor: 4095f0
void CSpriteFont16a::DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors) {
    if ((align & ALIGN_RIGHT) != 0) {
        x -= this->GetStrWidth(txt);
    }
    if ((align & ALIGN_HCENTER) != 0) {
        x -= this->GetStrWidth(txt) / 2;
    }
    if ((align & ALIGN_BOTTOM) != 0) {
        y -= this->bitmap->GetWidth(0);
    }
    if ((align & ALIGN_VCENTER) != 0) {
        y -= this->bitmap->GetWidth(0) / 2;
    }

    int32_t len = static_cast<int32_t>(strlen(txt));
    for (int32_t i = 0; i < len; i++) {
        uint8_t ch = static_cast<uint8_t>(DecodeFontChar(static_cast<uint8_t>(txt[i])) - 0x20);
        if (ch == 0) {
            x += this->bitmap->GetHeight(0) / 2;
        } else {
            this->bitmap->Draw(x, y, ch, static_cast<int32_t>(reinterpret_cast<uintptr_t>(colors)), 0);
        }
        x += this->char_widths[ch] + this->space;
    }
}

// editor: 409700
uint16_t* CSpriteFont16a::GetShadowColors() {
    return g_pal_black->colors;
}

// editor: 409710
void InitFontColors() {
    uint16_t black = MakeRgb16(8, 8, 8);
    for (int32_t i = 0; i < 16; i++) {
        clrsh_Black[i] = black;
        clrsh_ShockingBlack[i] = MakeRgb16(static_cast<uint8_t>(i * 0x11), static_cast<uint8_t>(i * 0x11), static_cast<uint8_t>(i * 0x11));
        clrsh_TechBlack[i] = MakeRgb16(static_cast<uint8_t>(i * 0x0E), static_cast<uint8_t>(i * 0x0E), static_cast<uint8_t>(i * 0x0E));
        clrsh_DullGold[i] = MakeRgb16(static_cast<uint8_t>((i * 0xB9) / 15), static_cast<uint8_t>((i * 0x9F) / 15), static_cast<uint8_t>((i * 0x49) / 15));
        clrsh_Oxley[i] = MakeRgb16(static_cast<uint8_t>((i * 0x6B) / 15), static_cast<uint8_t>((i * 0x9A) / 15), static_cast<uint8_t>((i * 0x78) / 15));
        clrsh_GoldenFizz[i] = MakeRgb16(static_cast<uint8_t>((i * 0xFF) / 15), static_cast<uint8_t>((i * 0xFF) / 15), static_cast<uint8_t>((i * 0x40) / 15));
        clrsh_CoralRed[i] = MakeRgb16(static_cast<uint8_t>((i * 0xFF) / 15), static_cast<uint8_t>((i * 0x40) / 15), static_cast<uint8_t>((i * 0x40) / 15));
        clrsh_ScreaminGreen[i] = MakeRgb16(static_cast<uint8_t>((i * 0x40) / 15), static_cast<uint8_t>((i * 0xFF) / 15), static_cast<uint8_t>((i * 0x40) / 15));
        clrsh_LuxorGold[i] = MakeRgb16(static_cast<uint8_t>((i * 0xA0) / 15), static_cast<uint8_t>((i * 0x78) / 15), static_cast<uint8_t>((i * 0x32) / 15));
        clrsh_Cumin[i] = MakeRgb16(static_cast<uint8_t>((i * 0x8B) / 15), static_cast<uint8_t>((i * 0x41) / 15), static_cast<uint8_t>((i * 0x20) / 15));
        clrsh_CharlieBrown[i] = MakeRgb16(static_cast<uint8_t>((i * 0x96) / 15), static_cast<uint8_t>((i * 0x5A) / 15), 0);
        clrsh_CreteToRed[i] = MakeRgb16(static_cast<uint8_t>(0x8D - (i * 0x3D) / 15), static_cast<uint8_t>((i * 0x7E) / 15), static_cast<uint8_t>((i * 0x31) / 15));
        clrsh_ScreamGreenToRed[i] = MakeRgb16(static_cast<uint8_t>(0xFF - (i * 0xAF) / 15), static_cast<uint8_t>((i * 0xFC) / 15), static_cast<uint8_t>((i * 0x62) / 15));
    }

    for (int32_t i = 0; i < 256; i++) {
        g_pal_rgb_black[i].rgbRed = 0;
        g_pal_rgb_black[i].rgbGreen = 0;
        g_pal_rgb_black[i].rgbBlue = 0;

        g_pal_rgb_gold[i].rgbRed = static_cast<BYTE>((i * 0xB9) / 255);
        g_pal_rgb_gold[i].rgbGreen = static_cast<BYTE>((i * 0x9F) / 255);
        g_pal_rgb_gold[i].rgbBlue = static_cast<BYTE>((i * 0x49) / 255);

        g_pal_rgb_paris_daisy[i].rgbRed = static_cast<BYTE>((i * 0xFF) / 255);
        g_pal_rgb_paris_daisy[i].rgbGreen = static_cast<BYTE>((i * 0xFF) / 255);
        g_pal_rgb_paris_daisy[i].rgbBlue = static_cast<BYTE>((i * 0x74) / 255);

        g_pal_rgb_brown_derby[i].rgbRed = static_cast<BYTE>((i * 0x41) / 255);
        g_pal_rgb_brown_derby[i].rgbGreen = static_cast<BYTE>((i * 0x2F) / 255);
        g_pal_rgb_brown_derby[i].rgbBlue = static_cast<BYTE>((i * 0x14) / 255);

        g_pal_rgb_tawny_port[i].rgbRed = static_cast<BYTE>((i * 0x65) / 255);
        g_pal_rgb_tawny_port[i].rgbGreen = static_cast<BYTE>((i * 0x27) / 255);
        g_pal_rgb_tawny_port[i].rgbBlue = static_cast<BYTE>((i * 0x3D) / 255);
    }

    g_pal_gold = new CGamePalette();
    g_pal_gold->SetPalette(g_pal_rgb_gold, 16, 4, 0);

    g_pal_paris_daisy = new CGamePalette();
    g_pal_paris_daisy->SetPalette(g_pal_rgb_paris_daisy, 16, 4, 0);

    g_pal_black = new CGamePalette();
    g_pal_black->SetPalette(g_pal_rgb_black, 16, 4, 0);

    g_pal_brown_derby = new CGamePalette();
    g_pal_brown_derby->SetPalette(g_pal_rgb_brown_derby, 16, 4, 0);

    g_pal_tawny_port = new CGamePalette();
    g_pal_tawny_port->SetPalette(g_pal_rgb_tawny_port, 16, 4, 0);
}

// editor: 40a150
void LoadFonts() {
    g_font1 = new CSpriteFont16("graphics\\font1\\font1", 2);
    g_font2 = new CSpriteFont16("graphics\\font2\\font2", 2);
    g_font3 = new CSpriteFont16("graphics\\font3\\font3", 2);
    g_font4 = new CSpriteFont16a("graphics\\font4\\font4", 2);
}

// editor: 40a270
void FreeFonts() {
    delete g_font1;
    delete g_font2;
    delete g_font3;
    delete g_font4;
    delete g_pal_paris_daisy;
    delete g_pal_gold;
    delete g_pal_black;
    delete g_pal_brown_derby;
    delete g_pal_tawny_port;
}
