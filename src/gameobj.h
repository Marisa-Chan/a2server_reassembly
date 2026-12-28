#ifndef GAMEOBJ_H
#define GAMEOBJ_H

#include <inttypes.h>

#include "core/str_util.h"
#include "core/geom.h"
#include "core/vec_util.h"
#include "alm.h"
#include "constants.h"
#include "gfx.h"
#include "item.h"
#include "util.h"

#include <array>

class VisPlayingArea;
class CGameBitmap;
class CSprite256;
class SfxBank;
class Unit;

extern std::vector<std::string> g_CUnitMaterialSpritePaths; //660e70


class TokenEntry {
public:
    enum {
        TYPE_SPELL = item_slot::magic_item,
        CAST_SPELL_ATTRIBUTE_ID = modifier::castspell,
    };
public:

    int32_t IsEmpty(); // 41f0d0 (client: 420930)
    int32_t IsDepleted(); // 4a78c0 (client: 4ab860)
    int32_t IsQuestItem(); // 43a5e5 (client: 43c8e3)
    int32_t IsQuestTreasure(); // 43a6d5 (client: 43c9d3)
    int32_t IsPotion(); // server: none (client: 43ca26)
    int32_t IsScroll(); // server: none (client: 43ca7a)
    int32_t IsTwoHandedWeapon(); // 4396fb (client: 43ba17)
    int32_t AddCount(int32_t num); // 4a7850 (client: 4ab8a0)
    int32_t RemoveCount(int32_t num); // 4a7880 (client: 4ab960)
    int32_t IsStackableWith(TokenEntry* other); // 4a7900 (client: 4ab8d0)
    int32_t GetFirstModAttrId(); // 43988e (client: 43bbaa)

    virtual ~TokenEntry(); // 4394bf (client: 43b7dd)

    TokenEntry(); // 438f90 (client: 43b2b0)
    TokenEntry(int id1); // 439009 (client: 43b329)
    TokenEntry(const TokenEntry* obj); // 439465 (client: 43b783)
    TokenEntry(uint8_t** data, int id1); // 439102 (client: 43b422)

    void operator=(const TokenEntry& obj); // 43a3cd (client: 43c6cb)

    std::string GetSpriteName(); // 4394f3 (client: 43b811)
    int HasKnownName(); // 4396d6 (client: 43b9f4)
    const char* GetHintText(); // 439973 (client: 43bc8f)

    int GetType() const { return this->item_id.slot; } // 41f0b0 (client: 420df0)
    int GetId() const { return this->item_id.equip_id; } // 43a800 (client: 43cb90)
    int GetMaterial() const { return this->item_id.material_id; } // 43a7c0 (client: 43cb50)
    int GetShape() const { return this->item_id.shape_id; } // 43a7e0 (client: 43cb70)

    uint32_t GetAttribute(uint8_t aid) const { // 4397de (client: 43bafa)
        if (!this->mods || this->mods_count == 0 || this->mods_size == 0) {
            return 0;
        }

        int pos = 0;
        uint32_t result = 0;

        const uint8_t* cmods = (const uint8_t*)this->mods;

        for (int i = 0; i < this->mods_count; i++) {
            uint8_t k = cmods[pos];
            if (k == aid) {
                if (k == modifier::price) {
                    result = GetU32(cmods + pos + 1);
                } else {
                    result = cmods[pos + 1];
                }
            }
            
            pos += k == modifier::price ? 5 : 2;
        }
        return result;
    }

    uint32_t GetCastSpellId() const { return this->GetAttribute(CAST_SPELL_ATTRIBUTE_ID); } // 41f0f0 (client: 420e10)
public:
    uint16_t match_id = 0;
    ItemId item_id = 0;
    uint8_t flg = 0;
    uint8_t mods_count = 0;
    uint8_t mods_size = 0;
    uint8_t gap_0xb = 0;
    void* mods = nullptr;
    uint32_t count = 1;
    uint32_t gap_0x14 = 0;
    uint32_t slot_code = 0;
    int32_t gap_0x1c = -1;
    int32_t list_index = -1;
};

struct TransientVisualElement {
    TransientVisualElement() = default;

    TransientVisualElement(int16_t x, int16_t y, int16_t z, uint8_t vfx_type, uint8_t phase) { // 4cd3c0 (client: 4d1d10)
        this->x = x;
        this->y = y;
        this->z = z;
        this->vfx_type = vfx_type;
        this->phase = phase;
    }

