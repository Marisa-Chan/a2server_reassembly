#ifndef A2_VIS_MENU_H
#define A2_VIS_MENU_H

#pragma once
#include "core/str_util.h"
#include "core/vec_util.h"
#include <string>
#include "core/map_util.h"
#include "vis_core.h"

class Quest;
class MainWindow;

std::string FormatQuestDescription(MainWindow* main_wnd, Quest* quest, const std::string& unit_name, bool include_progress);

//60a3a8
class QuestObjectivesHeaderDialogVisualObject : public VisMessageBoxWithList {
public:
    QuestObjectivesHeaderDialogVisualObject(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 445173 (client: 447841)

    virtual void OnCreate() override; // 4451e1 (client: 4478af)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override;
};

class VisMissionDialogs : public VisWindow {
public:
    VisMissionDialogs(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b);
    virtual ~VisMissionDialogs();

    virtual void OnCreate() override;
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override;
    virtual int32_t OnKeyDown(uint32_t wparam) override;

private:
    void RebuildPage();
    int32_t page = 0;
};

// VTable at 609b88
class VisCredits : public VisScreen {
public:
    virtual ~VisCredits(); // 43c3c6 (client: 43e7d6)

    virtual void Draw() override; // 43c60c (client: 43ea1c)
    virtual void DrawBackground(Rect* rect) override; // 43c9a8 (client: 43edb8)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 43c595 (client: 43e9a5)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 43c5f5 (client: 43ea05)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 43c5d4 (client: 43e9e4)

    virtual void OnCreate() override; // 43c438 (client: 43e848)
    virtual void DoOpen() override; // 43c4d6 (client: 43e8e6)
    virtual void DoClose(uint32_t code) override; // 43c553 (client: 43e963)

    void LoadContent(); // 43c9b5 (client: 43edc5)
    void FreeContent(); // 43cb77 (client: 43ef87)

    VisCredits(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 43c337 (client: 43e747)
public:
    std::unordered_map<std::string, CBmp64*> bitmaps;
    TxtFile text;
    uint32_t flag;
    int32_t first_visible;
    int32_t scroll;
};

//60a170
class VisDropGold : public VisScreen {
public:
    virtual ~VisDropGold(); // 441c63 (client: 444232) - (44F870 is the ??_G thunk)

    virtual void Redraw() override; // 441f1f (client: 4444f1)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 441f3c (client: 44450e)

    virtual void OnCreate() override; // 441c7f (client: 44424e)
    virtual void DoOpen() override; // 441fa3 (client: 444575)
    virtual void DoClose(uint32_t code) override; // 441fee (client: 4445c0)

    void SetSelection(int32_t idx); // 4a7a30 (client: 4aba60)

    VisDropGold(int32_t _id, int32_t _x, int32_t _y); // 441bec (client: 4441bb)
public:
    int32_t selection;
    char amount_text[100];
};

//60cd30
class VisMainMenu : public VisScreen {
public:
    virtual ~VisMainMenu(); // 4aaab6 (client: 4aeae6)

    virtual void Draw() override; // 4ab28f (client: 4af2bf)
    virtual void DrawBackground(Rect* rect) override; // 4ab411 (client: 4af441)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4ab41e (client: 4af44e)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4ab88c (client: 4af8bc)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4ab8af (client: 4af8df)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4ab8f3 (client: 4af923)

    virtual void OnCreate() override; // 4aab71 (client: 4aeba1)
    virtual void DoOpen() override; // 4aba8d (client: 4afabd)
    virtual void DoClose(uint32_t code) override; // 4abb14 (client: 4afb44)

    void UpdateButtonState(uint32_t wparam, Point mouse); // 4ab45d (client: 4af48d)
    void LoadGraphics(); // 4aada7 (client: 4aedd7)
    void LoadSfx(); // 4abb5e (client: 4afb8e)
    void FreeGraphics(); // 4ab07b (client: 4af0ab)
    void FreeSfx(); // 4abb87 (client: 4afbb7)

    VisMainMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4aa926 (client: 4ae956)
public:
    std::vector<CBmp64*> bmp_button;
    std::vector<CBmp64*> bmp_pressed;
    std::vector<CBmp64*> bmp_labels;
    std::vector<Rect> rect_buttons;
    std::vector<Rect> rect_labels;
    CBmp64* bmp_menu;
    CBmp256* bmp_menu_mask;
    SfxSample* snd_btn_click;
    CBmp64* bmp_active_button;
    Rect rect_active_button;
    int32_t over_button;
    int32_t active_button;
    int32_t pressed_button;
    uint32_t disable_mask;
    CA16* sprite;
};

class VisStartGameTextBox : public CVisualObject {
public:
    VisStartGameTextBox(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisStartGame* screen); // 4329f9 (client: 434b2a)

    virtual const char* GetHint() override; // 432ea3 (client: 434fdb)
    virtual void Draw() override; // 432d58 (client: 434e90)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 432c1f (client: 434d56)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 432c9e (client: 434dd5)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 432ce3 (client: 434e1a)
    virtual int32_t OnChar(uint32_t wparam) override; // 432d1b (client: 434e52)

    std::string GetText(); // 438d80 (client: 43add0)
    void SetText(const std::string& text); // 432c03 (client: 434d3a)

    void BackspaceChar(); // 432b80 (client: 434cb7)
    void AcceptChar(uint8_t ch); // 432b33 (client: 434c63)
    void InitTextBox(); // 432ad1 (client: 434c02)

public:
    VisStartGame* screen;
    std::string text;
    uint16_t* clr;
    uint16_t* clr_active;
    uint16_t* clr_inactive;
    int32_t is_active;
    uint32_t ts;
};

//609998
class VisStartGame : public VisScreen {
public:
    virtual ~VisStartGame(); // 4331fc (client: 435334)

    virtual const char* GetHint() override; // 437e13 (client: 439f45)
    virtual void Draw() override; // 435d72 (client: 437ea4)
    virtual void DrawBackground(Rect* rect) override; // 438dc0 (client: 43ac80)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 437571 (client: 4396a3)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 437664 (client: 439796)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 43769c (client: 4397ce)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 437617 (client: 439749)

    virtual void OnCreate() override; // 4333b9 (client: 4354f1)
    virtual void DoOpen() override; // 433e2d (client: 435f65)
    virtual void DoClose(uint32_t code) override; // 4341eb (client: 436323)

    uint32_t GetHotspotId(int32_t x, int32_t y); // 4356c2 (client: 4377fa)
    uint32_t DrawTipsHighlight(uint32_t hotspot); // 436e4b (client: 438f7d)
    uint32_t UpdateHotspots(int32_t x, int32_t y, uint32_t pressed); // 435867 (client: 43799b)
    void UpdateTipsProgress(uint32_t hotspot); // 437c25 (client: 439d57)
    void Accept(); // 43817d (client: 43a2af)
    void Cancel(); // 4382a9 (client: 43a5a4)

    void PlayLabelInputSound(); // 4382d9 (client: 43a5d4)

    void ClearDifficultySelectedFlags(); // 435743 (client: 43787b)
    void ClearPortraitSelectedFlags(); // 43578c (client: 4378c3)
    void ClearDifficultyHoverFlags(); // 4357d5 (client: 43790b)
    void ClearPortraitHoverFlags(); // 43581e (client: 437953)

    void LoadBitmaps(); // 43438b (client: 4364c3)
    void LoadSamples(); // 437ff4 (client: 43a126)
    void FreeSamples(); // 4380d3 (client: 43a205)
    void ResetHoverState(); // 435d26 (client: 437e58)
    void FreeBitmaps(); // 435097 (client: 4371cf)

