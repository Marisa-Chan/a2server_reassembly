#pragma once

#include <afxwin.h>
#include <ddraw.h>
#include <cstdint>

#include "assert_offset.h"

// Display / rendering globals (editor0 addresses)
extern DDSURFACEDESC g_selDrawBitmap; // editor: 49c7c0
extern CRect g_clipRect;              // editor: 49c5c0

extern uint16_t g_RBitMask;  // editor: 47a484
extern uint16_t g_GBitMask;  // editor: 47a486
extern uint16_t g_BBitMask;  // editor: 47a488
extern uint8_t g_RBitShift;  // editor: 47a48a
extern uint8_t g_GBitShift;  // editor: 47a48b
extern uint8_t g_BBitShift;  // editor: 49f2e4
extern uint8_t g_RBits;      // editor: 47a48c
extern uint8_t g_GBits;      // editor: 47a48d
extern uint8_t g_BBits;      // editor: 47a48e

extern uint16_t g_HalfMask;      // editor: 49f2e6
extern uint32_t g_isLowMemory;   // editor: 49f2e0
extern uint32_t g_BrightStride;  // editor: 49c5b8
extern uint16_t* g_BrightLut;    // editor: 49c83c
extern int8_t g_SlopeTable[128][128]; // editor: 4985b8

extern uint32_t g_GfxFlags;      // editor: 49f2f8
extern uint32_t g_CharsetMode;   // editor: 49f2e8 (1 = DOS CP866->CP1251 decode)

extern uint8_t g_DeltaR; // editor: 49f278
extern uint8_t g_DeltaG; // editor: 49f279
extern uint8_t g_DeltaB; // editor: 49f27a

extern uint16_t g_ScratchRow[0x16800 / 2]; // editor: 4819b4

// Font color ramps (16 entries each, initialized by InitFontColors 409710)
extern uint16_t clrsh_Black[16];          // editor: 49e034
extern uint16_t clrsh_ShockingBlack[16];  // editor: 49e014
extern uint16_t clrsh_TechBlack[16];      // editor: 49dff4
extern uint16_t clrsh_DullGold[16];       // editor: 49dfd4
extern uint16_t clrsh_CoralRed[16];       // editor: 49dfb4
extern uint16_t clrsh_ScreaminGreen[16];  // editor: 49df94
extern uint16_t clrsh_Oxley[16];          // editor: 49df74
extern uint16_t clrsh_GoldenFizz[16];     // editor: 49df54
extern uint16_t clrsh_LuxorGold[16];      // editor: 49df34
extern uint16_t clrsh_Cumin[16];          // editor: 49df14
extern uint16_t clrsh_CharlieBrown[16];   // editor: 49def4
extern uint16_t clrsh_CreteToRed[16];     // editor: 49ded4
extern uint16_t clrsh_ScreamGreenToRed[16]; // editor: 49deb4

class CGamePalette;
class CGameFont;

extern CGamePalette* g_pal_gold;         // editor: 49c8b0
extern CGamePalette* g_pal_paris_daisy;  // editor: 49c8ac
extern CGamePalette* g_pal_black;        // editor: 49c8a8
extern CGamePalette* g_pal_tawny_port;   // editor: 49c8a4
extern CGamePalette* g_pal_brown_derby;  // editor: 49c8a0

extern CGameFont* g_font1; // editor: 49c89c
extern CGameFont* g_font2; // editor: 49c898
extern CGameFont* g_font3; // editor: 49c894
extern CGameFont* g_font4; // editor: 49c890

inline uint16_t MakeRgb16(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(
        ((r >> (8 - g_RBits)) << g_RBitShift) |
        ((g >> (8 - g_GBits)) << g_GBitShift) |
        ((b >> (8 - g_BBits)) << g_BBitShift));
}

// Low-level graphics / blitting functions (editor0)
void InitBrightnessLookup(); // editor: 405f60
void FreeBrightnessLookup(); // editor: 4062e0
int32_t InitDirectDrawPixelFormat(); // editor: 406300
void SetClipRect(int32_t l, int32_t t, int32_t r, int32_t b); // editor: 4064e0

#ifdef A2EDITOR_PATCH
extern uint32_t g_Rgb565To32[65536];
void PresentRgb565ToDC(HDC hdc, const uint16_t* src, int32_t src_pitch_px,
                       int32_t src_w, int32_t src_h, const RECT& clip_rc);
#endif

void BlitBmp64k(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint16_t* src, int32_t sw, int32_t sh); // editor: 406510
void BlitBmp64kMasked(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint16_t* src, int32_t sw, int32_t sh); // editor: 406610
void BlitBmp256(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint8_t* src, int32_t sw, int32_t sh, const uint16_t* pal); // editor: 406730
void BlitBmp256Add(int32_t dx, int32_t dy, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, const uint8_t* src, int32_t sw, int32_t sh, const uint16_t* pal); // editor: 406900

