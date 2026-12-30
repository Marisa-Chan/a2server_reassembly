#ifndef A2_VIS_INVENTORY_H
#define A2_VIS_INVENTORY_H

#pragma once
#include "core/vec_util.h"
#include "vis_core.h"

// Puts `entry` back into `list` the way VisInvBase::SplitItem took it from `slot`: units return
// to the stack still sitting in that slot, a wholly taken entry is inserted back into it.
void RestoreTakenEntry(std::vector<TokenEntry*>& list, TokenEntry* entry, int32_t slot);

//60c9b0
class VisInvBase : public CVisualObject {
public:
    VisInvBase(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4a4938 (client: 4a8968)

    virtual ~VisInvBase(); // 4a4acc (client: 4a8afc)
    virtual const char* GetHint() override; // 4a4cf8 (client: 4a8d28)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4a5de0 (client: 4a9e0f)
    virtual int32_t InsertItem(TokenEntry* entry, int32_t idx); // 4a554f (client: 4a957e)
    virtual int32_t AppendItem(TokenEntry* entry); // 4a56c3 (client: 4a96f2)
    virtual TokenEntry* TakeItemById(uint32_t id); // 4a57a1 (client: 4a97d0)
    virtual TokenEntry* SplitItem(TokenEntry* entry, int32_t num); // 4a58dc (client: 4a990b)
    virtual int32_t GetSlotAt(const Point& pt); // 4a79a0 (client: 4ab810)
    virtual int32_t GetSlotAtPoint(const Point& pt); // 4a7990 (client: 4ab800)
    virtual void BindGridSource(std::vector<TokenEntry*>* arr); // 4a4da9 (client: 4a8dd9)
    virtual void BindUnitInventory(CGameObject* uni); // 4a4d05 (client: 4a8d35)
    virtual void UpdateVisibleStart(); // 4a4e28 (client: 4a8e58)
    virtual void InitCellArrays(); // 4a4c2f (client: 4a8c5f)
    virtual TokenEntry* PickupSlotItem(int32_t idx, int32_t num); // 4a5aae (client: 4a9add)
    virtual int32_t PlaceDraggedItem(int32_t idx); // 4a5c39 (client: 4a9c68)
    virtual int32_t GetTransferTab(); // 4a79b0 (client: 4ab820)

    int32_t GetVisibleStart(); // 46fb90 (client: 472fd0)
    int32_t HasAnimatingCells(); // 41f940 (client: 4207b0)
    void RefreshCellSprites(); // 4a4ebc (client: 4a8eec)
    void InitGlowOffsets(); // 4a4bcb (client: 4a8bfb)
    void ScrollCellsBack(); // 4a5350 (client: 4a937f)
    void ScrollCellsForward(); // 4a51c9 (client: 4a91f8)
    void TickCellAnims(); // 4a5e12 (client: 4a9e41)
    void DrawGlowTrail(int32_t x, int32_t y, int32_t idx); // 4a5fab (client: 4a9fda)

public:
    std::vector<CSprite256*> spr_cells;
    std::vector<uint32_t> cell_update_counter;
    std::vector<TokenEntry*>* grid_source;
    int32_t visible_columns;
    int32_t visible_rows;
    int32_t* visible_startref;
    int32_t random_offsets1[1024];
    int32_t random_offsets2[1024];
    std::vector<uint32_t> anim_frames;
    uint32_t anim_last_tick;
    int32_t has_anim_visible_cells;
};

//60ca60
class VisBagInventory : public VisInvBase {
public:
    virtual ~VisBagInventory(); // 4a7830 (client: 4aba40)
    // Tangar pack_scrolling (PSCRL_gameInventory, client vtable slot 0x5D8BAC):
    // the retail class inherits CVisualObject::OnKeyDown; the patched client
    // pages through the bags with PageUp/PageDown.
    virtual int32_t OnKeyDown(uint32_t wparam) override;

    virtual const char* GetHint() override; // 4a765d (client: 4ab68b)
    virtual void Draw() override; // 4a6449 (client: 4aa478)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4a7441 (client: 4ab46f)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4a716f (client: 4ab19d)
    virtual int32_t OnWmUser(uint32_t wparam, Point pos) override; // 4a741d (client: 4ab44b)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4a6e57 (client: 4aae86)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4a70ec (client: 4ab11a)
    virtual int32_t OnLButtonDblClk(uint32_t wparam, Point pos) override; // 4a6f44 (client: 4aaf73)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 4a6f32 (client: 4aaf61)
    virtual int32_t OnRButtonUp(uint32_t wparam, Point pos) override; // 4a715d (client: 4ab18b)
    virtual int32_t OnRButtonDblClk(uint32_t wparam, Point pos) override; // 4a70da (client: 4ab108)