    int16_t x;
    int16_t y;
    int16_t z;
    uint8_t vfx_type;
    uint8_t phase;
};


// CUnit::action (and last_action): the animation/behavior the unit is
// performing. Values 2 and 4 are never assigned or dispatched in the binaries.
enum UnitAction : uint8_t {
    ACTION_NONE   = 0, // idle (ctor default; also the reset value)
    ACTION_MOVE   = 1, // walk toward action_x/action_y
    ACTION_ATTACK = 3, // melee attack anim (PlayAttackSound at attack_delay)
    ACTION_TURN   = 5, // interpolate dir toward action_dir (turn_angle)
    ACTION_DIE    = 6, // dying animation (segments = dying_phases * 2)
    ACTION_SHOOT  = 7, // ranged attack (SpawnAttackProjectile at shoot_delay)
    ACTION_CAST   = 8, // cast spell (SpawnSpellProjectile / PlayCastSound)
};
class CGameObject {
public:

    virtual ~CGameObject(); // 46178a (client: 46539a)

    virtual void AssertValid() const; // 461dfa (client: 465a0a)

    virtual void SetSelected(int32_t selected); // 46f430 (client: 472c30)
    virtual int32_t GetPixelWidth(); // 46f460 (client: 472c60)
    virtual int32_t GetPixelHeight(); // 46f470 (client: 472c70)
    virtual int32_t GetTileWidth(); // 46f480 (client: 472c80)
    virtual int32_t GetTileHeight(); // 46f490 (client: 472c90)
    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light); // 46f4a0 (client: 472ca0)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light); // 46f4b0 (client: 472cb0)
    // GPU-варианты (только для RenderGameAreaGPU через SpriteGL3). Базовые — пустые.
    virtual void __thiscall DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light);
    virtual void __thiscall DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light);
    virtual void __thiscall DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt);
    virtual void DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt); // 46f4c0 (client: 472cc0)
    virtual void DrawMinimapRect(int32_t x, int32_t y, int32_t zoom); // 46f4d0 (client: 472cd0)
    virtual void DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom); // rawgl3
    virtual void UpdateTileLayer(); // 46f4e0 (client: 472ce0)
    virtual int32_t Update(); // 461f73 (client: 465b83)
    virtual void UpdateLight(); // 46f4f0 (client: 472cf0)
    virtual void UpdateOccupancy(); // 462190 (client: 465da0)
    virtual void MarkOccupancy(); // 462226 (client: 465e36)
    virtual int32_t UpdateBlockedState(); // 46207a (client: 465c8a)
    virtual void UpdateTransientVisualElements(); // 46f500 (client: 472d00)

    CGameObject(); // 4610b0 (client: 464cc0)
    CGameObject(const CGameObject *obj); // 4612f2 (client: 464f02)

    int32_t IsSelected() { return this->m_bSelected; } // 41f110 (client: 4206a0)
    uint32_t IsInControlGroup(uint32_t t) { return (1 << t) & this->controlGroupMask; } // 41f1c0 (client: 420d20)
    void UpdateMapPosition(); // 46190d (client: 46551d)
    void SetVals(uint16_t uni_id, int type_id, int32_t xpos, int32_t ypos, int32_t unk1, int32_t unk2, int32_t _phase, int32_t _speed, int32_t hp); // 46187d (client: 46548d)

    int32_t FindEffectTimer(int32_t effect_id); // 462405 (client: 46600b)
    int32_t GetControlGroup(); // 41f220 (client: 420e70)
    int32_t IsBlocked(); // 41f130 (client: 4206c0)
    void SetTileLayerCell(int32_t layer_id, CGameObject* obj); // 461c41 (client: 465851)
    int32_t GetDirTo(int32_t x, int32_t y); // 461f8e (client: 465b9e)
    void DrawBarFill(int32_t left, int32_t right, int32_t y, int32_t fill_width, uint16_t color_lo, uint16_t color_mid, uint16_t color_hi); // 46246b (client: 466071)
    void DrawBarFillGPU(int32_t left, int32_t right, int32_t y, int32_t fill_width, uint16_t color_lo, uint16_t color_mid, uint16_t color_hi);
    void DrawControlGroupNumber(int32_t x, int32_t y); // 4627bb (client: 4663b3)
    void AddControlGroup(int32_t grp); // 41f180 (client: 420db0)
    void SetControlGroup(int32_t grp); // 41f150 (client: 420d50)
    void RemoveControlGroup(int32_t grp); // 41f1f0 (client: 420d80)
