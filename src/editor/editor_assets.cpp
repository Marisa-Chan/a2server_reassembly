#include "editor/editor_assets.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "file.h"
#include "resource.h"

// Global text & item name tables
CArray<char*> g_TextLines;          // editor: 49f1a8
CMapWordToPtr g_ItemNameMap;        // editor: 49f180
CMapWordToPtr g_ItemDisplayNameMap;
EditorTextFile g_MainText;          // editor: 49f260
EditorTextFile g_HeroPictureText;   // editor: 49f250
EditorTextFile g_ItemNameText;      // editor: 49f1e0
EditorTextFile g_ItemDisplayNameText;

// Global time-of-day / lighting state
int32_t g_ShowTimeOfDay = 0;  // editor: 4a4a20
int32_t g_AmbientLight = 0;   // editor: 49f27b
int32_t g_SunLight = 0;       // editor: 49f27f
int32_t g_ShadowLevel = 0;    // editor: 49f283
int32_t g_ShadowLevelB = 0;   // editor: 49f287
double g_SunAngle = 0.0;      // editor: 49f28b

// Global terrain, interface, object, unit, structure assets
uint32_t g_TerrainFlags = 0;             // editor: 49c5dc
CBmp256* g_DirtTile = nullptr;           // editor: 4a3694
CBmp256* g_TerrainTiles[32][4] = {};     // editor: 4a3494
CGamePalette* g_TerrainPalettes[32] = {}; // editor: 4a3414

CSprite256* g_BackpackSprites = nullptr;  // editor: 4a3698
CSprite256* g_BackpackSpritesB = nullptr; // editor: 4a369c
CBmp64k* g_BallBmp = nullptr;             // editor: 4a36a0
CBmp64k* g_MiniMapDataBmp = nullptr;      // editor: 4a36a4
CBmp256* g_TestIvaBmp = nullptr;          // editor: 4a36a8

CArray<ObjectSpriteFile*> g_ObjectSpriteFiles; // editor: 49f378
CArray<ObjectInfo*> g_ObjectInfos;             // editor: 49f364

CArray<UnitSpriteFile*> g_UnitSpriteFiles;     // editor: 49f348
CArray<UnitInfo*> g_UnitInfos;                 // editor: 49f330
CArray<CGamePalette*> g_PlayerPalettes;        // editor: 49f31c
RGBQUAD g_HumanPalData[16][256] = {};          // editor: 49f38c

CArray<StructureInfo*> g_StructureInfos;       // editor: 49f300

char g_StatusTextBuf[256] = {}; // editor: 49e058

// ============================================================================
// EditorTextFile
// ============================================================================

// editor: 40e960
EditorTextFile::EditorTextFile() {
    this->data = nullptr;
    this->count = 0;
    this->base_idx = 0;
}

// editor: 40e510
EditorTextFile::~EditorTextFile() {
    this->Free();
}

// editor: 40e980
void EditorTextFile::Load(const char* filename) {
    ResArchiveFile file;
    file.Open(filename, 0, nullptr);
    uint32_t sz = static_cast<uint32_t>(file.GetLength());
    this->data = static_cast<char*>(malloc(sz + 1));
    file.Read(this->data, sz);
    this->data[sz] = '\0';
    file.Close();

    char* p = this->data;
    char* end = this->data + sz;
    this->count = 0;
    this->base_idx = static_cast<int32_t>(g_TextLines.GetSize());

    while (p < end) {
        g_TextLines.Add(p);
        while (p < end && *p != '\r' && *p != '\n') {
            p++;
        }
        if (p < end) {
            if (*p == '\r') {
                *p = '\0';
                p++;
                if (p < end && *p == '\n') {
                    p++;
                }
            } else {
                *p = '\0';
                p++;
            }
        }
        this->count++;
    }
}

// editor: 40ebc0
void EditorTextFile::Free() {
    if (this->data != nullptr) {
        int32_t idx = 0;
        while (g_TextLines[idx] != this->data) {
            idx++;
        }
        g_TextLines.RemoveAt(idx, this->count);
        free(this->data);
        this->data = nullptr;
    }
}

// editor: 40e880
void LoadItemNames() {
    ResArchiveFile file;
    file.Open("world\\data\\itemname.bin", 0, nullptr);
    uint32_t count = static_cast<uint32_t>(file.GetLength()) >> 1;
    uint16_t* ids = static_cast<uint16_t*>(malloc(count * 2));
    file.Read(ids, count * 2);
    file.Close();

    for (uint32_t i = 0; i < count; i++) {
        char* text = g_TextLines[g_ItemNameText.base_idx + static_cast<int32_t>(i)];
        g_ItemNameMap[ids[i]] = text;
        if (static_cast<int32_t>(i) < g_ItemDisplayNameText.count) {
            char* display_text = g_TextLines[g_ItemDisplayNameText.base_idx + static_cast<int32_t>(i)];
            g_ItemDisplayNameMap[ids[i]] = display_text;
        }
    }
    free(ids);
}

