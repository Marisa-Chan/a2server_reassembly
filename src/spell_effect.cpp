#include "spell_effect.h"
#include "director.h"

#include <cmath>

#include "constants.h"
#include "effect.h"
#include "game_app.h"
#include "map_stuff.h"
#include "player.h"
#include "server.h"
#include "unit.h"
#include "world.h"

// Distance between two TokenPos positions in sub-cell units.
// 5365ab (client: 5206ea)
uint32_t __cdecl CalcWalkDist(TokenPos* a, TokenPos* b) {
    double dxx = a->GetXx() - b->GetXx();
    double dyy = a->GetYy() - b->GetYy();
    return (uint32_t)std::sqrt(dxx * dxx + dyy * dyy);
}

// 6364D0
// Wave table for blizzard: count, 20 x-offsets, 20 y-offsets.
int32_t g_BlizzardWaveTable[41] = {1};

// 636578
// Wave table A used by AreaEffect::ApplyWaveDistribution.
const int32_t g_WaveDistA[41] = {
    10, // count
    -2, -1, 0, 1, 2, -2, -1, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
    1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 // y-offsets
};

// 636620
// Wave table B used by AreaEffect::ApplyWaveDistribution.
const int32_t g_WaveDistB[41] = {
    9, // count
    -2, -1, 0, 1, 2, -1, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
    2, 1, 0, -1, -2, 2, 1, 0, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 // y-offsets
};

// 6366C4
// Number of wave patterns for acid stream.
const int32_t g_AcidWaveCount = 6;

