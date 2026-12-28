// Tangar custom main menu, ported from a2mgr menu.cpp. The patched menu
// replaces the retail eight-button menu with a menunew.png background,
// three custom buttons (Play / Authors / Quit) drawn over the inn button
// art (dispatching through retail button codes 5 / 3 / 7), and the golden
// Rage of Mages amulet medallion on the right edge opening Settings (code 8).

#include "menu.h"

#include <cstdio>

#include "core/fs_util.h"
#include "core/gfx_blit.h"

#include "../vis_menu.h"
#include "../gfx.h"
#include "../gfx_terrain_gl3.h"
#include "../gfx_render_pipeline.h"
#include "../sound.h"
#include "client_config.h"
#include "image.h"
#include "menu_avatars.h"

namespace tangar_menu {

static constexpr int32_t kMenuButtonCount = 3;
static constexpr int32_t kAmuletSlot = 3; // hover/click slot id for the golden medallion

// Exact scanline spans of the golden amulet hotspot from Rage of Mages
// graphics\interface\chrgen\precreate\mask.bmp (mask value 0xA0, y = 133..327).
static constexpr int32_t kAmuletMinY = 133;
static constexpr int32_t kAmuletMaxY = 327;
static constexpr int32_t kAmuletDrawX = 528;
static constexpr int32_t kAmuletDrawY = 140;

struct AmuletSpan {
    uint16_t left;
    uint16_t right;
};

static const AmuletSpan kAmuletSpans[kAmuletMaxY - kAmuletMinY + 1] = {
    {598,623}, {596,632}, {595,634}, {592,636}, {587,637}, {585,638}, {583,639}, {580,639},
    {575,639}, {573,639}, {572,639}, {570,639}, {568,639}, {567,639}, {566,639}, {565,639},
    {564,639}, {562,639}, {561,639}, {560,639}, {559,639}, {559,639}, {558,639}, {558,639},
    {557,639}, {557,639}, {556,639}, {556,639}, {556,639}, {555,639}, {555,639}, {554,639},
    {554,639}, {553,639}, {553,639}, {552,639}, {551,639}, {550,639}, {550,639}, {549,639},
    {549,639}, {548,639}, {546,639}, {545,639}, {545,639}, {544,639}, {544,639}, {544,639},
    {543,639}, {543,639}, {542,639}, {542,639}, {542,639}, {540,639}, {538,639}, {537,639},
    {537,639}, {536,639}, {536,639}, {536,639}, {536,639}, {536,639}, {536,639}, {536,639},
    {536,639}, {536,639}, {536,639}, {536,639}, {536,639}, {537,639}, {537,639}, {538,639},
    {538,639}, {539,639}, {539,639}, {539,639}, {540,639}, {540,639}, {540,639}, {540,639},
    {540,639}, {541,639}, {541,639}, {541,639}, {542,639}, {542,639}, {543,639}, {543,639},
    {543,639}, {543,639}, {543,639}, {544,639}, {544,639}, {545,639}, {545,639}, {546,639},
    {548,639}, {549,639}, {549,639}, {550,639}, {550,639}, {550,639}, {550,639}, {550,639},
    {551,639}, {551,639}, {552,639}, {552,639}, {553,639}, {553,639}, {554,639}, {554,639},
    {554,639}, {555,639}, {555,639}, {555,639}, {555,639}, {555,639}, {556,639}, {556,639},
    {556,639}, {557,639}, {557,639}, {558,639}, {559,639}, {559,639}, {560,639}, {560,639},
    {561,639}, {561,639}, {562,639}, {563,639}, {563,639}, {564,639}, {565,639}, {565,639},
    {566,639}, {566,639}, {567,639}, {567,639}, {568,639}, {568,639}, {569,639}, {569,639},
    {570,639}, {571,639}, {573,639}, {574,639}, {574,639}, {575,639}, {575,639}, {575,639},
    {575,639}, {576,639}, {578,639}, {579,639}, {580,639}, {582,639}, {583,639}, {583,639},
    {584,639}, {584,639}, {584,639}, {585,639}, {585,639}, {586,639}, {586,639}, {588,639},
    {589,639}, {589,639}, {590,639}, {591,639}, {592,639}, {592,639}, {594,639}, {596,639},
    {598,639}, {599,639}, {599,639}, {600,639}, {600,639}, {600,639}, {601,639}, {601,639},
    {603,639}, {604,639}, {605,639}, {606,639}, {607,639}, {608,639}, {608,639}, {609,639},
    {610,639}, {618,638}, {620,636},
};

static PatchImage* img_menu_new = nullptr;
static PatchImage* img_amulet = nullptr;
static PatchImage* img_buttons_up[kMenuButtonCount] = { nullptr, nullptr, nullptr };
static PatchImage* img_buttons_down[kMenuButtonCount] = { nullptr, nullptr, nullptr };

static int32_t buttonpos[] = { 251, 258,
                               251, 304,
                               251, 351 };

static int32_t buttonhover = -1;
static int32_t buttonclick = -1;

static bool HitTestAmulet(int32_t local_x, int32_t local_y) {
    if (local_y < kAmuletMinY || local_y > kAmuletMaxY) {
        return false;
    }
    const AmuletSpan& span = kAmuletSpans[local_y - kAmuletMinY];
    return local_x >= span.left && local_x <= span.right;
}

static void DrawAmuletGlowFallback(int32_t xMin, int32_t yMin, bool pressed) {
    if (img_menu_new == nullptr || img_menu_new->GetPixels() == nullptr) {
        return;
    }
    if (g_selDrawBitmap.lpSurface == nullptr || g_selDrawBitmap.lPitch <= 0 || g_selDrawBitmap.dwHeight == 0) {
        return;
    }

    const int32_t img_w = static_cast<int32_t>(img_menu_new->GetWidth());
    const int32_t img_h = static_cast<int32_t>(img_menu_new->GetHeight());
    const uint32_t* src = img_menu_new->GetPixels();

    uint16_t* dst_base = static_cast<uint16_t*>(g_selDrawBitmap.lpSurface);
    const int32_t pitch_px = static_cast<int32_t>(g_selDrawBitmap.lPitch / 2);
    const int32_t max_w = (g_ScreenSize.right < pitch_px) ? g_ScreenSize.right : pitch_px;
    const int32_t max_h = (g_ScreenSize.bottom < static_cast<int32_t>(g_selDrawBitmap.dwHeight))
        ? g_ScreenSize.bottom
        : static_cast<int32_t>(g_selDrawBitmap.dwHeight);

    const int32_t r_gain = pressed ? 165 : 150;
    const int32_t g_gain = pressed ? 155 : 140;
    const int32_t b_gain = pressed ? 120 : 112;
    const int32_t r_add = pressed ? 24 : 16;
    const int32_t g_add = pressed ? 18 : 10;

    for (int32_t ly = kAmuletMinY; ly <= kAmuletMaxY; ly++) {
        if (ly >= img_h) {
            break;
        }
        int32_t dy = yMin + ly;
        if (dy < 0 || dy >= max_h) {
            continue;
        }
        const AmuletSpan& span = kAmuletSpans[ly - kAmuletMinY];
        int32_t lx_start = span.left;
        int32_t lx_end = (span.right < img_w) ? span.right : (img_w - 1);
        for (int32_t lx = lx_start; lx <= lx_end; lx++) {
            int32_t dx = xMin + lx;
            if (dx < 0 || dx >= max_w) {
                continue;
            }
            uint32_t px = src[static_cast<size_t>(ly) * img_w + lx];
            int32_t r = static_cast<int32_t>(px & 0xFFu);
            int32_t g = static_cast<int32_t>((px >> 8) & 0xFFu);
            int32_t b = static_cast<int32_t>((px >> 16) & 0xFFu);
            r = (r * r_gain) / 100 + r_add;
            g = (g * g_gain) / 100 + g_add;
            b = (b * b_gain) / 100;
            if (r > 255) {
                r = 255;
            }
            if (g > 255) {
                g = 255;
            }
            if (b > 255) {
                b = 255;
            }
            uint32_t lit = static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
                           (static_cast<uint32_t>(b) << 16) | 0xFF000000u;
            gfx_blit::BlendRgbaOverRgb565(dst_base[static_cast<size_t>(dy) * pitch_px + dx], lit, true, false);
        }
    }
}

// Button labels: patched string-table lines 238-240 (locale/patch.txt,
// 0-based; "Play", "Authors", "Quit"). The RU table is CP866, which is what
// the retail RU font expects, so the RU literals are CP866 byte strings.
static const char* ButtonLabel(int32_t i) {
    static const char* labels_en[kMenuButtonCount] = { "Play", "Authors", "Quit" };
    static const char* labels_ru[kMenuButtonCount] = {
        "\x88\xA3\xE0\xA0\xE2\xEC", // Играть
        "\x80\xA2\xE2\xAE\xE0\xEB", // Авторы
        "\x82\xEB\xE5\xAE\xA4",     // Выход
    };
    return tangar_cfg::z_russian ? labels_ru[i] : labels_en[i];
}

void Load() {
    if (img_menu_new == nullptr) {
        const char* new_menu_path = "data\\graphics\\interface\\mainmenu\\menunew.png";
        if (FsIsRegularFile(new_menu_path)) {
            img_menu_new = new PatchImage(new_menu_path);
        } else {
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "data\\locale\\%s\\graphics\\mainmenu\\menunew.png", tangar_cfg::z_russian ? "ru" : "en");
            img_menu_new = new PatchImage(path);
        }
    }
    if (img_amulet == nullptr) {
        static const char* const kAmuletPaths[] = {
            "data\\graphics\\interface\\mainmenu\\amulet.png",
            "data\\graphics\\interface\\mainmenu\\amulet.bmp",
            "data\\a1\\graphics\\interface\\chrgen\\precreate\\amulet.bmp",
        };
        for (const char* path : kAmuletPaths) {
            if (FsIsRegularFile(path)) {
                img_amulet = new PatchImage(path);
                // Retail Rage of Mages amulet.bmp uses pure-black (0,0,0) as a
                // color-key cutout around the adjacent hero medallion.
                uint32_t* px = img_amulet->GetPixels();
                size_t count = static_cast<size_t>(img_amulet->GetWidth()) * img_amulet->GetHeight();
                for (size_t i = 0; i < count; i++) {
                    if ((px[i] & 0x00FFFFFFu) == 0) {
                        px[i] = 0;
                    }
                }
                break;
            }
        }
    }
    for (int32_t i = 0; i < kMenuButtonCount; i++) {
        if (img_buttons_up[i] == nullptr) {
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "data\\graphics\\interface\\mainmenu\\button%doff.png", i + 1);
            if (!FsIsRegularFile(path)) {
                snprintf(path, sizeof(path), "data\\graphics\\interface\\inn\\button%doff.bmp", i + 1);
            }
            img_buttons_up[i] = new PatchImage(path);
        }
        if (img_buttons_down[i] == nullptr) {
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "data\\graphics\\interface\\mainmenu\\button%don.png", i + 1);
            if (!FsIsRegularFile(path)) {
                snprintf(path, sizeof(path), "data\\graphics\\interface\\inn\\button%don.bmp", i + 1);
            }
            img_buttons_down[i] = new PatchImage(path);
        }
    }
    tangar_menu_avatars::Load();
}