    VisStartGame(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 43305b (client: 435193)

    std::string GetName() { return this->char_name; } // 4973f0 (client: 49aa10)
    std::string GetClan() { return this->clan_name; } // 497430 (client: 49aa50)
    int32_t GetSelectedDifficulty() { return this->selectedDifficultyIndex; } // 4973d0 (client: 49a9f0)
    void SetSelectedDifficulty(int diff) { this->selectedDifficultyIndex = diff; } // 497370 (client: 49ab80)
    int32_t GetSelectedPortraitPlayerType() { return PortraitPlayerTypes[this->selectedPortraitIndex]; } // 4973b0 (client: 49a9d0)
    void SetSelectedPortraitPlayerType(int id) { this->selectedPortraitIndex = id; } // 497350 (client: 49ab60)
    void SetCharName(const std::string& name) { this->char_name = name; } // 497390 (client: 49aba0)

public:
    CBmp64* mainAreaBitmap; //0x68
    CBmp256* hotspotMaskBitmap; // 0x6c;
    CA16* blindAnimation; // 0x70;
    int32_t blindAnimationFrame; // 0x74;
    Point blindAnimationPosition; // 0x78;
    std::vector<Rect> blindSpawnRects; // 0x80;
    std::vector<CBmp64*> portraitSelectedBitmaps; // 0x94;
    std::vector<CBmp64*> portraitHoverBitmaps; // 0xa8;
    std::vector<CBmp64*> portraitSelectedHoverBitmaps; // 0xbc;
    std::vector<CBmp64*> difficultySelectedBitmaps; // 0xd0;
    std::vector<CBmp64*> difficultyHoverBitmaps; // 0xe4;
    std::vector<CBmp64*> difficultySelectedHoverBitmaps; // 0xf8;
    std::vector<Rect> portraitRects; // 0x10c;
    std::vector<Rect> difficultyRects; // 0x120;
    std::vector<uint32_t> portraitStateFlags; // 0x134;
    std::vector<uint32_t> difficultyStateFlags; // 0x148;
    CBmp64* returnToGameButtonBitmap; // 0x15c;
    CBmp64* acceptButtonBitmap; // 0x160;
    CBmp64* tableauBitmap; // 0x164;
    std::vector<CBmp64*> leftTorchFrames; // 0x168;
    std::vector<CBmp64*> rightTorchFrames; // 0x17c;
    Rect returnToGameButtonRect; // 0x190;
    Rect acceptButtonRect; // 0x1a0;
    int32_t torchFrameTick; // 0x1b0;
    CBmp64* returnToGameHoverBitmap; // 0x1b4;
    CBmp64* acceptHoverBitmap; // 0x1b8;
    int32_t gap_0x1bc;
    int32_t gap_0x1c0;
    CSound difficultyLevel1Sound; // 0x1c4;
    CSound difficultyLevel2Sound; // 0x1c8;
    CSound difficultyLevel3Sound; // 0x1cc;
    CSound portraitSelectSound; // 0x1d0;
    CSound acceptSound; // 0x1d4;
    CSound returnSound; // 0x1d8;
    CSound labelInputSound1; // 0x1dc;
    CSound labelInputSound2; // 0x1e0;
    CSound labelInputSound3; // 0x1e4;
    int32_t labelInputSoundIndex;
    VisStartGameTextBox* networkNameLabel; // 0x1ec;
    VisStartGameTextBox* nameLabel; // 0x1f0;
    VisStartGameTextBox* clanLabel; // 0x1f4;
    VisScreen* tipsPrompt; // 0x1f8;
    std::string char_name; // 0x1fc
    std::string clan_name; // 0x200
    int32_t gap_0x204;
    int32_t selectedPortraitIndex; // 0x208;
    int32_t selectedDifficultyIndex; // 0x20c;
    int32_t committedDifficultyIndex; // 0x210;
    int32_t committedPortraitIndex; // 0x214;
    int32_t tipsProgress; // 0x218;
    int32_t dialogActiveFlag; // 0x21c;

    static const int32_t PortraitPlayerTypes[4];
};

//609f50
class IngameMenu : public VisMenuWnd {
public:
    IngameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, uint32_t unk, const Rect& _r); // 440f23 (client: 44338a)
};

//609dc8
class LoadGameWindow : public VisWindow {
public:
    virtual ~LoadGameWindow() {} // 44f4b0 (client: 452fd0)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 43f63c (client: 441aa0)
    virtual void OnCreate() override; // 43ed94 (client: 4411f8)

    LoadGameWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SaveFileInfo* unk); // 43ecfb (client: 44115f)
public:
    SaveFileInfo* out_info;
    std::vector<std::string> file_names;
    std::vector<std::string> save_times;
    int32_t selected_index;
};

//609e50
class SaveGameWindow : public VisWindow {
public:
    virtual ~SaveGameWindow() {} // 44f540 (client: 453200)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 440726 (client: 442b8d)
    virtual void OnCreate() override; // 43fb2c (client: 441f90)

    SaveGameWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SaveFileInfo* unk); // 43fa42 (client: 441ea6)
    void CheckInput(); // 440cc4 (client: 44312b)

    static int __cdecl Compare(void const* a, void const* b); // 43faf4 (client: 441f58)
public:
    SaveFileInfo* out_info;
    std::vector<std::string> file_names;
    std::vector<std::string> save_times;
    int32_t selected_index;
    char* empty_cell_text;
};

//609ed8
class VisButtonSaveGame : public VisButton {
public:
    virtual ~VisButtonSaveGame(); // 44f650 (client: 453310)

    virtual int32_t OnKeyDown(uint32_t wparam) override; // 44f5f0 (client: 4532b0)

    VisButtonSaveGame(int32_t _id, const RECT& r, const char* _caption, CGameFont* _font, uint16_t* _clr, int32_t _msgid, int32_t _charid, const char* hint); // 44f5a0 (client: 453260)
};

//60a200
class GameOptionsWindow : public VisWindow {
public:
    virtual ~GameOptionsWindow() {} // 443cbb (client: 44628d)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 443cd7 (client: 4462a9)
    virtual void OnCreate() override; // 442646 (client: 444c18)

    GameOptionsWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b) : VisWindow(_id, l, t, r, b, nullptr) {}; // 44260f (client: 444be1)
};

//609fd8
class EndGameMenu : public VisMenuWnd {
public:
    EndGameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitm, uint32_t unk, const Rect& _r, int32_t unk2); // 441357 (client: 44387d)
};

//60a0e8
class ExitGameMenu : public VisMenuWnd {
public:
    ExitGameMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const Rect& _r); // 44186e (client: 443e3d)
};

//609cb0
class SoundPreferencesDialogVisualObject : public VisWindow {
public:
    SoundPreferencesDialogVisualObject(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* _bitmap, SoundSettings* pset); // 43d917 (client: 43fd7b)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 43e6f0 (client: 440b54)
    virtual void OnCreate() override; // 43d959 (client: 43fdbd)

    int32_t ConvVolumeToSlider(int32_t vol, int32_t max_val) { return max_val - (sqrt((float)-vol / (float)max_val) * (float)max_val); } // 45ca10 (client: 46063e)
    int32_t ConvSliderToVolume(int32_t pos, int32_t max_val) { // 45ca45 (client: 460673)
        float v = (float)(pos - max_val) / (float)max_val;
        return max_val * -(v * v);
    }
public:
    MusicPlayer* music_player;
    int32_t track_index;
    SoundSettings* settings;
};

//60db28
class VisLogoWnd : public VisScreen {
public:
    VisLogoWnd(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4cd4d0 (client: 4d1e20)
    ~VisLogoWnd(); // 4cd53c (client: 4d1e8c)

    virtual void Draw() override; // 4cd8d1 (client: 4d2221)
    virtual void DrawBackground(Rect* rect) override {}; // 4cd91e (client: 4d226e)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4cd72e (client: 4d207e)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4cd6c2 (client: 4d2012)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 4cd6f8 (client: 4d2048)

    virtual void OnCreate() override; // 4cd5be (client: 4d1f0e)
    virtual void DoClose(uint32_t code); // 4cd666 (client: 4d1fb6) - 29 method

public:
    CBmp256* logoBitmap;
    int32_t step;
    uint32_t timeoutStart;
    uint32_t timeoutTicks;
    uint32_t drawPendingFlag;
};

//60b098
class VisConfirmMenu : public VisMenuWnd {
public:
    virtual ~VisConfirmMenu(); // 450bd0 (client: 4548d0)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 44f30d (client: 452632)
    virtual void OnCreate() override; // 44f0e8 (client: 45240d)

    VisConfirmMenu(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const char* _txt, const Rect& _r); // 44f0a2 (client: 4523c7)

public:
    const char* txt;
};

//60af78
class VisMissionFailed : public VisMessageBoxWithList {
public:
    virtual ~VisMissionFailed(); // 450b30 (client: 454830)
    virtual void OnCreate() override; // 44e8ca (client: 451bef)

