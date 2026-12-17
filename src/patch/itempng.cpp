// Tangar PNG item/character sprite replacements, ported from a2mgr
// itempng.cpp. Draw/DrawIndexMask carry over the manager's IImage_Display /
// IImage_CopyTo logic (only full-size 160x240 portraits render; all draw
// parameters are ignored — the image always blits at the origin of the
// currently selected draw bitmap).

#include "itempng.h"

#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace {
std::map<std::string, std::unique_ptr<PatchPngSprite>> g_item_png_cache;
} // namespace

PatchPngSprite::PatchPngSprite(PatchImage* image)
    : CSprite256() {
    this->image = image;
}

PatchPngSprite::~PatchPngSprite() {
    delete this->image;
    this->image = nullptr;
}

void PatchPngSprite::Draw(int32_t x, int32_t y, int frame, int palid, int mode) {
    (void)x;
    (void)y;
    (void)frame;
    (void)palid;
    (void)mode;

    if (this->image == nullptr || this->image->GetPixels() == nullptr ||
        this->image->GetWidth() != 160 || this->image->GetHeight() != 240) {
        return;
    }
    if (g_selDrawBitmap.lpSurface == nullptr || g_selDrawBitmap.lPitch <= 0 ||
        g_selDrawBitmap.dwWidth == 0 || g_selDrawBitmap.dwHeight == 0) {
        return;
    }

    uint32_t max_w = (g_selDrawBitmap.dwWidth < 160u) ? (uint32_t)g_selDrawBitmap.dwWidth : 160u;
    uint32_t pitch_px = (uint32_t)(g_selDrawBitmap.lPitch / 2);
    if (max_w > pitch_px) {
        max_w = pitch_px;
    }
    uint32_t max_h = (g_selDrawBitmap.dwHeight < 240u) ? (uint32_t)g_selDrawBitmap.dwHeight : 240u;

    uint8_t* dst_base = (uint8_t*)g_selDrawBitmap.lpSurface;
    uint32_t* px = this->image->GetPixels();
    for (uint32_t row = 0; row < max_h; row++) {
        uint16_t* dst_row = (uint16_t*)(dst_base + (size_t)row * g_selDrawBitmap.lPitch);
        const uint32_t* src_row = px + (size_t)row * 160;
        for (uint32_t col = 0; col < max_w; col++) {
            uint32_t src_color = src_row[col];
            // lodepng byte order R,G,B,A packed little-endian: A<<24|B<<16|G<<8|R.
            uint8_t src_r = (src_color & 0x000000FF) >> 3;
            uint8_t src_g = (src_color & 0x0000FF00) >> 10;
            uint8_t src_b = (src_color & 0x00FF0000) >> 19;
            uint8_t src_a = (src_color & 0xFF000000) >> 24;

            if (src_a < 1) {
                continue;
            }

            uint16_t dst_color = dst_row[col];
            uint8_t dst_r = (dst_color & 0xF800) >> 11;
            uint8_t dst_g = (dst_color & 0x07E0) >> 5;
            uint8_t dst_b = (dst_color & 0x001F);
            // max for blue&red = 31.0
            // max for green = 63.0

            uint8_t out_r;
            uint8_t out_g;
            uint8_t out_b;

            if (src_a != 255) {
                double alpha = (double)src_a / 255.0;
                double Fout_r = (src_r * alpha) + (dst_r * (1.0 - alpha));
                double Fout_g = (src_g * alpha) + (dst_g * (1.0 - alpha));
                double Fout_b = (src_b * alpha) + (dst_b * (1.0 - alpha));

                // Unlike PatchImage::DisplayEx, the manager clamps to >= 1 here so
                // a blended pixel can never become color 0 (transparent).
                out_r = max(min((uint8_t)Fout_r, 0x1F), 1);
                out_g = max(min((uint8_t)Fout_g, 0x3F), 1);
                out_b = max(min((uint8_t)Fout_b, 0x1F), 1);
            } else {
                out_r = max(src_r, 1);
                out_g = max(src_g, 1);
                out_b = max(src_b, 1);
            }

            dst_color = ((uint16_t)(out_r & 0x1F) << 11);
            dst_color |= ((uint16_t)(out_g & 0x3F) << 5);
            dst_color |= out_b;
            dst_row[col] = dst_color;
        }
    }
}

void PatchPngSprite::DrawIndexMask(int32_t x, int32_t y, int frame, uint32_t mv) {
    (void)x;
    (void)y;
    (void)frame;

    if (this->image == nullptr || this->image->GetPixels() == nullptr ||
        this->image->GetWidth() != 160 || this->image->GetHeight() != 240) {
        return;
    }
    if (g_selDrawBitmap.lpSurface == nullptr || g_selDrawBitmap.lPitch <= 0 ||
        g_selDrawBitmap.dwWidth == 0 || g_selDrawBitmap.dwHeight == 0) {
        return;
    }

    uint32_t max_w = (g_selDrawBitmap.dwWidth < 160u) ? (uint32_t)g_selDrawBitmap.dwWidth : 160u;
    if (max_w > (uint32_t)g_selDrawBitmap.lPitch) {
        max_w = (uint32_t)g_selDrawBitmap.lPitch;
    }
    uint32_t max_h = (g_selDrawBitmap.dwHeight < 240u) ? (uint32_t)g_selDrawBitmap.dwHeight : 240u;

    uint8_t* dst_base = (uint8_t*)g_selDrawBitmap.lpSurface;
    uint32_t* px = this->image->GetPixels();
    for (uint32_t row = 0; row < max_h; row++) {
        uint8_t* dst_row = dst_base + (size_t)row * g_selDrawBitmap.lPitch;
        const uint32_t* src_row = px + (size_t)row * 160;
        for (uint32_t col = 0; col < max_w; col++) {
            uint32_t src_color = src_row[col];
            uint8_t src_a = (src_color & 0xFF000000) >> 24;

            if (src_a < 127) {
                continue;
            }

            dst_row[col] = (uint8_t)mv;
        }
    }
}

CSprite256* TangarLoadItemSprite(const char* retail_256_path) {
    std::string png_path = std::string("data\\") + retail_256_path;
    size_t dot = png_path.rfind('.');
    if (dot == std::string::npos) {
        return nullptr;
    }
    png_path.replace(dot, std::string::npos, ".png");

    auto it = g_item_png_cache.find(png_path);
    if (it != g_item_png_cache.end()) {
        return it->second.get();
    }

    FILE* fil = nullptr;
    if (fopen_s(&fil, png_path.c_str(), "rb") != 0) {
        g_item_png_cache.emplace(png_path, nullptr);
        return nullptr;
    }
    fclose(fil);

    auto sprite = std::make_unique<PatchPngSprite>(new PatchImage(png_path.c_str()));
    CSprite256* raw = sprite.get();
    g_item_png_cache.emplace(png_path, std::move(sprite));
    return raw;
}

void TangarFreeItemSprites() {
    g_item_png_cache.clear();
}