void BlitRle4(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal); // editor: 406a10
void BlitRle8(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal); // editor: 406c80
void BlitRle8Blend(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal); // editor: 406ec0
void BlitRle8Bright(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel); // editor: 4070f0
void BlitRle8Shadow(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel, int32_t tilt); // editor: 407310
void BlitRle8FlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal); // editor: 407600
void BlitRle8BlendFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, const uint16_t* pal); // editor: 407860
void BlitRle8BrightFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel); // editor: 407ab0
void BlitRle8ShadowFlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* data, int32_t blevel, int32_t tilt); // editor: 407cf0

void FillRect16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color); // editor: 407ff0
void DrawLine16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color); // editor: 408090
void DrawRectOutline16(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color); // editor: 408250

void DrawFlatTile(int32_t x, int32_t y, int32_t l_tl, int32_t l_tr, int32_t l_bl, int32_t l_br, const uint8_t* tile_pixels, const uint16_t* pal); // editor: 4082a0
void DrawSlopeTile(int32_t x0, int32_t x1, int32_t y_tl, int32_t y_tr, int32_t y_bl, int32_t y_br, int32_t l_tl, int32_t l_tr, int32_t l_bl, int32_t l_br, const uint8_t* tile_pixels, const uint16_t* pal); // editor: 408410

void BlitRle16(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data, const uint16_t* pal); // editor: 408720
void BlitRle16FlipX(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data, const uint16_t* pal); // editor: 408a90

void InitFontColors(); // editor: 409710
void LoadFonts();      // editor: 40a150
void FreeFonts();      // editor: 40a270

// Core bitmap & palette classes (matching exact binary sizeof: 0x0C and 0x24)

class CGamePalette : public CObject {
    DECLARE_DYNAMIC(CGamePalette)
public:
    CGamePalette(); // editor: 4026d0
    virtual ~CGamePalette(); // editor: 402700
    virtual void Dump(CDumpContext& dc) const; // editor: 402e20

    void SetPalette(const RGBQUAD* rgb, uint32_t count, int32_t mode, int32_t use_delta); // editor: 402730
    void Free(); // editor: 402e00
    uint16_t* GetPalette(int32_t idx) const { return this->colors + idx * 256; }

public:
    uint32_t count = 0;
    uint16_t* colors = nullptr;
};
ASSERT_SIZE(CGamePalette, 0x0C);

struct EditorSpriteFrame {
    uint32_t width;
    uint32_t height;
    uint32_t datasize;
    uint8_t data[1];
};

class CGameBitmap : public CObject {
    DECLARE_DYNAMIC(CGameBitmap)
public:
    CGameBitmap() = default;
    CGameBitmap(const char* fname); // editor: 402e40
    CGameBitmap(const CGameBitmap& source); // editor: 403030
    virtual ~CGameBitmap(); // editor: 4030f0

    virtual void DrawWithPalette(int32_t x, int32_t y, int32_t frame, int32_t palid, CGamePalette* pal, int32_t flip); // editor: 402ff0
    virtual void Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip); // editor: 402fe0
    virtual void DrawBrightened(int32_t x, int32_t y, int32_t frame, int32_t blevel, int32_t flip); // editor: 402fe0
    virtual int32_t GetWidth(int32_t frame = 0); // editor: 4033f0
    virtual int32_t GetHeight(int32_t frame = 0); // editor: 403400
    virtual void Dump(CDumpContext& dc) const; // editor: 403410
    virtual void SelectBitmapForDraw(); // editor: 403430
    virtual void FlipVertical(); // editor: 40a4d0
    virtual int32_t GetPixelSize(); // editor: 403000

    CBitmap* CreateCBitmap(int32_t width, int32_t height, int32_t start_frame, int32_t cols, int32_t rows, intptr_t pal_or_ptr); // editor: 403150
    void ResetPalette(uint32_t count, int32_t mode, int32_t use_delta); // editor: 4033b0
    void* GetData() const { return this->pdata + 8; }
    int32_t GetFrameCount() const { return static_cast<int32_t>(this->frames_count); }

public:
    uint32_t frames_count = 0;
    uint32_t data_size = 0;
    void** frames = nullptr;
    uint8_t* pdata = nullptr;
    CGamePalette palette;
    uint8_t* palette_data = nullptr;
};
ASSERT_SIZE(CGameBitmap, 0x24);

class CSprite16 : public CGameBitmap {
    DECLARE_DYNAMIC(CSprite16)
public:
    CSprite16(const char* fname); // editor: 403480
    virtual ~CSprite16(); // editor: 4034a0
    virtual void Dump(CDumpContext& dc) const override; // editor: 403530

    virtual void DrawRle4(int32_t x, int32_t y, int32_t frame, const uint16_t* pal, int32_t flip = 0); // editor: 403500
};

class CSprite256 : public CGameBitmap {
    DECLARE_DYNAMIC(CSprite256)
public:
    CSprite256(const char* fname); // editor: 403570
    CSprite256(const CSprite256& source); // editor: 403730
    virtual ~CSprite256(); // editor: 4040f0