CString FormatEditorItemName(uint16_t item_id) {
    void* serv_val = nullptr;
    if (!g_ItemNameMap.Lookup(item_id, serv_val) || serv_val == nullptr) {
        return CString();
    }
    const char* serv_name = static_cast<const char*>(serv_val);

    void* game_val = nullptr;
    if (!g_ItemDisplayNameMap.Lookup(item_id, game_val) || game_val == nullptr) {
        return CString(serv_name);
    }
    const char* game_name = static_cast<const char*>(game_val);
    if (game_name[0] == '\0' || strcmp(game_name, serv_name) == 0) {
        return CString(serv_name);
    }

    static const char* kRarities[] = {
        "Very Rare", "Rare", "Uncommon", "Common", "Elven", "Good", "Bad"
    };
    const char* rarity = nullptr;
    const char* rest = serv_name;
    for (const char* r : kRarities) {
        size_t len = strlen(r);
        if (strncmp(serv_name, r, len) == 0 && serv_name[len] == ' ') {
            rarity = r;
            rest = serv_name + len + 1;
            break;
        }
    }

    // Standard items where the in-game name simply drops the rarity prefix
    // (e.g. "Rare Adamantium Long Sword" -> "Adamantium Long Sword"): keep
    // the rarity prefix so different rarities remain distinguishable.
    if (strcmp(game_name, rest) == 0) {
        return CString(serv_name);
    }

    // Check whether multiple item IDs share the same in-game display name
    // (e.g. "Mage's Hat" across rarities, or "Part of Crown" quest variants).
    int32_t dup_count = 0;
    POSITION pos = g_ItemDisplayNameMap.GetStartPosition();
    while (pos != nullptr) {
        WORD k = 0;
        void* v = nullptr;
        g_ItemDisplayNameMap.GetNextAssoc(pos, k, v);
        if (v != nullptr && strcmp(static_cast<const char*>(v), game_name) == 0) {
            dup_count++;
            if (dup_count > 1) {
                break;
            }
        }
    }

    if (dup_count > 1) {
        if (rarity != nullptr) {
            CString label(rarity);
            label += ' ';
            label += game_name;
            return label;
        }
        CString label(game_name);
        label += " (";
        label += serv_name;
        label += ')';
        return label;
    }

    return CString(game_name);
}

// editor: 40ec30
size_t CopyStatusText(size_t max_len, char* dst) {
    size_t len = strlen(g_StatusTextBuf);
    if (len <= max_len) {
        max_len = len;
    }
    strncpy(dst, g_StatusTextBuf, max_len);
    dst[max_len] = '\0';
    return max_len;
}

// ============================================================================
// Time of day lighting
// ============================================================================

// editor: 40ec80
void UpdateTimeOfDay(int32_t minutes) {
    static const double kPiOver4 = 0.78539815;
    static const double kPiOver480 = 0.006544984583333333;
    static const double kPiOver1440 = 0.0021816615277777777;

    if (g_ShowTimeOfDay == 0) {
        g_DeltaR = 0;
        g_DeltaG = 0;
        g_DeltaB = 0;
        g_AmbientLight = 14;
        g_SunLight = 32;
        g_ShadowLevel = 4;
        g_ShadowLevelB = 2;
        g_SunAngle = kPiOver4;
        return;
    }

    int32_t hour = (minutes / 60) % 24;
    if (hour > 5 && hour < 18) {
        g_DeltaR = 0;
        g_DeltaG = 0;
        g_DeltaB = 0;
        g_AmbientLight = 14;
        g_SunLight = 32;
        g_ShadowLevel = 4;
        g_ShadowLevelB = 2;
        g_SunAngle = static_cast<double>((minutes + 360) % 720) * kPiOver1440 - kPiOver4;
        return;
    }

    if (hour < 2 || hour > 21) {
        g_SunAngle = kPiOver4 - static_cast<double>((minutes + 120) % 240) * kPiOver480;
        g_ShadowLevelB = 4;
        g_ShadowLevel = 8;
        g_SunLight = 8;
        g_AmbientLight = 32;
        g_DeltaB = 48;
        g_DeltaG = 12;
        g_DeltaR = 0;
        return;
    }

    if (hour < 4) {
        int32_t t = minutes % 120;
        g_SunLight = (t * 12) / 120 + 8;
        g_AmbientLight = 32 - (t * 4) / 120;
        g_DeltaB = static_cast<uint8_t>(48 - (t * 48) / 120);
        g_DeltaG = 12;
        g_DeltaR = static_cast<uint8_t>((t * 24) / 120);
        g_ShadowLevel = 6;
        g_ShadowLevelB = 3;
        g_SunAngle = -kPiOver4;
        return;
    }

    if (hour > 5) {
        if (hour < 20) {
            int32_t t = minutes % 120;
            g_DeltaR = static_cast<uint8_t>((t * 24) / 120);
            g_DeltaG = 0;
            g_DeltaB = static_cast<uint8_t>((t * 8) / 120);
            g_AmbientLight = (t * 10) / 120 + 14;
            g_SunLight = 32 - (t * 12) / 120;
            g_ShadowLevel = 6;
            g_ShadowLevelB = 3;
            g_SunAngle = kPiOver4;
            return;
        }
        int32_t t = minutes % 120;
        int32_t d12 = (t * 12) / 120;
        g_SunLight = 20 - d12;
        g_AmbientLight = (t * 8) / 120 + 24;
        g_DeltaB = static_cast<uint8_t>((t * 40) / 120 + 8);
        g_DeltaG = static_cast<uint8_t>(d12);
        g_DeltaR = static_cast<uint8_t>(24 - (t * 24) / 120);
        g_ShadowLevel = 6;
        g_ShadowLevelB = 3;
        g_SunAngle = kPiOver4;
        return;
    }

    int32_t t = minutes % 120;
    int32_t d12 = (t * 12) / 120;
    g_DeltaR = static_cast<uint8_t>(24 - (t * 24) / 120);
    g_DeltaG = static_cast<uint8_t>(12 - d12);
    g_DeltaB = 0;
    g_AmbientLight = 28 - (t * 14) / 120;
    g_SunLight = d12 + 20;
    g_ShadowLevel = 6;
    g_ShadowLevelB = 3;
    g_SunAngle = -kPiOver4;
}