void Free() {
    delete img_menu_new;
    img_menu_new = nullptr;
    delete img_amulet;
    img_amulet = nullptr;
    for (int32_t i = 0; i < kMenuButtonCount; i++) {
        delete img_buttons_up[i];
        img_buttons_up[i] = nullptr;
        delete img_buttons_down[i];
        img_buttons_down[i] = nullptr;
    }
    tangar_menu_avatars::Free();
}

// The whole menu content (background, hero medallions, buttons, labels). The
// raw pixel blits (PatchImage::Display / tangar_menu_avatars::Draw) and the
// text (g_font4) each route to the GUI-FBO on GPU and the back surface on CPU,
// so this body is identical for both pipelines.
static void DrawMenuContent(int32_t xMin, int32_t yMin) {
    img_menu_new->Display((int16_t)xMin, (int16_t)yMin);
    tangar_menu_avatars::Draw(xMin, yMin);

    // Highlight the golden Rage of Mages amulet medallion when hovered or clicked.
    if (buttonhover == kAmuletSlot || buttonclick == kAmuletSlot) {
        if (img_amulet != nullptr) {
            img_amulet->Display((int16_t)(xMin + kAmuletDrawX), (int16_t)(yMin + kAmuletDrawY));
        } else {
            DrawAmuletGlowFallback(xMin, yMin, buttonclick == kAmuletSlot);
        }
    }

    // display buttons
    for (int32_t i = 0; i < kMenuButtonCount; i++) {
        int32_t bx = xMin + buttonpos[i * 2];
        int32_t by = yMin + buttonpos[i * 2 + 1];

        // draw off for now
        if (buttonclick == i) {
            img_buttons_down[i]->Display((int16_t)bx, (int16_t)by);
        } else {
            img_buttons_up[i]->Display((int16_t)bx, (int16_t)by);
        }

        // display text
        uint16_t* col = palette_husk->GetPalette(0); // FONT_EXTCOLOR_GOLD

        int32_t tx = bx + 70;
        int32_t ty = by + 16;

        if (buttonclick == i) {
            ty += 1;
            col = palette_paris_daisy->GetPalette(0); // FONT_EXTCOLOR_GOLDBRIGHT
        } else if (buttonhover == i) {
            col = palette_paris_daisy->GetPalette(0);
        }

        g_font4->DrawTextWithShadow(tx, ty, ButtonLabel(i), CGameFont::ALIGN_HCENTER, col, 1);
    }
}