    virtual int32_t InsertItem(TokenEntry* entry, int32_t idx) override; // 4a79f0 (client: 4ab9d0)
    virtual int32_t AppendItem(TokenEntry* entry) override; // 4a79c0 (client: 4ab9a0)
    virtual int32_t GetSlotAt(const Point& pt) override; // 4a6d11 (client: 4aad40)
    virtual int32_t GetTransferTab() override; // 4a7a20 (client: 4aba00)

    VisBagInventory(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4a630b (client: 4aa33a)

public:
};

//60d0e8
class VisInvExtBase : public VisInvBase {
public:
    VisInvExtBase(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4b4a0c (client: 4b93dc)
    virtual ~VisInvExtBase(); // 4b4aec (client: 4b94bc)

    virtual const char* GetHint() override; // 4b4c64 (client: 4b9634)
    virtual void Draw() override; // 4b5072 (client: 4b9a42)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b5bbe (client: 4ba58d)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b5d19 (client: 4ba6e8)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b5d5c (client: 4ba72b)
    virtual int32_t OnLButtonDblClk(uint32_t wparam, Point pos) override; // 4b5f3f (client: 4ba90d)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 4b62a2 (client: 4bac6c)
    virtual int32_t OnRButtonUp(uint32_t wparam, Point pos) override; // 4b62b4 (client: 4bac7e)
    virtual int32_t OnRButtonDblClk(uint32_t wparam, Point pos) override; // 4b62c6 (client: 4bac90)

    virtual int32_t GetSlotAt(const Point& pt) override; // 4b4fa3 (client: 4b9973)
    virtual int32_t GetSlotAtPoint(const Point& pt) override; // 4b4e88 (client: 4b9858)
    virtual void BindGridSource(std::vector<TokenEntry*>* arr) override; // 4b4d91 (client: 4b9761)
    virtual int32_t GetTransferTab() override; // 4b9e40 (client: 4be810)

    virtual void InitCellRects(); // 4b9e30 (client: 4be800)
    virtual void ReplaceGridEntries(std::vector<TokenEntry*>* arr); // 4b4daa (client: 4b977a)
    virtual void LoadBitmaps(); // 4b9e50 (client: 4be820)
    virtual void FreeBitmaps(); // 4b9e60 (client: 4be830)

    int32_t EndItemDrag(); // 4b5b81 (client: 4ba550)
    int32_t StartItemDrag(int32_t idx); // 4b5a6c (client: 4ba43b)
    void FreeSpeechSfx(); // 4b4ba9 (client: 4b9579)
    void FreeGridSfx(); // 4b4c1c (client: 4b95ec)
    void LoadGridSfx(); // 4b4bc5 (client: 4b9595)
    void RefreshGrid(); // 4b4d33 (client: 4b9703)
    void ClampVisibleStart(); // 4b4fd1 (client: 4b99a1)

public:
    VisShop* shop;
    CSound snd_speech;
    CSound snd_put_on;
    CSound snd_put_off;
    CSound snd_scroll;
    int32_t gap_0x20c0; //unk type
    Rect* cell_rects;
};

//60d1a8
class VisShopShelfGrid : public VisInvExtBase {
public:
    virtual ~VisShopShelfGrid(); // 4b6522 (client: 4baeec)

    virtual const char* GetHint() override; // 4b6f8d (client: 4bb957)
    virtual void Draw() override; // 4b70c0 (client: 4bba8a)

    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b7690 (client: 4bc05a)
    virtual int32_t OnWmUser(uint32_t wparam, Point pos) override; // 4b7433 (client: 4bbdfd)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b7562 (client: 4bbf2c)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b7412 (client: 4bbddc)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 4b777c (client: 4bc146)
    virtual int32_t OnMouseWheel(uint32_t wparam, Point pos) override;

    virtual int32_t InsertItem(TokenEntry* entry, int32_t idx) override; // 4b790d (client: 4bc2d7)
    virtual TokenEntry* SplitItem(TokenEntry* entry, int32_t num) override; // 4b7a9f (client: 4bc469)

    virtual int32_t PlaceDraggedItem(int32_t idx) override; // 4b7d1c (client: 4bc6e6)
    virtual int32_t GetTransferTab() override; // 4b9e70 (client: 4be840)
    virtual void InitCellRects() override; // 4b6d46 (client: 4bb710)