public:
    uint16_t unit_id; // 4
    uint8_t __pad[2];
    int32_t x_pos;  // 8
    int32_t y_pos;  // c
    int32_t z_pos;  // 10
    MapPlayerData* map_player; // 14
    uint32_t availableSpellMask; // 18
    uint32_t spells; // 1c
    uint32_t activeSpellEffectMask; // 20
    int32_t typeId; // 24
    uint32_t face; // 28
    int32_t render_x; // 2c
    int32_t render_y; // 30
    int32_t walk_cycle_index;
    int32_t tileX; // 38
    int32_t tileY; // 3c
    int32_t mapBoundsLeft; // 40
    int32_t mapBoundsTop; // 44
    int32_t mapBoundsRight; // 48
    int32_t mapBoundsBottom; // 4c
    int32_t mapLayerActive; // 50
    int32_t screenX; // 54
    int32_t screenY; // 58
    int32_t centerWorldX8; // 5c
    int32_t centerWorldY8; // 60
    int32_t centerScreenX; // 64
    int32_t centerScreenY; // 68
    int32_t terrainHeightOffset; // 6c
    int32_t dir; // 70
    int32_t phase; // 74
    int32_t last_action; // 78
    int32_t bIsBlocked; // 7c
    int32_t m_bSelected; // 80
    int32_t gap_0x84;
    int32_t controlGroupMask; // 88
    UnitAction action; // 8c
    int8_t action_dir; // 8d
    uint16_t action_target; // 8e
    int32_t action_x; // 90
    int32_t action_y; // 94
    int32_t action_z; // 98
    int32_t action_phase; // 9c
    int32_t move_accum_x; // a0
    int32_t move_accum_y; // a4
    int32_t action_segments; // a8
    int32_t action_spell; // ac
    std::vector<uint16_t> actionTargets; // b0
    int32_t turn_angle; // c4
    Point occupiedLocation; // c8
    std::vector<TokenEntry*> tokenEntries; //0xd0
    int32_t shopInventoryVisibleStart; // e4
    VisPlayingArea* pMapObject; // e8
    char unit_name[12]; // ec
    char clan_name[12]; // f8
    int16_t hp; // 104
    int16_t gap_0x106; // 106
    int16_t hp_max; // 108
    int16_t scan_range; // 10a
    int16_t speed; // 10c
    int16_t carrying_weight_100g; // 10e
    int32_t exp_summary; // 110
    int32_t m_bSelectionDirty; // 114
    uint8_t active_spell; //autoCastSpellId
    uint8_t __pad2[3];
    std::vector<TransientVisualElement> transientVisualElements; // 11c
    std::vector<uint32_t> effect_timers;
};



// CUnit::unitFlags bit flags (client-side unit descriptor).
enum UnitFlag : int32_t {
    UNIT_FLAG_PLAYER_CLASS     = 0x1, // player-class humanoid: equipment/heropicture sprite path
    UNIT_FLAG_MAGE             = 0x2, // mage class (mmage/fmage sprite dirs, SoundBank_mage)
    UNIT_FLAG_FEMALE           = 0x4, // female (ffighter/fmage sprite dirs, female_face)
    UNIT_FLAG_EQUIP_CHANGED    = 0x8, // equipment changed - ReloadSprite needed
    UNIT_FLAG_CREATURE         = 0x10, // creature: monster sprite + unitname path (ApplyFace for typeId < 0x1a)
    UNIT_FLAG_TOKEN_GOLD_ENTRY = 0x20, // token list carries the trailing gold entry (set on the own hero)
    UNIT_FLAG_REMOTE_HERO      = 0x40, // remote hero stub (CreateRemoteHeroStub): no stats panel / stats hint
    UNIT_FLAG_HIDDEN           = 0x80, // out of vision (set/cleared by the UNIT_HIDDEN packet)
    UNIT_FLAG_NONE             = 0,    // no flags
};
// Convenience bit operators.
inline UnitFlag operator|(UnitFlag a, UnitFlag b) { return (UnitFlag)((int32_t)a | (int32_t)b); }
inline UnitFlag operator&(UnitFlag a, UnitFlag b) { return (UnitFlag)((int32_t)a & (int32_t)b); }
inline UnitFlag operator~(UnitFlag a) { return (UnitFlag)~(int32_t)a; }
inline UnitFlag& operator|=(UnitFlag& a, UnitFlag b) { a = a | b; return a; }
inline UnitFlag& operator&=(UnitFlag& a, UnitFlag b) { a = a & b; return a; }