double GetTimeOfDayRenderSunAngle() {
    if (g_SunAngle < 0.0 && g_SunAngle > -0.05) {
        return -0.05;
    }
    if (g_SunAngle > 0.0 && g_SunAngle < 0.05) {
        return 0.05;
    }
    return g_SunAngle / 1.5;
}

// ============================================================================
// Terrain & common interface graphics
// ============================================================================

// editor: 40f420
void LoadTerrainTiles(uint32_t mask) {
    char path[256];

    // Binary quirk: if (g_TerrainFlags & 2) is set, loads terrain.3d and then
    // unconditionally falls through to load standard terrain\ tiles as well.
    if ((g_TerrainFlags & 2) != 0) {
        if (mask != 0) {
            g_DirtTile = new CBmp256("graphics\\terrain.3d\\dirt.bmp");
        }
        for (int32_t group = 0; group < 32; group++) {
            if ((mask & (1u << group)) == 0) {
                for (int32_t j = 0; j < 4; j++) {
                    if (g_TerrainTiles[group][j] != nullptr) {
                        delete g_TerrainTiles[group][j];
                        g_TerrainTiles[group][j] = nullptr;
                    }
                }
            } else {
                int32_t tile_set = (group >> 2) + 1;
                int32_t tile_idx = (group & 3) << 2;
                for (int32_t j = 0; j < 4; j++) {
                    if (g_TerrainTiles[group][j] != nullptr) {
                        delete g_TerrainTiles[group][j];
                    }
                    if (tile_idx < 10) {
                        sprintf(path, "graphics\\terrain.3d\\tile%d-0%d.bmp", tile_set, tile_idx);
                    } else {
                        sprintf(path, "graphics\\terrain.3d\\tile%d-%d.bmp", tile_set, tile_idx);
                    }
                    g_TerrainTiles[group][j] = new CBmp256(path);
                    tile_idx++;
                }
            }
        }
    }

    if (mask != 0) {
        g_DirtTile = new CBmp256("graphics\\terrain\\dirt.bmp");
    }
    for (int32_t group = 0; group < 32; group++) {
        if ((mask & (1u << group)) == 0) {
            for (int32_t j = 0; j < 4; j++) {
                if (g_TerrainTiles[group][j] != nullptr) {
                    delete g_TerrainTiles[group][j];
                    g_TerrainTiles[group][j] = nullptr;
                }
            }
        } else {
            int32_t tile_set = (group >> 2) + 1;
            int32_t tile_idx = (group & 3) << 2;
            for (int32_t j = 0; j < 4; j++) {
                if (g_TerrainTiles[group][j] != nullptr) {
                    delete g_TerrainTiles[group][j];
                }
                if (tile_idx < 10) {
                    sprintf(path, "graphics\\terrain\\tile%d-0%d.bmp", tile_set, tile_idx);
                } else {
                    sprintf(path, "graphics\\terrain\\tile%d-%d.bmp", tile_set, tile_idx);
                }
                g_TerrainTiles[group][j] = new CBmp256(path);
                tile_idx++;
            }
        }
    }

    for (int32_t group = 0; group < 32; group++) {
        if (g_TerrainTiles[group][0] != nullptr) {
            g_TerrainTiles[group][0]->ResetPalette(96, 3, 1);
            g_TerrainPalettes[group] = &g_TerrainTiles[group][0]->palette;
        }
    }
}

// editor: 40f720
void FreeTerrainTiles() {
    LoadTerrainTiles(0);
    if (g_DirtTile != nullptr) {
        delete g_DirtTile;
        g_DirtTile = nullptr;
    }
}

// editor: 40f750
void ClearTerrainTiles() {
    memset(g_TerrainTiles, 0, sizeof(g_TerrainTiles));
}

