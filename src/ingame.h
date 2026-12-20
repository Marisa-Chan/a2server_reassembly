#pragma once
#include <inttypes.h>
#include <array>
#include "core/str_util.h"
#include "core/geom.h"
#include "core/vec_util.h"
#include "gfx.h"
#include "main_window.h"

class UnitVFXInfo;
class CGamePalette;
class GfxFile;
class GfxObject;
class StructureInfo;
class ProjectileInfo;
class UnitGfxFile;

extern SessionError g_GameStatusCode;
extern int32_t g_JoinState;
extern int32_t g_ShowFps; //660f6c
extern int32_t g_ShowNetStats; //660f70
extern int32_t g_SpellOffensive[24]; //62f908
extern std::vector<UnitVFXInfo*> g_VFX_info; //6610e0
extern std::vector<GfxFile*> g_GfxFiles; //661100
extern std::vector<GfxObject*> g_GfxObjects; //665330
extern std::vector<StructureInfo*> g_StructuresInfo; //661098
extern std::vector<ProjectileInfo*> g_ProjectileInfos; //6610b0
extern std::vector<UnitGfxFile*> g_UnitGfxFiles; //665118

extern CGamePalette* g_pal_projectiles; //665490
extern CGamePalette* g_pal_projectile_; //665494
extern CA16* g_spr_smoke[2]; //6610f8
extern uint16_t* clr_log_sblack;
extern uint16_t* clr_log_tblack;
extern uint16_t* clr_log_tok0;
extern uint16_t* clr_log_tok1;
extern uint16_t* clr_log_tok2;
extern uint16_t* clr_log_tok3;

extern std::vector<std::string> g_WwwServerList; // 666a00
extern uint32_t g_ConnectedServerID;
#ifdef A2TANGAR_HAT
extern bool g_HasPlayerProgress;
extern uint8_t g_PlayerCompletedCircles;
extern uint8_t g_PlayerAscended;
extern uint64_t g_PlayerCollectedTreasures;
void ApplyServerPlayerProgress(const uint8_t* data, uint32_t size);
void ClearServerPlayerProgress();
#endif


void LoadVfxData(); // 47b24e (client: 47f108)

uint8_t* __cdecl UpdateDayNightLighting(int32_t val); // 4764bc (client: 47a208)
void __cdecl ReloadPalettes(); // 47fa75 (client: 48392f)
void __cdecl LoadTerrainTiles(uint32_t val); // 477b59 (client: 47b899)


class UnitVFXInfo {
public:
    virtual ~UnitVFXInfo() { // 47ccb4 (client: 480b6e)
        if (this->palette) {
            for (int i = 0; i < 8; i++) {
                if (this->palettes[i]) {
                    delete this->palettes[i];
                    this->palettes[i] = nullptr;
                }

                if (this->palette_datas[i]) {
                    delete[] this->palette_datas[i];
                    this->palette_datas[i] = nullptr;
                }
            }
        }
    }

    UnitVFXInfo() { // 47cb20 (client: 4809da)
        this->palettes.fill(nullptr);
        this->palette_datas.fill(nullptr);
    }

    CGamePalette* GetPalette(int32_t idx); // 46f680 (client: 473010)
    uint8_t* GetPaletteData(int32_t idx); // 46f6e0 (client: 473070)

public:
    int32_t ID;
    int32_t N;
    int32_t file;
    int32_t index;
    int32_t move_phases;
    int32_t move_begin_phases;
    int32_t attack_phases;
    int32_t dying_phases;
    int32_t bone_phases;
    int32_t idle_phases;
    int32_t width;
    int32_t height;
    int32_t center_x;
    int32_t center_y;
    std::vector<int32_t> move_anim_frames;
    int32_t move_anim_frame_cnt;
    std::vector<int32_t> attack_anim_frames;
    int32_t attack_anim_frame_cnt;
    std::vector<int32_t> idle_anim_frames;
    int32_t idle_anim_frame_cnt;
    Rect selection;
    int32_t dying;
    int32_t palette;
    std::array <CGamePalette*, 8> palettes;
    std::array<uint8_t*, 8> palette_datas;
    std::vector<uint32_t> sound;
    int32_t tile_size;
    int32_t projectile;
    char info_picture[16];
    std::vector<uint32_t> shoot_offset;
    int32_t shoot_delay;
    int32_t attack_delay;
    int32_t z;
    int32_t flip;
    char desc_text[32];
};