void Draw() {
    const Rect& pRect = g_ScreenSize;

    int32_t xMin = pRect.right / 2 - 320;
    int32_t yMin = pRect.bottom / 2 - 240;

    // Всё меню рисуется через общий render-пайплайн: GPU — в GUI-FBO с полным
    // клипом, CPU — в back surface.
    Rect saved_clip;
    GetClipRect(&saved_clip);
    Rect full_clip(0, 0, pRect.right, pRect.bottom);
    SetClipRect(full_clip);
    {
        RenderScope scope(RenderLayer::Gui);
        DrawMenuContent(xMin, yMin);
    }
    SetClipRect(saved_clip);
}

void Reset() {
    buttonhover = -1;
    buttonclick = -1;
}

void Hover(VisMainMenu* menu, int32_t x, int32_t y, uint32_t buttons, bool is_button_down) {
    const Rect& pRect = g_ScreenSize;

    int32_t xMin = pRect.right / 2 - 320;
    int32_t yMin = pRect.bottom / 2 - 240;

    // for whatever reason, this also gets called on click (null hover)
    buttonhover = -1;
    if (buttons == 0) {
        buttonclick = -1;
    }
    for (int32_t i = 0; i < kMenuButtonCount; i++) {
        int32_t bx = xMin + buttonpos[i * 2];
        int32_t by = yMin + buttonpos[i * 2 + 1];
        int32_t bw = 140;
        int32_t bh = 46;

        // buttons is 1 or 2
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) {
            buttonhover = i;
            if (is_button_down && buttonclick < 0 && buttons == 1) {
                buttonclick = i;
                // play menu sound
                CSound::Play((CSound&)menu->snd_btn_click);
            }
        }
    }

    if (buttonhover < 0 && HitTestAmulet(x - xMin, y - yMin)) {
        buttonhover = kAmuletSlot;
        if (is_button_down && buttonclick < 0 && buttons == 1) {
            buttonclick = kAmuletSlot;
            CSound::Play((CSound&)menu->snd_btn_click);
        }
    }

    // Map the custom controls onto main-menu selection codes
    // (OnLButtonUp dispatches these): Play -> 5 (HAT server list),
    // Authors -> 3 (credits), Quit -> 7 (WM_CLOSE), Amulet -> 8 (Settings).
    if (buttonclick == buttonhover) {
        switch (buttonclick) {
        case 0:
            menu->active_button = 5;
            break;
        case 1:
            menu->active_button = 3;
            break;
        case 2:
            menu->active_button = 7;
            break;
        case kAmuletSlot:
            menu->active_button = 8;
            break;
        default:
            menu->active_button = -1;
            break;
        }
    } else {
        menu->active_button = -1;
    }
}

} // namespace tangar_menu