// 6366C8
// Wave patterns A for acid stream (6 records of: count, 20 x-offsets, 20 y-offsets).
const int32_t g_AcidWaveA[6][41] = {
    { 1, // count
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 3, // count
      -1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 5, // count
      -2, -1, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 7, // count
      -3, -2, -1, 0, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 9, // count
      -4, -3, -2, -1, 0, 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      4, 4, 4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 0, // count
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
};

// 636AA0
// Wave patterns B for acid stream.
const int32_t g_AcidWaveB[6][41] = {
    { 1, // count
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 2, // count
      1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 3, // count
      2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 4, // count
      3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 5, // count
      4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
    { 6, // count
      5, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // x-offsets
      0, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // y-offsets
    },
};

// 636488
IMPLEMENT_SERIALIZABLE(SpellEffect, Token, 1);

// 537371 (client: 5213ba)
SpellEffect::SpellEffect() : Token() {
    this->typeId = 0;
    this->caster = nullptr;
    this->expired = 0;
    this->offensive = 1;
    this->seen_by_mask = 0;
    this->seen_by_mask_prev = 0;
    this->notified_mask = 0;
}

// 5373cc (client: 521415)
SpellEffect::SpellEffect(const TokenPos* pos) : Token(pos) {
    this->typeId = 0;
    this->caster = nullptr;
    this->expired = 0;
    this->offensive = 1;
    this->seen_by_mask = 0;
    this->seen_by_mask_prev = 0;
    this->notified_mask = 0;
}

// 57c080 (client: 54ccd0)
SpellEffect::~SpellEffect() {}

// 53e44a (client: 5263a1)
void SpellEffect::Serialize(BinaryArchive& ar) {
    Token::Serialize(ar);
    if (ar.IsStoring()) {
        ar << this->expired;
        ar << this->offensive;
    } else {
        ar >> this->expired;
        ar >> this->offensive;
    }
}

// 53742d (client: 521476)
void SpellEffect::ProcessEffects() {}

// 537438 (client: 521481)
void SpellEffect::ExpireOnUnit(Unit* /*unit*/) {}


// 6364A0
IMPLEMENT_SERIALIZABLE(PointEffect, SpellEffect, 1);

// 5375a4 (client: 5215ea)
void PointEffect::FinishHit() {
    // Clean up effect caster if caster has no owner.
    if (this->effect != nullptr && this->effect->caster != nullptr && this->effect->caster->pOwner == nullptr) {
        this->effect->caster = nullptr;
    }

    if (!this->target->IsUnit()) {
        if (this->target->IsBuilding() && dynamic_cast<DirectDamage*>(this->effect) != nullptr) {
            this->effect->RemoveFromUnit(this->target);
        }
    } else {
        Unit* attacker = this->target;
        if (attacker != nullptr && attacker->pOwner != nullptr) {
            this->effect->RemoveFromUnit(attacker);
        }

        if (this->caster != nullptr && this->offensive != 0) {
            if (this->caster->monster_info == nullptr) {
                attacker->last_hit_by = nullptr;
            #if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
            // prevent_suicide_point_effect hook (53766C): self-damage must
            // not overwrite the kill attribution
            } else if (this->caster->pOwner != nullptr && attacker != this->caster) {
            #else
            } else if (this->caster->pOwner != nullptr) {
            #endif
                attacker->last_hit_by = this->caster;
                attacker->last_hit_spell_id = this->effect->itemDataID;
            }

            if (attacker != nullptr && this->caster != nullptr &&
                this->caster->pOwner != nullptr && attacker->pOwner != nullptr) {
                g_Director->world->RecordUnitHit(this->caster, attacker, 0);
            }
        }
    }

    this->expired = 1;
}

// 5374fc (client: 521542)
PointEffect::PointEffect() : SpellEffect() {
    this->target = nullptr;
    this->effect = nullptr;
}

// 53752f (client: 521575)
PointEffect::PointEffect(Effect* effect, Unit* target) : SpellEffect() {
    this->target = target;
    this->effect = effect;
    *this->position = *target->position;
}

// 537703 (client: 521741)
PointEffect::~PointEffect() {
    delete this->effect;
    this->effect = nullptr;
}

// 53e6d4 (client: 5264d1)
void PointEffect::Serialize(BinaryArchive& ar) {
    SpellEffect::Serialize(ar);

    if (ar.IsStoring()) {
        ar.WriteObject(this->effect);
        // TODO(64bit): sizeof(this->target) is 8 bytes on 64-bit, mismatching the 4-byte uint32_t read below.
        ar.Write(&this->target, sizeof(this->target));
    } else {
        ar >> this->effect;
        uint32_t key;
        ar.Read(&key, sizeof(key));
        void* found;
        if (MapLookup(g_Director->server->saved_ptr_map, reinterpret_cast<void*>(key), found)) {
            this->target = static_cast<Unit*>(found);
        } else {
            this->target = nullptr;
        }
    }
}

// 57c0a0 (client: 54ccf0)
void PointEffect::ProcessEffects() {
    this->FinishHit();
}

// 53e7f2 (client: 52654d)
void PointEffect::FixupPointers() {
    Token::FixupPointers();
    if (this->effect != nullptr) {
        this->effect->FixupPointers();
    }
}


// 5382fb (client: 522300)
void AreaEffect::ExpireOnUnit(Unit* unit) {
    this->effect->RemoveFromUnit(unit);
}

// 53831d (client: 522322)
void AreaEffect::DamageUnit(Unit* unit) {
    if (unit == nullptr || this->itemDataID == spell::wall_of_earth) {
        return;
    }

    if (this->itemDataID == spell::fire_ball) {
        DirectDamage local_dd(static_cast<DirectDamage*>(this->effect));
        int32_t size = (uint8_t)unit->GetTokenSize();
        int32_t size_sq = size * size;
        local_dd.unit_to_hit.magic_damage_min /= size_sq;
        local_dd.unit_to_hit.magic_damage_spread /= size_sq;
        local_dd.RemoveFromUnit(unit);
    } else {
        this->effect->RemoveFromUnit(unit);
    }

    if (this->itemDataID == spell::light) {
        return;
    }

    if ((unit->GetMovementType() & 0xFF) == 0 || this->caster == nullptr) {
        return;
    }

    if (this->caster->monster_info == nullptr) {
        unit->last_hit_by = nullptr;
    } else if (this->caster->pOwner == nullptr) {
        unit->last_hit_by = nullptr;
    #if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    // prevent_suicide_area_effect hook (538473): self-damage must not
    // overwrite the kill attribution
    } else if (this->itemDataID != spell::darkness && unit != this->caster) {
    #else
    } else if (this->itemDataID != spell::darkness) {
    #endif
        unit->last_hit_by = this->caster;
        unit->last_hit_spell_id = this->effect->itemDataID;
    }

    if (this->caster->pOwner != nullptr && unit->pOwner != nullptr) {
        if (g_Director->server->multiplayer == 0 || !this->caster->pOwner->is_ai || unit->pOwner->is_ai) {
            g_Director->world->RecordUnitHit(this->caster, unit, 1);
        }
    }
}

// 537c8c (client: 521cc5)
void AreaEffect::ApplyDistribution() {
    if (GetGameDataRes().spells[this->itemDataID].Values()[0].distribution == Spell::DIST_LONG_WALL) {
        this->ApplyWaveDistribution();
    } else {
        this->ApplyAroundPosition();
    }
}

// 538897 (client: 52286a) - Map area-effect layer index from effect type.
uint32_t AreaEffect::GetLayerIndex() const {
    switch (this->itemDataID) {
    case spell::wall_of_fire:
        return AreaEffect::LAYER_FIRE;
    case spell::poison_cloud:
        return AreaEffect::LAYER_POISON;
    case spell::darkness:
        return AreaEffect::LAYER_DARKNESS;
    case spell::light:
        return AreaEffect::LAYER_LIGHT;
    case spell::wall_of_earth:
        return AreaEffect::LAYER_EARTH_WALL;
    default:
        // Vanilla constructed the string "MapLayer() call - Invalid Area Effect" here, but didn't log it --- likely because it would be logged on every blizzard spell.
        return AreaEffect::LAYER_FIRE;
    }
}

// 53822c (client: 522235)
void AreaEffect::ApplyRadiusRing() {
    uint8_t x = this->position->GetX();
    uint8_t y = this->position->GetY();
    int32_t radius = this->radius;
    for (int32_t dx = x - radius; dx <= x + radius; dx++) {
        for (int32_t dy = y - radius; dy <= y + radius; dy++) {
            g_Director->map->PlaceAreaEffectAt(this, dx, dy);
        }
    }
    g_Director->net_main.SendAreaEffect(this, 0);
    this->zone_active = 0;
}

// 5384ff (client: 5224fa)
void AreaEffect::BroadcastAndApply() {
    g_Director->net_main.SendAreaEffect(this, 1);

    bool spread_damage = false;
    if (dynamic_cast<const DirectDamage*>(this->effect) != nullptr) {
        spread_damage = static_cast<DirectDamage*>(this->effect)->unit_to_hit.magic_damage_spread > 0;
    }

    uint8_t x = this->position->GetX();
    uint8_t y = this->position->GetY();
    int32_t radius = this->radius;
    for (int32_t dx = x - radius; dx <= x + radius; dx++) {
        for (int32_t dy = y - radius; dy <= y + radius; dy++) {
            uint16_t yx = PosYX(dx, dy).val;
            this->DamageUnit(g_Director->map->GetSmallUnitAt(yx));
            this->DamageUnit(g_Director->map->GetLargeUnitAt(yx));
            this->DamageUnit(g_Director->map->GetBuildingUnitAt(dx, dy));
            if (spread_damage) {
                this->ApplyCellLayer(dx, dy);
                g_Director->map->BlockCell(dx, dy);
            }
        }
    }
    this->expired = 1;
}

// 538137 (client: 522160)
void AreaEffect::ApplyAtCell(uint8_t x, uint8_t y, bool spread_damage) {
    uint16_t yx = PosYX(x, y).val;
    Unit* unit = g_Director->map->GetBuildingUnitAt(x, y);
    if (unit != nullptr && (g_Director->map->obstacle_map[yx].bits & obstacle_flag::structure) != 0) {
        return;
    }

    if (this->itemDataID == spell::wall_of_earth) {
        if (g_Director->map->GetUnitAt(yx) == nullptr) {
            g_Director->map->RegisterAreaEffectAt(this, x, y);
        }
        return;
    }

    g_Director->map->RegisterAreaEffectAt(this, x, y);
    this->ApplyCellLayer(x, y);
    if (spread_damage) {
        g_Director->map->BlockCell(x, y);
    }
}

// 53868d (client: 52267c)
void AreaEffect::ApplyCellLayer(uint8_t x, uint8_t y) {
    AreaEffect** layers = g_Director->map->GetAreaEffectsAt(PosYX(x, y).val);
    if (layers == nullptr) {
        return;
    }
    switch (this->itemDataID) {
    case spell::fire_ball:
    case spell::wall_of_fire:
        if (layers[AreaEffect::LAYER_POISON] != nullptr) {
            AreaEffect* layer = layers[AreaEffect::LAYER_POISON];
            g_Director->map->PlaceAreaEffectAt(layer, x, y);
            g_Director->net_main.SendAreaEffect(layer, 0);
        }
        if (layers[AreaEffect::LAYER_CLEARED_BY_FIRE] != nullptr) {
            AreaEffect* layer = layers[AreaEffect::LAYER_CLEARED_BY_FIRE];
            g_Director->map->PlaceAreaEffectAt(layer, x, y);
            g_Director->net_main.SendAreaEffect(layer, 0);
        }
        break;
    case spell::poison_cloud:
        if (layers[AreaEffect::LAYER_FIRE] != nullptr) {
            AreaEffect* layer = layers[AreaEffect::LAYER_POISON];
            g_Director->map->PlaceAreaEffectAt(layer, x, y);
            g_Director->net_main.SendAreaEffect(layer, 0);
        }
        break;
    case spell::darkness:
        if (layers[AreaEffect::LAYER_LIGHT] != nullptr) {
            g_Director->map->PlaceAreaEffectAt(layers[AreaEffect::LAYER_DARKNESS], x, y);
            AreaEffect* layer = layers[AreaEffect::LAYER_LIGHT];
            g_Director->map->PlaceAreaEffectAt(layer, x, y);
            g_Director->net_main.SendAreaEffect(layer, 0);
        }
        break;
    case spell::light:
        if (layers[AreaEffect::LAYER_DARKNESS] != nullptr) {
            g_Director->map->PlaceAreaEffectAt(layers[AreaEffect::LAYER_LIGHT], x, y);
            AreaEffect* layer = layers[AreaEffect::LAYER_DARKNESS];
            g_Director->map->PlaceAreaEffectAt(layer, x, y);
            g_Director->net_main.SendAreaEffect(layer, 0);
        }
        break;
    }
}

// 53801a (client: 522043)
void AreaEffect::ApplyAroundPosition() {
    uint8_t x = this->position->GetX();
    uint8_t y = this->position->GetY();

    bool spread_damage = false;
    if (dynamic_cast<const DirectDamage*>(this->effect) != nullptr) {
        spread_damage = static_cast<DirectDamage*>(this->effect)->unit_to_hit.magic_damage_spread > 0;
    }

    int32_t radius = this->radius;
    for (int32_t dx = -radius; dx <= radius; dx++) {
        for (int32_t dy = -radius; dy <= radius; dy++) {
            if (abs(dx) + abs(dy) <= radius + 1) {
                this->ApplyAtCell(x + dx, y + dy, spread_damage);
            }
        }
    }
    g_Director->net_main.SendAreaEffect(this, 1);
    this->zone_active = 1;
}

// 537f2c (client: 521f57)
void AreaEffect::ApplyWaveDistribution() {
    uint8_t x = this->position->GetX();
    uint8_t y = this->position->GetY();

    bool spread_damage = false;
    if (dynamic_cast<const DirectDamage*>(this->effect) != nullptr) {
        spread_damage = static_cast<DirectDamage*>(this->effect)->unit_to_hit.magic_damage_spread > 0;
    }

    WavePattern wave;
    wave.SetWaveTables(g_WaveDistA, g_WaveDistB, this->wave_pattern);
    for (int32_t i = 0; i < wave.count; i++) {
        this->ApplyAtCell(x + wave.x_mult * wave.x_offsets[i], y + wave.y_mult * wave.y_offsets[i], spread_damage);
    }
    g_Director->net_main.SendAreaEffect(this, 1);
    this->zone_active = 1;
}

// 537cd6 (client: 521d0d) - Acid stream and blizzard effects.
void AreaEffect::TickAcidBlizzard() {
    if (this->duration--) {
        return;
    }
    this->duration = 2;
    uint8_t x = this->position->GetX();
    uint8_t y = this->position->GetY();
    WavePattern wave = {};
    int32_t count = 0;
    uint8_t packet_type = 0x10;
    if (this->itemDataID == spell::blizzard) {
        g_BlizzardWaveTable[1] = Random0N(5) - 2;
        g_BlizzardWaveTable[0x15] = Random0N(5) - 2;
        wave.SetWaveTable(g_BlizzardWaveTable);
        count = 32;
    } else if (this->itemDataID == spell::acid_stream) {
        wave.SetWaveTables(g_AcidWaveA[this->wave_step], g_AcidWaveB[this->wave_step], this->wave_pattern);
        count = g_AcidWaveCount;
        packet_type = 0x12;
    }
    for (int32_t i = 0; i < wave.count; i++) {
        uint8_t nx = x + wave.x_mult * wave.x_offsets[i];
        uint8_t ny = y + wave.y_mult * wave.y_offsets[i];
        this->effect->typeId = this->itemDataID * 2 + 9;
        if (this->effect->position->ClampToMap(nx, ny)) {
            g_Director->net_main.BroadcastEffectMove(this->effect, packet_type);
            uint16_t yx = PosYX(nx, ny).val;
            this->DamageUnit(g_Director->map->GetSmallUnitAt(yx));
            this->DamageUnit(g_Director->map->GetLargeUnitAt(yx));
            this->DamageUnit(g_Director->map->GetBuildingUnitAt(nx, ny));
        }
    }
    this->wave_step++;
    if (this->wave_step >= count) {
        this->expired = 1;
    }
}

// 6364B8
IMPLEMENT_SERIALIZABLE(AreaEffect, SpellEffect, 1);

// 537846 (client: 521881)
AreaEffect::AreaEffect() : SpellEffect() {
    this->effect = nullptr;
    this->TokenID = 0;
    this->zone_active = 0;
}

// 537880 (client: 5218bb)
AreaEffect::AreaEffect(Effect* effect, TokenPos* pos, uint8_t range) : SpellEffect(pos) {
    this->effect = effect;
    this->TokenID = 0;
    this->zone_active = 0;
    this->radius = range;
    this->wave_step = 0;
    this->duration = 0;
}

// 5378d8 (client: 521913)
AreaEffect::~AreaEffect() {
    delete this->effect;
    this->effect = nullptr;
}

// 53e81f (client: 52657a)
void AreaEffect::Serialize(BinaryArchive& ar) {
    SpellEffect::Serialize(ar);
    if (ar.IsStoring()) {
        ar << this->zone_active;
        ar << this->radius;
        ar << this->wave_pattern;
        ar << this->wave_step;
        ar << this->duration;
        ar.WriteObject(this->effect);
    } else {
        ar >> this->zone_active;
        ar >> this->radius;
        ar >> this->wave_pattern;
        ar >> this->wave_step;
        ar >> this->duration;
        ar >> this->effect;
    }
}

// 537964 (client: 52199f)
void AreaEffect::ProcessEffects() {
    if (this->TokenID & AreaEffect::MODE_PHASED_WAVE) {
        this->TickAcidBlizzard();
        return;
    }
    if (!(this->TokenID & AreaEffect::MODE_PERSISTENT)) {
        this->BroadcastAndApply();
        return;
    }
    if (this->zone_active == 0) {
        this->ApplyDistribution();
        return;
    }
    if (this->duration == 0) {
        this->ApplyRadiusRing();
        this->expired = 1;
        return;
    }

    this->duration--;
    if ((this->duration & 0xF) == 0) {
        uint8_t x = this->position->GetX();
        uint8_t y = this->position->GetY();
        int32_t radius = this->radius;
        for (int32_t dx = -radius; dx <= radius; dx++) {
            for (int32_t dy = -radius; dy <= radius; dy++) {
                if (g_Director->map->CanApplyAreaEffect(this, x + dx, y + dy)) {
                    uint16_t yx = ((y + dy) << 8) | (x + dx);
                    Unit* unit = g_Director->map->GetUnitAt(yx);
                    this->DamageUnit(unit);
                }
            }
        }
    }
}

// 53eb1e (client: 526658)
void AreaEffect::FixupPointers() {
    Token::FixupPointers();
    if (this->effect != nullptr) {
        this->effect->FixupPointers();
    }
}

IMPLEMENT_SERIALIZABLE(SpellTransport, SpellEffect, 1); // 636FC8

// 5389e2 (client: 5229b2)
SpellTransport::SpellTransport() : SpellEffect() {
    this->spell_effect = nullptr;
    this->area_effect = nullptr;
}

// 538a15 (client: 5229e5)
SpellTransport::SpellTransport(SpellEffect* spell_effect, TokenPos* from_position, int16_t speed) : SpellEffect(from_position) {
    this->spell_effect = spell_effect;
    this->area_effect = nullptr;
    int32_t dist = (int32_t)CalcWalkDist(from_position, this->spell_effect->position);
    this->duration = (int16_t)(dist / speed);
}

// 538a9e (client: 522a6e)
SpellTransport::SpellTransport(AreaEffect* ae, TokenPos* from_position, int16_t speed) : SpellEffect(from_position) {
    this->spell_effect = nullptr;
    this->area_effect = ae;
    // WAT: dereferencing `this->spell_effect` is guaranteed to crash. This function has no callers.
    // I guess they meant `area_effect` instead?
    int32_t dist = (int32_t)CalcWalkDist(from_position, this->spell_effect->position);
    this->duration = (int16_t)(dist / speed);
}

// 538b27 (client: 522af7)
SpellTransport::~SpellTransport() {
    if (this->spell_effect != nullptr) {
        delete this->spell_effect;
        this->spell_effect = nullptr;
    }
    if (this->area_effect != nullptr) {
        delete this->area_effect;
        this->area_effect = nullptr;
    }
}

// 53e588 (client: 526404)
void SpellTransport::Serialize(BinaryArchive& ar) {
    SpellEffect::Serialize(ar);
    if (ar.IsStoring()) {
        ar.WriteObject(this->spell_effect);
        ar.WriteObject(this->area_effect);
        ar << this->duration;
    } else {
        ar >> this->spell_effect;
        ar >> this->area_effect;
        ar >> this->duration;
    }
}

// 538bf4 (client: 522bc4)
void SpellTransport::ProcessEffects() {
    this->duration--;
    if (this->duration < 1) {
        SpellEffect* effect = (this->spell_effect != nullptr) ? this->spell_effect : this->area_effect;
        g_Director->server->object_lists->effects_list->list.push_back(effect);
        this->spell_effect = nullptr;
        this->area_effect = nullptr;
        this->expired = 1;
    }
}

// 53e68d (client: 52648a)
void SpellTransport::FixupPointers() {
    Token::FixupPointers();
    if (this->spell_effect != nullptr) {
        this->spell_effect->FixupPointers();
    }
    if (this->area_effect != nullptr) {
        this->area_effect->FixupPointers();
    }
}


// 537ae8 (client: 521b21)
void WavePattern::SetWaveTable(const int32_t* table) {
    this->x_offsets = table + 1;
    this->y_offsets = table + 21;
    this->count = table[0];
    this->x_mult = 1;
    this->y_mult = 1;
}

// 537b2b (client: 521b64)
void WavePattern::SetWaveTables(const int32_t* table_a, const int32_t* table_b, uint8_t direction) {
    this->x_offsets = table_b + 1;
    this->y_offsets = table_b + 21;
    this->count = table_b[0];
    this->x_mult = 1;
    this->y_mult = 1;
    switch (direction) {
    case 0:
        this->x_offsets = table_a + 1;
        this->y_offsets = table_a + 21;
        this->count = table_a[0];
        this->y_mult = -1;
        break;
    case 1:
        this->y_mult = -1;
        break;
    case 2:
        this->x_offsets = table_a + 21;
        this->y_offsets = table_a + 1;
        this->count = table_a[0];
        break;
    case 3:
        break;
    case 4:
        this->x_offsets = table_a + 1;
        this->y_offsets = table_a + 21;
        this->count = table_a[0];
        this->x_mult = -1;
        break;
    case 5:
        this->x_mult = -1;
        break;
    case 6:
        this->x_offsets = table_a + 21;
        this->y_offsets = table_a + 1;
        this->count = table_a[0];
        this->x_mult = -1;
        break;
    case 7:
        this->x_mult = -1;
        this->y_mult = -1;
        break;
    }
}
