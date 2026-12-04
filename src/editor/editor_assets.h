#pragma once

#include <afxwin.h>
#include <afxtempl.h>
#include <cstdint>

#include "assert_offset.h"
#include "editor/editor_gfx.h"

// Text file loader (vtable 469218, sizeof 0x10)
class EditorTextFile {
public:
    EditorTextFile(); // editor: 40e960
    virtual ~EditorTextFile(); // editor: 40e510

    void Load(const char* filename); // editor: 40e980
    void Free(); // editor: 40ebc0

public:
    char* data;       // +0x04
    int32_t count;    // +0x08
    int32_t base_idx; // +0x0C
};
ASSERT_SIZE(EditorTextFile, 0x10);
ASSERT_OFFSET(EditorTextFile, data, 0x04);
ASSERT_OFFSET(EditorTextFile, count, 0x08);
ASSERT_OFFSET(EditorTextFile, base_idx, 0x0C);

// Object sprite sheet descriptor (vtable 469350, sizeof 0x14)
class ObjectSpriteFile {
public:
    ObjectSpriteFile();
    virtual ~ObjectSpriteFile(); // editor: 4100a0

    void Load(); // editor: 410120

public:
    CSprite256* sprites;  // +0x04
    CSprite256* spritesb; // +0x08
    CString base_path;    // +0x0C
    int32_t loaded;       // +0x10
};
ASSERT_SIZE(ObjectSpriteFile, 0x14);
ASSERT_OFFSET(ObjectSpriteFile, sprites, 0x04);
ASSERT_OFFSET(ObjectSpriteFile, spritesb, 0x08);
ASSERT_OFFSET(ObjectSpriteFile, base_path, 0x0C);
ASSERT_OFFSET(ObjectSpriteFile, loaded, 0x10);

// Object type descriptor from graphics\objects\objects.reg (vtable 469340, sizeof 0x6C)
class ObjectInfo {
public:
    ObjectInfo();
    virtual ~ObjectInfo(); // editor: 410250

public:
    int32_t id;                   // +0x04
    int32_t index_in_array;       // +0x08
    int32_t file_idx;             // +0x0C
    int32_t sprite_idx;           // +0x10
    int32_t phases;               // +0x14
    int32_t width;                // +0x18
    int32_t height;               // +0x1C
    int32_t center_x;             // +0x20
    int32_t center_y;             // +0x24
    CArray<uint32_t> anim_frames; // +0x28 (0x14 bytes)
    int32_t anim_length;          // +0x3C
    int32_t fire_object;          // +0x40
    int32_t dead_object;          // +0x44
    int32_t in_map_editor;        // +0x48
    char desc_text[32];           // +0x4C
};
ASSERT_SIZE(ObjectInfo, 0x6C);
ASSERT_OFFSET(ObjectInfo, id, 0x04);
ASSERT_OFFSET(ObjectInfo, anim_frames, 0x28);
ASSERT_OFFSET(ObjectInfo, anim_length, 0x3C);
ASSERT_OFFSET(ObjectInfo, fire_object, 0x40);
ASSERT_OFFSET(ObjectInfo, dead_object, 0x44);
ASSERT_OFFSET(ObjectInfo, in_map_editor, 0x48);
ASSERT_OFFSET(ObjectInfo, desc_text, 0x4C);

// Unit sprite sheet descriptor (vtable 46935c, sizeof 0x14)
class UnitSpriteFile {
public:
    UnitSpriteFile();
    virtual ~UnitSpriteFile(); // editor: 411560

    void Load(); // editor: 4115e0

public:
    CSprite256* sprites;  // +0x04
    CSprite256* spritesb; // +0x08
    CString base_path;    // +0x0C
    int32_t loaded;       // +0x10
};
ASSERT_SIZE(UnitSpriteFile, 0x14);
ASSERT_OFFSET(UnitSpriteFile, sprites, 0x04);
ASSERT_OFFSET(UnitSpriteFile, spritesb, 0x08);
ASSERT_OFFSET(UnitSpriteFile, base_path, 0x0C);
ASSERT_OFFSET(UnitSpriteFile, loaded, 0x10);

