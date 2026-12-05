#pragma once

#include <afxwin.h>
#include <afxtempl.h>
#include <cstdint>

#include "assert_offset.h"
#include "editor/editor_objects.h"
#include "editor/editor_templates.h"

// Global brush / map editing flags
extern int32_t g_BrushRadius;        // editor: 47d75c (init 6)
extern int32_t g_RandomTiles;        // editor: 47afc4 (init 1)
extern int32_t g_SmoothBrush;        // editor: 47afd0 (init 1)
extern int32_t g_FlattenUnderStruct; // editor: 4a4a1c (init 0)

// Sack / item container entry (sizeof 0x4C)
class SackData {
public:
    SackData(); // editor: 412840
    SackData(const SackData& other); // editor: 4128a0
    ~SackData(); // editor: 412970

public:
    CDWordArray item_ids;        // +0x00 (0x14 bytes)
    CDWordArray effect_indices;  // +0x14 (0x14 bytes)
    CWordArray item_flags;       // +0x28 (0x14 bytes)
    uint32_t owner_id;           // +0x3C
    int32_t x;                   // +0x40
    int32_t y;                   // +0x44
    int32_t money;               // +0x48
};
ASSERT_SIZE(SackData, 0x4C);
ASSERT_OFFSET(SackData, item_ids, 0x00);
ASSERT_OFFSET(SackData, effect_indices, 0x14);
ASSERT_OFFSET(SackData, item_flags, 0x28);
ASSERT_OFFSET(SackData, owner_id, 0x3C);
ASSERT_OFFSET(SackData, x, 0x40);
ASSERT_OFFSET(SackData, y, 0x44);
ASSERT_OFFSET(SackData, money, 0x48);

#pragma pack(push, 1)

// Effect sub-item (sizeof 0x06)
struct EffectSubItem {
    uint16_t w0;
    union {
        int32_t value;
        struct {
            uint16_t w1;
            uint16_t w2;
        };
    };
};
ASSERT_SIZE(EffectSubItem, 0x06);

// Magic / item effect entry (sizeof 0x2E)
class EffectData {
public:
    EffectData(); // editor: 412a00
    EffectData(const EffectData& other); // editor: 412a40
    ~EffectData();

public:
    uint32_t item_idx;                                 // +0x00
    SackData* sack_ptr;                                // +0x04
    int32_t x;                                         // +0x08
    int32_t y;                                         // +0x0C
    uint16_t type;                                     // +0x10
    union {
        uint32_t target_id;                            // +0x12 (struct/unit effect)
        struct {
            uint16_t damage_min;                       // +0x12 (item magic)
            uint16_t damage_spread;                    // +0x14 (item magic)
        };
    };
    uint16_t spell_id;                                 // +0x16
    uint16_t spell_strength;                           // +0x18
    CArray<EffectSubItem, EffectSubItem> sub_items;    // +0x1A (0x14 bytes)
};
ASSERT_SIZE(EffectData, 0x2E);
ASSERT_OFFSET(EffectData, item_idx, 0x00);
ASSERT_OFFSET(EffectData, sack_ptr, 0x04);
ASSERT_OFFSET(EffectData, x, 0x08);
ASSERT_OFFSET(EffectData, y, 0x0C);
ASSERT_OFFSET(EffectData, type, 0x10);
ASSERT_OFFSET(EffectData, target_id, 0x12);
ASSERT_OFFSET(EffectData, spell_id, 0x16);
ASSERT_OFFSET(EffectData, sub_items, 0x1A);

#pragma pack(pop)

// Script trigger entry (sizeof 0xB8 = 46 dwords)
struct TriggerEntry {
    char name[128];        // +0x00
    int32_t check1_a;      // +0x80
    int32_t check1_b;      // +0x84
    int32_t check2_a;      // +0x88
    int32_t check2_b;      // +0x8C
    int32_t check3_a;      // +0x90
    int32_t check3_b;      // +0x94
    int32_t inst_ids[4];   // +0x98..+0xA4
    int32_t op1;           // +0xA8
    int32_t op2;           // +0xAC
    int32_t op3;           // +0xB0
    int32_t run_once;      // +0xB4
};
ASSERT_SIZE(TriggerEntry, 0xB8);
ASSERT_OFFSET(TriggerEntry, check1_a, 0x80);
ASSERT_OFFSET(TriggerEntry, inst_ids, 0x98);
ASSERT_OFFSET(TriggerEntry, op1, 0xA8);
ASSERT_OFFSET(TriggerEntry, run_once, 0xB4);