// editor: 40f770
void LoadGraphics() {
    g_BallBmp = new CBmp64k("graphics\\interface\\Ball.bmp");
    g_BackpackSprites = new CSprite256("graphics\\backpack\\sprites.256");
    g_BackpackSpritesB = new CSprite256("graphics\\backpack\\spritesb.256");
    g_BackpackSprites->ResetPalette(16, 2, 1);
    g_MiniMapDataBmp = new CBmp64k("graphics\\interface\\MiniMapData.bmp");
    g_TestIvaBmp = new CBmp256("graphics\\interface\\testiva.bmp");
    g_TestIvaBmp->ResetPalette(16, 2, 0);
}

// editor: 40f8c0
void FreeGraphics() {
    if (g_BallBmp != nullptr) {
        delete g_BallBmp;
    }
    if (g_BackpackSprites != nullptr) {
        delete g_BackpackSprites;
    }
    if (g_BackpackSpritesB != nullptr) {
        delete g_BackpackSpritesB;
    }
    if (g_TestIvaBmp != nullptr) {
        delete g_TestIvaBmp;
    }
}

// ============================================================================
// ObjectSpriteFile & ObjectInfo
// ============================================================================

ObjectSpriteFile::ObjectSpriteFile() {
    this->sprites = nullptr;
    this->spritesb = nullptr;
    this->loaded = 0;
}

// editor: 4100a0
ObjectSpriteFile::~ObjectSpriteFile() {
    if (this->loaded != 0) {
        if (this->sprites != nullptr) {
            delete this->sprites;
        }
        if (this->spritesb != nullptr) {
            delete this->spritesb;
        }
        this->loaded = 0;
    }
}

// editor: 410120
void ObjectSpriteFile::Load() {
    this->loaded = 1;
    this->sprites = CSprite256::TryLoad(static_cast<const char*>(this->base_path + ".256"));
    this->spritesb = CSprite256::TryLoad(static_cast<const char*>(this->base_path + "b.256"));
    if (this->sprites == nullptr || this->spritesb == nullptr) {
        delete this->sprites;
        delete this->spritesb;
        this->sprites = nullptr;
        this->spritesb = nullptr;
        return;
    }
    this->sprites->ResetPalette(16, 2, 1);
}

ObjectInfo::ObjectInfo() {
}

// editor: 410250
ObjectInfo::~ObjectInfo() {
}

// editor: 40f910
void LoadObjectGfx() {
    RegFile reg("graphics\\objects\\objects.reg");
    uint32_t file_count = static_cast<uint32_t>(reg.GetInt("Global", "FileCount", 0));
    uint32_t obj_count = static_cast<uint32_t>(reg.GetInt("Global", "ObjectCount", 0));

    char key[256];
    char val[256];
    for (uint32_t i = 0; i < file_count; i++) {
        sprintf(key, "File%d", i);
        reg.GetSizedString("Files", key, "", val, 0x100);
        ObjectSpriteFile* sf = new ObjectSpriteFile();
        sf->base_path = "graphics\\objects\\";
        sf->base_path += val;
        sf->loaded = 0;
        g_ObjectSpriteFiles.Add(sf);
    }

    for (uint32_t i = 0; i < obj_count; i++) {
        char sec[256];
        char parent_sec[256];
        sprintf(sec, "Object%d", i);

        ObjectInfo* info = new ObjectInfo();
        info->id = reg.GetInt(sec, "ID", -1);
        info->index_in_array = static_cast<int32_t>(i);

        int32_t parent = reg.GetInt(sec, "Parent", -1);
        if (parent != -1) {
            sprintf(parent_sec, "Object%d", parent);
        }

        info->file_idx = reg.GetInt(sec, "File", -1);
        info->sprite_idx = reg.GetInt(sec, "Index", parent == -1 ? -1 : g_ObjectInfos[parent]->sprite_idx);
        info->phases = reg.GetInt(sec, "Phases", parent == -1 ? -1 : g_ObjectInfos[parent]->phases);
        info->width = reg.GetInt(sec, "Width", parent == -1 ? -1 : g_ObjectInfos[parent]->width);
        info->height = reg.GetInt(sec, "Height", parent == -1 ? -1 : g_ObjectInfos[parent]->height);
        info->center_x = reg.GetInt(sec, "CenterX", parent == -1 ? -1 : g_ObjectInfos[parent]->center_x);
        info->center_y = reg.GetInt(sec, "CenterY", parent == -1 ? -1 : g_ObjectInfos[parent]->center_y);
        info->fire_object = reg.GetInt(sec, "FireObject", parent == -1 ? -1 : g_ObjectInfos[parent]->fire_object);
        info->dead_object = reg.GetInt(sec, "DeadObject", parent == -1 ? -1 : g_ObjectInfos[parent]->dead_object);
        info->in_map_editor = reg.GetInt(sec, "InMapEditor", 0);

        memset(info->desc_text, 0, sizeof(info->desc_text));
        reg.GetSizedString(sec, "DescText", " ", info->desc_text, 0x1f);

        CArray<uint32_t> anim_time;
        CArray<uint32_t> anim_frame;
        reg.GetInt32Array(sec, "AnimationTime", &anim_time);
        if (parent != -1 && anim_time.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "AnimationTime", &anim_time);
        }
        reg.GetInt32Array(sec, "AnimationFrame", &anim_frame);
        if (parent != -1 && anim_frame.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "AnimationFrame", &anim_frame);
        }

        while (anim_time.GetSize() != 0 && anim_frame.GetSize() != 0) {
            uint32_t t_count = anim_time[0];
            uint32_t frame = anim_frame[0];
            for (uint32_t k = 0; k < t_count; k++) {
                info->anim_frames.Add(frame);
            }
            anim_time.RemoveAt(0, 1);
            anim_frame.RemoveAt(0, 1);
        }
        info->anim_length = static_cast<int32_t>(info->anim_frames.GetSize());

        g_ObjectInfos.Add(info);
    }
}

