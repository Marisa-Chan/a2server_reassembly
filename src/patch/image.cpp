// Tangar patch image loader, ported from a2mgr Image.cpp. Decode via
// lodepng (PNG) and a built-in BMP reader instead of SDL_image; everything
// else (blending, clipping, fatal-error handling) is behavior-identical.

#include "image.h"


#include <cstring>

#include "../game_app.h"
#include "../gfx.h"
#include "core/fs_util.h"
#include "core/gfx_blit.h"
#include "../gfx_render_pipeline.h"
#include "../gfx_sprite_gl3.h"
#include "lodepng.h"
#include "../sdl_platform.h"
#include "../server.h"
#include "crash_filter.h"

// Manager: MessageBoxA(GetHWND(), ...) + abort().
static void TangarImageFatal(const char* filename) {
    char msg[512];
    snprintf(msg, sizeof(msg), "FATAL ERROR: can't load %s", filename);
    tangar_crash::WriteDiagnostic(msg);
    SdlPlatformShowMessageBox("Allods2", msg, MB_ICONWARNING | MB_OK);
    std::abort();
}

PatchImage::PatchImage(const char* filename) {
    this->myPixels = nullptr;
    this->myWidth = 0;
    this->myHeight = 0;

    std::string resolved = FsResolvePath(filename);
    FILE* fil = fopen(resolved.c_str(), "rb");
    if (fil == nullptr) {
        TangarImageFatal(filename);
        return;
    }
    fseek(fil, 0, SEEK_END);
    long length = ftell(fil);
    fseek(fil, 0, SEEK_SET);
    if (length <= 0) {
        fclose(fil);
        TangarImageFatal(filename);
        return;
    }

    uint8_t* buffer = new uint8_t[length];
    memset(buffer, 0, length);
    size_t count_read = fread(buffer, 1, length, fil);
    fclose(fil);
    (void)count_read;

    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t* decoded = nullptr;
    bool ok = false;

    if (length >= 8 && buffer[0] == 0x89 && buffer[1] == 'P' && buffer[2] == 'N' && buffer[3] == 'G') {
        // lodepng_decode32 outputs R,G,B,A bytes per pixel, which is exactly
        // the layout this class expects (0xAABBGGRR little-endian dwords).
        ok = (lodepng_decode32(&decoded, &width, &height, buffer, length) == 0);
    } else if (length >= 54 && buffer[0] == 'B' && buffer[1] == 'M') {
        // Uncompressed bottom-up 24/32-bit BMP, expanded to opaque RGBA.
        uint32_t data_offset = buffer[10] | (buffer[11] << 8) | (buffer[12] << 16) | ((uint32_t)buffer[13] << 24);
        uint32_t header_size = buffer[14] | (buffer[15] << 8) | (buffer[16] << 16) | ((uint32_t)buffer[17] << 24);
        int32_t bmp_w = buffer[18] | (buffer[19] << 8) | (buffer[20] << 16) | ((int32_t)((uint32_t)buffer[21] << 24));
        int32_t bmp_h = buffer[22] | (buffer[23] << 8) | (buffer[24] << 16) | ((int32_t)((uint32_t)buffer[25] << 24));
        uint16_t bpp = buffer[28] | ((uint16_t)buffer[29] << 8);
        uint32_t compression = buffer[30] | (buffer[31] << 8) | (buffer[32] << 16) | ((uint32_t)buffer[33] << 24);

        if (header_size >= 40 && bmp_w > 0 && bmp_h > 0 && compression == 0 && (bpp == 24 || bpp == 32) &&
            (uint64_t)bmp_w * (uint64_t)bmp_h <= 16777216u) {
            uint64_t src_stride = (((uint64_t)bmp_w * bpp) / 8u + 3u) & ~3ull;
            if ((uint64_t)data_offset + src_stride * (uint64_t)bmp_h <= (uint64_t)length) {
                width = (uint32_t)bmp_w;
                height = (uint32_t)bmp_h;
                decoded = (uint8_t*)malloc((size_t)width * height * 4);
                if (decoded != nullptr) {
                    ok = true;
                    for (uint32_t y = 0; y < height; y++) {
                        const uint8_t* src_row = buffer + data_offset + (size_t)(height - 1 - y) * src_stride;
                        uint8_t* dst_row = decoded + (size_t)y * width * 4;
                        for (uint32_t x = 0; x < width; x++) {
                            dst_row[x * 4 + 0] = src_row[x * (bpp / 8) + 2]; // R
                            dst_row[x * 4 + 1] = src_row[x * (bpp / 8) + 1]; // G
                            dst_row[x * 4 + 2] = src_row[x * (bpp / 8) + 0]; // B
                            dst_row[x * 4 + 3] = 0xFF;                       // A (BMP has no alpha)
                        }
                    }
                }
            }
        }
    }

    delete[] buffer;

    if (!ok || decoded == nullptr || width == 0 || height == 0) {
        free(decoded);
        TangarImageFatal(filename);
        return;
    }

    this->myWidth = width;
    this->myHeight = height;
    this->myPixels = new uint32_t[(size_t)width * height];
    memcpy(this->myPixels, decoded, (size_t)width * height * 4);
    free(decoded);
}