// Unit group entry (sizeof 0x10)
struct GroupData {
    int32_t group_id;    // +0x00
    int32_t repop_time;  // +0x04
    int32_t flags;       // +0x08
    int32_t instance_id; // +0x0C
};
ASSERT_SIZE(GroupData, 0x10);

// Shop structure settings (sizeof 0x54)
struct ShopData {
    uint32_t struct_id; // +0x00
    int32_t data[20];   // +0x04..+0x50
};
ASSERT_SIZE(ShopData, 0x54);

// Inn structure settings (sizeof 0x0C)
struct InnData {
    uint32_t struct_id;       // +0x00
    int32_t flags;            // +0x04
    int32_t delivery_item_id; // +0x08
};
ASSERT_SIZE(InnData, 0x0C);

// Pointer / sign structure settings (sizeof 0x0C)
struct PointerData {
    uint32_t struct_id;  // +0x00
    int32_t flags;       // +0x04
    int32_t instance_id; // +0x08
};
ASSERT_SIZE(PointerData, 0x0C);

// Music region settings (sizeof 0x1C)
struct MusicData {
    int32_t data[7];    // +0x00..+0x18
};
ASSERT_SIZE(MusicData, 0x1C);

// Global default structure settings (used when placing new buildings)
extern InnData g_DefaultInn;         // editor: 4a3838
extern PointerData g_DefaultPointer; // editor: 4a3848
extern ShopData g_DefaultShop;       // editor: 4a3858

// Base map data (no vtable, sizeof 0x3AC)
class MapDataBase {
public:
    MapDataBase(int32_t width, int32_t height, uint16_t default_tile, int8_t default_height); // editor: 421dd0
    MapDataBase(const MapDataBase& other); // editor: 4220e0
    explicit MapDataBase(const char* filename); // editor: 422dd0
    ~MapDataBase(); // editor: 429c10

    uint16_t GetTile(int32_t x, int32_t y) const; // editor: 422db0
    int8_t GetHeight(int32_t x, int32_t y) const; // editor: 424a40
    uint8_t GetObject(int32_t x, int32_t y) const; // editor: 424a60
    void SetHeight(int32_t x, int32_t y, int8_t h); // editor: 424a80
    void SetObject(int32_t x, int32_t y, uint8_t obj); // editor: 424aa0
    void SetTile(int32_t x, int32_t y, uint16_t tile); // editor: 426be0

    void AddStructureFromTemplate(CGameObject tmpl); // editor: 424ac0
    void AddStructureFromLoad(int32_t tx, int32_t ty, int32_t type_id, int16_t hp, int32_t player_id, uint16_t id); // editor: 424f80
    void AddBackpack(uint32_t id, int32_t tx, int32_t ty, SackData* sack); // editor: 4251f0
    uint32_t FindFreeId(); // editor: 425410
    void AddUnit(CUnit* unit); // editor: 4254e0
    void AddUnitFromLoad(CUnit* unit); // editor: 4256d0
    CBridge* AddBridge(int32_t tx, int32_t ty, int16_t hp, int32_t player_id, int32_t bw, int32_t bh, int32_t type_id); // editor: 425ab0

    void RemoveStructureAt(int32_t tx, int32_t ty); // editor: 425e40
    void RemoveUnitAt(int32_t tx, int32_t ty); // editor: 426110
    void UpdateOccupancyFlags(uint32_t mark_occupied); // editor: 426470
    CGameObject* FindObjectById(uint32_t id); // editor: 426690
    void RemoveBackpackAt(int32_t tx, int32_t ty); // editor: 426730
    uint32_t FindObjectAtTile(int32_t tx, int32_t ty); // editor: 4269f0

    void SmoothHeights(int32_t cx, int32_t cy); // editor: 426c00
    void FlattenStructuresNear(int32_t cx, int32_t cy); // editor: 426e80

    uint16_t* CycleTileVariant(int32_t x, int32_t y); // editor: 4272a0
    void ApplyRoadPattern(int32_t x, int32_t y); // editor: 4273b0
    void AutoTile(int32_t x, int32_t y); // editor: 427610

