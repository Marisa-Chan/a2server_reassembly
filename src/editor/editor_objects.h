#pragma once

#include <afxwin.h>
#include <afxtempl.h>
#include <cstdint>

#include "assert_offset.h"
#include "editor/editor_gfx.h"

class CMapEditorView;

// Lightweight view/map context used by CGameObject rendering & grid registration
struct EditorViewContext {
    int32_t scroll_x;
    int32_t scroll_y;
    int32_t view_tiles_y;
    int32_t view_tiles_x;
    class CGameObject** grid_units;      // layer 2 (view + 0x98)
    class CGameObject** grid_layer3;     // layer 3 (view + 0x9C)
    class CGameObject** grid_structures; // layer 1 (view + 0xA0)
    class CGameObject** grid_backpacks;  // layer 0 (view + 0xA4)
    class CGameObject** grid_corpses;    // layer 4 (view + 0xA8)
    int32_t map_width;
    uint16_t* map_tiles;
    int8_t* map_heights;
    float sun_angle;
};

void EditorView_GetContext(CMapEditorView* view, EditorViewContext* out);

// Global rendering flags
extern int32_t g_DrawOverlay;       // editor: 47a5c0 (init 1)
extern int32_t g_AnimateStructures; // editor: 49f294 (init 0)

#pragma pack(push, 1)

// Editor item entry (vtable 468e5c, sizeof 0x1A)
class EditorItem {
public:
    EditorItem();
    EditorItem(const EditorItem& other); // editor: 4054f0
    virtual ~EditorItem(); // editor: 4054d0

public:
    uint16_t item_id;    // +0x04
    uint16_t count;      // +0x06
    uint8_t flags_08;    // +0x08
    uint8_t flags_09;    // +0x09
    uint8_t pad_0a[4];   // +0x0A
    uint32_t price;      // +0x0E
    uint32_t effect1;    // +0x12
    uint32_t effect2;    // +0x16
};
ASSERT_SIZE(EditorItem, 0x1A);
ASSERT_OFFSET(EditorItem, item_id, 0x04);
ASSERT_OFFSET(EditorItem, count, 0x06);
ASSERT_OFFSET(EditorItem, flags_08, 0x08);
ASSERT_OFFSET(EditorItem, price, 0x0E);
ASSERT_OFFSET(EditorItem, effect1, 0x12);
ASSERT_OFFSET(EditorItem, effect2, 0x16);

#pragma pack(pop)

// Editor player entry (CRuntimeClass 468e68, vtable 468e80, sizeof 0x48)
class CPlayer : public CObject {
    DECLARE_DYNAMIC(CPlayer)
public:
    CPlayer(); // editor: 405540
    CPlayer(const CPlayer& other); // editor: 405610
    CPlayer(int32_t player_id, int32_t color); // editor: 4056c0
    virtual ~CPlayer(); // editor: 4055d0
    virtual void Dump(CDumpContext& dc) const; // editor: 405780

public:
    int32_t id;             // +0x04
    int32_t color_idx;      // +0x08
    int32_t money;          // +0x0C
    char name[32];          // +0x10
    int32_t flags;          // +0x30
    CWordArray diplomacy;   // +0x34 (0x14 bytes)
};
ASSERT_SIZE(CPlayer, 0x48);
ASSERT_OFFSET(CPlayer, id, 0x04);
ASSERT_OFFSET(CPlayer, color_idx, 0x08);
ASSERT_OFFSET(CPlayer, money, 0x0C);
ASSERT_OFFSET(CPlayer, name, 0x10);
ASSERT_OFFSET(CPlayer, flags, 0x30);
ASSERT_OFFSET(CPlayer, diplomacy, 0x34);

#pragma pack(push, 1)

// Base editor map entity (CRuntimeClass 468fc8, vtable 469088, sizeof 0x117)
class CGameObject : public CObject {
    DECLARE_DYNAMIC(CGameObject)
public:
    CGameObject(); // editor: 40a380
    CGameObject(const CGameObject& other); // editor: 40a500
    virtual ~CGameObject(); // editor: 40a9a0