class CUnit : public CGameObject {
public:

    virtual ~CUnit(); // 46459d (client: 46826a)

    virtual void SetSelected(int32_t selected) override; // 4648e9 (client: 4685b5)
    virtual int32_t GetPixelWidth() override; // 46f5e0 (client: 472f20)
    virtual int32_t GetPixelHeight() override; // 46f5f0 (client: 472f30)
    virtual int32_t GetTileWidth() override; // 4648a1 (client: 46856d)
    virtual int32_t GetTileHeight() override; // 4648c5 (client: 468591)
    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 464974 (client: 468640)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) override; // 465b5a (client: 469826)
    virtual void DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt) override; // 466a78 (client: 46a757)
    virtual void DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt) override;
    void DrawHealthBarImpl(int32_t tile_x, int32_t tile_y, int32_t hgt, bool gpu);
    virtual void DrawMinimapRect(int32_t x, int32_t y, int32_t zoom) override; // 46761e (client: 46b3b2)
    virtual void DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom) override;
    virtual void UpdateTileLayer() override; // 464765 (client: 468432)
    virtual int32_t Update() override; // 46785f (client: 46b5ef)

    virtual void UpdateOccupancy() override; // 46f600 (client: 472f40)
    virtual void MarkOccupancy() override; // 46f630 (client: 472f70)
    virtual int32_t UpdateBlockedState() override; // 469e67 (client: 46dbd5)
    virtual void UpdateTransientVisualElements() override; // 468dcb (client: 46cb51)
    virtual void InitState(int16_t unit_id, int32_t typeId, int32_t x_pos, int32_t y_pos, int32_t z_pos, MapPlayerData* map_player, int32_t dir, int32_t phase, int16_t speed, int16_t hp); // 4646c1 (client: 46838e)
    virtual void SpawnAttackProjectile(); // 4684fb (client: 46c28b)
    virtual void SpawnSpellProjectile(); // 468765 (client: 46c4f1)
    virtual void PlayCastSound(); // 469499 (client: 46d21b)
    virtual void PlayAttackSound(); // 4693c1 (client: 46d145)
    virtual void PlayAttackVoice(); // 4698c0 (client: 46d63c)
    virtual void PlayMoveVoice(); // 46999f (client: 46d719)
    virtual void PlaySwarmVoice(); // 469a7e (client: 46d7f6)
    virtual void PlayHitSound(int32_t kind); // 469535 (client: 46d2b5)
    virtual void PlayDefendVoice(); // 469c3c (client: 46d9b0)
    virtual void PlayRetreatVoice(); // 469cf5 (client: 46da67)
    virtual void PlaySelectVoice(); // 469b5d (client: 46d8d3)
    virtual void PlayPickupVoice(); // 469dae (client: 46db1e)
    virtual void RenderHeroPortrait(const char* str, CBmp64* bmp1, CGameBitmap* bmp2); // 469ffc (client: 46dd6a)

    CUnit(); // 46411c (client: 467de9)

    void CopyFromUnit(const Unit& uni); // 46b0d7 (client: 46ee45)
    void ApplyFace(int32_t _face); // 46b7d2 (client: 46f540)
    void ReloadSprite(); // 46b91c (client: 46f688)
    SfxBank* GetSfxBank(); // 46978b (client: 46d507)
    const char* GetStatsHint(int32_t x, int32_t y); // 46d0f7 (client: 470e63)
    void DrawStatsPanel(Rect* rect); // 46c124 (client: 46fe90)
    int32_t IsItemRestricted(TokenEntry* entry); // 46c0c9 (client: 46fe35)

