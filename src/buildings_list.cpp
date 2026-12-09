#include "buildings_list.h"
#include "director.h"
#include "building.h"
#include "inn.h"
#include "map_stuff.h"
#ifndef A2CLIENT
#include "shop.h"
#endif

namespace {

template <typename TargetType>
TargetType* FindAdjacentOnMap(PosYX yx) {
    if (g_Director->map == nullptr) {
        return nullptr;
    }
    // Check orthogonal neighbors first, then diagonals. Skipping (0, 0) avoids a
    // cell_states hash lookup on the unit's own tile on open terrain; every usable
    // building has solid tiles so any adjacent cell touches at least one neighbor.
    static const int8_t kNeighborOffsets[8][2] = {
        { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 },
        { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 },
    };
    Building* seen[8];
    int32_t seen_count = 0;
    for (int32_t i = 0; i < 8; i++) {
        int32_t nx = static_cast<int32_t>(yx.x) + kNeighborOffsets[i][0];
        int32_t ny = static_cast<int32_t>(yx.y) + kNeighborOffsets[i][1];
        if (nx < 0 || nx > 255 || ny < 0 || ny > 255) {
            continue;
        }
        Building* building = g_Director->map->GetBuildingAt(PosYX(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny)).val);
        if (building == nullptr) {
            continue;
        }
        bool already_seen = false;
        for (int32_t s = 0; s < seen_count; s++) {
            if (seen[s] == building) {
                already_seen = true;
                break;
            }
        }
        if (already_seen) {
            continue;
        }
        seen[seen_count++] = building;
        if (!building->IsAdjacent(yx)) {
            continue;
        }
        if (auto* matched = dynamic_cast<TargetType*>(building)) {
            return matched;
        }
    }
    return nullptr;
}

} // namespace


// 55817b (client: 535e9e)
void BuildingsList::RegenTick() {
    for (auto it = this->begin(); it != this->end();) {
        Building* bld = *it++;
        bld->RegenTick();
    }
}

// 558055 (client: 535de3) - Find inn owned by given player
Building* BuildingsList::FindPlayerInn(Player* player) {
    for (Building* building : *this) {
        if (building->object_info_id != 0 && building->pOwner == player && dynamic_cast<const Inn*>(building) != nullptr) {
            return building;
        }
    }
    return nullptr;
}

// 558128 (client: 535e4b) - Find building adjacent to position
Building* BuildingsList::FindNearby(TokenPos* pos) {
    return this->FindNearbyExact(pos);
}

#ifndef A2CLIENT
// A2SERVER_PATCH: Shop-only variant of FindNearby to prevent non-shop buildings from hijacking the lookup.
Shop* BuildingsList::FindNearestShop(TokenPos* pos) {
    PosYX yx = pos->GetYX();
    if (g_Director->map != nullptr) {
        return FindAdjacentOnMap<Shop>(yx);
    }
    for (Building* building : *this) {
        if (!building->IsAdjacent(yx)) {
            continue;
        }
        if (auto* shop = dynamic_cast<Shop*>(building)) {
            return shop;
        }
    }
    return nullptr;
}
#endif

#ifndef A2CLIENT
// A2SERVER_PATCH: Inn-only variant of FindNearby to prevent non-inn buildings from hijacking the lookup.
Inn* BuildingsList::FindNearestInn(TokenPos* pos) {
    PosYX yx = pos->GetYX();
    if (g_Director->map != nullptr) {
        return FindAdjacentOnMap<Inn>(yx);
    }
    for (Building* building : *this) {
        if (!building->IsAdjacent(yx)) {
            continue;
        }
        if (auto* inn = dynamic_cast<Inn*>(building)) {
            return inn;
        }
    }
    return nullptr;
}
#endif

// 557db2 (client: 535cc5) - Look up building by ID
Building* BuildingsList::FindById(uint16_t id) {
    for (Building* building : *this) {
        if (building->building_id == id) {
            return building;
        }
    }
    return nullptr;
}

// 557ea5 (client: 535d09) - Get nearest building adjacent to position
Building* BuildingsList::FindNearbyExact(TokenPos* pos) {
    PosYX yx = pos->GetYX();
    if (g_Director->map != nullptr) {
        return FindAdjacentOnMap<Building>(yx);
    }
    for (Building* building : *this) {
        if (building->IsAdjacent(yx)) {
            return building;
        }
    }
    return nullptr;
}

// 557f69 (client: 535d62) - Find nearest building to position
Building* BuildingsList::FindClosest(TokenPos* pos) {
    int32_t best_distance = 0x7FFF;
    Building* best_building = nullptr;
    for (Building* building : *this) {
        if (building->object_info_id != 0) {
            uint8_t distance = building->position->Distance(pos);
            if (distance <= best_distance) {
                best_distance = distance;
                best_building = building;
            }
        }
    }
    return best_building;
}

// 558228 (client: 535ee0) - AddTailAndSetID
void BuildingsList::AddBuilding(Building* building) {
    this->push_back(building);
    building->building_id = building->TokenID + 0x6000;
}

// 558908 (client: 5360fc) - Serialize
void BuildingsList::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << IntSize(*this);
        for (Building* building : *this) {
            ar.WriteObject(building);
        }
    } else {
        this->clear();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            Building* building = nullptr;
            ar >> building;
            this->push_back(building);
        }
    }
}
