// Tangar PNG item/character sprite replacements, ported from a2mgr
// itempng.cpp. Draw/DrawIndexMask carry over the manager's IImage_Display /
// IImage_CopyTo logic (only full-size 160x240 portraits render; all draw
// parameters are ignored — the image always blits at the origin of the
// currently selected draw bitmap).

#include "itempng.h"
#include "core/fs_util.h"
#include "core/gfx_blit.h"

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
            // Clamp channels >= 1 so a blended pixel can never become color 0 (transparent).
            gfx_blit::BlendRgbaOverRgb565(dst_row[col], src_row[col], false, true);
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

    std::string resolved = FsResolvePath(png_path);
    FILE* fil = fopen(resolved.c_str(), "rb");
    if (fil == nullptr) {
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