    void SaveMapSimple(const char* filename); // editor: 428070
    void SaveMap(const char* filename); // editor: 4283c0

public:
    int32_t width;                                                // +0x000
    int32_t height;                                               // +0x004
    int32_t version;                                              // +0x008
    uint16_t* tiles;                                              // +0x00C
    uint8_t* objects;                                             // +0x010
    int8_t* heights;                                              // +0x014
    float sun_angle;                                              // +0x018
    int32_t time_in_minutes;                                      // +0x01C
    int32_t darkness;                                             // +0x020
    int32_t contrast;                                             // +0x024
    CArray<CPlayer*, CPlayer*> players;                           // +0x028 (0x14)
    CPlayer* self_player;                                         // +0x03C
    CList<LogicItem*, LogicItem*> checks;                         // +0x040 (0x1C)
    CList<LogicItem*, LogicItem*> instances;                      // +0x05C (0x1C)
    CArray<TriggerEntry, TriggerEntry> triggers;                  // +0x078 (0x14)
    uint32_t next_id;                                             // +0x08C
    uint32_t max_group_id;                                        // +0x090
    uint32_t use_tiles;                                           // +0x094
    char map_name[64];                                            // +0x098
    int32_t rec_players;                                          // +0x0D8
    int32_t level;                                                // +0x0DC
    int32_t map_flags;                                            // +0x0E0
    int32_t id0_unk2;                                             // +0x0E4
    char author[512];                                             // +0x0E8
    CArray<SackData*, SackData*> sacks;                           // +0x2E8 (0x14)
    CArray<EffectData*, EffectData*> effects;                     // +0x2FC (0x14)
    CArray<GroupData*, GroupData*> groups;                        // +0x310 (0x14)
    CArray<ShopData*, ShopData*> shops;                           // +0x324 (0x14)
    CArray<InnData*, InnData*> inns;                              // +0x338 (0x14)
    CArray<PointerData*, PointerData*> pointers;                  // +0x34C (0x14)
    CArray<MusicData*, MusicData*> music;                         // +0x360 (0x14)
    int32_t global_music[7];                                      // +0x374
    CMap<uint16_t, uint16_t, CGameObject*, CGameObject*> objects_by_id; // +0x390 (0x1C)
};
ASSERT_SIZE(MapDataBase, 0x3AC);
ASSERT_OFFSET(MapDataBase, width, 0x000);
ASSERT_OFFSET(MapDataBase, tiles, 0x00C);
ASSERT_OFFSET(MapDataBase, heights, 0x014);
ASSERT_OFFSET(MapDataBase, sun_angle, 0x018);
ASSERT_OFFSET(MapDataBase, players, 0x028);
ASSERT_OFFSET(MapDataBase, self_player, 0x03C);
ASSERT_OFFSET(MapDataBase, checks, 0x040);
ASSERT_OFFSET(MapDataBase, instances, 0x05C);
ASSERT_OFFSET(MapDataBase, triggers, 0x078);
ASSERT_OFFSET(MapDataBase, next_id, 0x08C);
ASSERT_OFFSET(MapDataBase, map_name, 0x098);
ASSERT_OFFSET(MapDataBase, author, 0x0E8);
ASSERT_OFFSET(MapDataBase, sacks, 0x2E8);
ASSERT_OFFSET(MapDataBase, effects, 0x2FC);
ASSERT_OFFSET(MapDataBase, groups, 0x310);
ASSERT_OFFSET(MapDataBase, shops, 0x324);
ASSERT_OFFSET(MapDataBase, inns, 0x338);
ASSERT_OFFSET(MapDataBase, pointers, 0x34C);
ASSERT_OFFSET(MapDataBase, music, 0x360);
ASSERT_OFFSET(MapDataBase, global_music, 0x374);
ASSERT_OFFSET(MapDataBase, objects_by_id, 0x390);

// Full map data with precomputed terrain lightmaps (sizeof 0x3B8)
class MapData : public MapDataBase {
public:
    MapData(int32_t width, int32_t height, uint16_t default_tile, int8_t default_height); // editor: 42a190
    MapData(const MapData& other); // editor: 42a210
    explicit MapData(const char* filename); // editor: 42a2c0
    ~MapData(); // editor: 42a330

    void RecalcLighting(int32_t x1, int32_t y1, int32_t x2, int32_t y2); // editor: 42a3a0
    void CopyLightToDyn(); // editor: 42a620

public:
    uint8_t* light_map;     // +0x3AC
    uint8_t* dyn_light_map; // +0x3B0
    int32_t light_dirty;    // +0x3B4
};
ASSERT_SIZE(MapData, 0x3B8);
ASSERT_OFFSET(MapData, light_map, 0x3AC);
ASSERT_OFFSET(MapData, dyn_light_map, 0x3B0);
ASSERT_OFFSET(MapData, light_dirty, 0x3B4);

// Auto-tiler free helpers
uint16_t MapTileSpecial(uint16_t tile, int32_t randomize); // editor: 427050
uint16_t NormalizeTile(uint16_t tile, int32_t remap_road); // editor: 427120
uint16_t RandomizeTileVariant(uint16_t tile); // editor: 4271d0
