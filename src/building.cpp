#include "building.h"
#include "director.h"
#include <algorithm>
#include <cstdlib>
#include "game_app.h"
#include "map_stuff.h"
#include "net.h"
#include "unit_to_hit.h"
#include "virtual_caster.h"

//  542341   BinaryArchive& AFXAPI operator>>(BinaryArchive& ar, class_name* &pOb)  
IMPLEMENT_SERIALIZABLE(Building, Token, 1);

// 542599 (client: 529a5d)
Building::Building(uint8_t type_id, TokenPos* pos, uint8_t width, uint8_t height)
    : Token(pos) {
    this->typeId = 0;
    this->object_info_id = type_id;
    this->building_info = nullptr;
    this->InitFromTable(width, height);
}

// 5424ac (client: 529970)
Building::Building(TokenPos* pos)
    : Token(pos) {
    this->InitByName("");
}

// 542534 (client: 5299f8)
Building::Building(const std::string& name) {
    this->InitByName(name);
}

// 54242a (client: 5298ee)
Building::Building() {
    this->InitByName("");
}

// 542624 (client: 529ae6) - Initialize building fields and look up type by name.
void Building::InitByName(const std::string& name) {
    this->object_info_id = 0;
    this->building_info = nullptr;
    this->typeId = 0;
    this->scan_range = 0;
    this->hp = this->hp_max = 50;
    if (IntSize(name) < 2) {
        return;
    }
    int32_t info_index = 0;
    for (int32_t i = IntSize(GetGameDataRes().buildings) - 1; i > 0; i--) {
        if (name == GetGameDataRes().buildings[i].name) {
            info_index = i;
            break;
        }
    }
    this->object_info_id = info_index;
    if (this->object_info_id == 0) {
        LogMessage("Invalid building " + name + " created.");
    } else {
        this->InitFromTable(0, 0);
    }
}

// 5427ac (client: 529c04) - Initialize building from info table and place on map.
void Building::InitFromTable(uint8_t width, uint8_t height) {
    if (this->object_info_id == 0 || this->object_info_id >= IntSize(GetGameDataRes().buildings)) {
        return;
    }
    this->typeId = this->object_info_id;
    this->building_info = &GetGameDataRes().buildings[this->object_info_id];
    TableValuesView<const BuildingInfoData> values = this->building_info->Values();
    this->scan_range = values[0].scan_range;
    this->hp_max = values[0].health_max;
    this->hp = this->hp_max;
    if (width + height != 0) {
        this->width = width;
        this->height = height;
        this->tiles_mask = 0xFFFFFFFF;
        this->unpassable_mask = 0;
    } else {
        this->width = values[0].width;
        this->height = values[0].height;
        this->unpassable_mask = values[0].unpassable_mask;
        this->tiles_mask = values[0].tiles_mask;
    }
    g_Director->map->PlaceBuilding(this);
}

// 54293a (client: 529d8e)
Building::~Building() {
    if (this->building_id != 0) {
        BldIdSet_Unset((uint16_t)this->building_id);
    }
    if (g_Director->map != nullptr) {
        g_Director->map->RemoveBuilding(this);
    }
}

// 542ce7 (client: 529f6d)
void Building::Serialize(BinaryArchive& ar) {
    Token::Serialize(ar);
    this->protections.Serialize(ar);
    if (ar.IsStoring()) {
        ar << this->object_info_id;
        ar << this->hp;
        ar << this->hp_max;
        ar << this->value1;
        ar << this->scan_range;
        ar << this->width;
        ar << this->height;
        ar << this->unpassable_mask;
        ar << this->tiles_mask;
    } else {
        ar >> this->object_info_id;
        ar >> this->hp;
        ar >> this->hp_max;
        ar >> this->value1;
        ar >> this->scan_range;
        ar >> this->width;
        ar >> this->height;
        ar >> this->unpassable_mask;
        ar >> this->tiles_mask;
        if (this->object_info_id == 0) {
            this->building_info = nullptr;
        } else {
            this->building_info = &GetGameDataRes().buildings[this->object_info_id];
        }
    }
}