PatchImage::~PatchImage() {
    if (this->myPixels) {
        delete[] this->myPixels;
    }
    this->myPixels = nullptr;
    this->myWidth = 0;
    this->myHeight = 0;
}

void PatchImage::Display(int16_t x, int16_t y) {
    this->DisplayEx(x, y, 0, 0, (int16_t)this->myWidth, (int16_t)this->myHeight, false);
}

void PatchImage::DisplayEx(int16_t x, int16_t y, int16_t inX, int16_t inY, int16_t w, int16_t h, bool no_alpha) {
    if (this->myPixels == nullptr || g_IsServer != 0) {
        return;
    }

    int32_t dx = x;
    int32_t dy = y;
    int32_t sx = inX;
    int32_t sy = inY;
    int32_t cw = w;
    int32_t ch = h;

    if (dx < 0) {
        sx -= dx;
        cw += dx;
        dx = 0;
    }
    if (dy < 0) {
        sy -= dy;
        ch += dy;
        dy = 0;
    }
    if (sx < 0) {
        dx -= sx;
        cw += sx;
        sx = 0;
    }
    if (sy < 0) {
        dy -= sy;
        ch += sy;
        sy = 0;
    }
    if (cw <= 0 || ch <= 0) {
        return;
    }

    if (sx >= (int32_t)this->myWidth || sy >= (int32_t)this->myHeight) {
        return;
    }
    if (sx + cw > (int32_t)this->myWidth) {
        cw = (int32_t)this->myWidth - sx;
    }
    if (sy + ch > (int32_t)this->myHeight) {
        ch = (int32_t)this->myHeight - sy;
    }

    const Rect& pRect = g_ScreenSize;
    if (dx >= pRect.right || dy >= pRect.bottom) {
        return;
    }
    if (dx + cw > pRect.right) {
        cw = pRect.right - dx;
    }
    if (dy + ch > pRect.bottom) {
        ch = pRect.bottom - dy;
    }
    if (cw <= 0 || ch <= 0) {
        return;
    }

    // GPU/CPU-паритет: на GPU back-буфер не композитится презентером, поэтому
    // сырые RGBA-пиксели рисуются текстурой в GUI-FBO (альфа-блендинг); на CPU —
    // как прежде: альфа-блендинг в back surface.
    if (GetRenderPipeline()->IsGpu()) {
        GetSpriteGL3().DrawRgbaBuffer(this->myPixels, (int32_t)this->myWidth, (int32_t)this->myHeight,
                                      dx, dy, sx, sy, cw, ch, no_alpha);
        return;
    }

    if (g_selDrawBitmap.lpSurface == nullptr || g_selDrawBitmap.lPitch <= 0 || g_selDrawBitmap.dwHeight == 0) {
        return;
    }

    uint16_t* pPixels = (uint16_t*)g_selDrawBitmap.lpSurface;
    uint32_t pPitch = g_selDrawBitmap.lPitch;
    int32_t pTotalWidth = pPitch / 2;
    int32_t surf_w = (g_selDrawBitmap.dwWidth > 0 && (int32_t)g_selDrawBitmap.dwWidth < pTotalWidth)
        ? (int32_t)g_selDrawBitmap.dwWidth
        : pTotalWidth;
    int32_t surf_h = (int32_t)g_selDrawBitmap.dwHeight;

    int32_t max_right = (pRect.right < surf_w) ? pRect.right : surf_w;
    int32_t max_bottom = (pRect.bottom < surf_h) ? pRect.bottom : surf_h;
    if (dx >= max_right || dy >= max_bottom) {
        return;
    }
    if (dx + cw > max_right) {
        cw = max_right - dx;
    }
    if (dy + ch > max_bottom) {
        ch = max_bottom - dy;
    }
    if (cw <= 0 || ch <= 0) {
        return;
    }

    int32_t inBorderLeft = dx;
    int32_t inBorderRight = pTotalWidth - (cw + inBorderLeft);
    if (inBorderLeft < 0 || inBorderRight < 0) {
        return;
    }

    int32_t rBorderLeft = sx;
    int32_t rBorderRight = (int32_t)this->myWidth - (cw + rBorderLeft);
    uint32_t* rPixels = this->myPixels;

    pPixels += (size_t)dy * pTotalWidth;
    rPixels += (size_t)sy * this->myWidth;
    for (int32_t row = 0; row < ch; row++) {
        rPixels += rBorderLeft;
        pPixels += inBorderLeft;
        for (int32_t col = 0; col < cw; col++) {
            gfx_blit::BlendRgbaOverRgb565(*pPixels++, *rPixels++, no_alpha, false);
        }
        rPixels += rBorderRight;
        pPixels += inBorderRight;
    }
}

uint32_t* PatchImage::GetPixels() {
    return this->myPixels;
}

uint32_t PatchImage::GetWidth() {
    return this->myWidth;
}

uint32_t PatchImage::GetHeight() {
    return this->myHeight;
}