    virtual void LoadBitmaps() override; // 4b663c (client: 4bb006)
    virtual void FreeBitmaps() override; // 4b6bc7 (client: 4bb591)

    void ClearCategoryGrids(); // 4b7859 (client: 4bc223)
    void SelectCategoryGrid(int32_t category); // 4b73e4 (client: 4bbdae)
    void DrawUpArrowHover(); // 4b7264 (client: 4bbc2e)
    void DrawUpArrowIdle(); // 4b72c1 (client: 4bbc8b)
    void DrawDownArrowHover(); // 4b731e (client: 4bbce8)
    void DrawDownArrowIdle(); // 4b7381 (client: 4bbd4b)

    VisShopShelfGrid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4b63f7 (client: 4badc1)

public:
    int32_t gap_0x20c8; //unk type
    Rect up_arrow_rect;
    Rect down_arrow_rect;
    CBmp64* arrow1;
    CBmp64* arrow3;
    CBmp64* arrow2;
    CBmp64* arrow4;
    CBmp64* shop_inv;
    std::vector<TokenEntry*> category_grids[4];
};

//60d910
class VisShopShelfGridKaarg : public VisShopShelfGrid {
public:
    virtual void LoadBitmaps() override; // 4b69ee (client: 4bb3b8)

    VisShopShelfGridKaarg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4c6cd0 (client: 4cb670)
};

//60d850
class VisShopShelfGridDruid : public VisShopShelfGrid {
public:
    virtual void LoadBitmaps() override; // 4b6815 (client: 4bb1df)

    VisShopShelfGridDruid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4c6c40 (client: 4cb5e0)
};

//60d268
class VisShopBagGrid : public VisInvExtBase {
public:
    virtual ~VisShopBagGrid(); // 4b80d9 (client: 4bcaa3)

    virtual const char* GetHint() override; // 4b8339 (client: 4bcd03)
    virtual void Draw() override; // 4b846c (client: 4bce36)

    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b88ec (client: 4bd2b6)
    virtual int32_t OnWmUser(uint32_t wparam, Point pos) override; // 4b877a (client: 4bd144)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b87ce (client: 4bd198)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b87ad (client: 4bd177)
    virtual int32_t OnKeyDown(uint32_t wparam) override;
    virtual int32_t OnMouseWheel(uint32_t wparam, Point pos) override;

    virtual int32_t InsertItem(TokenEntry* entry, int32_t idx) override; // 4b9ed0 (client: 4be8a0)
    virtual int32_t AppendItem(TokenEntry* entry) override; // 4b9ea0 (client: 4be870)

    virtual int32_t GetTransferTab() override; // 4b9f00 (client: 4be8d0)
    virtual void InitCellRects() override; // 4b8102 (client: 4bcacc)

    void DrawUpArrowHover(); // 4b860e (client: 4bcfd8)
    void DrawUpArrowIdle(); // 4b8666 (client: 4bd030)
    void DrawDownArrowHover(); // 4b86be (client: 4bd088)
    void DrawDownArrowIdle(); // 4b871c (client: 4bd0e6)

    VisShopBagGrid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4b7fe5 (client: 4bc9af)
public:
    int32_t gap_0x20c8; //unk type
    Rect up_arrow_rect;
    Rect down_arrow_rect;
};

//60d328
class VisShopBuyGrid : public VisInvExtBase {
public:
    virtual ~VisShopBuyGrid(); // 4b8cc5 (client: 4bd68f)

    virtual const char* GetHint() override; // 4b90cf (client: 4bda99)
    virtual void Draw() override; // 4b9155 (client: 4bdb1f)

    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4b92f9 (client: 4bdcc3)

    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4b93ae (client: 4bdd78)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4b93cf (client: 4bdd99)
    virtual int32_t OnLButtonDblClk(uint32_t wparam, Point pos) override; // 4b9436 (client: 4bde00)

    virtual int32_t InsertItem(TokenEntry* entry, int32_t idx) override; // 4b9457 (client: 4bde21)
    virtual int32_t AppendItem(TokenEntry* entry) override; // 4b949a (client: 4bde64)

    virtual TokenEntry* PickupSlotItem(int32_t idx, int32_t num) override; // 4b9c3c (client: 4be606)
    virtual int32_t PlaceDraggedItem(int32_t idx) override; // 4b9790 (client: 4be15a)
    virtual int32_t GetTransferTab() override; // 4b9f10 (client: 4be8e0)
    virtual void InitCellRects() override; // 4b8e9a (client: 4bd864)