    virtual void SetFlag7E(int32_t val); // editor: 40a490 (slot 3)
    virtual int32_t GetVMethod4(); // editor: 40a4b0 (slot 4)
    virtual int32_t GetVMethod5(); // editor: 40a4b0 (slot 5)
    virtual int32_t GetTileWidth(); // editor: 40a4b0 (slot 6)
    virtual int32_t GetTileHeight(); // editor: 40a4b0 (slot 7)
    virtual void Draw(int32_t tx, int32_t ty, int32_t light); // editor: 40a4c0 (slot 8)
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3); // editor: 40a4c0 (slot 9)
    virtual void DrawSelection(int32_t tx, int32_t ty, int32_t param3); // editor: 40a4c0 (slot 10)
    virtual void DrawMinimap(int32_t ox, int32_t oy, int32_t shift); // editor: 40a4c0 (slot 11)
    virtual void RegisterOnView(); // editor: 40a4d0 (slot 12)
    virtual int32_t GetVMethod13(); // editor: 40ae10 (slot 13)
    virtual void VMethod14(); // editor: 40a4d0 (slot 14)
    virtual void Dump(CDumpContext& dc) const; // editor: 40ade0 (slot 15)
    virtual void VMethod16(); // editor: 40ae00 (slot 16)

    void Init(uint16_t id, int32_t type_id, int32_t x, int32_t y, int32_t z, int32_t angle, int32_t anim_frame, int16_t hp_regen, int16_t hp); // editor: 40aa80
    void UpdateScreenCoords(); // editor: 40aae0
    void RegisterOnGrid(int32_t layer, CGameObject* value); // editor: 40acd0
    void DrawHealthBar(int32_t x1, int32_t x2, int32_t y, int32_t filled_w, uint16_t c_hi, uint16_t c_mid, uint16_t c_lo); // editor: 40ae20
    void DrawIdLabel(int32_t unused1, int32_t unused2); // editor: 40afc0

public:
    uint16_t id;                   // +0x004
    int32_t x;                     // +0x006
    int32_t y;                     // +0x00A
    int32_t z;                     // +0x00E
    CPlayer* player;               // +0x012
    int32_t field_16;              // +0x016
    int32_t field_1a;              // +0x01A
    int32_t field_1e;              // +0x01E
    int32_t type_id;               // +0x022
    int32_t face;                  // +0x026
    int32_t draw_x;                // +0x02A
    int32_t draw_y;                // +0x02E
    int32_t field_32;              // +0x032
    int32_t tile_x;                // +0x036
    int32_t tile_y;                // +0x03A
    int32_t grid_min_x;            // +0x03E
    int32_t grid_min_y;            // +0x042
    int32_t grid_max_x;            // +0x046
    int32_t grid_max_y;            // +0x04A
    int32_t visible;               // +0x04E
    int32_t screen_x;              // +0x052
    int32_t screen_y;              // +0x056
    int32_t center_world_x;        // +0x05A
    int32_t center_world_y;        // +0x05E
    int32_t screen_center_x;       // +0x062
    int32_t screen_center_y;       // +0x066
    int32_t altitude;              // +0x06A
    int32_t angle;                 // +0x06E
    int32_t anim_frame;            // +0x072
    int32_t state;                 // +0x076
    int32_t field_7a;              // +0x07A
    int32_t field_7e;              // +0x07E
    int32_t group_id;              // +0x082
    int32_t field_86;              // +0x086
    uint8_t field_8a;              // +0x08A
    uint8_t field_8b;              // +0x08B
    uint16_t field_8c;             // +0x08C
    int32_t field_8e;              // +0x08E
    int32_t field_92;              // +0x092
    int32_t field_96;              // +0x096
    int32_t field_9a;              // +0x09A
    int32_t field_9e;              // +0x09E
    int32_t field_a2;              // +0x0A2
    int32_t field_a6;              // +0x0A6
    int32_t field_aa;              // +0x0AA
    CArray<uint16_t> word_array;   // +0x0AE (0x14 bytes)
    int32_t field_c2;              // +0x0C2
    uint8_t pad_c6[8];             // +0x0C6
    CArray<EditorItem*> items;     // +0x0CE (0x14 bytes)
    int32_t field_e2;              // +0x0E2
    CMapEditorView* view;          // +0x0E6
    char name_ea[12];              // +0x0EA
    char name_f6[12];              // +0x0F6
    int16_t hp;                    // +0x102
    int16_t field_104;             // +0x104
    int16_t max_hp;                // +0x106
    int16_t field_108;             // +0x108
    int16_t hp_regen;              // +0x10A
    int16_t field_10c;             // +0x10C
    uint8_t pad_10e[4];            // +0x10E
    int32_t dirty;                 // +0x112
    uint8_t field_116;             // +0x116
};
ASSERT_SIZE(CGameObject, 0x117);
ASSERT_OFFSET(CGameObject, id, 0x04);
ASSERT_OFFSET(CGameObject, player, 0x12);
ASSERT_OFFSET(CGameObject, type_id, 0x22);
ASSERT_OFFSET(CGameObject, tile_x, 0x36);
ASSERT_OFFSET(CGameObject, screen_center_x, 0x62);
ASSERT_OFFSET(CGameObject, altitude, 0x6A);
ASSERT_OFFSET(CGameObject, group_id, 0x82);
ASSERT_OFFSET(CGameObject, word_array, 0xAE);
ASSERT_OFFSET(CGameObject, items, 0xCE);
ASSERT_OFFSET(CGameObject, view, 0xE6);
ASSERT_OFFSET(CGameObject, hp, 0x102);
ASSERT_OFFSET(CGameObject, max_hp, 0x106);
ASSERT_OFFSET(CGameObject, dirty, 0x112);