//60b880
class GfxFile {
public:
    GfxFile(const char* _fname); // 47ae53 (client: 47ed0d)
    ~GfxFile(); // 47aed9 (client: 47ed93)

    void Init(); // 47af39 (client: 47edf3)
    void Deinit(); // 47b0ab (client: 47ef65)

    CSprite256* GetSprite(); // 41f870 (client: 420720)
    CSprite256* GetSpriteB(); // 41f8a0 (client: 420750)

public:
    CSprite256* spr;
    CSprite256* spr_b;
    std::string fname;
    int32_t inited;
};


//60b898
class GfxObject {
public:
    GfxObject() = default; // 47b127 (client: 47efe1)
    ~GfxObject() = default; // 47b1ef (client: 47f0a9)

public:
    int32_t id;
    int32_t sn;
    int32_t file;
    int32_t index;
    int32_t phases;
    int32_t width;
    int32_t height;
    int32_t center_x;
    int32_t center_y;
    std::vector<uint32_t> frames;
    int32_t frame_count;
    int32_t fire_object;
    int32_t dead_object;
    int32_t in_map_editor;
    char desc_text[32];
};

//60b8b0
class UnitGfxFile {
public:
    UnitGfxFile() = default; // 47c806 (client: 4806c0)
    UnitGfxFile(const char* _fname); // 47c85d (client: 480717)
    ~UnitGfxFile(); // 47c8e3 (client: 48079d)

    void Init(); // 47c943 (client: 4807fd)
    void Deinit(); // 47caa4 (client: 48095e)

    CSprite256* GetSprite(); // 46f700 (client: 473090)
    CSprite256* GetSpriteB(); // 46f730 (client: 4730c0)
public:
    CSprite256* spr;
    CSprite256* spr_b;
    std::string fname;
    int32_t inited;
};


//60b910
class StructureInfo {
public:
    StructureInfo(const char *fname); // 47eca2 (client: 482b5c)
    virtual ~StructureInfo(); // 47ed4e (client: 482c08)

    void Init(); // 47edd8 (client: 482c92)
    void Deinit(); // 47ef52 (client: 482e0c)

    CSprite256* GetSprite(); // 46f790 (client: 472e00)
    CSprite256* GetSpriteB(); // 46f7c0 (client: 472e30)
public:
    CSprite256* spr = nullptr;
    CSprite256* spr_b = nullptr;
    int32_t id;
    int32_t tile_width;
    int32_t tile_height;
    int32_t full_height;
    int32_t phases;
    Rect selection;
    int32_t shadow_y;
    char* anim_mask = nullptr;
    int32_t anim_frame_stride;
    int32_t frame_count;
    std::vector<uint32_t> frames;
    char picture[16];
    int32_t indestructible;
    char desc_text[32];
    int32_t variable_size;
    int32_t usable;
    int32_t flat;
    int32_t light_radius;
    int32_t light_pulse;
    std::string fname;
    int32_t inited;
};


class ProjectileInfo {
public:
    ProjectileInfo(const char* fname, int32_t a16); // 47e1ec (client: 4820a6)
    virtual ~ProjectileInfo(); // 47e50b (client: 4823c5)

    void Init(); // 47e26b (client: 482125)
    void Deinit(); // 47e56b (client: 482425)

    CSprite256* GetSprite(); // 41f8f0 (client: 420780)
    CSprite256* GetSpriteB(); // 46f760 (client: 473240)
public:
    CSprite256* sprite1 = nullptr;
    CSprite256* sprite2 = nullptr;
    std::string filename;
    int32_t phases;
    int32_t id;
    int32_t rotation_phases;
    int32_t width;
    int32_t height;
    int32_t sfx;
    int32_t palette;
    int32_t homing;
    int32_t flip;
    int32_t a16;
    int32_t inited = 0;
};