    VisMissionFailed(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::string& _txt); // 44e875 (client: 451b9a)
};

//60b008
class VisCutScenesDlg : public VisMessageBox {
public:
    virtual ~VisCutScenesDlg(); // 450b80 (client: 454880)

    VisCutScenesDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::vector<std::string>& _payload); // 44eabb (client: 451de0)


    virtual CVisualObject* CreateContent(const void* data, const RECT& r) override; // 44eb08 (client: 451e2d)
};

//60e140
class VisListBoxDiplomacy : public VisListBox {
public:
    virtual ~VisListBoxDiplomacy(); // 4dceba (client: 4e183d)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4dd7f3 (client: 4e2176)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4dd44a (client: 4e1dcd)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 4dd8c5 (client: 4e2248)
    virtual int32_t IsValidIndex(int32_t idx) override; // 4dd098 (client: 4e1a1b)
    virtual void DrawItem(int32_t idx, Point pos, uint16_t* clr) override; // 4dd0bd (client: 4e1a40)
    virtual void SelectItem(int32_t idx) override; // 4dcf98 (client: 4e191b)
    virtual void DrawSelection(Point pos, const Rect& r) override; // 4e3d30 (client: 4e9cc0)

    VisListBoxDiplomacy(int32_t _id, const RECT& r, std::vector<DiplomacyEntry*>* _diplomacy, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _entry_height); // 4dc9fb (client: 4e137e)

    void WriteRadioState(); // 4dd1b2 (client: 4e1b35)
    void UpdateScrollBar(); // 4dd2c7 (client: 4e1c4a)
    void RestoreRect(); // 4dd424 (client: 4e1da7)
    void UpdateRadioPositions(int32_t vis_start_index); // 4dd54c (client: 4e1ecf)

public:
    std::vector<DiplomacyEntry*>* diplomacy; //0x94
    std::vector<VisCheckBoxGroup*>* enemy_radios; //0x98
    std::vector<VisCheckBoxGroup*>* ally_radios; //0x9c
    std::vector<VisCheckBoxGroup*>* see_radios; //0xa0
    std::vector<VisCheckBoxGroup*>* mute_radios; //0xa4
};

//60a4c8
class VisDiplomacy : public VisMessageBox {
public:
    virtual ~VisDiplomacy(); // 445d18 (client: 4483e9)

    VisDiplomacy(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const std::vector<DiplomacyEntry*>* _payload); // 445bcb (client: 44829c)

    virtual void ReadData(const void* buf) override; // 445d34 (client: 448405)
    virtual CVisualObject* CreateContent(const void* data, const RECT& r) override; // 445c2e (client: 4482ff)
    virtual void OnResult(int32_t code) override; // 445cf1 (client: 4483c2)
public:
    // Points at MainWindow's std::vector<DiplomacyEntry*>* variable (the binary puns it
    // through a const CArray* ctor parameter), so ReadData re-reads the current array.
    std::vector<DiplomacyEntry*>** diplomacy; //0x78
};

//60e650
class VisTipsDialog : public VisScreen {
public:
    virtual ~VisTipsDialog(); // 4e4510 (client: 4e98b0)

    virtual void DrawBackground(Rect* rect) override; // 4e27cd (client: 4e7151)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4e2b95 (client: 4e7519)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4e2c42 (client: 4e75c6)
    virtual int32_t OnKeyDown(uint32_t wparam) override { return 0; } // 4e2c33 (client: 4e75b7)

    VisTipsDialog(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const char* txt); // 4e2541 (client: 4e6ec5)

    void InitTipsDialog(int32_t l, int32_t t, int32_t r, int32_t b, const char* txt); // 4e25c1 (client: 4e6f45)
    void SetText(const char* text); // 4e2b73 (client: 4e74f7)

public:
    uint8_t __unused__[12];
};

//60e6d8
class VisQuestStatus : public VisScreen {
public:
    virtual ~VisQuestStatus(); // 4e2ef4 (client: 4e7878)

    virtual void Draw() override; // 4e2f76 (client: 4e78fa)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4e4530 (client: 4e9cd0)

    VisQuestStatus(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4e2e3d (client: 4e77c1)

public:
    CSprite256* icon;
};

#endif