// Replenishes magic wells while tick16 is a multiple of 60 (5429c2 loads Server+0), i.e. a burst
// of up to 16 hp every 16 * 60 ticks.
// 5429b6 (client: 529e08)
void Building::RegenTick() {
    if (g_Director->server->tick16 % 60 != 0) {
        return;
    }
    // 15 is "Magic Well 2" (restores health), 16 is "Magic Well 3" (restores mana).
    if (this->object_info_id != TYPE_MAGIC_WELL_HP && this->object_info_id != TYPE_MAGIC_WELL_MP) {
        return;
    }
    if (this->hp >= this->hp_max || this->hp < 0) {
        return;
    }
    this->hp++;
    g_Director->net_main.BroadcastTokenState(this, nullptr, 0);
}

// 57c3a0 (client: 54d380)
int32_t Building::IsBuilding() {
    return 1;
}

// 57c3b0 (client: 54d390)
int32_t Building::IsOutpost() {
    return 0;
}

// 542a31 (client: 529e83) - Building attack.
int32_t Building::RollDamage(UnitToHit* to_hit, Unit* /*caster*/) {
    if (to_hit == nullptr || this->hp_max == 0) {
        return 0;
    }

    int32_t damage = 0;
    if (to_hit->magic_damage_spread != 0) {
        damage = to_hit->magic_damage_min + Random0N(to_hit->magic_damage_spread);
    }
    damage -= 5;
    if (damage <= 0) {
        return 0;
    }
    if (damage < this->hp) {
        return damage;
    }

    std::list<VirtualCaster*>& vc_list = g_Director->server->object_lists->virtual_casters_list;
    auto pos = vc_list.begin();
    while (pos != vc_list.end()) {
        auto cur = pos;
        VirtualCaster* vc = *pos++;
        if (this->position->IsSameYX(vc->position)) {
            vc_list.erase(cur);
            delete vc;
        }
    }

    return damage;
}

uint8_t Building::DistanceTo(PosYX pos) const {
    if (this->position == nullptr) {
        return 0xFF;
    }

    PosYX origin = this->position->GetYX();
    int32_t ox = static_cast<int32_t>(origin.x);
    int32_t oy = static_cast<int32_t>(origin.y);
    int32_t px = static_cast<int32_t>(pos.x);
    int32_t py = static_cast<int32_t>(pos.y);

    uint32_t mask = this->tiles_mask & this->unpassable_mask;
    if (mask == 0) {
        mask = this->tiles_mask;
    }

    if (this->width == 0 || this->height == 0 || mask == 0) {
        int32_t dx = std::abs(px - ox);
        int32_t dy = std::abs(py - oy);
        return static_cast<uint8_t>((std::max)(dx, dy));
    }

    int32_t w = static_cast<int32_t>(this->width);
    int32_t h = static_cast<int32_t>(this->height);
    int32_t dx = (px < ox) ? (ox - px) : (px >= ox + w ? px - (ox + w - 1) : 0);
    int32_t dy = (py < oy) ? (oy - py) : (py >= oy + h ? py - (oy + h - 1) : 0);
    uint8_t box_dist = static_cast<uint8_t>((std::max)(dx, dy));

    int32_t area = w * h;
    uint32_t full_mask = (area >= 32) ? 0xFFFFFFFFu : ((1u << area) - 1u);
    if ((mask & full_mask) == full_mask) {
        return box_dist;
    }

    uint8_t best_dist = 0xFF;
    int32_t bit_index = 0;
    for (int32_t row = 0; row < h; row++) {
        for (int32_t col = 0; col < w; col++) {
            if (bit_index < 32 && (mask & (1u << bit_index)) != 0) {
                int32_t cdx = std::abs(px - (ox + col));
                int32_t cdy = std::abs(py - (oy + row));
                uint8_t dist = static_cast<uint8_t>((std::max)(cdx, cdy));
                if (dist < best_dist) {
                    best_dist = dist;
                    if (best_dist == box_dist) {
                        return best_dist;
                    }
                }
            }
            bit_index++;
        }
    }
    return best_dist;
}