// editor: 40fff0
void FreeObjectGfx() {
    for (int32_t i = 0; i < g_ObjectSpriteFiles.GetSize(); i++) {
        if (g_ObjectSpriteFiles[i] != nullptr) {
            delete g_ObjectSpriteFiles[i];
        }
    }
    for (int32_t i = 0; i < g_ObjectInfos.GetSize(); i++) {
        if (g_ObjectInfos[i] != nullptr) {
            delete g_ObjectInfos[i];
        }
    }
    g_ObjectSpriteFiles.RemoveAll();
    g_ObjectInfos.RemoveAll();
}

// ============================================================================
// UnitSpriteFile & UnitInfo
// ============================================================================

UnitSpriteFile::UnitSpriteFile() {
    this->sprites = nullptr;
    this->spritesb = nullptr;
    this->loaded = 0;
}

// editor: 411560
UnitSpriteFile::~UnitSpriteFile() {
    if (this->loaded != 0) {
        if (this->sprites != nullptr) {
            delete this->sprites;
        }
        if (this->spritesb != nullptr) {
            delete this->spritesb;
        }
        this->loaded = 0;
    }
}

// editor: 4115e0
void UnitSpriteFile::Load() {
    this->sprites = new CSprite256(static_cast<const char*>(this->base_path + ".256"));
    this->spritesb = new CSprite256(static_cast<const char*>(this->base_path + "b.256"));
    this->loaded = 1;
}

// editor: 4116e0
UnitInfo::UnitInfo() {
    memset(this->palettes, 0, sizeof(this->palettes));
    memset(this->raw_palettes, 0, sizeof(this->raw_palettes));
}

// editor: 4117a0
UnitInfo::~UnitInfo() {
    if (this->palette_count != 0) {
        for (int32_t i = 0; i < 8; i++) {
            if (this->palettes[i] != nullptr) {
                delete this->palettes[i];
                this->palettes[i] = nullptr;
            }
            if (this->raw_palettes[i] != nullptr) {
                free(this->raw_palettes[i]);
                this->raw_palettes[i] = nullptr;
            }
        }
    }
}

