#ifndef A2_GAMEPLAY_H
#define A2_GAMEPLAY_H

// HUD children of the in-game screen, the chat/console family and the
// shared message-log helper (HudMessageLog). The playing-area screen itself
// (VisPlayingArea, ex VisPlayingArea) lives in vis_playing_area.{h,cpp}.
#pragma once
#include "core/str_util.h"
#include "core/geom.h"
#include "core/vec_util.h"
#include "vis_core.h"
#include "take_damage.h"

class HudMessageLog {
public:
    virtual ~HudMessageLog(); // 4020ad (client: 4020ad)
    HudMessageLog(); // 401f50 (client: 401f50)

    void Add(const char* msg, uint16_t* clr, uint32_t t); // 4021fe (client: 4021fe)
    void AddWithCheck(const char* msg, uint16_t* clr, uint32_t t); // 4023aa (client: 4023aa)
    void Clear(); // 4021d2 (client: 4021d2)
    void Draw(); // 40261a (client: 40261a)
    void SetRect(const Rect& r); // 40212b (client: 40212b)
    void Update(); // 402585 (client: 402585)
public:
    std::vector<std::string> text;
    std::vector<void*> color;
    std::vector<uint32_t> times;
    uint32_t timestamp;
    uint32_t elapsed_time;
    int32_t max_size;
    Rect out_area;
    int32_t dirty; //unk type
};


//60ce80
class VisRightPanel : public CVisualObject {
public:
    virtual ~VisRightPanel(); // 4b4710 (client: 4b90e0)

    virtual void Draw() override; // 4aee31 (client: 4b3771)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4aee44 (client: 4b3784)

    VisRightPanel(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4aedcf (client: 4b370f)
};


//60cef8
class VisMiniMap : public CVisualObject {
public:
    virtual ~VisMiniMap(); // 4aef4d (client: 4b388d)

    virtual void Draw() override; // 4afb8e (client: 4b44c4)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4af006 (client: 4b3946)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b0c2f (client: 4b5561)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b0788 (client: 4b50be)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b0c84 (client: 4b55b6)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 4b0aad (client: 4b53df)

    VisMiniMap(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4aeec3 (client: 4b3803)

    void RebuildMap(); // 4af0dc (client: 4b3a1c)
    void UpdateCursor(); // 4b042e (client: 4b4d64)

public:
    VisPlayingArea* map_context;
    CBmp64* bitmap1;
    CBmp64* bitmap2;
    int32_t zoom;
    uint32_t viewer;
    // GPU-кэш миникарты (rawgl3): готовый RGBA-виджет 160x158 (кристалл +
    // скомпонованная bitmap2), обновляется только при minimap_dirty и
    // рисуется в GUI-FBO отдельной стриминговой текстурой (не через атлас).
    std::vector<uint32_t> minimap_rgba;
    int32_t minimap_rgba_w;
    int32_t minimap_rgba_h;
    bool minimap_full_refresh;
};


//60cf70
class VisOrderToolbar : public CVisualObject {
public:
    virtual ~VisOrderToolbar(); // 4b4790 (client: 4b9160)

    virtual const char* GetHint() override; // 4b0d9a (client: 4b56cc)
    virtual void Draw() override; // 4b12e3 (client: 4b5c15)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4b0ed1 (client: 4b5803)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b12b3 (client: 4b5be5)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b107b (client: 4b59ad)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b124c (client: 4b5b7e)
    virtual int32_t OnLButtonDblClk(uint32_t wparam, Point pos) override; // 4b1213 (client: 4b5b45)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 4b1201 (client: 4b5b33)
    virtual int32_t OnRButtonUp(uint32_t wparam, Point pos) override; // 4b1287 (client: 4b5bb9)
    virtual int32_t OnRButtonDblClk(uint32_t wparam, Point pos) override; // 4b123a (client: 4b5b6c)

    void UpdateCursor(); // 4b1468 (client: 4b5d9a)