bool Building::IsAdjacent(PosYX pos) const {
    if (this->position == nullptr) {
        return false;
    }

    PosYX origin = this->position->GetYX();
    int32_t ox = static_cast<int32_t>(origin.x);
    int32_t oy = static_cast<int32_t>(origin.y);
    int32_t px = static_cast<int32_t>(pos.x);
    int32_t py = static_cast<int32_t>(pos.y);

    uint32_t mask = this->tiles_mask & this->unpassable_mask;
    if (mask == 0) {
        mask = this->tiles_mask;
    }

    int32_t w = static_cast<int32_t>(this->width);
    int32_t h = static_cast<int32_t>(this->height);
    if (w == 0 || h == 0 || mask == 0) {
        return std::abs(px - ox) <= 1 && std::abs(py - oy) <= 1;
    }

    if (px + 1 < ox || px > ox + w || py + 1 < oy || py > oy + h) {
        return false;
    }

    int32_t area = w * h;
    uint32_t full_mask = (area >= 32) ? 0xFFFFFFFFu : ((1u << area) - 1u);
    if ((mask & full_mask) == full_mask) {
        return true;
    }

    int32_t r0 = (std::max)(0, py - 1 - oy);
    int32_t r1 = (std::min)(h - 1, py + 1 - oy);
    int32_t c0 = (std::max)(0, px - 1 - ox);
    int32_t c1 = (std::min)(w - 1, px + 1 - ox);
    for (int32_t row = r0; row <= r1; row++) {
        int32_t row_base = row * w;
        for (int32_t col = c0; col <= c1; col++) {
            int32_t bit_index = row_base + col;
            if (bit_index < 32 && (mask & (1u << bit_index)) != 0) {
                return true;
            }
        }
    }
    return false;
}

PosYX Building::NearestTileTo(PosYX pos) const {
    if (this->position == nullptr) {
        return pos;
    }

    PosYX origin = this->position->GetYX();
    int32_t ox = static_cast<int32_t>(origin.x);
    int32_t oy = static_cast<int32_t>(origin.y);
    int32_t px = static_cast<int32_t>(pos.x);
    int32_t py = static_cast<int32_t>(pos.y);

    uint32_t mask = this->tiles_mask & this->unpassable_mask;
    if (mask == 0) {
        mask = this->tiles_mask;
    }

    int32_t w = static_cast<int32_t>(this->width);
    int32_t h = static_cast<int32_t>(this->height);
    if (w == 0 || h == 0 || mask == 0) {
        return origin;
    }

    int32_t area = w * h;
    uint32_t full_mask = (area >= 32) ? 0xFFFFFFFFu : ((1u << area) - 1u);
    if ((mask & full_mask) == full_mask) {
        int32_t cx = (std::max)(ox, (std::min)(ox + w - 1, px));
        int32_t cy = (std::max)(oy, (std::min)(oy + h - 1, py));
        return PosYX(static_cast<uint8_t>(cx), static_cast<uint8_t>(cy));
    }

    uint8_t best_dist = 0xFF;
    int32_t best_euclid = 0x7FFFFFFF;
    PosYX best_pos = origin;
    int32_t bit_index = 0;
    for (int32_t row = 0; row < h; row++) {
        for (int32_t col = 0; col < w; col++) {
            if (bit_index < 32 && (mask & (1u << bit_index)) != 0) {
                int32_t tx = ox + col;
                int32_t ty = oy + row;
                int32_t dx = std::abs(px - tx);
                int32_t dy = std::abs(py - ty);
                uint8_t dist = static_cast<uint8_t>((std::max)(dx, dy));
                int32_t euclid = dx * dx + dy * dy;
                if (dist < best_dist || (dist == best_dist && euclid < best_euclid)) {
                    best_dist = dist;
                    best_euclid = euclid;
                    best_pos = PosYX(static_cast<uint8_t>(tx), static_cast<uint8_t>(ty));
                }
            }
            bit_index++;
        }
    }
    return best_pos;
}

IMPLEMENT_SERIALIZABLE(Pointer, Building, 1);

// 5a3140 (client: 5712b0)
Pointer::Pointer(uint8_t type_id, TokenPos* pos, uint8_t width, uint8_t height)
    : Building(type_id, pos, width, height) {
    this->script_instance_id = -1;
}

// 54235d (client: 54d350) - default, used by CreateObject
Pointer::Pointer()
    : Building() {
    this->script_instance_id = -1;
}

// 57c3f0 (client: 54d3d0)
Pointer::~Pointer() {}

// 5430fb (client: 52a0ec)
void Pointer::Serialize(BinaryArchive& ar) {
    Building::Serialize(ar);
    if (ar.IsStoring()) {
        ar << this->script_instance_id;
    } else {
        ar >> this->script_instance_id;
    }
}