// Unit type descriptor from graphics\units\units.reg (vtable 469368, sizeof 0x14C)
class UnitInfo {
public:
    UnitInfo(); // editor: 4116e0
    virtual ~UnitInfo(); // editor: 4117a0

public:
    int32_t id;                          // +0x04
    int32_t index_in_reg;                // +0x08
    int32_t file_idx;                    // +0x0C
    int32_t sprite_idx;                  // +0x10
    int32_t move_phases;                 // +0x14
    int32_t move_begin_phases;           // +0x18
    int32_t attack_phases;               // +0x1C
    int32_t dying_phases;                // +0x20
    int32_t bone_phases;                 // +0x24
    int32_t idle_phases;                 // +0x28
    int32_t width;                       // +0x2C
    int32_t height;                      // +0x30
    int32_t center_x;                    // +0x34
    int32_t center_y;                    // +0x38
    CArray<uint32_t> move_anim_frames;   // +0x3C (0x14 bytes)
    int32_t move_anim_length;            // +0x50
    CArray<uint32_t> attack_anim_frames; // +0x54 (0x14 bytes)
    int32_t attack_anim_length;          // +0x68
    CArray<uint32_t> idle_anim_frames;   // +0x6C (0x14 bytes)
    int32_t idle_anim_length;            // +0x80
    int32_t selection_x1;                // +0x84
    int32_t selection_y1;                // +0x88
    int32_t selection_x2;                // +0x8C
    int32_t selection_y2;                // +0x90
    int32_t dying;                       // +0x94
    int32_t palette_count;               // +0x98
    CGamePalette* palettes[8];           // +0x9C
    RGBQUAD* raw_palettes[8];            // +0xBC
    CArray<uint32_t> sounds;             // +0xDC (0x14 bytes)
    int32_t tile_size;                   // +0xF0
    int32_t projectile;                  // +0xF4
    char info_picture[16];               // +0xF8
    CArray<uint32_t> shoot_offset;       // +0x108 (0x14 bytes)
    int32_t shoot_delay;                 // +0x11C
    int32_t attack_delay;                // +0x120
    int32_t z_height;                    // +0x124
    int32_t flip;                        // +0x128
    char desc_text[32];                  // +0x12C
};
ASSERT_SIZE(UnitInfo, 0x14C);
ASSERT_OFFSET(UnitInfo, move_anim_frames, 0x3C);
ASSERT_OFFSET(UnitInfo, attack_anim_frames, 0x54);
ASSERT_OFFSET(UnitInfo, idle_anim_frames, 0x6C);
ASSERT_OFFSET(UnitInfo, selection_x1, 0x84);
ASSERT_OFFSET(UnitInfo, palette_count, 0x98);
ASSERT_OFFSET(UnitInfo, palettes, 0x9C);
ASSERT_OFFSET(UnitInfo, raw_palettes, 0xBC);
ASSERT_OFFSET(UnitInfo, sounds, 0xDC);
ASSERT_OFFSET(UnitInfo, tile_size, 0xF0);
ASSERT_OFFSET(UnitInfo, info_picture, 0xF8);
ASSERT_OFFSET(UnitInfo, shoot_offset, 0x108);
ASSERT_OFFSET(UnitInfo, flip, 0x128);
ASSERT_OFFSET(UnitInfo, desc_text, 0x12C);

// Structure descriptor from graphics\structures\structures.reg (vtable 469378, sizeof 0xA4)
class StructureInfo {
public:
    StructureInfo();
    virtual ~StructureInfo(); // editor: 411890

    void Load(); // editor: 411930

public:
    CSprite256* sprites;          // +0x04
    CSprite256* spritesb;         // +0x08
    int32_t id;                   // +0x0C
    int32_t tile_width;           // +0x10
    int32_t tile_height;          // +0x14
    int32_t full_height;          // +0x18
    int32_t phases;               // +0x1C
    int32_t selection_x1;         // +0x20
    int32_t selection_y1;         // +0x24
    int32_t selection_x2;         // +0x28
    int32_t selection_y2;         // +0x2C
    int32_t shadow_y;             // +0x30
    char* anim_mask;              // +0x34
    int32_t anim_mask_count;      // +0x38
    int32_t anim_length;          // +0x3C
    CArray<uint32_t> anim_frames; // +0x40 (0x14 bytes)
    char picture[16];             // +0x54
    int32_t indestructible;       // +0x64
    char desc_text[32];           // +0x68
    int32_t variable_size;        // +0x88
    int32_t usable;               // +0x8C
    int32_t flat;                 // +0x90
    int32_t light_radius;         // +0x94
    int32_t light_pulse;          // +0x98
    CString base_path;            // +0x9C
    int32_t loaded;               // +0xA0
};
ASSERT_SIZE(StructureInfo, 0xA4);
ASSERT_OFFSET(StructureInfo, id, 0x0C);
ASSERT_OFFSET(StructureInfo, anim_mask, 0x34);
ASSERT_OFFSET(StructureInfo, anim_frames, 0x40);
ASSERT_OFFSET(StructureInfo, picture, 0x54);
ASSERT_OFFSET(StructureInfo, indestructible, 0x64);
ASSERT_OFFSET(StructureInfo, desc_text, 0x68);
ASSERT_OFFSET(StructureInfo, variable_size, 0x88);
ASSERT_OFFSET(StructureInfo, light_radius, 0x94);
ASSERT_OFFSET(StructureInfo, base_path, 0x9C);
ASSERT_OFFSET(StructureInfo, loaded, 0xA0);