// editor: 410290
void LoadUnitGfx() {
    RegFile reg("graphics\\units\\units.reg");
    uint32_t file_count = static_cast<uint32_t>(reg.GetInt("Global", "FileCount", 0));
    uint32_t unit_count = static_cast<uint32_t>(reg.GetInt("Global", "UnitCount", 0));

    char key[256];
    char val[256];
    for (uint32_t i = 0; i < file_count; i++) {
        sprintf(key, "File%d", i);
        val[0] = '\0';
        reg.GetSizedString("Files", key, "", val, 0x100);
        // Retail units.reg has a trailing space on "File0 " (humans\swordsman\swordsman),
        // causing Man_Sword (type_id 3) to attempt loading "graphics\units\.256" and abort.
        if (val[0] == '\0') {
            sprintf(key, "File%d ", i);
            reg.GetSizedString("Files", key, "", val, 0x100);
        }
        UnitSpriteFile* sf = new UnitSpriteFile();
        sf->loaded = 0;
        sf->base_path = "graphics\\units\\";
        sf->base_path += val;
        g_UnitSpriteFiles.Add(sf);
    }

    for (uint32_t i = 0; i < unit_count; i++) {
        char sec[256];
        char parent_sec[256];
        sprintf(sec, "Unit%d", i);

        UnitInfo* info = new UnitInfo();
        info->id = reg.GetInt(sec, "ID", -1);
        info->index_in_reg = static_cast<int32_t>(i);

        int32_t parent = reg.GetInt(sec, "Parent", -1);
        if (parent != -1) {
            sprintf(parent_sec, "Unit%d", parent);
        }

        info->file_idx = reg.GetInt(sec, "File", parent == -1 ? -1 : g_UnitInfos[parent]->file_idx);
        info->sprite_idx = reg.GetInt(sec, "Index", parent == -1 ? -1 : g_UnitInfos[parent]->sprite_idx);
        info->move_phases = reg.GetInt(sec, "MovePhases", parent == -1 ? -1 : g_UnitInfos[parent]->move_phases);
        info->move_begin_phases = reg.GetInt(sec, "MoveBeginPhases", parent == -1 ? -1 : g_UnitInfos[parent]->move_begin_phases);
        info->attack_phases = reg.GetInt(sec, "AttackPhases", parent == -1 ? -1 : g_UnitInfos[parent]->attack_phases);
        info->dying_phases = reg.GetInt(sec, "DyingPhases", parent == -1 ? -1 : g_UnitInfos[parent]->dying_phases);
        info->bone_phases = reg.GetInt(sec, "BonePhases", parent == -1 ? -1 : g_UnitInfos[parent]->bone_phases);
        info->idle_phases = reg.GetInt(sec, "IdlePhases", parent == -1 ? 0 : g_UnitInfos[parent]->idle_phases);
        info->width = reg.GetInt(sec, "Width", parent == -1 ? -1 : g_UnitInfos[parent]->width);
        info->height = reg.GetInt(sec, "Height", parent == -1 ? -1 : g_UnitInfos[parent]->height);
        info->center_x = reg.GetInt(sec, "CenterX", parent == -1 ? -1 : g_UnitInfos[parent]->center_x);
        info->center_y = reg.GetInt(sec, "CenterY", parent == -1 ? -1 : g_UnitInfos[parent]->center_y);
        info->selection_x1 = reg.GetInt(sec, "SelectionX1", parent == -1 ? -1 : g_UnitInfos[parent]->selection_x1);
        info->selection_y1 = reg.GetInt(sec, "SelectionY1", parent == -1 ? -1 : g_UnitInfos[parent]->selection_y1);
        info->selection_x2 = reg.GetInt(sec, "SelectionX2", parent == -1 ? -1 : g_UnitInfos[parent]->selection_x2);
        info->selection_y2 = reg.GetInt(sec, "SelectionY2", parent == -1 ? -1 : g_UnitInfos[parent]->selection_y2);
        info->dying = reg.GetInt(sec, "Dying", parent == -1 ? 0 : g_UnitInfos[parent]->dying);
        info->palette_count = reg.GetInt(sec, "Palette", parent == -1 ? 0 : g_UnitInfos[parent]->palette_count);
        reg.GetSizedString(sec, "DescText", "", info->desc_text, 0x20);

        for (int32_t p = 0; p < info->palette_count; p++) {
            info->palettes[p] = new CGamePalette();
            char pal_path[80];
            char pal_name[16];
            strcpy(pal_path, static_cast<const char*>(g_UnitSpriteFiles[info->file_idx]->base_path));
            char* slash = strrchr(pal_path, '\\');
            if (slash != nullptr) {
                *slash = '\0';
            }
            sprintf(pal_name, "\\palette%d", p + 1);
            if (p == 0) {
                pal_name[strlen(pal_name) - 1] = '\0';
            }
            strcat(pal_path, pal_name);
            strcat(pal_path, ".pal");

            ResArchiveFile pal_file;
            pal_file.Open(pal_path, 0, nullptr);
            pal_file.Seek(0x36, CFile::begin);
            info->raw_palettes[p] = static_cast<RGBQUAD*>(malloc(0x400));
            pal_file.Read(info->raw_palettes[p], 0x400);
            pal_file.Close();
        }

        info->flip = reg.GetInt(sec, "Flip", parent == -1 ? 0 : g_UnitInfos[parent]->flip);
        reg.GetInt32Array(sec, "Sound", &info->sounds);
        if (parent != -1 && info->sounds.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "Sound", &info->sounds);
        }

        info->tile_size = reg.GetInt(sec, "TileSize", parent == -1 ? 1 : g_UnitInfos[parent]->tile_size);
        info->projectile = reg.GetInt(sec, "Projectile", parent == -1 ? 0 : g_UnitInfos[parent]->projectile);

        reg.GetSizedString(sec, "InfoPicture", "", info->info_picture, 0x10);
        if (parent != -1 && info->info_picture[0] == '\0') {
            reg.GetSizedString(parent_sec, "InfoPicture", "", info->info_picture, 0x10);
        }

        info->shoot_delay = reg.GetInt(sec, "ShootDelay", parent == -1 ? 0 : g_UnitInfos[parent]->shoot_delay);
        info->attack_delay = reg.GetInt(sec, "AttackDelay", parent == -1 ? 0 : g_UnitInfos[parent]->attack_delay);
        info->z_height = reg.GetInt(sec, "Z", parent == -1 ? 0 : g_UnitInfos[parent]->z_height);

        reg.GetInt32Array(sec, "ShootOffset", &info->shoot_offset);
        if (parent != -1 && info->shoot_offset.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "ShootOffset", &info->shoot_offset);
        }

        CArray<uint32_t> anim_time;
        CArray<uint32_t> anim_frame;

        reg.GetInt32Array(sec, "MoveAnimTime", &anim_time);
        if (parent != -1 && anim_time.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "MoveAnimTime", &anim_time);
        }
        reg.GetInt32Array(sec, "MoveAnimFrame", &anim_frame);
        if (parent != -1 && anim_frame.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "MoveAnimFrame", &anim_frame);
        }
        while (anim_time.GetSize() != 0 && anim_frame.GetSize() != 0) {
            uint32_t t_count = anim_time[0];
            uint32_t frame = anim_frame[0];
            for (uint32_t k = 0; k < t_count; k++) {
                info->move_anim_frames.Add(frame);
            }
            anim_time.RemoveAt(0, 1);
            anim_frame.RemoveAt(0, 1);
        }
        info->move_anim_length = static_cast<int32_t>(info->move_anim_frames.GetSize());

        reg.GetInt32Array(sec, "IdleAnimTime", &anim_time);
        if (parent != -1 && anim_time.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "IdleAnimTime", &anim_time);
        }
        reg.GetInt32Array(sec, "IdleAnimFrame", &anim_frame);
        if (parent != -1 && anim_frame.GetSize() == 0) {
            // Binary quirk (0x410d7e): reads "IdleAnimTime" instead of "IdleAnimFrame" from parent.
            reg.GetInt32Array(parent_sec, "IdleAnimTime", &anim_frame);
        }
        while (anim_time.GetSize() != 0 && anim_frame.GetSize() != 0) {
            uint32_t t_count = anim_time[0];
            uint32_t frame = anim_frame[0];
            for (uint32_t k = 0; k < t_count; k++) {
                info->idle_anim_frames.Add(frame);
            }
            anim_time.RemoveAt(0, 1);
            anim_frame.RemoveAt(0, 1);
        }
        info->idle_anim_length = static_cast<int32_t>(info->idle_anim_frames.GetSize());

        reg.GetInt32Array(sec, "AttackAnimTime", &anim_time);
        if (parent != -1 && anim_time.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "AttackAnimTime", &anim_time);
        }
        reg.GetInt32Array(sec, "AttackAnimFrame", &anim_frame);
        if (parent != -1 && anim_frame.GetSize() == 0) {
            reg.GetInt32Array(parent_sec, "AttackAnimFrame", &anim_frame);
        }
        while (anim_time.GetSize() != 0 && anim_frame.GetSize() != 0) {
            uint32_t t_count = anim_time[0];
            uint32_t frame = anim_frame[0];
            for (uint32_t k = 0; k < t_count; k++) {
                info->attack_anim_frames.Add(frame);
            }
            anim_time.RemoveAt(0, 1);
            anim_frame.RemoveAt(0, 1);
        }
        info->attack_anim_length = static_cast<int32_t>(info->attack_anim_frames.GetSize());

        g_UnitInfos.SetAtGrow(info->id, info);
    }

    ResArchiveFile human_pal;
    human_pal.Open("graphics\\units\\humans\\human.pal", 0, nullptr);
    human_pal.Read(g_HumanPalData, sizeof(g_HumanPalData));
    human_pal.Close();

    for (int32_t i = 0; i < 16; i++) {
        CGamePalette* pal = new CGamePalette();
        pal->SetPalette(g_HumanPalData[i], 16, 2, 1);
        g_PlayerPalettes.Add(pal);
        if (i == 15) {
            CGamePalette* gray = new CGamePalette();
            gray->SetPalette(g_HumanPalData[0], 16, 5, 0);
            g_PlayerPalettes.Add(gray);
        }
    }
}