    virtual void LoadBitmaps() override; // 4b8d43 (client: 4bd70d)
    virtual void FreeBitmaps() override; // 4b8e43 (client: 4bd80d)

    virtual TokenEntry* TakeItemByIdAndSlot(int32_t match_id, int32_t slot_code); // 4b95c5 (client: 4bdf8f)

    int32_t IsBuyGridFull(TokenEntry* entry); // 4b91f9 (client: 4bdbc3)
    VisShopBuyGrid(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, VisShop* shop); // 4b8bba (client: 4bd584)

    void ClearBuyEntries(); // 4b970e (client: 4be0d8)
    int32_t DropDraggedItem(int32_t idx); // 4b9b2f (client: 4be4f9)
public:
    int32_t gap_0x20c8; //unk type
    Rect up_arrow_rect;
    Rect down_arrow_rect;
    CBmp64* shoptable;
    int32_t gap_0x20f0; //unk type
    std::vector<TokenEntry*> entries;
};

// VTable at 60da00
class VisSpellBook : public CVisualObject {
public:
    virtual ~VisSpellBook(); // 4cb050 (client: 4cf9d0)

    virtual const char* GetHint() override; // 4c9a6f (client: 4ce3ff)
    virtual void Draw() override; // 4ca2a1 (client: 4cec31)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 4caad7 (client: 4cf465)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 4caf8c (client: 4cf912)
    virtual int32_t OnWmUser(uint32_t wparam, Point pos) override; // 4caff5 (client: 4cf97b)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 4cad6a (client: 4cf6f0)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 4caea6 (client: 4cf82c)
    virtual int32_t OnLButtonDblClk(uint32_t wparam, Point pos) override; // 4cadee (client: 4cf774)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 4cadd2 (client: 4cf758)
    virtual int32_t OnRButtonUp(uint32_t wparam, Point pos) override; // 4caf70 (client: 4cf8f6)
    virtual int32_t OnRButtonDblClk(uint32_t wparam, Point pos) override; // 4cae94 (client: 4cf81a)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 4cac9b (client: 4cf621)

    void ClearSpellSelection(); // 4caa69 (client: 4cf3f7)

    int32_t HitTestSpellCell(Point* pos); // 4ca7c2 (client: 4cf150)
    void SelectScrollEntry(int32_t idx); // 4ca925 (client: 4cf2b3)
    int32_t IsSpellAvailable(int32_t id); // 4ca89b (client: 4cf229)
    int32_t IsSpellEffectActive(int32_t id); // 4ca8e0 (client: 4cf26e)
    int32_t GetActiveSlot(); // 41f9b0 (client: 4208e0)
    int32_t HasSelectedSpell(); // 41f9e0 (client: 420910)
    int32_t NeedsUnitTarget(); // 4caaa7 (client: 4cf435)

    VisSpellBook(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 4c99c7 (client: 4ce357)

public:
    int32_t dirty;
    int32_t pressed;
    int32_t selected;
    int32_t spell;
};

// Sub-rectangle of the 80x80 scroll .16a sprite containing its top-right spell icon
// (completely disjoint from the scroll artwork across all 29 spells).
constexpr int32_t kItemSpellIconLeft         = 46;
constexpr int32_t kItemSpellIconTop          = 0;
constexpr int32_t kItemSpellIconRight        = 80;
constexpr int32_t kItemSpellIconBottom       = 31;
constexpr int32_t kItemSphereIconRightAnchor = 76;
constexpr int32_t kItemSphereIconTop         = 5;

struct SphereIconImage {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint32_t> pixels; // Straight RGBA8888 (lodepng byte order: R | G<<8 | B<<16 | A<<24)
};

struct ItemIconOverlay {
    int32_t spell_id = 0;
    int32_t sphere = 0;

    bool IsEmpty() const {
        return this->spell_id == 0 && this->sphere == 0;
    }
};

ItemIconOverlay GetItemIconOverlay(const TokenEntry* entry);
CA16* GetScrollSpellSprite(int32_t spell_id);
const SphereIconImage* GetSphereOverlayIcon(int32_t sphere);
void DrawItemIconOverlay(int32_t spell_id, int32_t sphere, int32_t cell_x, int32_t cell_y);
void DrawItemIconOverlay(const TokenEntry* entry, int32_t cell_x, int32_t cell_y);
void FreeItemOverlayIcons();

#endif