public:
    uint8_t body;
    uint8_t mind;
    uint8_t spirit;
    uint8_t reaction;
    int16_t mp;
    int16_t mp_max;
    uint8_t __gap_u0[2];
    uint8_t absorb;
    uint8_t __gap_u1;
    int16_t defence;
    int16_t attack;
    uint8_t damage_min;
    uint8_t damage_spread;
    uint8_t special_stat_kind;
    uint8_t skill_levels[5];
    uint8_t magic_protect[5];
    uint8_t gap_0x161;
    uint8_t gap_0x162;
    uint8_t __gap_u2;
    int16_t gap_0x164;
    uint8_t __gap_u3[6];
    int32_t experience_per_sphere[5];
    uint8_t stat_body; // 0x180
    uint8_t stat_reaction; // 0x181
    uint8_t stat_mind; // 0x182
    uint8_t stat_spirit; // 0x183
    uint8_t death_state; // 0x184: 0=alive, 1=dying, 2..4 bone phases, >=5 fully dead
    uint8_t __gap_u5[3];
    std::array<TokenEntry*, 12> equipmentTokens; // 0x188
    UnitFlag unitFlags; // 0x1b8
    int32_t lastVoicePlaybackTick; // 1bc
    CSprite256* sprite;
    CSprite256* sprite_b;
    char heroSpritePictureName[16];
    int32_t heroSpriteArmorMaterial;
    uint16_t serverId;
    uint8_t __gap_u4[2];
    int32_t questFlags; //1e0
};


class TransientVisualEffectBuilder {
public:
    TransientVisualEffectBuilder(); // 4cb0a0 (client: 4cfa20)
    ~TransientVisualEffectBuilder(); // 4cb190 (client: 4cfb10)

    int32_t BuildRisingParticles(std::vector<TransientVisualElement>* existing, int16_t x_radius, int16_t y_radius, int16_t z_radius, uint16_t visual_id); // 4cc22d (client: 4d0ba1)
    int32_t BuildFallingParticles(std::vector<TransientVisualElement>* existing, int16_t x_radius, int16_t y_radius, int16_t z_radius, uint16_t visual_id); // 4cc3fd (client: 4d0d71)
    void BuildEnergyColumn(int16_t height, float speed, float radius, uint32_t phase); // 4cc944 (client: 4d12b4)
    void BuildGroundRing(int16_t height, float radius, uint32_t phase); // 4ccaf2 (client: 4d1452)
    void BuildGroundRingReversed(int16_t height, float radius, uint32_t phase); // 4ccc7b (client: 4d15d3)
    void AddOffsetElement(int16_t height, uint8_t effect_type, uint8_t phase); // 4cce04 (client: 4d1754)
    void AddElement(int16_t height, uint8_t phase); // 4cced2 (client: 4d181e)

    void BuildCirclePoints(int32_t x, int32_t y, int32_t radius, int32_t step); // 4cc5d1 (client: 4d0f45)
    void BuildTiltedRing(int32_t x, int32_t y, int32_t height, float speed, float radius, int32_t angle); // 4cc798 (client: 4d110c)
    void BuildLightningLine(double x0, double y0, double x1, double y1, uint8_t vfx_type); // 4cc059 (client: 4d09d3)
    void BuildJitterWalk(double x0, double y0, double x1, double y1); // 4cb993 (client: 4d030d)
    void SampleQuadraticArc(double px0, double py0, double px1, double py1, double px2, double py2); // 4cb85f (client: 4d01d9)

    void Clear(); // 46f390 (client: 473270)

    std::vector<TransientVisualElement>* GetVisualElements() { return &this->visual_elements; } // 46f3f0 (client: 4730f0)

public:
    Point gap_0x0;
    uint8_t gap_0x8[0x1c];
    Point gap_0x24;
    Point gap_0x2c;
    Point gap_0x34[2];
    Point gap_0x44[2];
    int32_t gap_0x54;
    double wobble_scale;
    double line_length;
    std::vector<Point> circle_points;
    std::vector<TransientVisualElement> visual_elements; // 0x7c
    std::vector<double> arc_x;
    std::vector<double> arc_y;
    std::vector<double> jitter_progress;
    std::vector<double> jitter_wobble;
};


// Enterable structures collection (global at 65fa38)
struct EnterableStructures {
    std::vector<CUnit*> structure_list;
    std::vector<CUnit*> party_list;
    int32_t female_party_count;
    int32_t male_party_count;

    EnterableStructures(); // 474f20 (client: 477ac0)
    ~EnterableStructures(); // 474f90 (client: 477b30)
    void RebuildFromMap(); // 473b80 (client: 4778d0)
    int32_t FindFlaggedStructureUnit(); // 473d10 (client: 477a60)
    void AddStructureUnit(CUnit* unit); // 474ff0 (client: none)
    void ClearGroups(); // 475010 (client: 477b90)
    void AddPartyMember(CUnit* unit); // 475080 (client: 477f70)
};

extern EnterableStructures g_StructEnter; //65fa38