// Backpack / sack entity (CRuntimeClass 469040, vtable 4690e4, sizeof 0x117)
class CBackPack : public CGameObject {
    DECLARE_DYNAMIC(CBackPack)
public:
    CBackPack(); // editor: 40b0a0
    CBackPack(const CBackPack& other); // editor: 40b1c0
    virtual ~CBackPack(); // editor: 40b0e0

    virtual int32_t GetTileWidth() override; // editor: 4040e0
    virtual int32_t GetTileHeight() override; // editor: 4040e0
    virtual void Draw(int32_t tx, int32_t ty, int32_t light) override; // editor: 40b1e0
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40b270
    virtual void RegisterOnView() override; // editor: 40b350
    virtual void Dump(CDumpContext& dc) const; // editor: 40b360
};
ASSERT_SIZE(CBackPack, 0x117);

// Structure / building entity (CRuntimeClass 468fe0, vtable 469138, sizeof 0x117)
class CStructure : public CGameObject {
    DECLARE_DYNAMIC(CStructure)
public:
    CStructure(); // editor: 40b380
    CStructure(const CStructure& other); // editor: 40b4a0
    virtual ~CStructure(); // editor: 40b3c0

    virtual int32_t GetTileWidth() override; // editor: 40bc60
    virtual int32_t GetTileHeight() override; // editor: 40bc70
    virtual void Draw(int32_t tx, int32_t ty, int32_t light) override; // editor: 40b570
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40b730
    virtual void DrawSelection(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40b930
    virtual void DrawMinimap(int32_t ox, int32_t oy, int32_t shift) override; // editor: 40bc80
    virtual void RegisterOnView() override; // editor: 40b4c0
    virtual void Dump(CDumpContext& dc) const; // editor: 40bc40

    int32_t IsShop() const; // editor: 40b4d0
    int32_t IsInn() const; // editor: 40b510
    int32_t IsPointer() const; // editor: 40b550
};
ASSERT_SIZE(CStructure, 0x117);

// Variable-size bridge base (CRuntimeClass 468ff8, vtable 469188, sizeof 0x11F)
class CBridge : public CStructure {
    DECLARE_DYNAMIC(CBridge)
public:
    CBridge(int32_t w, int32_t h); // editor: 40bd70
    CBridge(const CBridge& other); // editor: 40bee0
    virtual ~CBridge(); // editor: 40be00

    virtual int32_t GetTileWidth() override; // editor: 40bda0
    virtual int32_t GetTileHeight() override; // editor: 40bdb0
    virtual void SetBridgeSize(int32_t w, int32_t h); // editor: 40bdc0 (slot 17)

public:
    int32_t bridge_width;  // +0x117
    int32_t bridge_height; // +0x11B
};
ASSERT_SIZE(CBridge, 0x11F);
ASSERT_OFFSET(CBridge, bridge_width, 0x117);
ASSERT_OFFSET(CBridge, bridge_height, 0x11B);

// Vertical wooden bridge (CRuntimeClass 469010, vtable 46a820, sizeof 0x11F)
class CVerticalWoodenBridge : public CBridge {
    DECLARE_DYNAMIC(CVerticalWoodenBridge)
public:
    CVerticalWoodenBridge(int32_t w, int32_t h) : CBridge(w, h) {}
    CVerticalWoodenBridge(const CVerticalWoodenBridge& other) : CBridge(other) {}
    virtual ~CVerticalWoodenBridge() {} // editor: 422d80