    VisOrderToolbar(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4b0cfc (client: 4b562e)
public:
    VisPlayingArea* map_context;
    uint32_t selected_order;
    uint32_t avail_orders_mask;
    uint32_t enabled;
    uint32_t dirty;
};

//609a58 - console-style input line used by VisChatBar
class VisChatInputBox : public CVisualObject {
public:
    virtual ~VisChatInputBox(); // 43ac08 (client: 43d017)

    virtual void Draw() override; // 43b32f (client: 43d73e)
    virtual void WriteData(void* buf) override; // 43ad35 (client: 43d144)
    virtual uint32_t DataSize() override; // 43c020 (client: 43e3b0)
    virtual void ReadData(const void* buf) override; // 43acca (client: 43d0d9)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 43b283 (client: 43d692)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 43b159 (client: 43d564)
    virtual int32_t OnChar(uint32_t wparam) override; // 43b240 (client: 43d64b)

    void AppendInputChar(uint8_t ch); // 43ae1c (client: 43d22b)
    void BackspaceInputChar(); // 43b03a (client: 43d445)
    void CompletePlayerName(); // 43b724 (client: 43db33)
    void DeletePreviousWord(); // 43ba75 (client: 43de84)
    void DrawInputLine(std::string* str); // 43b504 (client: 43d913)

    VisChatInputBox(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameFont* _font, uint16_t* _clr, const char* hint); // 43ab28 (client: 43cf38)

    void ResetInputState(); // 43ac8c (client: 43d09b) - reset input/history state
    void SaveHistoryBackup(); // 43ad86 (client: 43d195) - commit current line to history
    void RecallHistoryPrev(); // 43ada3 (client: 43d1b2) - recall previous line from history
    int32_t GetMatchPlayerIndex(); // 4972f0 (client: 49a970)
    int32_t GetMatchNameLength(); // 497330 (client: 49a9b0)

public:
    std::vector<std::string> history_backup;
    std::vector<std::string> history; // history
    std::string input_line; // current line
    CGameFont* font; // 0x88
    uint16_t* clr; // 0x8c
    int32_t match_player_index; // 0x90
    int32_t match_name_length; // 0x94
    uint32_t blink_last_tick; // 0x98 - last input tick
    int32_t blink_now_tick; // 0x9c
    int32_t cursor_visible; // 0xa0
};

    int32_t IsWordSeparator(char ch); // 43aae0 (client: 43cef0) - chat separator test (' ', ',', '.', ':', ';')
    void MakeLowerDosCp(std::string* str); // 476236 (client: 479f82) - lowercase respecting DOS CP

//609ad0
class VisChatBar : public VisScreen {
public:
    virtual ~VisChatBar(); // 43c000 (client: 43e420)

    virtual void Draw() override; // 43be80 (client: 43e28f)
    virtual void DrawBackground(Rect* rect) override; // 43be73 (client: 43e282)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 43bdcb (client: 43e1da)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 43bdec (client: 43e1fb)

    virtual void OnCreate() override; // 43bc3c (client: 43e04b)
    virtual void DoOpen() override; // 43bd2e (client: 43e13d)
    virtual void DoClose(uint32_t code) override; // 43bd96 (client: 43e1a5)

    int32_t GetMatchPlayerIndex(); // 4972d0 (client: 49a950)
    int32_t GetMatchNameLength(); // 497310 (client: 49a990)
    void RepositionAboveDialogs(); // 43be9f (client: 43e2ae)

    VisChatBar(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 43bb70 (client: 43df7f)

public:
    char buffer[256];
    VisChatInputBox* text_block;
    uint32_t active;
};

//60d070
class VisSideStatus : public CVisualObject {
public:
    virtual ~VisSideStatus(); // 4b4810 (client: 4b91e0)

    virtual const char* GetHint() override; // 4b45bb (client: 4b8f8a)
    virtual void Draw() override; // 4b4190 (client: 4b8b61)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4b4490 (client: 4b8e5f)

    void UpdateCursor(); // 4b4019 (client: 4b89ea)

    VisSideStatus(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4b3fa3 (client: 4b8974)
public:
    uint32_t dirty;
};


#endif