class CAirUnit : public CUnit {
public:
    virtual ~CAirUnit(); // 46f010 (client: 473180)


    virtual void UpdateTileLayer() override; // 46d6fb (client: 471467)

    CAirUnit(); // 46d6ad (client: 471419)
};


class CBackPack : public CGameObject {
public:

    virtual ~CBackPack(); // 46ef30 (client: 472d90)


    virtual int32_t GetTileWidth() override; // 46f5c0 (client: 472d40)
    virtual int32_t GetTileHeight() override; // 46f5d0 (client: 472d50)
    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 462887 (client: 46647f)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) override; // 46295a (client: 466629)
    virtual void DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void UpdateTileLayer() override; // 462a98 (client: 46676f)

    CBackPack(); // 462843 (client: 46643b)
};

class CProjectile : public CGameObject {
public:
    virtual ~CProjectile(); // 46f060 (client: 4731f0)


    virtual int32_t GetTileWidth() override; // 46f660 (client: 4731a0)
    virtual int32_t GetTileHeight() override; // 46f670 (client: 4731b0)
    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 46e291 (client: 471fee)
    virtual void DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;

    virtual int32_t Update() override; // 46d8d8 (client: 471643)
    virtual void UpdateLight() override; // 46e805 (client: 472562)
    virtual void UpdateTransientVisualElements() override; // 46eb80 (client: 4728dd)

    CProjectile(); // 46d802 (client: 47156d)
    CProjectile(CProjectile* obj); // 46d85c (client: 4715c7)

public:
    std::vector<uint32_t> path_history;
};




//60b520
class CStructure : public CGameObject {
public:
    virtual ~CStructure(); // 46f5a0 (client: 472de0)


    virtual int32_t GetTileWidth() override; // 4637ca (client: 46749b)
    virtual int32_t GetTileHeight() override; // 4637eb (client: 4674bc)
    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 462d11 (client: 4669e8)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) override; // 462f58 (client: 466c2f)
    virtual void DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) override;
    virtual void DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt) override; // 4631f3 (client: 466eca)
    virtual void DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt) override;
    void DrawHealthBarImpl(int32_t tile_x, int32_t tile_y, int32_t hgt, bool gpu);
    virtual void DrawMinimapRect(int32_t x, int32_t y, int32_t zoom) override; // 46380c (client: 4674dd)
    virtual void DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom) override;
    virtual void UpdateTileLayer() override; // 462b0f (client: 4667e6)
    virtual int32_t Update() override; // 463a05 (client: 4676d2)
    virtual void UpdateLight() override; // 463a58 (client: 467725)
    virtual int32_t UpdateBlockedState() override; // 462b28 (client: 4667ff)
    // no UpdateTransientVisualElements override: the binary vtable keeps CGameObject's here

    CStructure(); // 462acb (client: 4667a2)
    CStructure(const CStructure* obj); // 462aea (client: 4667c1)
};

//60b578
class CBridge : public CStructure {
public:
    virtual ~CBridge(); // 46f580 (client: 472f00)

    virtual int32_t GetTileWidth() override; // 46f510 (client: 472e60) - (returns bridge_width)
    virtual int32_t GetTileHeight() override; // 46f530 (client: 472e80) - (returns bridge_height)
    virtual void SetSize(int32_t width, int32_t height); // 46f550 (client: 472ea0)

    CBridge(int32_t width, int32_t height); // 463c7f (client: 46794c)

    int32_t bridge_width; // 0x144
    int32_t bridge_height; // 0x148
};

//60cb70
class CVerticalWoodenBridge : public CBridge {
public:
    virtual ~CVerticalWoodenBridge(); // 4a9ef0 (client: 4adc60)

    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 463d26 (client: 4679f3)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) override; // 463f01 (client: 467bce) - (stub)

    CVerticalWoodenBridge(int32_t width, int32_t height); // 4a9e90 (client: 4adc00)
};

//60cbc8
class CHorisontalWoodenBridge : public CBridge {
public:
    virtual ~CHorisontalWoodenBridge(); // 4a9f70 (client: 4adce0)

    virtual void Draw(int32_t tile_x, int32_t tile_y, int32_t light) override; // 463f0e (client: 467bdb)
    virtual void DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) override; // 46410f (client: 467ddc) - (stub)

    CHorisontalWoodenBridge(int32_t width, int32_t height); // 4a9f10 (client: 4adc80)
};






#endif