    virtual void DrawWithPalette(int32_t x, int32_t y, int32_t frame, int32_t palid, CGamePalette* pal, int32_t flip) override; // editor: 403830
    virtual void Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) override; // editor: 403750
    virtual void DrawBrightened(int32_t x, int32_t y, int32_t frame, int32_t blevel, int32_t flip) override; // editor: 403930
    virtual void Dump(CDumpContext& dc) const override; // editor: 4039f0

    virtual void DrawWithPaletteBlend(int32_t x, int32_t y, int32_t frame, int32_t palid, CGamePalette* pal, int32_t flip); // editor: 4038b0
    virtual void DrawBlend(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip); // editor: 4037c0
    virtual void DrawShadowed(int32_t x, int32_t y, int32_t frame, int32_t blevel, int32_t tilt, int32_t flip); // editor: 403990
    virtual void DrawIndexMask(int32_t x, int32_t y, int32_t frame, uint32_t mv); // editor: 4039e0
};

class CBmp64k : public CGameBitmap {
    DECLARE_DYNAMIC(CBmp64k)
public:
    CBmp64k(const char* fname); // editor: 403a30
    CBmp64k(int32_t w, int32_t h); // editor: 403c90
    virtual ~CBmp64k(); // editor: 4040f0

    virtual void Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) override; // editor: 403e10
    virtual int32_t GetWidth(int32_t frame = 0) override; // editor: 404330
    virtual int32_t GetHeight(int32_t frame = 0) override; // editor: 403ef0
    virtual void Dump(CDumpContext& dc) const override; // editor: 403ed0
    virtual void FlipVertical() override; // editor: 403cf0

    virtual void DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b); // editor: 403e40
    virtual void DrawSubRectMasked(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b); // editor: 403e80
    virtual void DrawSubRectAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b); // editor: 403ec0
};

class CBmp256 : public CGameBitmap {
    DECLARE_DYNAMIC(CBmp256)
public:
    CBmp256(const char* fname); // editor: 403f00
    virtual ~CBmp256(); // editor: 4040f0

    virtual void Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) override; // editor: 404280
    virtual int32_t GetWidth(int32_t frame = 0) override; // editor: 404330
    virtual int32_t GetHeight(int32_t frame = 0) override; // editor: 403ef0
    virtual void Dump(CDumpContext& dc) const override; // editor: 404310
    virtual void FlipVertical() override; // editor: 404110
    virtual int32_t GetPixelSize() override; // editor: 4040e0

    virtual void DrawSubRect(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int32_t palid); // editor: 404230
    virtual void DrawSubRectAdd(int32_t x, int32_t y, int32_t l, int32_t t, int32_t r, int32_t b, int32_t palid); // editor: 4042c0
};

class CA16 : public CSprite256 {
    DECLARE_DYNAMIC(CA16)
public:
    CA16(const char* fname); // editor: 404340
    virtual ~CA16(); // editor: 4040f0

    virtual void Draw(int32_t x, int32_t y, int32_t frame, int32_t palid, int32_t flip) override; // editor: 404360
};

// Font classes (matching exact binary sizeof: 0x10)
class CGameFont : public CObject {
public:
    enum AlignFlags : uint32_t {
        ALIGN_LEFT_TOP = 0,
        ALIGN_RIGHT    = 0x01,
        ALIGN_HCENTER  = 0x02,
        ALIGN_BOTTOM   = 0x04,
        ALIGN_VCENTER  = 0x08,
        ALIGN_CENTER   = ALIGN_HCENTER | ALIGN_VCENTER,
    };

    CGameFont() = default;
    virtual ~CGameFont(); // editor: 408e50

    virtual void DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors); // editor: 402fe0
    virtual uint16_t* GetShadowColors(); // editor: 40a4b0

    int32_t GetStrWidth(const char* str); // editor: 408eb0
    void DrawTextWithShadow(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors, int32_t shadow_dxy); // editor: 408f60

public:
    CGameBitmap* bitmap = nullptr;
    int32_t* char_widths = nullptr;
    int32_t space = 0;
};
ASSERT_SIZE(CGameFont, 0x10);

class CSpriteFont16 : public CGameFont {
public:
    CSpriteFont16(const char* fname, int32_t space_px); // editor: 408fb0
    virtual ~CSpriteFont16(); // editor: 409180

    virtual void DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors) override; // editor: 4091e0
    virtual uint16_t* GetShadowColors() override; // editor: 4093a0
};

class CSpriteFont16a : public CGameFont {
public:
    CSpriteFont16a(const char* fname, int32_t space_px); // editor: 4093b0
    virtual ~CSpriteFont16a(); // editor: 409590

    virtual void DrawTxt(int32_t x, int32_t y, const char* txt, uint32_t align, uint16_t* colors) override; // editor: 4095f0
    virtual uint16_t* GetShadowColors() override; // editor: 409700
};
ASSERT_SIZE(CSpriteFont16a, 0x10);