    virtual void Draw(int32_t tx, int32_t ty, int32_t light) override; // editor: 40bf20
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40c070
};
ASSERT_SIZE(CVerticalWoodenBridge, 0x11F);

// Horizontal wooden bridge (CRuntimeClass 469028, vtable 46a868, sizeof 0x11F)
class CHorisontalWoodenBridge : public CBridge {
    DECLARE_DYNAMIC(CHorisontalWoodenBridge)
public:
    CHorisontalWoodenBridge(int32_t w, int32_t h) : CBridge(w, h) {}
    CHorisontalWoodenBridge(const CHorisontalWoodenBridge& other) : CBridge(other) {}
    virtual ~CHorisontalWoodenBridge() {} // editor: 422d80

    virtual void Draw(int32_t tx, int32_t ty, int32_t light) override; // editor: 40c080
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40c070
};
ASSERT_SIZE(CHorisontalWoodenBridge, 0x11F);

// Unit entity (CRuntimeClass 469058, vtable 4691d0, sizeof 0x196)
class CUnit : public CGameObject {
    DECLARE_DYNAMIC(CUnit)
public:
    CUnit(); // editor: 40c1d0
    CUnit(const CUnit& other); // editor: 40c2a0
    virtual ~CUnit(); // editor: 40c560

    virtual int32_t GetVMethod4() override; // editor: 40c260
    virtual int32_t GetVMethod5() override; // editor: 40c270
    virtual int32_t GetTileWidth() override; // editor: 40c750
    virtual int32_t GetTileHeight() override; // editor: 40c750
    virtual void Draw(int32_t tx, int32_t ty, int32_t light) override; // editor: 40c770
    virtual void DrawShadow(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40cf30
    virtual void DrawSelection(int32_t tx, int32_t ty, int32_t param3) override; // editor: 40d7e0
    virtual void DrawMinimap(int32_t ox, int32_t oy, int32_t shift) override; // editor: 40dbf0
    virtual void RegisterOnView() override; // editor: 40c710
    virtual void Dump(CDumpContext& dc) const; // editor: 40dcd0
    virtual void InitUnit(uint16_t id, int32_t type_id, int32_t x, int32_t y, int32_t z, CPlayer* player, int32_t angle, int32_t anim_frame, int16_t hp_regen, int16_t hp); // editor: 40c690 (slot 17)

public:
    uint8_t body;                  // +0x117
    uint8_t reaction;              // +0x118
    uint8_t mind;                  // +0x119
    uint8_t spirit;                // +0x11A
    int16_t mana;                  // +0x11B
    int16_t max_mana;              // +0x11D
    int16_t field_11f;             // +0x11F
    uint8_t speed;                 // +0x121
    int16_t carrying_weight;       // +0x122
    int16_t field_124;             // +0x124
    uint8_t scan_range;            // +0x126
    uint8_t field_127;             // +0x127
    int32_t exp;                   // +0x128
    int16_t field_12c;             // +0x12C
    int32_t spells_mask;           // +0x12E
    uint8_t field_132;             // +0x132
    uint8_t field_133;             // +0x133
    uint8_t field_134;             // +0x134
    int16_t field_135;             // +0x135
    uint8_t corpse_state;          // +0x137
    EditorItem* equipment[12];     // +0x138
    uint32_t unit_flags;           // +0x168
    int32_t field_16c;             // +0x16C
    int32_t field_170;             // +0x170
    CSprite256* custom_sprites;    // +0x174
    CSprite256* custom_spritesb;   // +0x178
    char hero_picture[16];         // +0x17C
    int32_t field_18c;             // +0x18C
    uint16_t field_190;            // +0x190
    int32_t field_192;             // +0x192
};
ASSERT_SIZE(CUnit, 0x196);
ASSERT_OFFSET(CUnit, body, 0x117);
ASSERT_OFFSET(CUnit, mana, 0x11B);
ASSERT_OFFSET(CUnit, max_mana, 0x11D);
ASSERT_OFFSET(CUnit, corpse_state, 0x137);
ASSERT_OFFSET(CUnit, equipment, 0x138);
ASSERT_OFFSET(CUnit, unit_flags, 0x168);
ASSERT_OFFSET(CUnit, custom_sprites, 0x174);
ASSERT_OFFSET(CUnit, custom_spritesb, 0x178);
ASSERT_OFFSET(CUnit, hero_picture, 0x17C);
ASSERT_OFFSET(CUnit, field_18c, 0x18C);
ASSERT_OFFSET(CUnit, field_192, 0x192);

// Air unit subtype (CRuntimeClass 469070, sizeof 0x196)
class CAirUnit : public CUnit {
    DECLARE_DYNAMIC(CAirUnit)
public:
    CAirUnit() = default;
    virtual ~CAirUnit() = default;
};
ASSERT_SIZE(CAirUnit, 0x196);

#pragma pack(pop)