// Global text & item name tables
extern CArray<char*> g_TextLines;          // editor: 49f1a8
extern CMapWordToPtr g_ItemNameMap;        // editor: 49f180 (server/internal names from itemserv.txt)
extern CMapWordToPtr g_ItemDisplayNameMap; // in-game display names from itemname.txt
extern EditorTextFile g_MainText;          // editor: 49f260
extern EditorTextFile g_HeroPictureText;   // editor: 49f250
extern EditorTextFile g_ItemNameText;      // editor: 49f1e0
extern EditorTextFile g_ItemDisplayNameText;

// Global time-of-day / lighting state
extern int32_t g_ShowTimeOfDay;  // editor: 4a4a20
extern int32_t g_AmbientLight;   // editor: 49f27b
extern int32_t g_SunLight;       // editor: 49f27f
extern int32_t g_ShadowLevel;    // editor: 49f283
extern int32_t g_ShadowLevelB;   // editor: 49f287
extern double g_SunAngle;        // editor: 49f28b

// Global terrain, interface, object, unit, structure assets
extern uint32_t g_TerrainFlags;              // editor: 49c5dc
extern CBmp256* g_DirtTile;                  // editor: 4a3694
extern CBmp256* g_TerrainTiles[32][4];       // editor: 4a3494
extern CGamePalette* g_TerrainPalettes[32];  // editor: 4a3414

extern CSprite256* g_BackpackSprites;        // editor: 4a3698
extern CSprite256* g_BackpackSpritesB;       // editor: 4a369c
extern CBmp64k* g_BallBmp;                   // editor: 4a36a0
extern CBmp64k* g_MiniMapDataBmp;            // editor: 4a36a4
extern CBmp256* g_TestIvaBmp;                // editor: 4a36a8

extern CArray<ObjectSpriteFile*> g_ObjectSpriteFiles; // editor: 49f378
extern CArray<ObjectInfo*> g_ObjectInfos;             // editor: 49f364

extern CArray<UnitSpriteFile*> g_UnitSpriteFiles;     // editor: 49f348
extern CArray<UnitInfo*> g_UnitInfos;                 // editor: 49f330
extern CArray<CGamePalette*> g_PlayerPalettes;        // editor: 49f31c
extern RGBQUAD g_HumanPalData[16][256];               // editor: 49f38c

extern CArray<StructureInfo*> g_StructureInfos;       // editor: 49f300

extern char g_StatusTextBuf[256]; // editor: 49e058

// Asset loader & palette functions (editor0)
void LoadItemNames();                     // editor: 40e880
CString FormatEditorItemName(uint16_t item_id);
size_t CopyStatusText(size_t max_len, char* dst); // editor: 40ec30
void UpdateTimeOfDay(int32_t minutes);    // editor: 40ec80

void LoadTerrainTiles(uint32_t mask);     // editor: 40f420
void FreeTerrainTiles();                  // editor: 40f720
void ClearTerrainTiles();                 // editor: 40f750

void LoadGraphics();                      // editor: 40f770
void FreeGraphics();                      // editor: 40f8c0

void LoadObjectGfx();                     // editor: 40f910
void FreeObjectGfx();                     // editor: 40fff0

void LoadUnitGfx();                       // editor: 410290
void FreeUnitGfx();                       // editor: 411480

void LoadStructureGfx();                  // editor: 411a50
void FreeStructureGfx();                  // editor: 4120a0

void ReloadAllPalettes();                 // editor: 412100