// editor: 411480
void FreeUnitGfx() {
    for (int32_t i = 0; i < g_UnitSpriteFiles.GetSize(); i++) {
        if (g_UnitSpriteFiles[i] != nullptr) {
            delete g_UnitSpriteFiles[i];
        }
    }
    for (int32_t i = 0; i < g_UnitInfos.GetSize(); i++) {
        if (g_UnitInfos[i] != nullptr) {
            delete g_UnitInfos[i];
        }
    }
    g_UnitSpriteFiles.RemoveAll();
    g_UnitInfos.RemoveAll();
    for (int32_t i = 0; i < g_PlayerPalettes.GetSize(); i++) {
        if (g_PlayerPalettes[i] != nullptr) {
            delete g_PlayerPalettes[i];
        }
    }
    g_PlayerPalettes.RemoveAll();
}

// ============================================================================
// StructureInfo
// ============================================================================

StructureInfo::StructureInfo() {
    this->sprites = nullptr;
    this->spritesb = nullptr;
    this->anim_mask = nullptr;
    this->loaded = 0;
}

// editor: 411890
StructureInfo::~StructureInfo() {
    if (this->loaded != 0) {
        if (this->sprites != nullptr) {
            delete this->sprites;
        }
        if (this->spritesb != nullptr) {
            delete this->spritesb;
        }
        this->loaded = 0;
    }
    if (this->anim_mask != nullptr) {
        free(this->anim_mask);
    }
}

// editor: 411930
void StructureInfo::Load() {
    this->sprites = new CSprite256(static_cast<const char*>(this->base_path + ".256"));
    this->spritesb = new CSprite256(static_cast<const char*>(this->base_path + "b.256"));
    this->sprites->ResetPalette(16, 2, 1);
    this->loaded = 1;
}

// editor: 411a50
void LoadStructureGfx() {
    RegFile reg("graphics\\structures\\structures.reg");
    uint32_t count = static_cast<uint32_t>(reg.GetInt("Global", "Count", 0));

    for (uint32_t i = 0; i < count; i++) {
        char sec[256];
        char file_val[256];
        sprintf(sec, "Structure%d", i);
        reg.GetSizedString(sec, "File", "", file_val, 0x100);

        StructureInfo* info = new StructureInfo();
        info->loaded = 0;
        info->base_path = "graphics\\structures\\";
        info->base_path += file_val;

        info->id = reg.GetInt(sec, "ID", -1);
        info->tile_width = reg.GetInt(sec, "TileWidth", -1);
        info->tile_height = reg.GetInt(sec, "TileHeight", -1);
        info->full_height = reg.GetInt(sec, "FullHeight", -1);
        info->phases = reg.GetInt(sec, "Phases", -1);
        info->selection_x1 = reg.GetInt(sec, "SelectionX1", -1);
        info->selection_y1 = reg.GetInt(sec, "SelectionY1", -1);
        info->selection_x2 = reg.GetInt(sec, "SelectionX2", -1);
        info->selection_y2 = reg.GetInt(sec, "SelectionY2", -1);
        info->shadow_y = reg.GetInt(sec, "ShadowY", 0);
        info->anim_mask = nullptr;
        info->anim_length = 0;
        info->anim_mask_count = 0;

        reg.GetSizedString(sec, "Picture", "", info->picture, 0x10);
        info->indestructible = reg.GetInt(sec, "Indestructible", 0);
        reg.GetSizedString(sec, "DescText", "", info->desc_text, 0x20);
        info->variable_size = reg.GetInt(sec, "VariableSize", 0);
        info->usable = reg.GetInt(sec, "Usable", 0);
        info->light_radius = reg.GetInt(sec, "LightRadius", 0);
        info->light_pulse = reg.GetInt(sec, "LightPulse", 0);
        info->flat = reg.GetInt(sec, "Flat", 0);

        if (info->phases > 1) {
            CArray<uint32_t> anim_time;
            CArray<uint32_t> anim_frame;
            reg.GetInt32Array(sec, "AnimTime", &anim_time);
            reg.GetInt32Array(sec, "AnimFrame", &anim_frame);
            while (anim_time.GetSize() != 0 && anim_frame.GetSize() != 0) {
                uint32_t t_count = anim_time[0];
                uint32_t frame = anim_frame[0];
                for (uint32_t k = 0; k < t_count; k++) {
                    info->anim_frames.Add(frame);
                }
                anim_time.RemoveAt(0, 1);
                anim_frame.RemoveAt(0, 1);
            }
            info->anim_length = static_cast<int32_t>(info->anim_frames.GetSize());

            int32_t mask_sz = info->full_height * info->tile_width + 1;
            info->anim_mask = static_cast<char*>(malloc(static_cast<size_t>(mask_sz)));
            reg.GetSizedString(sec, "AnimMask", "", info->anim_mask, static_cast<uint32_t>(mask_sz));

            size_t mask_len = strlen(info->anim_mask);
            for (size_t k = 0; k < mask_len; k++) {
                if (info->anim_mask[k] != '-') {
                    info->anim_mask_count++;
                }
            }
        }

        g_StructureInfos.SetAtGrow(info->id, info);
    }
}

// editor: 4120a0
void FreeStructureGfx() {
    for (int32_t i = 0; i < g_StructureInfos.GetSize(); i++) {
        if (g_StructureInfos[i] != nullptr) {
            delete g_StructureInfos[i];
        }
    }
    g_StructureInfos.RemoveAll();
}

// ============================================================================
// Palette reload on time-of-day change
// ============================================================================

// editor: 412100
void ReloadAllPalettes() {
    for (int32_t i = 0; i < g_UnitInfos.GetSize(); i++) {
        UnitInfo* u = g_UnitInfos[i];
        if (u != nullptr && u->palette_count > 0) {
            for (int32_t p = 0; p < u->palette_count; p++) {
                if (u->palettes[p] != nullptr) {
                    u->palettes[p]->Free();
                }
            }
        }
    }

    for (int32_t i = 0; i < 16; i++) {
        CGamePalette* pal = new CGamePalette();
        pal->SetPalette(g_HumanPalData[i], 16, 2, 1);
        if (g_PlayerPalettes[i] != nullptr) {
            delete g_PlayerPalettes[i];
        }
        g_PlayerPalettes[i] = pal;
    }

    for (int32_t i = 0; i < 32; i++) {
        if (g_TerrainTiles[i][0] != nullptr) {
            g_TerrainTiles[i][0]->ResetPalette(96, 3, 1);
            g_TerrainPalettes[i] = &g_TerrainTiles[i][0]->palette;
        }
    }

    for (int32_t i = 0; i < g_ObjectSpriteFiles.GetSize(); i++) {
        ObjectSpriteFile* sf = g_ObjectSpriteFiles[i];
        if (sf != nullptr && sf->loaded != 0 && sf->sprites != nullptr) {
            sf->sprites->palette.Free();
            sf->sprites->ResetPalette(16, 2, 1);
        }
    }

    for (int32_t i = 0; i < g_StructureInfos.GetSize(); i++) {
        StructureInfo* s = g_StructureInfos[i];
        if (s != nullptr && s->loaded != 0) {
            s->sprites->palette.Free();
            s->sprites->ResetPalette(16, 2, 1);
        }
    }

    g_BackpackSprites->palette.Free();
    g_BackpackSprites->ResetPalette(16, 2, 1);
}
