#include "map_stuff.h"
#include "director.h"
#include "render_flags.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include "core/platform_compat.h"

#include "alm.h"
#include "constants.h"
#include "building.h"
#include "eye.h"
#include "file.h"
#include "game_app.h"
#include "item.h"
#include "group.h"
#include "net.h"
#include "player.h"
#include "players_list.h"
#include "resource.h"
#include "sack.h"
#include "spell_effect.h"
#include "unit.h"
#include "world.h"
#ifdef A2CLIENT
#include "gfx.h"
#include "ingame.h"
#include "main_window.h"
#include "sound.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_net.h"
#endif
#ifdef A2TANGAR_HAT
#include "patch/flags.h"
#include "patch/solo.h"
#endif

std::string g_MissionText; //660f2c
std::string g_MissionBriefing; //660de8
std::vector<std::string> g_MissionFailures; //660f18
std::vector<std::string> g_MissionSubjs; //660ea8

// 587e19 (client: 5572c9)
TerrainMap::TerrainMap(MapAlm* alm, UnitList* unit_list) {
    this->InitFromUnitList(unit_list);
    this->InitFromAlm(alm);
}

// 587f70 (client: 557420)
TerrainMap::~TerrainMap() {
}

// 58e891 (client: 55dd41)
void TerrainMap::InitFromUnitList(UnitList* unit_list) {
    this->all_units = unit_list;
    this->scan_presence_grid.unit_list = unit_list;
    this->scan_presence_grid.num_detected = IntSize(unit_list->unit_list);
    this->scan_presence_grid.scan_delta = IntSize(unit_list->unit_list);

    this->map_width = 0x80;
    this->map_height = 0x80;
    this->visibility.map_stuff = this;

    memset(this->walk_cost_map, 1, sizeof(this->walk_cost_map));
    memset(this->obstacle_map, 0, sizeof(this->obstacle_map));
    memset(this->obstacle_map2, 0, sizeof(this->obstacle_map2));
    memset(this->height_map, 0, sizeof(this->height_map));

    this->cell_states.reserve(100);

    this->neighbor_dx[0] = 0;   this->neighbor_dy[0] = -1;
    this->neighbor_dx[1] = 1;   this->neighbor_dy[1] = -1;
    this->neighbor_dx[2] = 1;   this->neighbor_dy[2] = 0;
    this->neighbor_dx[3] = 1;   this->neighbor_dy[3] = 1;
    this->neighbor_dx[4] = 0;   this->neighbor_dy[4] = 1;
    this->neighbor_dx[5] = -1;  this->neighbor_dy[5] = 1;
    this->neighbor_dx[6] = -1;  this->neighbor_dy[6] = 0;
    this->neighbor_dx[7] = -1;  this->neighbor_dy[7] = -1;
    for (int32_t i = 0; i < 8; i++) {
        this->neighbor_yx[i] = this->neighbor_dy[i] * 0x100 + this->neighbor_dx[i];
    }

    // Direction/terrain cost lookup table; purpose not fully reversed.
    static const uint8_t direction_cost_table[4][14] = {
        { 2, 3, 2, 4, 3, 4, 2, 2, 2, 2, 4, 4, 4, 4 },
        { 3, 5, 3, 3, 1, 3, 2, 4, 2, 2, 4, 2, 4, 4 },
        { 2, 3, 2, 4, 3, 4, 2, 4, 2, 2, 4, 2, 4, 4 },
        { 5, 5, 5, 5, 5, 5, 2, 2, 2, 2, 4, 4, 4, 4 },
    };
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 14; col++) {
            this->direction_costs[row][col] = direction_cost_table[row][col];
        }
    }

    for (int32_t i = 0; i < 16; i++) {
        this->direction_pairs[i] = PosYX(0, 0);
    }
    this->direction_pairs[0] = PosYX(2, 1);
    this->direction_pairs[1] = PosYX(5, 1);
    this->direction_pairs[2] = PosYX(4, 1);
    this->direction_pairs[3] = PosYX(7, 1);
    this->direction_pairs[4] = PosYX(6, 1);
    this->direction_pairs[5] = PosYX(5, 6);
    this->direction_pairs[6] = PosYX(3, 7);
    this->direction_pairs[7] = PosYX(8, 6);
    this->direction_pairs[12] = PosYX(10, 1);

    ResArchiveFile f;
    f.Open("World\\Data\\map.reg", BinaryFile::kRead, nullptr);

    RegFile reg;
    reg.ReadFromFile(&f, -1);

    this->walk_cost[0] = 0xFF;
    this->walk_cost[1] = reg.GetInt("Terrain", "CostLand", 8);
    this->walk_cost[2] = reg.GetInt("Terrain", "CostGrass", 8);
    this->walk_cost[3] = reg.GetInt("Terrain", "CostFlowers", 9);
    this->walk_cost[4] = reg.GetInt("Terrain", "CostSand", 14);
    this->walk_cost[5] = reg.GetInt("Terrain", "CostCracked", 6);
    this->walk_cost[6] = reg.GetInt("Terrain", "CostStones", 12);
    this->walk_cost[7] = reg.GetInt("Terrain", "CostSavanna", 11);
    this->walk_cost[8] = reg.GetInt("Terrain", "CostMountain", 16);
    this->walk_cost[9] = reg.GetInt("Terrain", "CostWater", 8);
    this->walk_cost[10] = reg.GetInt("Terrain", "CostRoad", 6);

    this->speed_multiplier = reg.GetInt("Path Finding", "SpeedMultiplier", 8);

    this->line_walk_delta[0][0] = 1;  this->line_walk_delta[0][1] = 0;
    this->line_walk_delta[1][0] = 0;  this->line_walk_delta[1][1] = 1;
    this->line_walk_delta[2][0] = -1; this->line_walk_delta[2][1] = 0;
    this->line_walk_delta[3][0] = 0;  this->line_walk_delta[3][1] = -1;
    this->line_walk_delta[4][0] = 1;  this->line_walk_delta[4][1] = 0;
    this->line_walk_delta[5][0] = 0;  this->line_walk_delta[5][1] = 1;
    this->line_walk_delta[6][0] = -1; this->line_walk_delta[6][1] = 0;
    this->line_walk_delta[7][0] = 0;  this->line_walk_delta[7][1] = -1;
    this->line_walk_delta[8][0] = 1;  this->line_walk_delta[8][1] = 0;
    this->line_walk_delta[9][0] = 0;  this->line_walk_delta[9][1] = 1;
    this->line_walk_delta[10][0] = -1; this->line_walk_delta[10][1] = 0;
    this->line_walk_delta[11][0] = 0;  this->line_walk_delta[11][1] = -1;

    memset(this->gap_0x54170, 0, sizeof(this->gap_0x54170));

    this->static_scan_ahead = reg.GetInt("Path Finding", "StaticScanAhead", 5);
    this->dynamic_scan_ahead = reg.GetInt("Path Finding", "DynamicScanAhead", 3);
    this->static_refresh_rate = reg.GetInt("Path Finding", "StaticRefreshRate", 16);
    this->dynamic_refresh_rate = reg.GetInt("Path Finding", "DynamicRefreshRate", 32);
    this->dynamic_by_static_lookup = reg.GetInt("Path Finding", "DynamicByStaticLookup", 3);
    this->static_isnt_needed = reg.GetInt("Path Finding", "StaticIsntNeeded", 5);

    this->astar.Reset();
    uint8_t min_wc = 0xFF;
    for (int32_t i = 1; i <= 10; i++) {
        if (this->walk_cost[i] > 0 && this->walk_cost[i] < min_wc) {
            min_wc = this->walk_cost[i];
        }
    }
    this->astar.min_walk_cost = (min_wc < 0xFF) ? min_wc : 1;
    this->spatial_units.Reset();
}

// Marks an 8-tile-thick obstacle border around the map edges — 58E670
// 58e670 (client: 55db20) - Marks an 8-tile-thick obstacle border around the map edges
void TerrainMap::MarkMapBorder() {
    if (this->map_width == this->map_height) {
        for (int32_t i = 0; i < this->map_width; i++) {
            for (int32_t j = 0; j < 8; j++) {
                this->ObstacleAt(PosYX(j, i)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(this->map_width - 1 - j, i)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(i, j)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(i, this->map_width - 1 - j)) = obstacle_flag::border_all;
            }
        }
    } else {
        for (int32_t i = 0; i < 256; i++) {
            for (int32_t j = 0; j < 8; j++) {
                this->ObstacleAt(PosYX(j, i)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(255 - j, i)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(i, j)) = obstacle_flag::border_all;
                this->ObstacleAt(PosYX(i, 255 - j)) = obstacle_flag::border_all;
            }
        }
        for (int32_t i = 0; i < this->map_height; i++) {
            for (int32_t j = 0; j < 8; j++) {
                this->ObstacleAt(PosYX(this->map_width - 1 - j, i)) = obstacle_flag::border_all;
            }
        }
        for (int32_t i = 0; i < this->map_width; i++) {
            for (int32_t j = 0; j < 8; j++) {
                this->ObstacleAt(PosYX(i, this->map_height - 1 - j)) = obstacle_flag::border_all;
            }
        }
    }
}

// 58f166 (client: 55e616)
void TerrainMap::InitFromAlm(MapAlm* alm) {
    this->map_width = alm->map_width;
    this->map_height = alm->map_height;

    this->map_min_x = 8;
    this->map_min_y = 8;
    this->map_max_x = this->map_width - 9;
    this->map_max_y = this->map_height - 9;
    this->map_min_xy = PosYX(this->map_min_x, this->map_min_y).val;
    this->map_max_xy = PosYX(this->map_max_x, this->map_max_y).val;

    for (uint16_t x = 0; x < this->map_width; x++) {
        for (uint16_t y = 0; y < this->map_height; y++) {
            uint16_t idx = y * this->map_width + x;
            PosYX yx(x, y);

            LandscapeTile terrain(alm->landscape[idx]);
            if (terrain.scorched_or_imp) {
                this->ObstacleAt(yx) = obstacle_flag::land;
            }

            uint8_t map_height_val = alm->map_heights[idx];
            uint8_t map_object_val = alm->map_objects[idx];

            int32_t walk_cost_val;
            uint8_t classification = this->CalcTerrainWalkCost(terrain.raw & LandscapeTile::SERVER_TERRAIN_MASK, &walk_cost_val);
            if (classification == 8) {
                this->ObstacleAt(yx) = obstacle_flag::land;
            }

            if (classification < 0xD) {
                this->WalkCostAt(yx) = (uint8_t)walk_cost_val;
            } else {
                this->WalkCostAt(yx) = this->walk_cost[0];
            }

            if ((terrain & 0x300) == 0x200) {
                this->ObstacleAt(yx) = obstacle_flag::land;
            }

            if (map_object_val != 0) {
                this->ObstacleAt(yx) = obstacle_flag::land | obstacle_flag::structure;
            }

            this->height_map[yx.val] = map_height_val;
        }
    }

    this->MarkMapBorder();
    memcpy(this->obstacle_map2, this->obstacle_map, sizeof(this->obstacle_map));
}

// Computes edge-blended walk cost + classification code for a terrain cell (bits 0-9 of a
// landscape tile: bits 0-3 = weight index, bits 4-5 = sub index, bits 6-9 = direction pair
// index, bits 8-9 == 2 selects a special-case path). 58F48D
// 58f48d (client: 55e93d) - Computes edge-blended walk cost + classification code for a terrain cell
uint8_t TerrainMap::CalcTerrainWalkCost(uint16_t terrain_code, int32_t* out_walk_cost) {
    uint8_t result = 0xFF;
    *out_walk_cost = 8;

    LandscapeTile tile(terrain_code);
    if ((terrain_code & 0x300) == 0x200) {
        if (tile.sub_tile < 8) {
            if (tile.sub_tile == 4) {
                result = (tile.variant == 1) ? 1 : 9;
            } else {
                result = 9;
            }
        }
    } else {
        uint32_t dir_idx = tile.dir_idx;
        uint32_t sub_idx = tile.variant;
        uint32_t weight_idx = tile.sub_tile;

        if (weight_idx < 0xE && dir_idx < 16) {
            PosYX dir_pair(this->direction_pairs[dir_idx]);
            uint8_t idx_a = dir_pair.x;
            uint8_t idx_b = dir_pair.y;
            if (idx_a < 11 && idx_b < 11) {
                uint8_t weight = this->direction_costs[sub_idx][weight_idx];

                result = (weight > 2) ? idx_a : idx_b;

                switch (weight) {
                case 1:
                    *out_walk_cost = this->walk_cost[idx_b];
                    break;
                case 2:
                    *out_walk_cost = (this->walk_cost[idx_a] + this->walk_cost[idx_b] * 3) >> 2;
                    break;
                case 3:
                    *out_walk_cost = (this->walk_cost[idx_a] + this->walk_cost[idx_b]) >> 1;
                    break;
                case 4:
                    *out_walk_cost = (this->walk_cost[idx_a] * 3 + this->walk_cost[idx_b]) >> 2;
                    break;
                case 5:
                    *out_walk_cost = this->walk_cost[idx_a];
                    break;
                }
            }
        }
    }

    return result;
}

// Shared by GetFacingTo/GetFacingFor/ClassifyDirection16
// split from 592831 (client: 561ce1)
uint8_t TerrainMap::ClassifyDirection16(int32_t dx, int32_t dy) {
    uint16_t abs_dx = abs(dx);
    uint16_t abs_dy = abs(dy);

    if (dx > 0) {
        if (dy > 0) {
            if (abs_dx > abs_dy) {
                return (abs_dx <= abs_dy * 2) ? 5 : 4;
            }
            return (abs_dy <= abs_dx * 2) ? 6 : 7;
        }
        if (abs_dx > abs_dy) {
            return (abs_dx <= abs_dy * 2) ? 2 : 3;
        }
        return (abs_dy <= abs_dx * 2) ? 1 : 0;
    }
    if (dy > 0) {
        if (abs_dx > abs_dy) {
            return (abs_dx <= abs_dy * 2) ? 10 : 11;
        }
        return (abs_dy <= abs_dx * 2) ? 9 : 8;
    }
    if (abs_dx > abs_dy) {
        return (abs_dx <= abs_dy * 2) ? 13 : 12;
    }
    return (abs_dy <= abs_dx * 2) ? 14 : 15;
}

// Shared by GetFacingTo/GetFacingFor
// split from 591424 (client: 5608d4)
uint8_t TerrainMap::ClassifyFacing16(int32_t dx, int32_t dy) {
    uint8_t raw = this->ClassifyDirection16(dx, dy);
    if (raw != 0) {
        raw += 1;
    }
    return (raw >> 1) << 5;
}

// 591424 (client: 5608d4) - Compute facing direction from unit to target.
uint8_t TerrainMap::GetFacingTo(Unit* unit, Unit* target) {
    int32_t dx = target->GetRightXx() - unit->GetRightXx();
    int32_t dy = target->GetBottomYy() - unit->GetBottomYy();
    return this->ClassifyFacing16(dx, dy);
}

// 59166c (client: 560b1c) - Pick rotation angle for the unit to look at `yx`.
uint8_t TerrainMap::GetFacingFor(Unit* unit, PosYX yx) {
    int32_t dx = yx.x - unit->position->GetX();
    int32_t dy = yx.y - unit->position->GetY();
    return this->ClassifyFacing16(dx, dy);
}

#ifdef A2TANGAR_HAT
// OnCast helper from srvmgr/common_new.cpp: full GMs (GMF_ANY) cast unit (8)
// and ground (9) spells from any distance across the map without walking.
static bool TangarOnCast(Unit* unit) {
    if (unit == nullptr) {
        return false;
    }
    Player* player = unit->pOwner;
    if (player == nullptr || player->is_ai) {
        return false;
    }
    if ((player->flags & GMF_ANY) != GMF_ANY) {
        return false;
    }
    if (unit->ai_state == nullptr) {
        return false;
    }
    uint8_t action = unit->ai_state->cast_action;
    return action == UnitAiState::ACTION_CAST_UNIT || action == UnitAiState::ACTION_CAST_POS;
}
#endif

// 58fe6d (client: 55f31d) - Check if unit faces target and is in range.
int TerrainMap::FacesTargetInRange(Unit* unit, Unit* target, uint8_t max_range) {
    unit->position->IsAtCellCenter();
    uint8_t current_facing = unit->eye->facing;
    uint8_t computed_facing = this->GetFacingTo(unit, target);
    if (current_facing != computed_facing) {
        return 0;
    }
#ifdef A2TANGAR_HAT
    // imp_OnCast3 hook (58FEA8)
    if (TangarOnCast(unit)) {
        return 1;
    }
#endif
    if (this->GetRangeTo(unit, target) <= max_range) {
        return 1;
    }
    return 0;
}

// 58feda (client: 55f38a) - Check if unit faces yx and is in range.
int TerrainMap::FacesPosInRange(Unit* unit, PosYX yx, uint8_t max_range) {
    unit->position->IsAtCellCenter();
    uint8_t current_facing = unit->eye->facing;
    uint8_t computed_facing = this->GetFacingFor(unit, yx);
    if (current_facing != computed_facing) {
        return 0;
    }
#ifdef A2TANGAR_HAT
    // imp_OnCast1 hook (58FF16)
    if (TangarOnCast(unit)) {
        return 1;
    }
#endif
    uint8_t distance = this->ChebyshevDistance(unit->position->GetYX(), yx);
    if (distance <= max_range) {
        return 1;
    }
    return 0;
}

// 58ff51 (client: 55f401) - AI movement tick for unit toward yx.
void TerrainMap::MoveStepTowardPos(Unit* unit, PosYX yx, uint8_t max_range) {
    uint8_t distance = this->ChebyshevDistance(unit->position->GetYX(), yx);
    int32_t in_cell_middle = unit->position->IsAtCellCenter();

    if (!in_cell_middle) {
        this->UpdateEyeMoveTime(unit);
        return;
    }

#ifdef A2TANGAR_HAT
    // imp_OnCast2 hook (58FF96)
    if (TangarOnCast(unit) || distance <= max_range) {
#else
    if (distance <= max_range) {
#endif
        if (max_range != 0) {
            this->FacePosition(unit, yx);
        } else {
            unit->eye->target_reached = 1;
            unit->eye->order_arrived = 1;
        }
        return;
    }

    unit->eye->dynamic_age++;

    if (unit->eye->static_path_cell != yx || unit->eye->static_age > this->static_refresh_rate) {
        this->FindPath(unit, yx.x, yx.y, 1, nullptr);
        unit->eye->target_reached = 0;
        unit->eye->static_path_cell = yx;

        if (!unit->coarse_path.empty()) {
            unit->eye->move_target = unit->coarse_path.back();
        } else {
            unit->eye->move_target = unit->position->GetYX();
            unit->eye->order_arrived = 1;
        }
        unit->eye->static_age = 0;
        unit->local_path.clear();
    }

    if (unit->position->GetYX() == unit->eye->move_target) {
        unit->eye->target_reached = 1;
        unit->eye->order_arrived = 1;
        return;
    }

    uint8_t ok = 0;
    if (unit->local_path.empty() || unit->eye->dynamic_age > this->dynamic_refresh_rate) {
        uint16_t next_yx = this->PeekNextStep(unit);
        ok = 0;
        if (next_yx != 0) {
            if (this->IsAreaClear(unit, next_yx, 0) == 0) {
                ok = this->world->CanClaimMoveCell(unit, next_yx);
            }
        }
        if (ok) {
            uint8_t facing = this->GetFacingFor(unit, next_yx);
            if (unit->eye->facing != facing) {
                this->FacePosition(unit, next_yx);
                unit->ai_state->cast_action = UnitAiState::ACTION_TURN;
            } else {
                unit->ai_state->cast_action = UnitAiState::ACTION_NONE;
            }
        } else {
            this->PickNextPathTarget(unit, nullptr);
            unit->eye->static_age++;
            unit->eye->dynamic_age = 0;
        }
    }
    if (!ok && unit->eye->order_arrived == 0) {
        this->AdvanceLocalPath(unit);
    }
}

void TerrainMap::MoveStepTowardBuilding(Unit* unit, Building* building) {
    int32_t in_cell_middle = unit->position->IsAtCellCenter();

    if (!in_cell_middle) {
        this->UpdateEyeMoveTime(unit);
        return;
    }

    PosYX cur_yx = unit->position->GetYX();
    if (building->IsAdjacent(cur_yx)) {
        PosYX face_tile = building->NearestTileTo(cur_yx);
        if (face_tile.val != cur_yx.val) {
            this->FacePosition(unit, face_tile);
        }
        return;
    }

    unit->eye->dynamic_age++;

    PosYX bld_key = building->position->GetYX();
    bool target_blocked = false;
    if (unit->eye->static_path_cell == bld_key && !unit->coarse_path.empty() && unit->eye->move_target != cur_yx) {
        if ((unit->local_path.empty() || unit->eye->dynamic_age > this->dynamic_refresh_rate) && this->IsCellPassableDynamicIgnoringSelf(unit, unit->eye->move_target.val) == 0) {
            target_blocked = true;
        }
    }

    if (unit->eye->static_path_cell != bld_key || unit->eye->static_age > this->static_refresh_rate || target_blocked) {
        this->FindPathToBuilding(unit, building);
        unit->eye->target_reached = 0;
        unit->eye->static_path_cell = bld_key;

        if (!unit->coarse_path.empty()) {
            unit->eye->move_target = unit->coarse_path.back();
        } else {
            unit->eye->move_target = cur_yx;
            unit->eye->order_arrived = 1;
        }
        unit->eye->static_age = 0;
        unit->local_path.clear();
    }

    if (cur_yx == unit->eye->move_target) {
        unit->eye->target_reached = 1;
        return;
    }

    uint8_t ok = 0;
    if (unit->local_path.empty() || unit->eye->dynamic_age > this->dynamic_refresh_rate) {
        uint16_t next_yx = this->PeekNextStep(unit);
        ok = 0;
        if (next_yx != 0) {
            if (this->IsAreaClear(unit, next_yx, 0) == 0) {
                ok = this->world->CanClaimMoveCell(unit, next_yx);
            }
        }
        if (ok) {
            uint8_t facing = this->GetFacingFor(unit, next_yx);
            if (unit->eye->facing != facing) {
                this->FacePosition(unit, next_yx);
                unit->ai_state->cast_action = UnitAiState::ACTION_TURN;
            } else {
                unit->ai_state->cast_action = UnitAiState::ACTION_NONE;
            }
        } else {
            this->PickNextPathTarget(unit, nullptr);
            unit->eye->static_age++;
            unit->eye->dynamic_age = 0;
        }
    }
    if (!ok) {
        this->AdvanceLocalPath(unit);
    }
}

// 59028d (client: 55f73d) - AI movement tick for unit pursuing target.
void TerrainMap::MoveStepTowardUnit(Unit* unit, Unit* target, uint8_t max_range) {
    PosYX target_yx = target->position->GetYX();
    uint8_t range = this->GetRangeTo(unit, target);
    int32_t in_cell_middle = unit->position->IsAtCellCenter();

    if (!in_cell_middle) {
        this->UpdateEyeMoveTime(unit);
        return;
    }

#ifdef A2TANGAR_HAT
    // imp_OnCast4 hook (5902D9)
    if (TangarOnCast(unit) || range <= max_range) {
#else
    if (range <= max_range) {
#endif
        this->FaceTarget(unit, target);
        return;
    }

    // Out of range — pursue target
    unit->eye->dynamic_age++;

    if (unit->eye->target_unit != target) {
        unit->eye->static_age = 0xFF;
        unit->coarse_path.clear();
        unit->local_path.clear();
        unit->eye->static_path_len = 0xFF;
        unit->eye->move_target = target_yx;
        unit->eye->dynamic_path_cell = target_yx;
    }

    if (unit->eye->static_age > IntSize(unit->coarse_path) / 3 + 1) {
        if (unit->eye->static_path_len > this->static_isnt_needed) {
            this->FindPath(unit, target_yx.x, target_yx.y, 1, target);
        } else {
            unit->coarse_path.clear();
            unit->coarse_path.push_back(unit->eye->move_target);
        }

        unit->eye->static_path_len = IntSize(unit->coarse_path);
        unit->eye->static_path_cell = target_yx;

        if (!unit->coarse_path.empty()) {
            unit->eye->move_target = unit->coarse_path.back();
            unit->eye->dynamic_path_cell = target_yx;
        } else {
            unit->eye->move_target = unit->position->GetYX();
            unit->eye->dynamic_path_cell = target_yx;
            unit->eye->order_arrived = 1;
        }

        unit->eye->target_unit = target;
        unit->eye->static_age = 0;

        if (unit->eye->static_path_len > this->static_isnt_needed) {
            unit->local_path.clear();
        }
    }

    if (unit->position->GetYX() == unit->eye->move_target && unit->eye->dynamic_path_cell == target_yx) {
        unit->eye->static_age++;
        unit->eye->target_unit = nullptr;
        return;
    }

    if (unit->local_path.empty() || unit->eye->dynamic_age > this->dynamic_refresh_rate) {
        if (unit->eye->facing == unit->eye->target_facing) {
            this->PickNextPathTarget(unit, target);
            unit->eye->dynamic_path_target = target_yx;
            unit->eye->dynamic_path_origin = unit->position->GetYX();
            unit->eye->static_age++;
            unit->eye->dynamic_age = 0;
        }
    }

    if (unit->eye->order_arrived == 0) {
        this->AdvanceLocalPath(unit);
    }
}

// 5913bd (client: 56086d) - Movement time for unit entering tile (x,y).
int16_t TerrainMap::GetTileMoveTime(Unit* unit, uint8_t x, uint8_t y) {
    uint8_t type = (uint8_t)unit->GetMovementType();
    if (type == 1) {
        uint8_t walk_cost = this->walk_cost_map[y * 256 + x];
#ifndef A2CLIENT
        if (walk_cost == 0) {
            return 0;
        }
#endif
        return unit->speed * 8 / walk_cost;
    }
    if (type == 2 || type == 3) {
        return unit->speed;
    }
    return 0;
}

// 58fb12 (client: 55efc2) - Reconciles eye position1/rotation-target state against the unit's current tile.
void TerrainMap::SyncEyeState(Unit* unit) {
    uint16_t old_x = unit->position->GetXx();
    uint16_t old_y = unit->position->GetYy();

    UnitEye* eye = unit->eye;
    eye->move_step_index += 1;

    uint16_t new_x = old_x + eye->move_dx;
    uint16_t new_y = old_y + eye->move_dy;

    int16_t mode = eye->move_dir;
    if ((mode == 1 || mode == 5) && (new_x & 0xFF) == 0 && (new_y & 0xFF) == 0) {
        new_x -= 1;
    }

    if ((old_x >> 8) == (new_x >> 8) && (old_y >> 8) == (new_y >> 8)) {
        unit->position->SetSubcellCoords(new_x, new_y);
    } else {
        PosYX old_yx = unit->position->CompatGetYX();
        this->MoveUnitBlockers(unit, 0, 2);
        this->UnitFitsAt(unit);
        unit->position->SetSubcellCoords(new_x, new_y);
        this->PlaceUnit(unit);
        this->MoveUnitBlockers(unit, old_yx, 0);
    }

    if (eye->move_step_total <= eye->move_step_index) {
        // Inline 58FD16: reset subcell position to cell center.
        unit->position->x_subcell = 0x80;
        unit->position->y_subcell = 0x80;
    }
}

// 590678 (client: 55fb28)
void TerrainMap::UpdateEyeMoveTime(Unit* unit) {
    uint16_t prev_yx = unit->position->CompatGetYX();
    this->SyncEyeState(unit);

    if (prev_yx != unit->position->CompatGetYX()) {
        unit->eye->tile_move_time = this->GetTileMoveTime(unit, unit->position->GetX(), unit->position->GetY());
    }

    if (!unit->position->IsAtCellCenter()) {
        return;
    }

    unit->eye->move_speed = 0;
    unit->eye->move_step_total = 0;
    unit->eye->move_step_index = 0;

    this->MoveUnitBlockers(unit, 0, 2);
    this->MoveUnitBlockers(unit, 0, 1);
    unit->local_path.clear();

    if (!MapLookup(this->cell_states, unit->position->CompatGetYX(), this->scratch_cell_state)) {
        return;
    }

    if (this->scratch_cell_state.spell_id == spell::teleport) {
        this->TeleportUnit(unit, this->scratch_cell_state.teleport_x, this->scratch_cell_state.teleport_y);
    }
}

// 5907be (client: 55fc6e)
void TerrainMap::AdvanceLocalPath(Unit* unit) {
    if (unit->local_path.empty()) {
        this->StepRotateToTarget(unit);
        return;
    }

    PosYX head_yx = unit->local_path.front();
    PosYX cur_yx = unit->position->GetYX();
    if (abs(head_yx.x - cur_yx.x) > 1 || abs(head_yx.y - cur_yx.y) > 1) {
        unit->local_path.clear();
        this->StepRotateToTarget(unit);
        return;
    }
    unit->eye->next_cell = head_yx;

    uint16_t fresh_yx = unit->position->CompatGetYX();
    unit->eye->reserved_cell = fresh_yx;
    unit->eye->gap_0x9c = 0;

    this->MoveUnitBlockers(unit, 0, 2);
    this->MoveUnitBlockers(unit, unit->eye->next_cell, 0);

    unit->eye->target_facing = this->ClassifyDirection8(unit, unit->eye->next_cell);

    if (unit->eye->facing == unit->eye->target_facing) {
        this->CalcMoveStep(unit, unit->position->CompatGetYX(), unit->eye->facing);
        unit->eye->move_step_index = 0;
        this->SyncEyeState(unit);
    } else {
        this->SetFacing(unit, unit->eye->target_facing);
    }
}

// 58fd2f (client: 55f1df) - Rotates eye->facing toward eye->target_facing by up to rotation_speed.
void TerrainMap::StepRotateToTarget(Unit* unit) {
    uint8_t orig_facing = unit->eye->facing;

    uint8_t diff = abs(unit->eye->facing - unit->eye->target_facing);
    if (diff > 0x80) {
        diff = 0x100 - diff;
    }

    if (diff < unit->eye->rotation_speed) {
        unit->eye->facing = unit->eye->target_facing;
        return;
    }

    if (((orig_facing + diff) & 0xFF) == unit->eye->target_facing) {
        unit->eye->facing = unit->eye->facing + unit->eye->rotation_speed;
    } else if (((orig_facing - diff) & 0xFF) == unit->eye->target_facing) {
        unit->eye->facing = unit->eye->facing - unit->eye->rotation_speed;
    }
}

// 590f94 (client: 560444)
void TerrainMap::SetFacing(Unit* unit, uint8_t facing) {
    unit->eye->target_facing = facing;

    uint8_t diff = abs(unit->eye->facing - unit->eye->target_facing);

    if (unit->eye->turning == 0) {
        unit->eye->turn_tick = 0;
    }

    if (unit->eye->turning == 0 && (diff < 0x21 || (0x100 - diff) < 0x21)) {
        unit->eye->facing = unit->eye->target_facing;
        unit->eye->turn_steps = 1;
    } else {
        this->StepRotateToTarget(unit);

        if (diff > 0x80) {
            diff = 0x100 - diff;
        }

        unit->eye->turn_steps = diff / unit->eye->rotation_speed;

        if (unit->eye->turn_steps * unit->eye->rotation_speed != diff) {
            unit->eye->turn_steps += 1;
        }
    }

    unit->eye->turning = 1;
    unit->eye->turn_tick += 1;

    if (unit->eye->facing == unit->eye->target_facing) {
        unit->eye->turning = 0;
    }
}

// 590902 (client: 55fdb2)
void TerrainMap::PickNextPathTarget(Unit* unit, Unit* target) {
    int32_t distance = 0;
    int32_t kind = 0;
    PosYX cur_yx = unit->position->CompatGetYX();
    PosYX next_yx;

    int32_t list1_count = IntSize(unit->coarse_path);
    if (list1_count != 0) {
        next_yx = unit->coarse_path.front();
        distance = this->ChebyshevDistanceXY(cur_yx.x, cur_yx.y, next_yx.x, next_yx.y);
    }

    PosYX target_yx;
    if (list1_count <= this->static_isnt_needed) {
        target_yx = unit->eye->move_target;
        kind = 1;
    } else if (distance > this->dynamic_by_static_lookup) {
        target_yx = next_yx;
        kind = 2;
    } else {
        auto pos = unit->coarse_path.begin();
        for (int32_t i = 0; i < this->dynamic_by_static_lookup + 1; i++) {
            target_yx = *pos++;
        }
        kind = 3;
    }

    this->FindPath(unit, target_yx.x, target_yx.y, 0, target);

    if (unit->local_path.empty()) {
        bool allow_midpath_abort = (unit->order_state != Unit::ORDER_MOVE &&
                                    unit->order_state != Unit::ORDER_PATROL_STEP &&
                                    unit->order_state != Unit::ORDER_SCRIPT_PATROL &&
                                    unit->order_state != Unit::ORDER_ENTER_BUILDING);
        if (kind == 1 || allow_midpath_abort) {
            unit->eye->order_arrived = 1;
        }
    }

    if (list1_count != 0 && distance <= this->dynamic_by_static_lookup) {
        unit->coarse_path.pop_front();
    }
}

// 58e407 (client: 55d8b7) - Check if sack can be placed on map
int TerrainMap::CanPlaceSack(Sack* sack) {
    if (this->DynamicObstacleAt(sack->position->CompatGetYX()).TestBits(obstacle_flag::land)) {
        return 0;
    }

    if (MapLookup(this->cell_states, sack->position->CompatGetYX(), this->scratch_cell_state)) {
        if (this->scratch_cell_state.sack != nullptr) {
            return 0;
        }
        this->scratch_cell_state.sack = sack;
        this->cell_states[sack->position->CompatGetYX()] = this->scratch_cell_state;
        return 1;
    }

    this->SnapshotCellState(sack->position->CompatGetYX());

    if (!MapLookup(this->cell_states, sack->position->CompatGetYX(), this->scratch_cell_state)) {
        return 0;
    }

    this->scratch_cell_state.sack = sack;
    this->cell_states[sack->position->CompatGetYX()] = this->scratch_cell_state;
    this->RefreshCellObstacles(sack->position->CompatGetYX());
    return 1;
}

// 596576 (client: 565a26) - Apply terrain modification from 6-byte src buffer at yx
int TerrainMap::ApplyTerrainMod(uint16_t yx, void* src) {
    if (this->DynamicObstacleAt(yx).TestBits(obstacle_flag::land)) {
        return 0;
    }

    if (MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        bool had_spell = this->scratch_cell_state.spell_id != 0;
        memcpy(&this->scratch_cell_state.spell_id, src, 6);
        this->cell_states[yx] = this->scratch_cell_state;
        return had_spell ? 0 : 1;
    }

    this->SnapshotCellState(yx);

    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return 0;
    }

    memcpy(&this->scratch_cell_state.spell_id, src, 6);
    this->cell_states[yx] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    return 1;
}

void SpatialUnitGrid::Reset() {
    std::memset(this->sector_start, 0, sizeof(this->sector_start));
    std::memset(this->sector_cursor, 0, sizeof(this->sector_cursor));
    this->raw.clear();
    this->sorted.clear();
    this->query_scratch.clear();
    this->active = false;
}

void SpatialUnitGrid::Build(UnitList* all_units) {
    std::memset(this->sector_start, 0, sizeof(this->sector_start));
    this->raw.clear();

    if (all_units != nullptr) {
        std::list<Unit*>& list = all_units->unit_list;
        uint32_t order = 0;
        for (auto it = list.begin(); it != list.end();) {
            Unit* unit = *it++;
            PosYX yx(unit->position->x, unit->position->y);
            uint32_t sec = SectorIndex(unit->position->x, unit->position->y);
            this->raw.push_back({ unit, order, yx });
            this->sector_start[sec + 1]++;
            order++;
        }
    }

    for (int32_t i = 1; i <= kNumSectors; i++) {
        this->sector_start[i] += this->sector_start[i - 1];
    }
    std::memcpy(this->sector_cursor, this->sector_start, sizeof(this->sector_cursor));

    this->sorted.resize(this->raw.size());
    for (const SpatialUnitEntry& e : this->raw) {
        uint32_t sec = SectorIndex(e.yx.x, e.yx.y);
        this->sorted[this->sector_cursor[sec]++] = e;
    }

    this->active = true;
}

void SpatialUnitGrid::Invalidate() {
    this->active = false;
}

// 5964d7 (client: 565987) - Gather units near yx within range into out_list.
void TerrainMap::GatherUnitsNear(uint16_t yx, uint8_t range, Player* owner, UnitList* out_list) {
    out_list->unit_list.clear();
    if (this->all_units == nullptr) {
        return;
    }

    if (this->spatial_units.active) {
        PosYX center(yx);
        int32_t min_x = (std::max)(0, static_cast<int32_t>(center.x) - static_cast<int32_t>(range));
        int32_t max_x = (std::min)(255, static_cast<int32_t>(center.x) + static_cast<int32_t>(range));
        int32_t min_y = (std::max)(0, static_cast<int32_t>(center.y) - static_cast<int32_t>(range));
        int32_t max_y = (std::min)(255, static_cast<int32_t>(center.y) + static_cast<int32_t>(range));

        int32_t sx0 = min_x >> SpatialUnitGrid::kSectorShift;
        int32_t sx1 = max_x >> SpatialUnitGrid::kSectorShift;
        int32_t sy0 = min_y >> SpatialUnitGrid::kSectorShift;
        int32_t sy1 = max_y >> SpatialUnitGrid::kSectorShift;

        std::vector<SpatialUnitEntry>& matches = this->spatial_units.query_scratch;
        matches.clear();

        for (int32_t sy = sy0; sy <= sy1; sy++) {
            uint32_t row_base = static_cast<uint32_t>(sy) << 5;
            uint32_t begin = this->spatial_units.sector_start[row_base + static_cast<uint32_t>(sx0)];
            uint32_t end = this->spatial_units.sector_start[row_base + static_cast<uint32_t>(sx1) + 1];
            for (uint32_t idx = begin; idx < end; idx++) {
                const SpatialUnitEntry& e = this->spatial_units.sorted[idx];
                if (this->ChebyshevDistance(center, e.yx) <= range) {
                    matches.push_back(e);
                }
            }
        }

        if (matches.size() > 1) {
            std::sort(matches.begin(), matches.end(), [](const SpatialUnitEntry& a, const SpatialUnitEntry& b) {
                return a.order_idx < b.order_idx;
            });
        }
        for (const SpatialUnitEntry& e : matches) {
            out_list->AddTail(e.unit);
        }
        return;
    }

    std::list<Unit*>& list = this->all_units->unit_list;

    auto it = list.begin();
    while (it != list.end()) {
        Unit* unit = *it++;
        uint8_t distance = this->ChebyshevDistance(yx, unit->position->GetYX());
        if (distance <= range) {
            out_list->AddTail(unit);
        }
    }
}

void TerrainMap::GatherVisibleUnits(UnitList* out_list) {
    if (this->all_units == nullptr) {
        return;
    }

    if (!this->spatial_units.active) {
        std::list<Unit*>& src = this->all_units->unit_list;
        for (auto it = src.begin(); it != src.end();) {
            Unit* unit = *it++;
#ifdef A2CLIENT
            if (this->visibility.IsCellVisible(unit->position->CompatGetYX()) || A2_RENDER_ALL_WORLD_OBJECTS) {
#else
            if (this->visibility.IsCellVisible(unit->position->CompatGetYX())) {
#endif
                out_list->unit_list.push_back(unit);
            }
        }
        return;
    }

    std::vector<SpatialUnitEntry>& matches = this->spatial_units.query_scratch;
    matches.clear();

    const std::vector<VisSectorBox>& boxes = this->visibility.vis_boxes;
    if (boxes.size() == 1) {
        const VisSectorBox& b = boxes[0];
        for (int32_t sy = b.sy0; sy <= b.sy1; sy++) {
            uint32_t row_base = static_cast<uint32_t>(sy) << 5;
            uint32_t begin = this->spatial_units.sector_start[row_base + b.sx0];
            uint32_t end = this->spatial_units.sector_start[row_base + b.sx1 + 1];
            for (uint32_t idx = begin; idx < end; idx++) {
                const SpatialUnitEntry& e = this->spatial_units.sorted[idx];
#ifdef A2CLIENT
                if (this->visibility.IsCellVisible(e.yx.val) || A2_RENDER_ALL_WORLD_OBJECTS) {
#else
                if (this->visibility.IsCellVisible(e.yx.val)) {
#endif
                    matches.push_back(e);
                }
            }
        }
    } else if (!boxes.empty()) {
        uint32_t visited[SpatialUnitGrid::kGridDim] = {};
        for (const VisSectorBox& b : boxes) {
            uint32_t width = static_cast<uint32_t>(b.sx1 - b.sx0) + 1u;
            uint32_t xmask = (width >= 32u) ? 0xFFFFFFFFu : (((1u << width) - 1u) << b.sx0);
            for (int32_t sy = b.sy0; sy <= b.sy1; sy++) {
                uint32_t todo = xmask & ~visited[sy];
                if (todo == 0) {
                    continue;
                }
                visited[sy] |= todo;
                uint32_t row_base = static_cast<uint32_t>(sy) << 5;
                while (todo != 0) {
                    uint32_t sx = A2Ctz32(todo);
                    todo &= todo - 1;
                    uint32_t sec = row_base + sx;
                    uint32_t begin = this->spatial_units.sector_start[sec];
                    uint32_t end = this->spatial_units.sector_start[sec + 1];
                    for (uint32_t idx = begin; idx < end; idx++) {
                        const SpatialUnitEntry& e = this->spatial_units.sorted[idx];
#ifdef A2CLIENT
                        if (this->visibility.IsCellVisible(e.yx.val) || A2_RENDER_ALL_WORLD_OBJECTS) {
#else
                        if (this->visibility.IsCellVisible(e.yx.val)) {
#endif
                            matches.push_back(e);
                        }
                    }
                }
            }
        }
    }

    if (matches.size() > 1) {
        std::sort(matches.begin(), matches.end(), [](const SpatialUnitEntry& a, const SpatialUnitEntry& b) {
            return a.order_idx < b.order_idx;
        });
    }
    for (const SpatialUnitEntry& e : matches) {
        out_list->unit_list.push_back(e.unit);
    }
}

// 5948b0 (client: 563d60) - encode map terrain into encode_buf
void TerrainMap::EncodeTerrain(std::vector<uint16_t>* encode_buf) {
    encode_buf->clear();

    uint8_t max_x = this->map_max_x;
    uint8_t max_y = this->map_max_y;

    PosYX yx(8, 8);

    uint8_t cur = this->ObstacleAt(yx).TestBits(obstacle_flag::dynamic_block);
    encode_buf->push_back(cur);
    uint16_t run_len = 1;

    for (;;) {
        yx.val += 1;
        uint8_t bits = this->ObstacleAt(yx).TestBits(obstacle_flag::dynamic_block);

        if (cur == bits) {
            run_len += 1;
        } else {
            encode_buf->push_back(run_len);
            cur = bits;
            run_len = 1;
        }

        if (yx.x == max_x && yx.y == max_y) {
            encode_buf->push_back(run_len);
            break;
        }

        if (yx.x == max_x) {
            yx.val = (yx.val & 0xFF00) + 0x107;
        }
    }
}

// 594076 (client: 563526)
bool TerrainMap::IsInMapBounds(uint8_t x, uint8_t y) const {
    if (x < this->map_min_x || x > this->map_max_x) {
        return false;
    }
    if (y < this->map_min_y || y > this->map_max_y) {
        return false;
    }
    return true;
}

// 59190d (client: 560dbd) - Visibility/range check between two units.
int TerrainMap::GetRangeTo(Unit* target, Unit* observer) {
    int32_t target_size = target->GetTokenSize();
    int32_t observer_size = observer->GetTokenSize();

    int32_t x1 = target->position->GetXx() + (target_size - 1) * 0x80;
    int32_t y1 = target->position->GetYy() + (target_size - 1) * 0x80;
    int32_t x2 = observer->position->GetXx() + (observer_size - 1) * 0x80;
    int32_t y2 = observer->position->GetYy() + (observer_size - 1) * 0x80;

    int32_t dx = abs(x1 - x2) - (target_size + observer_size) * 0x80;
    if (dx < 0) {
        dx = 0;
    }

    int32_t dy = abs(y1 - y2) - (target_size + observer_size) * 0x80;
    if (dy < 0) {
        dy = 0;
    }

    int32_t range = (std::max)(dx, dy);
    return (range >> 8) + 1;
}

// 597140 (client: 566590)
int TerrainMap::IsAreaClear(Unit* unit, PosYX yx, int32_t flag) {
    int32_t size = unit->GetTokenSize();

    for (int32_t dx = 0; dx < size; dx++) {
        for (int32_t dy = 0; dy < size; dy++) {
            PosYX cell(yx.x + dx, yx.y + dy);
            bool blocked = (flag != 0)
                ? this->ObstacleAt(cell).TestBits(unit->eye->path_mask)
                : this->DynamicObstacleAt(cell).TestBits(unit->eye->path_mask);
            if (blocked) {
                return 0;
            }
        }
    }

    return 1;
}

// 58aeef (client: 55a39f) - Checks whether unit can occupy cell (x,y), triggering any spell tile in the process.
int32_t TerrainMap::CanOccupyCell(Unit* unit, uint8_t x, uint8_t y) {
    PosYX yx(x, y);
    int32_t movement_type = unit->MovementType();

    CellState& cell = this->scratch_cell_state;

    if (movement_type != 0 && movement_type <= 2) {
        if (MapLookup(this->cell_states, yx, cell)) {
            if (cell.spell_id != 0) {
                if (cell.spell_id == spell::teleport) {
                    unit->ai_state->teleport_pos = PosYX{cell.teleport_x, cell.teleport_y}.val;
                } else {
                    // WAT: original code guards this call with a stub that always returns true here,
                    // so the else branch (ServerObjectLists::MakeAreaSpellEffect) is unreachable.
                    g_Director->server->object_lists->MakeTargetSpellEffect(cell.spell_x, cell.spell_y, unit, cell.spell_id, cell.spell_damage);
                }
            }
            if (this->scratch_cell_state.small_unit != nullptr) {
                return 0;
            }
            cell.small_unit = unit;
            this->cell_states[yx] = cell;
            this->RefreshCellObstacles(yx);
            return 1;
        }

        this->SnapshotCellState(yx);
        if (!MapLookup(this->cell_states, yx, cell)) {
            return 0;
        }
        cell.small_unit = unit;
        this->cell_states[yx] = cell;
        this->RefreshCellObstacles(yx);
        return 1;
    }

    if (movement_type == 3) {
        if (MapLookup(this->cell_states, yx, cell)) {
            if (cell.large_unit != nullptr) {
                return 0;
            }
            cell.large_unit = unit;
            this->cell_states[yx] = cell;
            this->RefreshCellObstacles(yx);
            return 1;
        }

        this->SnapshotCellState(yx);
        if (!MapLookup(this->cell_states, yx, cell)) {
            return 0;
        }
        cell.large_unit = unit;
        this->cell_states[yx] = cell;
        this->RefreshCellObstacles(yx);
        return 1;
    }

    return 0;
}

// 58ad4a (client: 55a1fa) - Place unit on map at current TokenPos position
int TerrainMap::PlaceUnit(Unit* unit) {
    int32_t size = unit->GetTokenSize();

    uint8_t x = unit->position->GetX();
    uint8_t y = unit->position->GetY();

    unit->eye->tile_move_time = this->GetTileMoveTime(unit, x, y);
    unit->eye->place_x = x;
    unit->eye->place_y = y;
    unit->eye->place_x_sub = unit->position->GetXx();
    unit->eye->place_y_sub = unit->position->GetYy();

    if (!this->CanPlaceUnit(unit)) {
        if (unit->eye->guard_cell.val != unit->position->CompatGetYX()) {
            // WAT: Original code calls an empty no-op stub function here.
        }
    }

    for (int32_t dy = 0; dy < size; dy++) {
        for (int32_t dx = 0; dx < size; dx++) {
            if (!this->CanOccupyCell(unit, x + dx, y + dy)) {
                return 0;
            }
        }
    }

    this->MoveUnitBlockers(unit, unit->position->CompatGetYX(), 1);
    return 1;
}

// 58b5d6 (client: 55aa86)
void TerrainMap::ApplyCellState(CellState& cell) {

    PosYX pos = cell.cell_yx;
    Obstacle old = this->ObstacleAt(pos);

    Obstacle* ob1 = &this->ObstacleAt(pos);
    Obstacle* ob2 = &this->DynamicObstacleAt(pos);

    *ob1 = cell.obstacle;
    this->WalkCostAt(pos) = cell.walk_cost;

    ob1->SetBits(obstacle_flag::cell_state);
    *ob2 = *ob1;

    if (cell.static_blocker) {
        ob2->SetBits(obstacle_flag::ground_unit);
    }

    if (cell.dynamic_blocker) {
        ob2->SetBits(obstacle_flag::air_unit);
    }

    if (cell.building) {
        TokenPos* bldpos = cell.building->position;
        if ((cell.building->unpassable_mask & (1 << (((pos.y - bldpos->GetY()) * cell.building->width) + pos.x - bldpos->GetX()))) == 0) {
            ob1->UnsetBits(obstacle_flag::land | obstacle_flag::structure);
            ob2->UnsetBits(obstacle_flag::land | obstacle_flag::structure);
            this->WalkCostAt(pos) = this->walk_cost[5];
        } else {
            ob1->SetBits(obstacle_flag::land | obstacle_flag::structure);
            ob2->SetBits(obstacle_flag::land | obstacle_flag::structure);
        }
    }

    for (int i = 0; i < AreaEffect::LAYER_COUNT; i++) {
        if (cell.area_effects[i]) {
            if (true) { // 59a050
                this->WalkCostAt(pos) *= 4;
            }
        }
    }
    if (cell.area_effects[AreaEffect::LAYER_EARTH_WALL]) {
        ob1->SetBits(obstacle_flag::land | obstacle_flag::structure);
        ob2->SetBits(obstacle_flag::land | obstacle_flag::structure);
    }

    if (old.TestBits(obstacle_flag::dynamic_block)) {
        ob1->SetBits(obstacle_flag::dynamic_block);
        ob2->SetBits(obstacle_flag::dynamic_block);
    }
}

// 58b4a6 (client: 55a956)
int TerrainMap::RestoreCellState(PosYX yx) {
    if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        return 0;
    }

    Obstacle old = this->ObstacleAt(yx);
    this->WalkCostAt(yx) = this->scratch_cell_state.walk_cost;
    this->ObstacleAt(yx) = this->scratch_cell_state.obstacle;
    this->cell_states.erase(yx.val);

    if (old.TestBits(obstacle_flag::dynamic_block)) {
        this->ObstacleAt(yx).SetBits(obstacle_flag::dynamic_block);
        this->DynamicObstacleAt(yx).SetBits(obstacle_flag::dynamic_block);
    }
    return 1;
}

// 596d3e (client: 5661ee)
void TerrainMap::ClearBlockerAt(Unit* unit, PosYX yx) {
    if (this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state) && MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        if ((unit->GetMovementType() & 0xff) == 3) {
            if (this->scratch_cell_state.dynamic_blocker == unit) {
                this->scratch_cell_state.dynamic_blocker = nullptr;
            }
        } else {
            if (this->scratch_cell_state.static_blocker == unit) {
                this->scratch_cell_state.static_blocker = nullptr;
            }
        }

        this->ApplyCellState(this->scratch_cell_state);
        this->cell_states[yx.val] = this->scratch_cell_state;
        if (this->scratch_cell_state.IsEmpty()) {
            this->RestoreCellState(yx);
        }
    }
}

// 58b3e0 (client: 55a890)
void TerrainMap::SnapshotCellState(PosYX yx) {
    if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        this->scratch_cell_state.Null();
        this->scratch_cell_state.walk_cost = this->WalkCostAt(yx);
        this->scratch_cell_state.obstacle = this->ObstacleAt(yx);
        this->scratch_cell_state.cell_yx = yx;

        this->cell_states[yx.val] = this->scratch_cell_state;

        this->ObstacleAt(yx).SetBits(obstacle_flag::cell_state);
    }
}

// 596e0e (client: 5662be)
void TerrainMap::SetBlockerAt(Unit* unit, PosYX yx) {
    if (this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state) == 0 || !MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        this->SnapshotCellState(yx);

        if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
            return;
        }
    }
    if ((unit->GetMovementType() & 0xff) == 3) {
        if (this->scratch_cell_state.dynamic_blocker && scratch_cell_state.dynamic_blocker != unit) {
            return;
        }

        scratch_cell_state.dynamic_blocker = unit;
    } else {
        if (scratch_cell_state.static_blocker && scratch_cell_state.static_blocker != unit) {
            return;
        }

        scratch_cell_state.static_blocker = unit;
    }
        
    this->ApplyCellState(scratch_cell_state);
    this->cell_states[yx.val] = scratch_cell_state;
}

// 5969c6 (client: 565e76)
void TerrainMap::MoveUnitBlockers(Unit* unit, PosYX yx, uint8_t t) {
    int sz = unit->GetTokenSize();
    this->footprint_scratch.fill(0);
    for (int j = 0; j < sz + 2; j++) {
        for (int i = 0; i < sz + 2; i++) {
            this->footprint_scratch(i, j) = 1;
        }
    }

    if (t == 0) {
        int dx = unit->position->GetX();
        int dy = unit->position->GetY();
        for (int j = 1; j < sz + 1; j++) {
            for (int i = 1; i < sz + 1; i++) {
                int x = j + yx.x - dx;
                int y = i + yx.y - dy;
                // Patch-only bounds check: the retail store below is unchecked.
                if (x < 0 || x >= 8 || y < 0 || y >= 8) {
                    continue;
                }
                this->footprint_scratch(y, x) = 2;
            }
        }
    }

    if (t != 2) {
        for (int j = 1; j < sz + 1; j++) {
            for (int i = 1; i < sz + 1; i++) {
                this->footprint_scratch(i, j) = 3;
            }
        }
    }


    int dx = unit->position->GetX() - 1;
    int dy = unit->position->GetY() - 1;
    for (int j = 0; j < sz + 2; j++) {
        for (int i = 0; i < sz + 2; i++) {
            switch (this->footprint_scratch(i, j)) {
            case 0:
                break;

            case 1:
                this->ClearBlockerAt(unit, PosYX(dx + j, dy + i));
                break;

            case 2:
                this->SetBlockerAt(unit, PosYX(dx + j, dy + i));
                break;

            case 3:
                this->SetBlockerAt(unit, PosYX(dx + j, dy + i));
                break;
            }
        }
    }

    if (t == 0) {
        unit->eye->guard_cell = yx;
    } else if (t == 1) {
        unit->eye->guard_cell = unit->position->GetYX();
    } else if (t == 2) {
        unit->eye->guard_cell = PosYX(0, 0);
    }
}




// 5955b5 (client: 564a65)
ScanPresenceGrid::ScanPresenceGrid() {
    memset(this->control, 0, sizeof(this->control));
}

namespace {
// Server-only helper: run the ray visibility scan for one observer unit into
// the ScanPresenceGrid cell mask, marking each visible cell plus a 2 tile
// Chebyshev pad (already included in cell_mask). Does not touch the global
// Visibility scratch (vis_stamp/vis_boxes/vis_budget_compact).
void ScanUnitVisibilityIntoCellMask(ScanPresenceGrid* grid, Unit* unit, TerrainMap* map) {
    const int32_t center = Visibility::CENTER;
    const int32_t base_x = static_cast<int32_t>(unit->position->GetX()) - center;
    const int32_t base_y = static_cast<int32_t>(unit->position->GetY()) - center;
    const int32_t base_yx = base_y * 0x100 + base_x;
    const uint16_t unit_yx = unit->position->CompatGetYX();
    const int32_t base_height = map->height_map[unit_yx];
    const Visibility* vis = &map->visibility;
    const int32_t initial_budget = ((unit->EffectiveScanRange() >> 8) << vis->scan_shift) + (1 << (vis->scan_shift - 1));
    int32_t budget[41][41] = {};
    budget[center][center] = initial_budget;

    const uint16_t observer_mask = unit->pOwner->vision_sharing_mask;

    auto clamp_coord = [](int32_t v, int32_t lo, int32_t hi) -> int32_t {
        if (v < lo) {
            return lo;
        }
        if (v > hi) {
            return hi;
        }
        return v;
    };

    // Mark the +/-2 tile Chebyshev pad around each visible cell.
    auto mark_cell = [&](int32_t wx, int32_t wy) {
        if (wx < map->map_min_x || wx > map->map_max_x || wy < map->map_min_y || wy > map->map_max_y) {
            return;
        }
        int32_t x0 = clamp_coord(wx - 2, map->map_min_x, map->map_max_x);
        int32_t x1 = clamp_coord(wx + 2, map->map_min_x, map->map_max_x);
        int32_t y0 = clamp_coord(wy - 2, map->map_min_y, map->map_max_y);
        int32_t y1 = clamp_coord(wy + 2, map->map_min_y, map->map_max_y);
        for (int32_t yy = y0; yy <= y1; yy++) {
            for (int32_t xx = x0; xx <= x1; xx++) {
                grid->cell_mask[(yy << 8) | xx] |= observer_mask;
            }
        }
    };

    // The observer's own cell is always visible, and so is its whole footprint.
    int32_t unit_size = unit->GetTokenSize();
    if (unit_size < 1) {
        unit_size = 1;
    }
    int32_t fx = unit->position->GetX();
    int32_t fy = unit->position->GetY();
    for (int32_t yy = fy; yy < fy + unit_size; yy++) {
        for (int32_t xx = fx; xx < fx + unit_size; xx++) {
            mark_cell(xx, yy);
        }
    }

    auto step_or_zero = [&](int32_t x1, int32_t y1) -> bool {
        int32_t wx = base_x + x1;
        int32_t wy = base_y + y1;
        if (wx >= map->map_min_x && wx <= map->map_max_x && wy >= map->map_min_y && wy <= map->map_max_y) {
            PosYX direction(vis->ray_dir_table[x1][y1]);
            uint16_t world_yx = static_cast<uint16_t>(base_yx + (y1 << 8) + x1);
            int32_t height = map->height_map[world_yx];
            uint8_t px = static_cast<uint8_t>(x1 + direction.x);
            uint8_t py = static_cast<uint8_t>(y1 + direction.y);
            int32_t value = budget[px][py] - (vis->dist_scale_table[x1][y1] + height - base_height);
            budget[x1][y1] = value;
            if (value >= 1) {
                mark_cell(wx, wy);
                return true;
            }
            return false;
        }
        budget[x1][y1] = 0;
        return false;
    };

    bool keep_going = true;
    for (int32_t radius = 1; radius < center && keep_going; radius++) {
        keep_going = false;
        int32_t top_y = center - radius;
        int32_t bot_y = center + radius;
        for (int32_t offset = -radius; offset <= radius; offset++) {
            int32_t x1 = center + offset;
            if (step_or_zero(x1, top_y)) {
                keep_going = true;
            }
            if (step_or_zero(x1, bot_y)) {
                keep_going = true;
            }
        }
        int32_t left_x = center - radius;
        int32_t right_x = center + radius;
        for (int32_t offset = -radius + 1; offset <= radius - 1; offset++) {
            int32_t y1 = center + offset;
            if (step_or_zero(left_x, y1)) {
                keep_going = true;
            }
            if (step_or_zero(right_x, y1)) {
                keep_going = true;
            }
        }
    }
}

} // namespace

void ScanPresenceGrid::RebuildCellMask() {
    memset(this->cell_mask, 0, sizeof(this->cell_mask));
    TerrainMap* map = g_Director->map;
    if (map == nullptr) {
        return;
    }

    // Observers: every unit whose owner is not AI, plus the main unit of every
    // non-AI player. Mirrors the MarkWatchedSector observers.
    auto scan_unit_if_observer = [&](Unit* unit) {
        if (unit == nullptr || unit->position == nullptr) {
            return;
        }
        if (unit->pOwner == nullptr || unit->pOwner->is_ai) {
            return;
        }
        ScanUnitVisibilityIntoCellMask(this, unit, map);
    };

    auto unit_it = this->unit_list->unit_list.begin();
    while (unit_it != this->unit_list->unit_list.end()) {
        scan_unit_if_observer(*unit_it++);
    }

    if (g_Director->server != nullptr && g_Director->server->object_lists != nullptr) {
        auto server_unit_it = g_Director->server->object_lists->units_list->unit_list.begin();
        while (server_unit_it != g_Director->server->object_lists->units_list->unit_list.end()) {
            scan_unit_if_observer(*server_unit_it++);
        }
    }

    auto player_it = g_Director->players->list.begin();
    while (player_it != g_Director->players->list.end()) {
        Player* player = *player_it++;
        if (player->is_ai || player->main_unit == nullptr) {
            continue;
        }
        scan_unit_if_observer(player->main_unit);
    }
}

uint16_t ScanPresenceGrid::GetCellVisibilityMask(int32_t x, int32_t y) const {
    if (x < 0 || x > 255 || y < 0 || y > 255) {
        return 0;
    }
    return this->cell_mask[(y << 8) | x];
}

uint16_t ScanPresenceGrid::GetAreaVisibilityMask(int32_t x, int32_t y, int32_t width, int32_t height) const {
    if (width <= 0 || height <= 0) {
        return 0;
    }
    uint16_t mask = 0;
    for (int32_t yy = y; yy < y + height; yy++) {
        for (int32_t xx = x; xx < x + width; xx++) {
            mask |= this->GetCellVisibilityMask(xx, yy);
        }
    }
    return mask;
}

bool ScanPresenceGrid::IsAreaVisibleTo(int32_t x, int32_t y, int32_t width, int32_t height, uint16_t player_id_bit) const {
    if ((this->GetAreaVisibilityMask(x, y, width, height) & player_id_bit) != 0) {
        return true;
    }
    return false;
}

uint16_t TokenVisibilityMask(Token* token) {
    if (token == nullptr || token->position == nullptr) {
        return 0;
    }
    int32_t x = token->position->GetX();
    int32_t y = token->position->GetY();
    int32_t width = 1;
    int32_t height = 1;
    if (token->IsUnit() != 0) {
        Unit* unit = static_cast<Unit*>(token);
        int32_t size = unit->GetTokenSize();
        if (size < 1) {
            size = 1;
        }
        width = height = size;
    } else if (token->IsBuilding() != 0) {
        Building* building = static_cast<Building*>(token);
        if (building->width < 1) {
            width = 1;
        } else {
            width = building->width;
        }
        if (building->height < 1) {
            height = 1;
        } else {
            height = building->height;
        }
    }
    TerrainMap* map = g_Director->map;
    if (map == nullptr) {
        return 0;
    }
    return map->scan_presence_grid.GetAreaVisibilityMask(x, y, width, height);
}

bool TokenIsVisibleTo(Token* token, Player* player) {
    if (player == nullptr) {
        return true;
    }
    if (g_Director->map == nullptr) {
        return true;
    }
    if (g_Director->server == nullptr || g_Director->server->online_session == 0) {
        return true;
    }
    if (token == nullptr || token->position == nullptr) {
        return false;
    }
    uint16_t mask;
    if (dynamic_cast<AreaEffect*>(token) != nullptr) {
        mask = AreaEffectVisibilityMask(static_cast<AreaEffect*>(token));
    } else {
        mask = TokenVisibilityMask(token);
    }
    return (mask & player->vision_sharing_id) != 0;
}

uint16_t AreaEffectVisibilityMask(AreaEffect* ae) {
    if (ae == nullptr || ae->position == nullptr) {
        return 0;
    }
    int32_t x = ae->position->GetX();
    int32_t y = ae->position->GetY();
    int32_t radius = static_cast<int32_t>(ae->radius);
    int32_t width = (radius > 0) ? (2 * radius + 1) : 1;
    int32_t height = width;
    int32_t x0 = x - ((radius > 0) ? radius : 0);
    int32_t y0 = y - ((radius > 0) ? radius : 0);
    TerrainMap* map = g_Director->map;
    if (map == nullptr) {
        return 0;
    }
    return map->scan_presence_grid.GetAreaVisibilityMask(x0, y0, width, height);
}

// 596047 (client: 5654f7) - Register area effect into the scan grid (RegisterAreaEffect)
void ScanPresenceGrid::RegisterAreaEffect(AreaEffect* ae) {
    if (ae == nullptr) {
        return;
    }
    ae->seen_by_mask = AreaEffectVisibilityMask(ae);
}

// 5957e2 (client: 564c92) - AI units with hp < hp_max are flagged as detected.
void ScanPresenceGrid::MarkWatchedSector(Unit* unit) {
    if (unit->pOwner->is_ai && unit->hp < unit->hp_max) {
        unit->group->order_state->presence_detected = 1;
    }
}

// 5963b9 (client: 565869) - Clear the visibility mask and reset per-unit/per-group detection state
void ScanPresenceGrid::ClearPresenceGrid() {
    memset(this->cell_mask, 0, sizeof(this->cell_mask));
    auto player_it = g_Director->players->list.begin();
    while (player_it != g_Director->players->list.end()) {
        Player* player = *player_it++;
        if (player->is_ai) {
            auto group_it = player->group_list->groups.begin();
            while (group_it != player->group_list->groups.end()) {
                Group* group = *group_it++;
                group->order_state->presence_detected = 0;
            }
        }
    }
    if (g_Director->server_units != nullptr) {
        auto it = g_Director->server_units->unit_list.begin();
        while (it != g_Director->server_units->unit_list.end()) {
            Unit* unit = *it++;
            unit->seen_by_mask = 0;
        }
    }
    // Player main units are kept in Player::unit_list but not in server_units,
    // so they need to be cleared/recomputed separately (otherwise their
    // seen_by_mask stays forever at whatever it was when they joined).
    auto unit_list_it = g_Director->players->list.begin();
    while (unit_list_it != g_Director->players->list.end()) {
        Player* player = *unit_list_it++;
        if (player == nullptr || player->is_ai || player->unit_list == nullptr) {
            continue;
        }
        auto it = player->unit_list->unit_list.begin();
        while (it != player->unit_list->unit_list.end()) {
            Unit* unit = *it++;
            unit->seen_by_mask = 0;
        }
    }
}

// 596131 (client: 5655e1) - Rebuild presence grid from all active units/players
void ScanPresenceGrid::RebuildPresenceGrid() {
    this->ClearPresenceGrid();
    this->num_detected = 0;
    this->unwatched_active_detections = 0;

    auto unit_it = this->unit_list->unit_list.begin();
    while (unit_it != this->unit_list->unit_list.end()) {
        Unit* unit = *unit_it++;
        this->MarkWatchedSector(unit);
    }

    auto player_it = g_Director->players->list.begin();
    while (player_it != g_Director->players->list.end()) {
        Player* player = *player_it++;
        if (!player->is_ai && player->main_unit != nullptr) {
            this->MarkWatchedSector(player->main_unit);
        }
    }

    // Recompute the exact visibility zone (line-of-sight based, visible cells plus
    // a 2 tile pad) from the observer units and main units.
    this->RebuildCellMask();

    unit_it = this->unit_list->unit_list.begin();
    while (unit_it != this->unit_list->unit_list.end()) {
        Unit* unit = *unit_it++;
        uint16_t mask = TokenVisibilityMask(unit);
        unit->seen_by_mask = mask;
        if (mask != 0) {
            unit->group->order_state->presence_detected = 1;
            this->num_detected++;
        } else if (unit->group->order_state->active != 0) {
            unit->group->order_state->presence_detected = 1;
            this->num_detected++;
            this->unwatched_active_detections++;
        }
    }

    auto server_unit_it = g_Director->server->object_lists->units_list->unit_list.begin();
    while (server_unit_it != g_Director->server->object_lists->units_list->unit_list.end()) {
        Unit* unit = *server_unit_it++;
        uint16_t mask = TokenVisibilityMask(unit);
        unit->seen_by_mask = mask;
        // Keep the owner (and vision-sharing allies who already know about this unit)
        // subscribed to decay updates so their clients always receive DECAY_BONES and
        // stop granting vision, even if another player's sector overwrote seen_by_mask.
        if (unit->pOwner != nullptr && !unit->pOwner->is_ai && unit->decay < Unit::DECAY_REMOVED) {
            unit->seen_by_mask |= unit->sent_to_mask & unit->pOwner->vision_sharing_mask;
        }
    }

    // Player main units and other per-player units that are not in server_units
    // (main units are removed from it in JoinPlayer) must still receive a fresh
    // per-player visibility mask; otherwise their seen_by_mask goes stale and
    // movement updates keep being sent to players who cannot see them.
    auto player_unit_list_it = g_Director->players->list.begin();
    while (player_unit_list_it != g_Director->players->list.end()) {
        Player* player = *player_unit_list_it++;
        if (player == nullptr || player->is_ai || player->unit_list == nullptr) {
            continue;
        }
        auto unit_list_it = player->unit_list->unit_list.begin();
        while (unit_list_it != player->unit_list->unit_list.end()) {
            Unit* unit = *unit_list_it++;
            if (unit == nullptr || unit->exec_state == Unit::EXEC_DEAD) {
                continue;
            }
            uint16_t mask = TokenVisibilityMask(unit);
            if (unit->pOwner == player) {
                // The owner always sees its own units even if it is currently
                // phased out (e.g. inside a building) and does not scan.
                mask |= player->vision_sharing_id;
            }
            unit->seen_by_mask = mask;
        }
    }

    auto effect_it = g_Director->server->object_lists->effects_list->list.begin();
    while (effect_it != g_Director->server->object_lists->effects_list->list.end()) {
        SpellEffect* effect = *effect_it++;
        this->RegisterAreaEffect(static_cast<AreaEffect*>(effect));
    }

    this->scan_delta = IntSize(this->unit_list->unit_list) - this->num_detected;
}




// 599ff0 (client: 5692e0)
MapScratchBlock1K::MapScratchBlock1K() {
    this->gap_0x0 = 0;
    this->gap_0x4 = 0;
    this->data[1000] = 2;
}

uint8_t g_MapScratchBlockData0[4] = {};
uint8_t g_MapScratchBlockData1[4] = {};
uint8_t g_MapScratchBlockData2[8] = {};

// 5a3180 (client: 4cc890)
MapScratchBlock2K::MapScratchBlock2K() {
    this->gap_0x0 = g_MapScratchBlockData0;
    this->gap_0x4 = g_MapScratchBlockData1;
    this->gap_0x8 = g_MapScratchBlockData2;
    this->gap_0xc = 0;
}

// 58a38c (client: 55983c)
CellState::CellState() {
    this->Null();
}

// 596f60 (client: 566410)
CellState::~CellState() {
}

// 58bef6 (client: 55b3a6)
int CellState::IsEmpty() const {
    if (this->small_unit != nullptr ||
        this->large_unit != nullptr ||
        this->building != nullptr ||
        this->sack != nullptr ||
        this->effect_count != 0 ||
        this->spell_id != 0 ||
        this->static_blocker != nullptr ||
        this->dynamic_blocker != nullptr) {
        return 0;
    }
    return 1;
}

// 58a3da (client: 55988a)
void CellState::Null() {
    this->walk_cost = 0;
    this->obstacle = 0;
    this->effect_count = 0;
    this->gap_0x03 = 0;
    this->small_unit = nullptr;
    this->large_unit = nullptr;
    this->building = nullptr;
    this->sack = nullptr;
    this->area_effects.fill(nullptr);
    this->static_blocker = nullptr;
    this->dynamic_blocker = nullptr;
    this->spell_id = 0;
    this->spell_damage = 0;
    this->spell_x = 0;
    this->spell_y = 0;
    this->teleport_x = 0;
    this->teleport_y = 0;
    this->cell_yx = 0;
}

void CellState::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->walk_cost;
        ar << this->obstacle;
        ar << this->effect_count;
        ar << this->gap_0x03;
        ar << g_Director->server->GetSavePtrId(this->small_unit);
        ar << g_Director->server->GetSavePtrId(this->large_unit);
        ar << g_Director->server->GetSavePtrId(this->building);
        ar << g_Director->server->GetSavePtrId(this->sack);
        for (int32_t i = 0; i < 6; i++) {
            ar << g_Director->server->GetSavePtrId(this->area_effects[i]);
        }
        ar << g_Director->server->GetSavePtrId(this->static_blocker);
        ar << g_Director->server->GetSavePtrId(this->dynamic_blocker);
        ar << this->spell_id;
        ar << this->spell_damage;
        ar << this->spell_x;
        ar << this->spell_y;
        ar << this->teleport_x;
        ar << this->teleport_y;
        ar << this->cell_yx.val;
    } else {
        uint32_t ptr_id = 0;
        ar >> this->walk_cost;
        ar >> this->obstacle;
        ar >> this->effect_count;
        ar >> this->gap_0x03;
        ar >> ptr_id;
        this->small_unit = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> ptr_id;
        this->large_unit = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> ptr_id;
        this->building = Server::SavedKeyToPtr<Building>(ptr_id);
        ar >> ptr_id;
        this->sack = Server::SavedKeyToPtr<Sack>(ptr_id);
        for (int32_t i = 0; i < 6; i++) {
            ar >> ptr_id;
            this->area_effects[i] = Server::SavedKeyToPtr<AreaEffect>(ptr_id);
        }
        ar >> ptr_id;
        this->static_blocker = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> ptr_id;
        this->dynamic_blocker = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> this->spell_id;
        ar >> this->spell_damage;
        ar >> this->spell_x;
        ar >> this->spell_y;
        ar >> this->teleport_x;
        ar >> this->teleport_y;
        ar >> this->cell_yx.val;
    }
}

// 59423f (client: 5636ef) - Remaps stale on-disk pointer fields through g_Server's pointer remap table.
void CellState::RelinkPointers() {
    Unit* remapped_unit = nullptr;
    Building* remapped_building = nullptr;
    Sack* remapped_sack = nullptr;
    AreaEffect* remapped_ae = nullptr;

    if (this->small_unit != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->small_unit), remapped_unit)) {
        this->small_unit = remapped_unit;
    }
    if (this->large_unit != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->large_unit), remapped_unit)) {
        this->large_unit = remapped_unit;
    }
    if (this->building != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->building), remapped_building)) {
        this->building = remapped_building;
    }
    if (this->sack != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->sack), remapped_sack)) {
        this->sack = remapped_sack;
    }
    if (this->static_blocker != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->static_blocker), remapped_unit)) {
        this->static_blocker = remapped_unit;
    }
    if (this->dynamic_blocker != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->dynamic_blocker), remapped_unit)) {
        this->dynamic_blocker = remapped_unit;
    }
    for (int32_t i = 0; i < 6; i++) {
        if (this->area_effects[i] != nullptr &&
            g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->area_effects[i]), remapped_ae)) {
            this->area_effects[i] = remapped_ae;
        }
    }
}



// 4e13db (client: 4e5d5c)
void __cdecl MissionGetBriefing(std::string* out) {
    out->clear();
    int pos = StrFind(g_MissionText, "#briefing");
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + 11);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}

// 4e14a4 (client: 4e5e25)
void __cdecl MissionGetFailure(int32_t idx, std::string* out) {
    out->clear();

    std::string str;
    str = StrFormat("#failure%d", idx);

    int pos = StrFind(g_MissionText, str);
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + IntSize(str) + 2);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}

// 4e15b9 (client: 4e5f3a)
void __cdecl MissionGetTips(int32_t idx, std::string* out) {
    out->clear();

    std::string str;
    str = StrFormat("#tips%d", idx);

    int pos = StrFind(g_MissionText, str);
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + IntSize(str) + 2);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}

// 4e16ce (client: 4e604f)
void __cdecl MissionGetSubj(int32_t idx, std::string* out) {
    out->clear();

    std::string str;
    str = StrFormat("#subobjective%d", idx);

    int pos = StrFind(g_MissionText, str);
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + IntSize(str) + 2);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}

// 4e17e3 (client: 4e6164)
void __cdecl MissionGetLocName(int32_t t, int32_t idx, std::string* out) {
    out->clear();

    std::string str;
    if (t == 1) {
        str = StrFormat("#title%d", idx);
    } else {
        str = StrFormat("#town%d", idx);
    }

    int pos = StrFind(g_MissionText, str);
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + IntSize(str) + 2);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}


// 4e1915 (client: 4e6296)
void __cdecl MissionGetDescription(int32_t t, int32_t idx, std::string* out) {
    out->clear();

    std::string str;
    if (t == 1) {
        str = StrFormat("#briefing%d", idx);
    } else {
        str = StrFormat("#description%d", idx);
    }

    int pos = StrFind(g_MissionText, str);
    if (pos != -1) {
        std::string txt = StrMid(g_MissionText, pos + IntSize(str) + 2);
        pos = StrFind(txt, '#');
        if (pos == -1) {
            pos = IntSize(txt);
        }

        *out = StrLeft(txt, pos);
    }
}

// 58ca1b (client: 55becb) - Get unit at map coordinate yx
Unit* TerrainMap::GetUnitAt(PosYX yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.small_unit;
}

// 5897aa (client: 558c5a) - Build a temporary UnitList of units around yx
UnitList* TerrainMap::BuildNearbyUnitList(PosYX yx, uint8_t range) {
    this->nearby_units.unit_list.clear();

    if (this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        Unit* unit = this->GetUnitAt(yx);
        if (unit != nullptr) {
            this->nearby_units.AddTail(unit);
        }
    }

    for (uint8_t ring = 1; ring < range + 1; ring++) {
        for (int32_t offset = -(int32_t)ring; offset < ring + 1; offset++) {
            uint16_t cell = (ring << 8) + offset + yx.val;
            if (this->obstacle_map[cell].TestBits(obstacle_flag::cell_state)) {
                Unit* unit = this->GetUnitAt(cell);
                if (unit != nullptr) {
                    this->nearby_units.AddTail(unit);
                }
            }

            cell = yx.val - (ring << 8) + offset;
            if (this->obstacle_map[cell].TestBits(obstacle_flag::cell_state)) {
                Unit* unit = this->GetUnitAt(cell);
                if (unit != nullptr) {
                    this->nearby_units.AddTail(unit);
                }
            }

            if (std::abs(offset) != ring) {
                cell = yx.val + (offset << 8) + ring;
                if (this->obstacle_map[cell].TestBits(obstacle_flag::cell_state)) {
                    Unit* unit = this->GetUnitAt(cell);
                    if (unit != nullptr) {
                        this->nearby_units.AddTail(unit);
                    }
                }

                cell = yx.val + (offset << 8) - ring;
                if (this->obstacle_map[cell].TestBits(obstacle_flag::cell_state)) {
                    Unit* unit = this->GetUnitAt(cell);
                    if (unit != nullptr) {
                        this->nearby_units.AddTail(unit);
                    }
                }
            }
        }
    }

    return &this->nearby_units;
}

// 58cb5a (client: 55c00a) - Get small unit occupying cell yx
Unit* TerrainMap::GetSmallUnitAt(uint16_t yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.small_unit;
}

// 58cbb9 (client: 55c069) - Get large unit occupying cell yx
Unit* TerrainMap::GetLargeUnitAt(uint16_t yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.large_unit;
}

// 58826d (client: 55771d)
void TerrainMap::FindPath(Unit* unit, uint8_t x, uint8_t y, int32_t flag, Unit* target) {
    uint8_t cur_x = unit->position->GetX();
    uint8_t cur_y = unit->position->GetY();
    this->FindPathInternal(unit, cur_x, cur_y, x, y, flag, target);
}

// 58b27f (client: 55a72f) - Clear unit occupancy from cell (x,y), refresh state, cache eye position
int TerrainMap::ClearUnitCell(Unit* unit, uint8_t x, uint8_t y) {
    PosYX yx(x, y);
    if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        return 0;
    }

    uint32_t type = unit->GetMovementType();
    if (type == 1 || type == 2) {
        if (!this->scratch_cell_state.small_unit) {
            return 0;
        }
        this->scratch_cell_state.small_unit = nullptr;
    } else if (type == 3) {
        if (!this->scratch_cell_state.large_unit) {
            return 0;
        }
        this->scratch_cell_state.large_unit = nullptr;
    }

    this->cell_states[yx.val] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    if (this->scratch_cell_state.IsEmpty()) {
        this->RestoreCellState(yx);
    }

    unit->eye->placed_x = unit->position->GetX();
    unit->eye->placed_y = unit->position->GetY();
    unit->eye->placed_x_sub = unit->position->GetXx();
    unit->eye->placed_y_sub = unit->position->GetYy();
    return 1;
}

// 58b1d7 (client: 55a687) - Check if unit fits/can be placed over all cells at its current position
int TerrainMap::UnitFitsAt(Unit* unit) {
    int32_t size = unit->GetTokenSize() & 0xFF;
    uint8_t x = unit->position->GetX();
    uint8_t y = unit->position->GetY();

    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < size; j++) {
            if (!this->ClearUnitCell(unit, x + j, y + i)) {
                return 0;
            }
        }
    }
    return 1;
}

// 58b593 (client: 55aa43) - Refresh derived obstacle bits for cell yx from its stored cell state
void TerrainMap::RefreshCellObstacles(PosYX yx) {
    if (MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        this->ApplyCellState(this->scratch_cell_state);
    }
}

// 58e611 (client: 55dac1) - Get sack at cell yx if the cell has a stored state
Sack* TerrainMap::GetSackInCell(uint16_t yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.sack;
}

// 59449a (client: 56394a) - Clear building from the cell state at yx
int TerrainMap::ClearCellBuilding(Building* building, PosYX yx) {
    if (!MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        return 0;
    }

    this->scratch_cell_state.building = nullptr;
    this->cell_states[yx.val] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    if (this->scratch_cell_state.IsEmpty()) {
        this->RestoreCellState(yx);
    }
    return 1;
}

// 594a2d (client: 563edd) - collect passable sack cells in expanding rings around the unit. - collect passable sack cells in expanding rings around the unit, up to its scan range
void TerrainMap::CollectSackCells(Unit* unit, int32_t flag) {
    uint16_t yx = unit->position->CompatGetYX();
    uint8_t range = unit->scan_range >> 8;
    this->sack_cells.clear();
    Sack* sack_here = this->GetSackInCell(yx);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    if (sack_here != nullptr && !CanUnitPickUpSack(unit, sack_here)) {
        sack_here = nullptr;
    }
#endif
    if (sack_here != nullptr) {
        this->sack_cells.push_front(yx);
        if (flag != 0) {
            return;
        }
    }

    for (uint8_t ring = 1; ring < range + 1; ring++) {
        for (int8_t offset = -ring; offset <= ring; offset++) {
            uint16_t pos = yx + (ring << 8) + offset;
            if (this->IsPassableSackCell(unit, pos) != 0) {
                this->sack_cells.push_front(pos);
            }
            pos = yx - (ring << 8) + offset;
            if (this->IsPassableSackCell(unit, pos) != 0) {
                this->sack_cells.push_front(pos);
            }
            if (abs(offset) != ring) {
                pos = yx + (offset << 8) + ring;
                if (this->IsPassableSackCell(unit, pos) != 0) {
                    this->sack_cells.push_front(pos);
                }
                pos = yx + (offset << 8) - ring;
                if (this->IsPassableSackCell(unit, pos) != 0) {
                    this->sack_cells.push_front(pos);
                }
            }
            if (flag != 0 && !this->sack_cells.empty()) {
                return;
            }
        }
    }
}

// 594c4b (client: 5640fb) - check whether cell yx holds a sack and is passable for unit.
int32_t TerrainMap::IsPassableSackCell(Unit* unit, uint16_t yx) {
    Sack* sack = this->GetSackInCell(yx);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    if (sack != nullptr && !CanUnitPickUpSack(unit, sack)) {
        sack = nullptr;
    }
#endif
    // Ignore the unit's own blocker on yx: while rotating or stepping onto an
    // adjacent sack cell, AdvanceLocalPath has already reserved yx with this
    // unit's blocker, which otherwise makes CollectSackCells skip the sack.
    if (sack != nullptr && this->IsCellPassableDynamicIgnoringSelf(unit, yx) != 0) {
        return 1;
    }
    return 0;
}

// 595468 (client: 564918) - Check if unit can move onto and off of yx (both directions clear)
int TerrainMap::CanTraverseCell(Unit* unit, PosYX yx) {
    if (!this->IsAreaClear(unit, yx, 0)) {
        return 0;
    }
    if (!this->IsAreaClear(unit, yx, 1)) {
        return 0;
    }
    return 1;
}

// 58e3d1 (client: 55d881) - add unit to map
int TerrainMap::AddUnitToMap(Unit* unit) {
    this->MoveUnitBlockers(unit, PosYX(0, 0), 2);
    return this->UnitFitsAt(unit) != 0;
}

// 58e525 (client: 55d9d5) - Remove a sack token from the map
void TerrainMap::RemoveSack(Sack* sack) {
    PosYX yx = sack->position->CompatGetYX();
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    ClearStapleCell(yx.val);
#endif
    if (MapLookup(this->cell_states, yx.val, this->scratch_cell_state)) {
        this->scratch_cell_state.sack = nullptr;
        this->cell_states[yx.val] = this->scratch_cell_state;
        this->RefreshCellObstacles(yx);
        if (this->scratch_cell_state.IsEmpty()) {
            this->RestoreCellState(yx);
        }
    }
}

// 58e5c7 (client: 55da77) - Look up sack at map position
Sack* TerrainMap::GetSackAt(uint16_t x, uint16_t y) {
    PosYX yx((uint8_t)x, (uint8_t)y);
    return this->GetSackInCell(yx.val);
}

// 58e5f3 (client: 55daa3)
Sack* TerrainMap::GetSackAtPos(TokenPos* pos) {
    return this->GetSackInCell(pos->CompatGetYX());
}

// 590f0a (client: 5603ba) - Check if unit can be placed at current position
int TerrainMap::CanPlaceUnit(Unit* unit) {
    PosYX yx = unit->position->CompatGetYX();
    if (!this->IsAreaClear(unit, yx, 0)) {
        return 0;
    }
    if (!this->IsAreaClear(unit, yx, 1)) {
        return 0;
    }
    return 1;
}

bool TerrainMap::IsCellVisibleFromTop(uint8_t x, uint8_t y, int32_t min_visible_px) const {
    if (y >= 12) {
        return true;
    }
    if (x + 1 >= this->map_width || y + 1 >= this->map_height) {
        return false;
    }

    // At the northernmost camera scroll (view_y = 8), corner screen Y is
    // (corner_y - 8) * 32 - (int8_t)height_map[corner].
    int32_t top_base = (y - 8) * 32;
    int32_t bot_base = top_base + 32;
    int32_t y00 = top_base - static_cast<int8_t>(this->height_map[PosYX(x, y).val]);
    int32_t y10 = top_base - static_cast<int8_t>(this->height_map[PosYX(x + 1, y).val]);
    int32_t y01 = bot_base - static_cast<int8_t>(this->height_map[PosYX(x, y + 1).val]);
    int32_t y11 = bot_base - static_cast<int8_t>(this->height_map[PosYX(x + 1, y + 1).val]);

    // Compare in 2x units at cell horizontal center to avoid integer rounding bias.
    int32_t top2 = y00 + y10;
    int32_t bot2 = y01 + y11;
    int32_t visible2 = bot2 - (std::max)(0, top2);
    return visible2 >= min_visible_px * 2;
}

// 5918b8 (client: 560d68)
void TerrainMap::FaceTarget(Unit* unit, Unit* target) {
    uint8_t facing = this->GetFacingTo(unit, target);
    this->SetFacing(unit, facing);
}

// 5918e2 (client: 560d92)
void TerrainMap::FacePosition(Unit* unit, PosYX yx) {
    uint8_t facing = this->GetFacingFor(unit, yx);
    this->SetFacing(unit, facing);
}

// 593aa4 (client: 562f54)
uint16_t TerrainMap::PeekNextStep(Unit* unit) {
    if (unit->coarse_path.empty()) {
        return 0;
    }
    PosYX tail = unit->coarse_path.front();
    uint8_t x = unit->position->GetX();
    uint8_t y = unit->position->GetY();
    if (this->ChebyshevDistance(PosYX(x, y), tail) == 1) {
        return tail.val;
    }
    return 0;
}

// 593b29 (client: 562fd9) - Chebyshev distance between two YX positions.
uint8_t TerrainMap::ChebyshevDistance(PosYX yx1, PosYX yx2) {
    uint8_t dx = abs(yx1.x - yx2.x);
    uint8_t dy = abs(yx1.y - yx2.y);
    return (std::max)(dx, dy);
}

// 58ab48 (client: 559ff8) - Serialize - serialize obstacle/cell state
void TerrainMap::Serialize(BinaryArchive& ar) {
    std::list<uint32_t> obstacle_diffs;

    if (ar.IsStoring()) {
        for (uint32_t yx = 0x807; yx < 0xEDEE; yx++) {
            uint8_t obstacle2 = this->DynamicObstacleAt(yx);
            if (obstacle2 > 0xF) {
                uint8_t obstacle = this->ObstacleAt(yx);
                uint32_t packed = (((yx << 8) + obstacle2) << 8) + obstacle;
                obstacle_diffs.push_back(packed);
            }
        }
        SerializePodList(ar, obstacle_diffs);
        ar.WriteCount(static_cast<uint32_t>(this->cell_states.size()));
        for (auto& kv : this->cell_states) {
            ar << kv.first;
            kv.second.Serialize(ar);
        }
        ar << g_Director->server->GetSavePtrId(this);
    }

    if (ar.IsLoading()) {
        SerializePodList(ar, obstacle_diffs);
        this->cell_states.clear();
        const uint32_t state_count = ar.ReadCount();
        for (uint32_t i = 0; i < state_count; ++i) {
            uint16_t yx = 0;
            CellState state;
            ar >> yx;
            state.Serialize(ar);
            this->cell_states[yx] = state;
        }

        uint32_t key = 0;
        ar >> key;
        g_Director->server->RegisterLoadedPtr(key, this);

        auto pos = obstacle_diffs.begin();
        while (pos != obstacle_diffs.end()) {
            uint32_t packed = *pos++;
            uint16_t yx = (uint16_t)(packed >> 16);
            this->DynamicObstacleAt(yx) = (uint8_t)(packed >> 8);
            this->ObstacleAt(yx) = (uint8_t)packed;
        }
    }
}

// post-load map relink helper: remaps stale on-disk pointers in
// each cell_states entry via g_Server's pointer remap table (RelinkPointers).
// 594125 (client: 5635d5) - Post-load map relink helper
void TerrainMap::RelinkAfterLoad() {
    auto pos = this->cell_states.begin();
    while (pos != this->cell_states.end()) {
        uint16_t key;
        CellState val;
        auto _cur_pos = pos++; key = _cur_pos->first; val = _cur_pos->second;
        val.RelinkPointers();
        this->cell_states[key] = val;
    }
}

// 5943d0 (client: 563880) - set building pointer in cell state at yx
int TerrainMap::SetCellBuilding(Building* building, uint16_t yx) {
    if (MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        if (this->scratch_cell_state.building != nullptr) {
            return 0;
        }
        this->scratch_cell_state.building = building;
        this->cell_states[yx] = this->scratch_cell_state;
        return 1;
    }

    this->SnapshotCellState(yx);
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return 0;
    }
    this->scratch_cell_state.building = building;
    this->cell_states[yx] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    return 1;
}

// 5945ef (client: 563a9f) - Remove building from map
int32_t TerrainMap::RemoveBuilding(Building* building) {
    int bit_index = 0;
    for (int row = 0; row < building->height; row++) {
        for (int col = 0; col < building->width; col++) {
            if (building->tiles_mask & (1u << bit_index)) {
                uint8_t x = building->position->GetX() + col;
                uint8_t y = building->position->GetY() + row;
                if (!this->ClearCellBuilding(building, PosYX(x, y))) {
                    return 0;
                }
            }
            bit_index++;
        }
    }
    return 1;
}

// 59451f (client: 5639cf) - Place building on the map
int32_t TerrainMap::PlaceBuilding(Building* building) {
    int bit_index = 0;
    for (int row = 0; row < building->height; row++) {
        for (int col = 0; col < building->width; col++) {
            if (building->tiles_mask & (1u << bit_index)) {
                uint8_t x = building->position->GetX() + col;
                uint8_t y = building->position->GetY() + row;
                if (!this->SetCellBuilding(building, PosYX(x, y).val)) {
                    return 0;
                }
            }
            bit_index++;
        }
    }
    return 1;
}

// 594eba (client: 56436a) - register area effect into cell state at yx
int TerrainMap::RegisterAreaEffectCell(AreaEffect* ae, uint16_t yx) {
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        this->SnapshotCellState(yx);
        if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
            return 0;
        }
    }
    uint8_t idx = ae->GetLayerIndex();
    this->scratch_cell_state.area_effects[idx] = ae;
    this->scratch_cell_state.effect_count = 0;
    for (int32_t i = 0; i < AreaEffect::LAYER_COUNT; i++) {
        if (this->scratch_cell_state.area_effects[i] != nullptr) {
            this->scratch_cell_state.effect_count++;
        }
    }
    this->cell_states[yx] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    return 1;
}

// 595073 (client: 564523) - remove area effect from cell state at yx
int TerrainMap::RemoveAreaEffectAt(AreaEffect* ae, uint16_t yx) {
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return 0;
    }
    uint8_t idx = ae->GetLayerIndex();
    if (this->scratch_cell_state.area_effects[idx] != ae) {
        return 0;
    }
    this->scratch_cell_state.area_effects[idx] = nullptr;
    this->scratch_cell_state.effect_count = 0;
    for (int32_t i = 0; i < AreaEffect::LAYER_COUNT; i++) {
        if (this->scratch_cell_state.area_effects[i] != nullptr) {
            this->scratch_cell_state.effect_count++;
        }
    }
    this->cell_states[yx] = this->scratch_cell_state;
    this->RefreshCellObstacles(yx);
    if (this->scratch_cell_state.IsEmpty()) {
        this->RestoreCellState(yx);
    }
    return 1;
}

// 59536c (client: 56481c) - Get pointer to area_effects[6] array at cell yx.
AreaEffect** TerrainMap::GetAreaEffectsAt(uint32_t yx) {
    uint16_t key = (uint16_t)yx;
    if (!this->ObstacleAt(key).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, key, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.area_effects.data();
}

// 5953cb (client: 56487b) - Check if area effect covers cell coord
AreaEffect* TerrainMap::AreaEffectCovers(AreaEffect* ae, uint16_t coord) {
    if (!this->ObstacleAt(coord).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, coord, this->scratch_cell_state)) {
        return nullptr;
    }
    uint8_t idx = ae->GetLayerIndex();
    return this->scratch_cell_state.area_effects[idx];
}

// 595438 (client: 5648e8) - Check if area effect can be applied at (x, y)
int TerrainMap::CanApplyAreaEffect(AreaEffect* ae, uint8_t x, uint8_t y) {
    return this->AreaEffectCovers(ae, PosYX(x, y).val) != nullptr;
}

// 595561 (client: 564a11) - smallest angular difference between two facing bytes.
uint8_t TerrainMap::FacingDiff(uint8_t a, uint8_t b) {
    uint8_t diff = std::abs(a - b);
    if (diff > 0x80) {
        diff = 0x100 - diff;
    }
    return diff;
}

// 5954ac (client: 56495c) - Teleport unit to (x, y)
bool TerrainMap::TeleportUnit(Unit* unit, uint8_t x, uint8_t y) {
    PosYX yx(x, y);
    if (!this->CanTraverseCell(unit, yx)) {
        return true;
    }
    int added = this->AddUnitToMap(unit);
    unit->position->SetCoords(x, y);
    if (unit->ai_state != nullptr && unit->ai_state->ai_state == 3) {
        unit->ai_state->ai_state = 0;
    }
    if (unit->eye != nullptr) {
        unit->eye->move_speed = 0;
        unit->eye->move_step_total = 0;
        unit->eye->move_step_index = 0;
    }
    bool placed = this->PlaceUnit(unit) != 0;
    unit->coarse_path.clear();
    unit->local_path.clear();
    bool is_ai = (unit->pOwner != nullptr && unit->pOwner->is_ai);
    if (is_ai) {
        // Preserve original home anchor (and guard/patrol order) for AI units so
        // teleporting doesn't make them forget where they came from after combat.
        // Scripted teleports (ScriptOP_0x1b) explicitly re-anchor via OrderGuardPosition.
        PosYX saved_anchor = (unit->ai_state != nullptr) ? unit->ai_state->anchor_pos : PosYX();
        int32_t saved_order = unit->order_state;
        this->world->ResetUnitToHold(unit);
        if (unit->ai_state != nullptr) {
            if (saved_anchor.val != 0) {
                unit->ai_state->anchor_pos = saved_anchor;
            }
            if (saved_order == Unit::ORDER_GUARD_POSITION || saved_order == Unit::ORDER_PATROL_STEP) {
                unit->order_state = saved_order;
            }
        }
    } else {
        // Stop non-AI units after teleporting so group move/attack-move orders
        // don't keep walking them back toward their pre-teleport destination.
        this->world->ResetUnitToIdle(unit);
        if (unit->ai_state != nullptr) {
            unit->ai_state->command_to = yx.val;
        }
        if (unit->eye != nullptr) {
            unit->eye->moving_to = 0;
            unit->eye->target_reached = 0;
            unit->eye->order_arrived = 0;
        }
        if (unit->group != nullptr && unit->group->order_state != nullptr) {
            uint8_t group_order = unit->group->order_state->order;
            if (group_order == GroupOrderState::ORDER_MOVE || group_order == GroupOrderState::ORDER_SWARM || group_order == GroupOrderState::ORDER_ATTACK_MOVE) {
                unit->group->order_state->order = GroupOrderState::ORDER_DEFAULT;
            }
        }
    }
    g_Director->net_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    return placed && added != 0;
}

// Shared by RelaxStaticMapToDynamicQueue/RelaxStaticMapToStaticQueue/RelaxDynamicMapToDynamicQueue/RelaxDynamicMapToStaticQueue.
// split from 597bb0 (client: 567000)
void TerrainMap::PropagateNeighborCost(uint16_t yx, uint8_t flag_byte, int32_t cond_flag, Obstacle* obstacle_map, uint16_t& queue_tail, uint16_t* queue) {
    static const int32_t offsets[8] = { -0x101, -0xFF, 0xFF, 0x101, -0x100, -1, 1, 0x100 };
    uint16_t source_cost = this->path_cost[yx];

    for (int32_t i = 0; i < 8; i++) {
        bool diagonal = i < 4;
        uint16_t neighbor = yx + offsets[i];

        if (obstacle_map[neighbor].TestBits(flag_byte)) {
            continue;
        }

        uint16_t new_cost;
        if (cond_flag != 0) {
            new_cost = source_cost + this->walk_cost_map[neighbor];
            if (diagonal) {
                new_cost += this->walk_cost_map[neighbor] / 2;
            }
        } else {
            new_cost = source_cost + (diagonal ? 3 : 2);
        }

        if (new_cost < this->path_cost[neighbor]) {
            this->path_cost[neighbor] = new_cost;
            if (queue_tail < 0x1000) {
                queue[queue_tail++] = neighbor;
            }
        }
    }
}

// 597bb0 (client: 567000) - Relax 8-neighbor path costs of yx against obstacle_map, queue into dynamic ring buffer
void TerrainMap::RelaxStaticMapToDynamicQueue(Unit* unit, uint16_t yx, uint8_t flag_byte, int32_t cond_flag) {
    this->PropagateNeighborCost(yx, flag_byte, cond_flag, this->obstacle_map, this->dynamic_queue_count, this->path_queue_dynamic);
}

// 5983d0 (client: 567820) - Relax 8-neighbor path costs of yx against obstacle_map, queue into static ring buffer
void TerrainMap::RelaxStaticMapToStaticQueue(Unit* unit, uint16_t yx, uint8_t flag_byte, int32_t cond_flag) {
    this->PropagateNeighborCost(yx, flag_byte, cond_flag, this->obstacle_map, this->static_queue_count, this->path_queue_static);
}

// 598bf0 (client: 568040) - Relax 8-neighbor path costs of yx against obstacle_map2, queue into dynamic ring buffer
void TerrainMap::RelaxDynamicMapToDynamicQueue(Unit* unit, uint16_t yx, uint8_t flag_byte, int32_t cond_flag) {
    this->PropagateNeighborCost(yx, flag_byte, cond_flag, this->obstacle_map2, this->dynamic_queue_count, this->path_queue_dynamic);
}

// 599410 (client: 568860) - Relax 8-neighbor path costs of yx against obstacle_map2, queue into static ring buffer
void TerrainMap::RelaxDynamicMapToStaticQueue(Unit* unit, uint16_t yx, uint8_t flag_byte, int32_t cond_flag) {
    this->PropagateNeighborCost(yx, flag_byte, cond_flag, this->obstacle_map2, this->static_queue_count, this->path_queue_static);
}

// 5882ae (client: 55775e) - pathfinding BFS from (cur_x, cur_y) to (x, y)
void TerrainMap::FindPathInternal(Unit* unit, uint8_t cur_x, uint8_t cur_y, uint8_t x, uint8_t y, int32_t flag, Unit* target) {
    ScopedPerfSample perf_path(flag != 0 ? PerfBucket::kPathCoarse : PerfBucket::kPathLocal);
    if (g_Director->server_config.astar_pathfinding) {
        this->FindPathInternalAStar(unit, cur_x, cur_y, x, y, flag, target);
        return;
    }
    PosYX dest(x, y);
    int32_t unit_size = unit->GetTokenSize();

    if (flag != 0) {
        unit->coarse_path.clear();
    } else {
        unit->local_path.clear();
    }

    if (cur_x == x && cur_y == y) {
        return;
    }

    const uint16_t distance = this->ChebyshevDistanceXY(cur_x, cur_y, x, y);

    // Seed the BFS work queue with the unit's current tile.
    this->static_queue_count = 0;
    this->dynamic_queue_count = 0;
    this->path_queue_scratch[0] = cur_x;
    this->path_queue_scratch[0x1000] = cur_y;
    this->static_queue_count = 1;

    uint16_t ring = 0;

    if (flag == 0) {
        this->MoveUnitBlockers(unit, unit->position->CompatGetYX(), 2);

        if (unit_size == 1) {
            this->path_queue_static[0] = PosYX(cur_x, cur_y);
            uint8_t flag_byte = unit->eye->path_mask;
            int32_t cond_flag = (unit->MovementType() == 1) ? 1 : 0;

            int32_t extra = distance >> 2;
            if (extra < this->dynamic_scan_ahead) {
                extra = this->dynamic_scan_ahead;
            }
            uint16_t ring_limit = distance + extra;

            int32_t cur_packed = PosYX(cur_x, cur_y).val;
            int32_t half_width = (ring_limit << 8) + ring_limit + 0x200;
            int32_t lo = cur_packed - half_width;
            if (lo < 0) {
                lo = 0;
            }
            int32_t hi = cur_packed + half_width;
            if ((uint32_t)hi >= 0x10000) {
                hi = 0x10000;
            }
            memset(this->path_cost + lo, 0xFF, (hi - lo) * 2);
            *this->GetCostGridAt(cur_x, cur_y) = 0;

            while (this->path_cost[dest.val] == 0xFFFF && this->static_queue_count != 0 && ring < ring_limit) {
                this->dynamic_queue_count = 0;
                for (int i = 0; i < this->static_queue_count; i++) {
                    this->RelaxDynamicMapToDynamicQueue(unit, this->path_queue_static[i], flag_byte, cond_flag);
                }
                this->static_queue_count = 0;
                for (int i = 0; i < this->dynamic_queue_count; i++) {
                    this->RelaxDynamicMapToStaticQueue(unit, this->path_queue_dynamic[i], flag_byte, cond_flag);
                }
                ring += 2;
            }
        } else {
            memset(this->path_cost, 0xFF, 0x20000);
            *this->GetCostGridAt(cur_x, cur_y) = 0;

            while (*this->GetCostGridAt(x, y) == 0xFFFF && this->static_queue_count != 0 && ring < distance + this->dynamic_scan_ahead) {
                this->dynamic_queue_count = 0;
                for (int i = 0; i < this->static_queue_count; i++) {
                    this->ExpandDynamicCostsToDynamicQueue(unit, this->path_queue_scratch[i], this->path_queue_scratch[0x1000 + i]);
                }
                this->static_queue_count = 0;
                for (int i = 0; i < this->dynamic_queue_count; i++) {
                    this->ExpandDynamicCostsToStaticQueue(unit, this->path_queue_scratch[0x2000 + i], this->path_queue_scratch[0x3000 + i]);
                }
                ring += 2;
            }
        }

        this->MoveUnitBlockers(unit, unit->position->CompatGetYX(), 1);
    } else if (unit_size == 1) {
        this->path_queue_static[0] = PosYX(cur_x, cur_y);
        uint8_t flag_byte = unit->eye->path_mask;
        int32_t cond_flag = (unit->MovementType() == 1) ? 1 : 0;

        int32_t extra = distance >> 2;
        if (extra < this->static_scan_ahead) {
            extra = this->static_scan_ahead;
        }
        int32_t ring_limit = distance + extra;

        if (unit->pOwner->is_ai == 0 && this->IsCellPassableStatic(unit, dest.val) != 0) {
            ring_limit = 1000;
            memset(this->path_cost, 0xFF, 0x20000);
            *this->GetCostGridAt(cur_x, cur_y) = 0;
        } else {
            int32_t cur_packed = PosYX(cur_x, cur_y).val;
            int32_t half_width = (ring_limit << 8) + ring_limit + 0x200;
            int32_t lo = cur_packed - half_width;
            if (lo < 0) {
                lo = 0;
            }
            int32_t hi = cur_packed + half_width;
            if ((uint32_t)hi >= 0x10000) {
                hi = 0x10000;
            }
            memset(this->path_cost + lo, 0xFF, (hi - lo) * 2);
            *this->GetCostGridAt(cur_x, cur_y) = 0;
        }

        while (this->path_cost[dest.val] == 0xFFFF && this->static_queue_count != 0 && (int32_t)ring < ring_limit) {
            this->dynamic_queue_count = 0;
            for (int i = 0; i < this->static_queue_count; i++) {
                this->RelaxStaticMapToDynamicQueue(unit, this->path_queue_static[i], flag_byte, cond_flag);
            }
            this->static_queue_count = 0;
            for (int i = 0; i < this->dynamic_queue_count; i++) {
                this->RelaxStaticMapToStaticQueue(unit, this->path_queue_dynamic[i], flag_byte, cond_flag);
            }
            ring += 2;
        }
    } else {
        memset(this->path_cost, 0xFF, 0x20000);
        *this->GetCostGridAt(cur_x, cur_y) = 0;

        while (*this->GetCostGridAt(x, y) == 0xFFFF && this->static_queue_count != 0 && ring < distance + this->static_scan_ahead) {
            this->dynamic_queue_count = 0;
            for (int i = 0; i < this->static_queue_count; i++) {
                this->ExpandStaticCostsToDynamicQueue(unit, this->path_queue_scratch[i], this->path_queue_scratch[0x1000 + i]);
            }
            this->static_queue_count = 0;
            for (int i = 0; i < this->dynamic_queue_count; i++) {
                this->ExpandStaticCostsToStaticQueue(unit, this->path_queue_scratch[0x2000 + i], this->path_queue_scratch[0x3000 + i]);
            }
            ring += 2;
        }
    }

    if (*this->GetCostGridAt(x, y) == 0xFFFF) {
        if (flag == 0) {
            uint16_t result_yx;
            if (target == nullptr) {
                result_yx = this->FindCheapestCellNear(unit, 0, dest.val, 8);
            } else {
                result_yx = this->PickAttackPosition(unit, target);
            }
            if (result_yx != 0) {
                PosYX result(result_yx);
                this->BuildLocalPath(unit, cur_x, cur_y, result.x, result.y);
            }
        } else {
            uint16_t step = this->FindCheapestCellNear(unit, 0, dest.val, (distance >> 2) + 4);
            Building* reached = this->GetBuildingAt(dest.val);
            if (reached == nullptr) {
                if (this->ChebyshevDistance(PosYX(step), dest) > 1) {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
                }
            } else {
                if (this->ChebyshevDistance(PosYX(step), dest) > 2) {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
                }
            }

            if (unit->group && unit->group->order_state && unit->ai_state && unit->group->order_state->order == GroupOrderState::ORDER_DEFEND && unit->ai_state->cast_action == UnitAiState::ACTION_CHASE_ATTACK) {
                int32_t size = unit->GetTokenSize();
                uint8_t range = this->BoxDistance(step, dest.val, size);
                if (this->world->UnitMaxRange(unit) < range) {
                    unit->ai_state->tick16 = g_Director->server->tick16;
                }
            }

            if (step == 0) {
                unit->coarse_path.clear();
            } else {
                this->BuildCoarsePath(unit, cur_x, cur_y, (uint8_t)step, (uint8_t)(step >> 8));
            }
        }
    } else if (flag == 0) {
        this->BuildLocalPath(unit, cur_x, cur_y, x, y);
    } else {
        this->BuildCoarsePath(unit, cur_x, cur_y, x, y);
    }
}

void TerrainMap::FindPathToBuilding(Unit* unit, Building* building) {
    ScopedPerfSample perf_path(PerfBucket::kPathBuilding);
    if (g_Director->server_config.astar_pathfinding) {
        this->FindPathToBuildingAStar(unit, building);
        return;
    }
    PosYX cur = unit->position->GetYX();
    int32_t unit_size = unit->GetTokenSize();

    unit->coarse_path.clear();

    if (building == nullptr || building->position == nullptr || building->IsAdjacent(cur)) {
        return;
    }

    PosYX origin = building->position->GetYX();
    int32_t min_x = (std::max)(static_cast<int32_t>(this->map_min_x), static_cast<int32_t>(origin.x) - 1);
    int32_t max_x = (std::min)(static_cast<int32_t>(this->map_max_x), static_cast<int32_t>(origin.x) + static_cast<int32_t>(building->width));
    int32_t min_y = (std::max)(static_cast<int32_t>(this->map_min_y), static_cast<int32_t>(origin.y) - 1);
    int32_t max_y = (std::min)(static_cast<int32_t>(this->map_max_y), static_cast<int32_t>(origin.y) + static_cast<int32_t>(building->height));

    PosYX candidates[64];
    bool candidate_free[64];
    int32_t candidate_count = 0;
    bool any_free_candidate = false;
    uint16_t min_dist = 0xFFFF;

    for (int32_t y = min_y; y <= max_y; y++) {
        for (int32_t x = min_x; x <= max_x; x++) {
            PosYX p(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
            if (this->IsCellPassableStatic(unit, p.val) != 0 && building->IsAdjacent(p)) {
                if (candidate_count < 64) {
                    bool is_free = this->IsCellPassableDynamicIgnoringSelf(unit, p.val) != 0;
                    candidates[candidate_count] = p;
                    candidate_free[candidate_count] = is_free;
                    candidate_count++;
                    uint16_t d = static_cast<uint16_t>(this->ChebyshevDistanceXY(cur.x, cur.y, p.x, p.y));
                    if (d < min_dist) {
                        min_dist = d;
                    }
                    if (is_free) {
                        any_free_candidate = true;
                    }
                }
            }
        }
    }

    if (candidate_count == 0) {
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
        return;
    }

    int32_t cond_flag = (unit->MovementType() == 1) ? 1 : 0;
    int32_t min_step_cost = (cond_flag != 0) ? (std::min)(this->walk_cost[5], this->walk_cost[10]) : 2;
    if (min_step_cost < 1) {
        min_step_cost = 1;
    }

    auto run_flood = [&](int32_t ring_limit, bool full_clear) -> bool {
        this->static_queue_count = 0;
        this->dynamic_queue_count = 0;
        this->path_queue_scratch[0] = cur.x;
        this->path_queue_scratch[0x1000] = cur.y;
        this->static_queue_count = 1;

        if (full_clear) {
            memset(this->path_cost, 0xFF, 0x20000);
        } else {
            int32_t cur_packed = cur.val;
            int32_t half_width = (ring_limit << 8) + ring_limit + 0x200;
            int32_t lo = cur_packed - half_width;
            if (lo < 0) {
                lo = 0;
            }
            int32_t hi = cur_packed + half_width;
            if (static_cast<uint32_t>(hi) >= 0x10000) {
                hi = 0x10000;
            }
            memset(this->path_cost + lo, 0xFF, (hi - lo) * 2);
        }
        *this->GetCostGridAt(cur.x, cur.y) = 0;

        uint16_t ring = 0;
        int32_t stop_ring = ring_limit;
        bool reached_any = false;

        if (unit_size == 1) {
            this->path_queue_static[0] = cur;
            uint8_t flag_byte = unit->eye->path_mask;

            while (this->static_queue_count != 0 && static_cast<int32_t>(ring) < stop_ring) {
                this->dynamic_queue_count = 0;
                for (int32_t i = 0; i < this->static_queue_count; i++) {
                    this->RelaxStaticMapToDynamicQueue(unit, this->path_queue_static[i], flag_byte, cond_flag);
                }
                this->static_queue_count = 0;
                for (int32_t i = 0; i < this->dynamic_queue_count; i++) {
                    this->RelaxStaticMapToStaticQueue(unit, this->path_queue_dynamic[i], flag_byte, cond_flag);
                }
                ring += 2;

                uint16_t best_target_cost = 0xFFFF;
                for (int32_t c = 0; c < candidate_count; c++) {
                    uint16_t cost = this->path_cost[candidates[c].val];
                    if (cost != 0xFFFF) {
                        reached_any = true;
                        if ((!any_free_candidate || candidate_free[c]) && cost < best_target_cost) {
                            best_target_cost = cost;
                        }
                    }
                }
                if (best_target_cost != 0xFFFF) {
                    int32_t max_useful_ring = (static_cast<int32_t>(best_target_cost) + min_step_cost - 1) / min_step_cost;
                    stop_ring = (std::min)(stop_ring, (std::min)(static_cast<int32_t>(ring) + 2, max_useful_ring));
                }
            }
        } else {
            while (this->static_queue_count != 0 && static_cast<int32_t>(ring) < stop_ring) {
                this->dynamic_queue_count = 0;
                for (int32_t i = 0; i < this->static_queue_count; i++) {
                    this->ExpandStaticCostsToDynamicQueue(unit, this->path_queue_scratch[i], this->path_queue_scratch[0x1000 + i]);
                }
                this->static_queue_count = 0;
                for (int32_t i = 0; i < this->dynamic_queue_count; i++) {
                    this->ExpandStaticCostsToStaticQueue(unit, this->path_queue_scratch[0x2000 + i], this->path_queue_scratch[0x3000 + i]);
                }
                ring += 2;

                uint16_t best_target_cost = 0xFFFF;
                for (int32_t c = 0; c < candidate_count; c++) {
                    uint16_t cost = this->path_cost[candidates[c].val];
                    if (cost != 0xFFFF) {
                        reached_any = true;
                        if ((!any_free_candidate || candidate_free[c]) && cost < best_target_cost) {
                            best_target_cost = cost;
                        }
                    }
                }
                if (best_target_cost != 0xFFFF) {
                    int32_t max_useful_ring = (static_cast<int32_t>(best_target_cost) + min_step_cost - 1) / min_step_cost;
                    stop_ring = (std::min)(stop_ring, (std::min)(static_cast<int32_t>(ring) + 2, max_useful_ring));
                }
            }
        }
        return reached_any;
    };

    int32_t extra = min_dist >> 2;
    if (extra < this->static_scan_ahead) {
        extra = this->static_scan_ahead;
    }
    int32_t bounded_limit = min_dist + extra;

    bool reached = run_flood(bounded_limit, unit_size != 1);
    if (!reached && unit->pOwner->is_ai == 0 && bounded_limit < 1000) {
        run_flood(1000, true);
    }

    uint16_t best_cost = 0xFFFF;
    PosYX best_yx(0);
    for (int32_t c = 0; c < candidate_count; c++) {
        uint16_t cost = this->path_cost[candidates[c].val];
        if (candidate_free[c] && cost < best_cost) {
            best_cost = cost;
            best_yx = candidates[c];
        }
    }
    if (best_cost == 0xFFFF) {
        for (int32_t c = 0; c < candidate_count; c++) {
            uint16_t cost = this->path_cost[candidates[c].val];
            if (cost < best_cost) {
                best_cost = cost;
                best_yx = candidates[c];
            }
        }
    }

    if (best_cost != 0xFFFF) {
        this->BuildCoarsePath(unit, cur.x, cur.y, best_yx.x, best_yx.y);
    } else {
        PosYX fallback_dest = building->NearestTileTo(cur);
        uint16_t step = this->FindCheapestCellNear(unit, 0, fallback_dest.val, (min_dist >> 2) + 4);
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
        if (step != 0) {
            this->BuildCoarsePath(unit, cur.x, cur.y, static_cast<uint8_t>(step), static_cast<uint8_t>(step >> 8));
        }
    }
}

static inline uint32_t Ctz32(uint32_t v) {
    return A2Ctz32(v);
}

static inline uint32_t OctileHeuristicToBox(
    int32_t x, int32_t y,
    int32_t min_x, int32_t min_y, int32_t max_x, int32_t max_y,
    uint32_t min_orth, uint32_t min_diag) {
    int32_t dx = 0;
    if (x < min_x) {
        dx = min_x - x;
    } else if (x > max_x) {
        dx = x - max_x;
    }
    int32_t dy = 0;
    if (y < min_y) {
        dy = min_y - y;
    } else if (y > max_y) {
        dy = y - max_y;
    }
    int32_t d_min = (dx < dy) ? dx : dy;
    int32_t d_max = (dx > dy) ? dx : dy;
    return static_cast<uint32_t>(d_min) * min_diag +
           static_cast<uint32_t>(d_max - d_min) * min_orth;
}

void AStarScratch::Reset() {
    std::memset(this->cells, 0, sizeof(this->cells));
    std::memset(this->non_empty, 0, sizeof(this->non_empty));
    for (uint32_t i = 0; i < kNumBuckets; i++) {
        this->buckets[i].clear();
    }
    this->open_stamp = 0;
    this->cur_f = 0;
    this->open_count = 0;
    this->min_walk_cost = 1;
}

void AStarScratch::BeginSearch(uint32_t start_f) {
    if (this->open_stamp >= 0xFFFCu) {
        for (int32_t i = 0; i < 65536; i++) {
            this->cells[i].stamp = 0;
        }
        this->open_stamp = 0;
    }
    this->open_stamp += 2;
    if (this->open_count > 0) {
        for (uint32_t w = 0; w < kMaskWords; w++) {
            uint32_t bits = this->non_empty[w];
            while (bits != 0) {
                uint32_t bit = Ctz32(bits);
                this->buckets[(w << 5) + bit].clear();
                bits &= bits - 1;
            }
            this->non_empty[w] = 0;
        }
        this->open_count = 0;
    }
    this->cur_f = start_f;
}

uint32_t AStarScratch::GetCost(uint16_t yx) const {
    return (this->cells[yx].stamp >= this->open_stamp) ? static_cast<uint32_t>(this->cells[yx].g_cost) : UINT32_MAX;
}

void AStarScratch::BucketPush(uint16_t yx, uint32_t f) {
    if (f < this->cur_f) {
        f = this->cur_f;
    } else if (f - this->cur_f >= kNumBuckets) {
        f = this->cur_f + kNumBuckets - 1;
    }
    uint32_t b = f & kBucketMask;
    std::vector<uint16_t>& vec = this->buckets[b];
    if (vec.empty()) {
        this->non_empty[b >> 5] |= (1u << (b & 31));
    }
    vec.push_back(yx);
    this->open_count++;
}

uint16_t AStarScratch::PopMin() {
    uint32_t b = this->cur_f & kBucketMask;
    if (this->buckets[b].empty()) {
        uint32_t w = b >> 5;
        uint32_t bit_off = b & 31;
        uint32_t masked = this->non_empty[w] & (~0u << bit_off);
        uint32_t next_b = 0;
        if (masked != 0) {
            next_b = (w << 5) + Ctz32(masked);
        } else {
            for (uint32_t step = 1; step <= kMaskWords; step++) {
                uint32_t nw = (w + step) & (kMaskWords - 1);
                if (this->non_empty[nw] != 0) {
                    next_b = (nw << 5) + Ctz32(this->non_empty[nw]);
                    break;
                }
            }
        }
        uint32_t delta = (next_b - b) & kBucketMask;
        this->cur_f += delta;
        b = next_b;
    }
    std::vector<uint16_t>& vec = this->buckets[b];
    uint16_t yx = vec.back();
    vec.pop_back();
    if (vec.empty()) {
        this->non_empty[b >> 5] &= ~(1u << (b & 31));
    }
    this->open_count--;
    return yx;
}

void TerrainMap::ReconstructAStarPath(PosYX start_yx, PosYX goal_yx, std::list<PosYX>& path) {
    path.clear();
    if (start_yx.val == goal_yx.val) {
        return;
    }
    uint16_t cur = goal_yx.val;
    uint16_t steps = 0;
    while (cur != start_yx.val) {
        steps++;
        if (steps > 1000) {
            path.clear();
            return;
        }
        path.push_front(PosYX(cur));
        cur = this->astar.cells[cur].parent;
    }
}

uint16_t TerrainMap::FindCheapestCellNearAStar(PosYX yx, uint32_t radius) const {
    uint32_t best_cost = UINT32_MAX;
    uint16_t best_yx = 0;
    int32_t max_ring = static_cast<int32_t>(radius & 0xFFFF);
    int32_t cx = yx.x;
    int32_t cy = yx.y;

    auto consider = [&](int32_t px, int32_t py) {
        if (static_cast<uint32_t>(px) >= static_cast<uint32_t>(this->map_width) ||
            static_cast<uint32_t>(py) >= static_cast<uint32_t>(this->map_height)) {
            return;
        }
        uint16_t pos = PosYX(static_cast<uint8_t>(px), static_cast<uint8_t>(py)).val;
        uint32_t cost = this->astar.GetCost(pos);
        if (cost < best_cost) {
            best_cost = cost;
            best_yx = pos;
        }
    };

    for (int32_t ring = 1; ring < max_ring; ring++) {
        for (int32_t offset = -ring; offset <= ring; offset++) {
            consider(cx + offset, cy + ring);
            consider(cx + offset, cy - ring);
            consider(cx + ring, cy + offset);
            consider(cx - ring, cy + offset);
        }
        if (best_cost < UINT32_MAX) {
            break;
        }
    }

    return (best_cost == UINT32_MAX) ? 0 : best_yx;
}

uint16_t TerrainMap::PickAttackPositionAStar(Unit* unit, Unit* target) {
    int32_t box_max_x = target->position->GetX() + target->GetTokenSize();
    int32_t box_max_y = target->position->GetY() + target->GetTokenSize();
    int32_t box_min_x = target->position->GetX() - unit->GetTokenSize();
    int32_t box_min_y = target->position->GetY() - unit->GetTokenSize();

    uint8_t direction = this->ClassifyDirection16(target, unit);
    int32_t quadrant = (((direction + 2) & 0xC) >> 2) + 4; // 4..7

    float dx = static_cast<float>(static_cast<int32_t>(target->GetRightXx()) - static_cast<int32_t>(unit->GetRightXx()));
    float dy = static_cast<float>(static_cast<int32_t>(target->GetBottomYy()) - static_cast<int32_t>(unit->GetBottomYy()));

    float slope;
    int32_t intercept;
    if (quadrant & 1) {
        if (dx == 0.0f) {
            dx = 1.0f;
        }
        slope = dy / dx;
        intercept = static_cast<int32_t>(target->GetBottomYy() - target->GetRightXx() * slope);
    } else {
        if (dy == 0.0f) {
            dy = 1.0f;
        }
        slope = dx / dy;
        intercept = static_cast<int32_t>(target->GetRightXx() - target->GetBottomYy() * slope);
    }

    uint32_t best_cost = UINT32_MAX;
    uint16_t best_x = 0;
    uint16_t best_y = 0;
    int32_t attempts = 0;

    while (best_cost == UINT32_MAX && attempts < 8) {
        attempts++;

        int32_t seed_x = 0;
        int32_t seed_y = 0;
        int32_t edge;
        switch (quadrant) {
        case 4:
            edge = (box_min_y << 8) + 0x80;
            seed_x = static_cast<int32_t>(edge * slope + intercept) >> 8;
            seed_y = box_min_y;
            break;
        case 5:
            edge = (box_max_x << 8) + 0x80;
            seed_x = box_max_x;
            seed_y = static_cast<int32_t>(edge * slope + intercept) >> 8;
            break;
        case 6:
            edge = (box_max_y << 8) + 0x80;
            seed_x = static_cast<int32_t>(edge * slope + intercept) >> 8;
            seed_y = box_max_y;
            break;
        case 7:
            edge = (box_min_x << 8) + 0x80;
            seed_x = box_min_x;
            seed_y = static_cast<int32_t>(edge * slope + intercept) >> 8;
            break;
        }

        int32_t dir_a = quadrant;
        int32_t dir_b = quadrant;
        int32_t x_a = seed_x;
        int32_t y_a = seed_y;
        int32_t x_b = seed_x;
        int32_t y_b = seed_y;

        int32_t perimeter_len = (box_max_x - box_min_x) + (box_max_y - box_min_y) + 1;

        for (int32_t step = 0; step < perimeter_len; step++) {
            if (static_cast<uint32_t>(x_a) < static_cast<uint32_t>(this->map_width) &&
                static_cast<uint32_t>(y_a) < static_cast<uint32_t>(this->map_height)) {
                uint32_t cost_a = this->astar.GetCost(PosYX(static_cast<uint8_t>(x_a), static_cast<uint8_t>(y_a)).val);
                if (cost_a < best_cost) {
                    best_cost = cost_a;
                    best_x = static_cast<uint16_t>(x_a);
                    best_y = static_cast<uint16_t>(y_a);
                }
            }

            if (static_cast<uint32_t>(x_b) < static_cast<uint32_t>(this->map_width) &&
                static_cast<uint32_t>(y_b) < static_cast<uint32_t>(this->map_height)) {
                uint32_t cost_b = this->astar.GetCost(PosYX(static_cast<uint8_t>(x_b), static_cast<uint8_t>(y_b)).val);
                if (cost_b < best_cost) {
                    best_cost = cost_b;
                    best_x = static_cast<uint16_t>(x_b);
                    best_y = static_cast<uint16_t>(y_b);
                }
            }

            switch (dir_a % 4) {
            case 0: if (x_a == box_max_x) { dir_a++; } break;
            case 1: if (y_a == box_max_y) { dir_a++; } break;
            case 2: if (x_a == box_min_x) { dir_a++; } break;
            case 3: if (y_a == box_min_y) { dir_a++; } break;
            }

            switch (dir_b % 4) {
            case 0: if (x_b == box_min_x) { dir_b--; } break;
            case 1: if (y_b == box_min_y) { dir_b--; } break;
            case 2: if (x_b == box_max_x) { dir_b--; } break;
            case 3: if (y_b == box_max_y) { dir_b--; } break;
            }

            x_a += this->line_walk_delta[dir_a][0];
            y_a += this->line_walk_delta[dir_a][1];
            x_b -= this->line_walk_delta[dir_b][0];
            y_b -= this->line_walk_delta[dir_b][1];

            if (step > 100) {
                break;
            }
        }

        box_min_x--;
        box_min_y--;
        box_max_x++;
        box_max_y++;
    }

    if (best_cost == UINT32_MAX) {
        return 0;
    }
    return PosYX(static_cast<uint8_t>(best_x), static_cast<uint8_t>(best_y)).val;
}

void TerrainMap::FindPathInternalAStar(Unit* unit, uint8_t cur_x, uint8_t cur_y, uint8_t x, uint8_t y, int32_t flag, Unit* target) {
    const PosYX start(cur_x, cur_y);
    const PosYX dest(x, y);
    const int32_t unit_size = unit->GetTokenSize();

    if (flag != 0) {
        unit->coarse_path.clear();
    } else {
        unit->local_path.clear();
    }

    if (cur_x == x && cur_y == y) {
        return;
    }

    const uint16_t distance = static_cast<uint16_t>(this->ChebyshevDistanceXY(cur_x, cur_y, x, y));
    const uint8_t flag_byte = unit->eye->path_mask;
    const int32_t cond_flag = (unit->MovementType() == 1) ? 1 : 0;
    const uint32_t min_orth = (cond_flag != 0) ? this->astar.min_walk_cost : 2u;
    const uint32_t min_diag = (cond_flag != 0) ? (min_orth + (min_orth >> 1)) : 3u;
    Obstacle* obs_grid = (flag == 0) ? this->obstacle_map2 : this->obstacle_map;

    if (flag == 0) {
        this->MoveUnitBlockers(unit, unit->position->CompatGetYX(), 2);
    }

    int32_t step_limit = 0;
    if (flag == 0) {
        if (unit_size == 1) {
            int32_t extra = distance >> 2;
            if (extra < this->dynamic_scan_ahead) {
                extra = this->dynamic_scan_ahead;
            }
            step_limit = distance + extra;
        } else {
            step_limit = distance + this->dynamic_scan_ahead;
        }
    } else if (unit_size == 1) {
        int32_t extra = distance >> 2;
        if (extra < this->static_scan_ahead) {
            extra = this->static_scan_ahead;
        }
        step_limit = distance + extra;
        if (unit->pOwner != nullptr && unit->pOwner->is_ai == 0 && this->IsCellPassableStatic(unit, dest.val) != 0) {
            step_limit = 1000;
        }
    } else {
        step_limit = distance + this->static_scan_ahead;
    }
    step_limit = (step_limit + 1) & ~1;

    auto is_passable = [&](uint16_t cell_yx) -> bool {
        if (unit_size == 1) {
            return !obs_grid[cell_yx].TestBits(flag_byte);
        }
        if (flag == 0) {
            return this->IsCellPassableDynamic(unit, cell_yx) != 0;
        }
        return this->IsCellPassableStatic(unit, cell_yx) != 0;
    };

    const bool exact_dest_goal = is_passable(dest.val);
    uint16_t multi_goals[64];
    int32_t multi_goal_count = 0;
    int32_t goal_min_x = dest.x;
    int32_t goal_max_x = dest.x;
    int32_t goal_min_y = dest.y;
    int32_t goal_max_y = dest.y;

    auto mark_goal_cell = [&](int32_t gx, int32_t gy) {
        if (static_cast<uint32_t>(gx) >= static_cast<uint32_t>(this->map_width) ||
            static_cast<uint32_t>(gy) >= static_cast<uint32_t>(this->map_height)) {
            return;
        }
        uint16_t gyx = PosYX(static_cast<uint8_t>(gx), static_cast<uint8_t>(gy)).val;
        if (!is_passable(gyx)) {
            return;
        }
        for (int32_t k = 0; k < multi_goal_count; k++) {
            if (multi_goals[k] == gyx) {
                return;
            }
        }
        if (multi_goal_count < 64) {
            multi_goals[multi_goal_count] = gyx;
            if (multi_goal_count == 0) {
                goal_min_x = gx;
                goal_max_x = gx;
                goal_min_y = gy;
                goal_max_y = gy;
            } else {
                if (gx < goal_min_x) { goal_min_x = gx; }
                if (gx > goal_max_x) { goal_max_x = gx; }
                if (gy < goal_min_y) { goal_min_y = gy; }
                if (gy > goal_max_y) { goal_max_y = gy; }
            }
            multi_goal_count++;
        }
    };

    if (!exact_dest_goal) {
        if (flag == 0 && target != nullptr && target->position != nullptr) {
            int32_t tx = target->position->GetX();
            int32_t ty = target->position->GetY();
            int32_t tsz = target->GetTokenSize();
            if (dest.x >= tx && dest.x < tx + tsz && dest.y >= ty && dest.y < ty + tsz) {
                int32_t bmin_x = tx - unit_size;
                int32_t bmax_x = tx + tsz;
                int32_t bmin_y = ty - unit_size;
                int32_t bmax_y = ty + tsz;
                for (int32_t gx = bmin_x; gx <= bmax_x; gx++) {
                    mark_goal_cell(gx, bmin_y);
                    mark_goal_cell(gx, bmax_y);
                }
                for (int32_t gy = bmin_y + 1; gy < bmax_y; gy++) {
                    mark_goal_cell(bmin_x, gy);
                    mark_goal_cell(bmax_x, gy);
                }
            }
        } else {
            int32_t max_probe_ring = (flag == 0) ? 1 : (std::min)(4, static_cast<int32_t>((distance >> 2) + 3));
            for (int32_t ring = 1; ring <= max_probe_ring; ring++) {
                for (int32_t offset = -ring; offset <= ring; offset++) {
                    mark_goal_cell(static_cast<int32_t>(dest.x) + offset, static_cast<int32_t>(dest.y) + ring);
                    mark_goal_cell(static_cast<int32_t>(dest.x) + offset, static_cast<int32_t>(dest.y) - ring);
                    mark_goal_cell(static_cast<int32_t>(dest.x) + ring, static_cast<int32_t>(dest.y) + offset);
                    mark_goal_cell(static_cast<int32_t>(dest.x) - ring, static_cast<int32_t>(dest.y) + offset);
                }
                if (multi_goal_count > 0) {
                    break;
                }
            }
        }
    }

    const bool has_multi_goal = (multi_goal_count > 0);
    static const int8_t kDx[8] = { -1, 1, -1, 1, 0, -1, 1, 0 };
    static const int8_t kDy[8] = { -1, -1, 1, 1, -1, 0, 0, 1 };

    uint32_t start_h = OctileHeuristicToBox(start.x, start.y, goal_min_x, goal_min_y, goal_max_x, goal_max_y, min_orth, min_diag);
    this->astar.BeginSearch(start_h);
    const uint16_t open_s = this->astar.open_stamp;
    const uint16_t closed_s = open_s + 1;

    AStarCell& start_cell = this->astar.cells[start.val];
    start_cell.stamp = open_s;
    start_cell.g_cost = 0;
    start_cell.parent = start.val;
    start_cell.depth = 0;
    this->astar.BucketPush(start.val, start_h);

    bool found_goal = false;
    PosYX found_yx(0);
    const uint32_t map_w = static_cast<uint32_t>(this->map_width);
    const uint32_t map_h = static_cast<uint32_t>(this->map_height);

    while (this->astar.open_count > 0) {
        uint16_t u = this->astar.PopMin();
        AStarCell& u_cell = this->astar.cells[u];
        if (u_cell.stamp == closed_s) {
            continue;
        }
        u_cell.stamp = closed_s;

        int32_t cx = u & 0xFF;
        int32_t cy = u >> 8;

        if (exact_dest_goal) {
            if (u == dest.val) {
                found_goal = true;
                found_yx = PosYX(u);
                break;
            }
        } else if (has_multi_goal) {
            if (cx >= goal_min_x && cx <= goal_max_x && cy >= goal_min_y && cy <= goal_max_y) {
                for (int32_t k = 0; k < multi_goal_count; k++) {
                    if (multi_goals[k] == u) {
                        found_goal = true;
                        found_yx = PosYX(u);
                        break;
                    }
                }
                if (found_goal) {
                    break;
                }
            }
        }

        uint16_t cur_depth = u_cell.depth;
        if (static_cast<int32_t>(cur_depth) >= step_limit) {
            continue;
        }

        uint32_t cur_g = u_cell.g_cost;
        uint16_t next_depth = cur_depth + 1;

        for (int32_t i = 0; i < 8; i++) {
            int32_t nx = cx + kDx[i];
            int32_t ny = cy + kDy[i];
            if (static_cast<uint32_t>(nx) >= map_w || static_cast<uint32_t>(ny) >= map_h) {
                continue;
            }

            uint16_t nb = static_cast<uint16_t>((ny << 8) | nx);
            if (!is_passable(nb)) {
                continue;
            }

            AStarCell& nb_cell = this->astar.cells[nb];
            uint16_t nb_stamp = nb_cell.stamp;
            if (nb_stamp == closed_s) {
                continue;
            }

            bool diagonal = (i < 4);
            uint32_t step_cost;
            if (cond_flag != 0) {
                uint32_t wc = this->walk_cost_map[nb];
                if (wc == 0) {
                    wc = 1;
                }
                step_cost = diagonal ? (wc + (wc >> 1)) : wc;
            } else {
                step_cost = diagonal ? 3u : 2u;
            }

            uint32_t new_g = cur_g + step_cost;
            if (new_g > 0xFFFEu) {
                new_g = 0xFFFEu;
            }
            if (nb_stamp < open_s || new_g < nb_cell.g_cost) {
                nb_cell.stamp = open_s;
                nb_cell.g_cost = static_cast<uint16_t>(new_g);
                nb_cell.parent = u;
                nb_cell.depth = next_depth;
                uint32_t nh = OctileHeuristicToBox(nx, ny, goal_min_x, goal_min_y, goal_max_x, goal_max_y, min_orth, min_diag);
                this->astar.BucketPush(nb, new_g + nh);
            }
        }
    }

    if (flag == 0) {
        this->MoveUnitBlockers(unit, unit->position->CompatGetYX(), 1);
    }

    if (exact_dest_goal && found_goal) {
        if (flag == 0) {
            this->ReconstructAStarPath(start, dest, unit->local_path);
        } else {
            this->ReconstructAStarPath(start, dest, unit->coarse_path);
        }
    } else if (flag == 0) {
        uint16_t result_yx = 0;
        if (has_multi_goal && found_goal) {
            result_yx = found_yx.val;
        } else if (target == nullptr) {
            result_yx = this->FindCheapestCellNearAStar(dest, 8);
        } else {
            result_yx = this->PickAttackPositionAStar(unit, target);
        }
        if (result_yx != 0) {
            this->ReconstructAStarPath(start, PosYX(result_yx), unit->local_path);
        }
    } else {
        uint16_t step = (has_multi_goal && found_goal)
            ? found_yx.val
            : this->FindCheapestCellNearAStar(dest, (distance >> 2) + 4);
        Building* reached = this->GetBuildingAt(dest.val);
        if (reached == nullptr) {
            if (this->ChebyshevDistance(PosYX(step), dest) > 1) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
            }
        } else {
            if (this->ChebyshevDistance(PosYX(step), dest) > 2) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
            }
        }

        if (unit->group != nullptr && unit->group->order_state != nullptr && unit->ai_state != nullptr &&
            unit->group->order_state->order == GroupOrderState::ORDER_DEFEND && unit->ai_state->cast_action == UnitAiState::ACTION_CHASE_ATTACK) {
            int32_t size = unit->GetTokenSize();
            uint8_t range = this->BoxDistance(step, dest.val, size);
            if (this->world->UnitMaxRange(unit) < range) {
                unit->ai_state->tick16 = g_Director->server->tick16;
            }
        }

        if (step == 0) {
            unit->coarse_path.clear();
        } else {
            this->ReconstructAStarPath(start, PosYX(step), unit->coarse_path);
        }
    }
}

void TerrainMap::FindPathToBuildingAStar(Unit* unit, Building* building) {
    const PosYX cur = unit->position->GetYX();
    const int32_t unit_size = unit->GetTokenSize();

    unit->coarse_path.clear();

    if (building == nullptr || building->position == nullptr || building->IsAdjacent(cur)) {
        return;
    }

    PosYX origin = building->position->GetYX();
    int32_t min_x = (std::max)(static_cast<int32_t>(this->map_min_x), static_cast<int32_t>(origin.x) - 1);
    int32_t max_x = (std::min)(static_cast<int32_t>(this->map_max_x), static_cast<int32_t>(origin.x) + static_cast<int32_t>(building->width));
    int32_t min_y = (std::max)(static_cast<int32_t>(this->map_min_y), static_cast<int32_t>(origin.y) - 1);
    int32_t max_y = (std::min)(static_cast<int32_t>(this->map_max_y), static_cast<int32_t>(origin.y) + static_cast<int32_t>(building->height));

    uint16_t candidates[64];
    bool candidate_free[64];
    int32_t candidate_count = 0;
    bool any_free_candidate = false;
    uint16_t min_dist = 0xFFFF;
    int32_t cand_min_x = 255;
    int32_t cand_max_x = 0;
    int32_t cand_min_y = 255;
    int32_t cand_max_y = 0;

    for (int32_t y = min_y; y <= max_y; y++) {
        for (int32_t x = min_x; x <= max_x; x++) {
            PosYX p(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
            if (this->IsCellPassableStatic(unit, p.val) != 0 && building->IsAdjacent(p)) {
                if (candidate_count < 64) {
                    bool is_free = this->IsCellPassableDynamicIgnoringSelf(unit, p.val) != 0;
                    candidates[candidate_count] = p.val;
                    candidate_free[candidate_count] = is_free;
                    candidate_count++;
                    uint16_t d = static_cast<uint16_t>(this->ChebyshevDistanceXY(cur.x, cur.y, p.x, p.y));
                    if (d < min_dist) {
                        min_dist = d;
                    }
                    if (is_free) {
                        any_free_candidate = true;
                    }
                    if (x < cand_min_x) { cand_min_x = x; }
                    if (x > cand_max_x) { cand_max_x = x; }
                    if (y < cand_min_y) { cand_min_y = y; }
                    if (y > cand_max_y) { cand_max_y = y; }
                }
            }
        }
    }

    if (candidate_count == 0) {
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
        return;
    }

    const uint8_t flag_byte = unit->eye->path_mask;
    const int32_t cond_flag = (unit->MovementType() == 1) ? 1 : 0;
    const uint32_t min_orth = (cond_flag != 0) ? this->astar.min_walk_cost : 2u;
    const uint32_t min_diag = (cond_flag != 0) ? (min_orth + (min_orth >> 1)) : 3u;

    int32_t extra = min_dist >> 2;
    if (extra < this->static_scan_ahead) {
        extra = this->static_scan_ahead;
    }
    int32_t bounded_limit = (min_dist + extra + 1) & ~1;
    int32_t step_limit = (unit->pOwner != nullptr && unit->pOwner->is_ai == 0) ? (std::max)(bounded_limit, 1000) : bounded_limit;
    uint32_t max_free_detour = (std::max)(256u, min_orth * static_cast<uint32_t>(2 * (building->width + building->height) + 24));

    static const int8_t kDx[8] = { -1, 1, -1, 1, 0, -1, 1, 0 };
    static const int8_t kDy[8] = { -1, -1, 1, 1, -1, 0, 0, 1 };

    uint32_t start_h = OctileHeuristicToBox(cur.x, cur.y, cand_min_x, cand_min_y, cand_max_x, cand_max_y, min_orth, min_diag);
    this->astar.BeginSearch(start_h);
    const uint16_t open_s = this->astar.open_stamp;
    const uint16_t closed_s = open_s + 1;

    AStarCell& start_cell = this->astar.cells[cur.val];
    start_cell.stamp = open_s;
    start_cell.g_cost = 0;
    start_cell.parent = cur.val;
    start_cell.depth = 0;
    this->astar.BucketPush(cur.val, start_h);

    uint32_t best_free_g = UINT32_MAX;
    PosYX best_free_yx(0);
    uint32_t best_occupied_g = UINT32_MAX;
    PosYX best_occupied_yx(0);

    const uint32_t map_w = static_cast<uint32_t>(this->map_width);
    const uint32_t map_h = static_cast<uint32_t>(this->map_height);

    while (this->astar.open_count > 0) {
        uint16_t u = this->astar.PopMin();
        AStarCell& u_cell = this->astar.cells[u];
        if (u_cell.stamp == closed_s) {
            continue;
        }
        if (best_occupied_g != UINT32_MAX && this->astar.cur_f > best_occupied_g + max_free_detour) {
            break;
        }
        u_cell.stamp = closed_s;

        uint32_t cur_g = u_cell.g_cost;
        int32_t cx = u & 0xFF;
        int32_t cy = u >> 8;

        if (cx >= cand_min_x && cx <= cand_max_x && cy >= cand_min_y && cy <= cand_max_y) {
            bool stop_now = false;
            for (int32_t c = 0; c < candidate_count; c++) {
                if (candidates[c] == u) {
                    if (candidate_free[c]) {
                        best_free_g = cur_g;
                        best_free_yx = PosYX(u);
                        stop_now = true;
                    } else if (!any_free_candidate) {
                        best_occupied_g = cur_g;
                        best_occupied_yx = PosYX(u);
                        stop_now = true;
                    } else if (best_occupied_g == UINT32_MAX) {
                        best_occupied_g = cur_g;
                        best_occupied_yx = PosYX(u);
                    }
                    break;
                }
            }
            if (stop_now) {
                break;
            }
        }

        uint16_t cur_depth = u_cell.depth;
        if (static_cast<int32_t>(cur_depth) >= step_limit) {
            continue;
        }

        uint16_t next_depth = cur_depth + 1;

        for (int32_t i = 0; i < 8; i++) {
            int32_t nx = cx + kDx[i];
            int32_t ny = cy + kDy[i];
            if (static_cast<uint32_t>(nx) >= map_w || static_cast<uint32_t>(ny) >= map_h) {
                continue;
            }

            uint16_t nb = static_cast<uint16_t>((ny << 8) | nx);
            if (unit_size == 1) {
                if (this->obstacle_map[nb].TestBits(flag_byte)) {
                    continue;
                }
            } else if (this->IsCellPassableStatic(unit, nb) == 0) {
                continue;
            }

            AStarCell& nb_cell = this->astar.cells[nb];
            uint16_t nb_stamp = nb_cell.stamp;
            if (nb_stamp == closed_s) {
                continue;
            }

            bool diagonal = (i < 4);
            uint32_t step_cost;
            if (cond_flag != 0) {
                uint32_t wc = this->walk_cost_map[nb];
                if (wc == 0) {
                    wc = 1;
                }
                step_cost = diagonal ? (wc + (wc >> 1)) : wc;
            } else {
                step_cost = diagonal ? 3u : 2u;
            }

            uint32_t new_g = cur_g + step_cost;
            if (new_g > 0xFFFEu) {
                new_g = 0xFFFEu;
            }
            if (nb_stamp < open_s || new_g < nb_cell.g_cost) {
                nb_cell.stamp = open_s;
                nb_cell.g_cost = static_cast<uint16_t>(new_g);
                nb_cell.parent = u;
                nb_cell.depth = next_depth;
                uint32_t nh = OctileHeuristicToBox(nx, ny, cand_min_x, cand_min_y, cand_max_x, cand_max_y, min_orth, min_diag);
                this->astar.BucketPush(nb, new_g + nh);
            }
        }
    }

    if (best_free_g != UINT32_MAX) {
        this->ReconstructAStarPath(cur, best_free_yx, unit->coarse_path);
    } else if (best_occupied_g != UINT32_MAX) {
        this->ReconstructAStarPath(cur, best_occupied_yx, unit->coarse_path);
    } else {
        PosYX fallback_dest = building->NearestTileTo(cur);
        uint16_t step = this->FindCheapestCellNearAStar(fallback_dest, (min_dist >> 2) + 4);
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_UNREACHABLE, 0, unit->pOwner);
        if (step != 0) {
            this->ReconstructAStarPath(cur, PosYX(step), unit->coarse_path);
        }
    }
}

// Shared by ExpandStaticCostsToDynamicQueue/ExpandStaticCostsToStaticQueue/ExpandDynamicCostsToStaticQueue/ExpandDynamicCostsToDynamicQueue: recomputes movement cost to each
// of the 9 neighbor cells (including self) around (x,y) in the path_cost cost grid,
// gated by the given passability check, and enqueues improved cells into the given queue.
// split from 597290 (client: 5666e0)
void TerrainMap::ExpandCostGridNeighbors(Unit* unit, uint8_t x, uint8_t y, PassableCheckFn passable, uint8_t* out_x, uint8_t* out_y, uint16_t& out_count) {
    for (int8_t dx = -1; dx <= 1; dx++) {
        for (int8_t dy = -1; dy <= 1; dy++) {
            uint8_t nx = x + dx;
            uint8_t ny = y + dy;
            if (!(this->*passable)(unit, PosYX(nx, ny).val)) {
                continue;
            }

            uint16_t cost;
            if (dx == 0 || dy == 0) {
                if (unit->MovementType() == 1) {
                    cost = *this->GetCostGridAt(x, y) + *this->GetWalkCostMapAt(nx, ny);
                } else {
                    cost = *this->GetCostGridAt(x, y) + 2;
                }
            } else {
                if (unit->MovementType() == 1) {
                    uint8_t walk_cost = *this->GetWalkCostMapAt(nx, ny);
                    cost = *this->GetCostGridAt(x, y) + walk_cost + (walk_cost / 2);
                } else {
                    cost = *this->GetCostGridAt(x, y) + 3;
                }
            }

            if (cost < *this->GetCostGridAt(nx, ny)) {
                *this->GetCostGridAt(nx, ny) = cost;
                if (out_count < 0x1000) {
                    out_x[out_count] = nx;
                    out_y[out_count] = ny;
                    out_count++;
                }
            }
        }
    }
}

// expands the static-path cost grid from (x,y) using IsCellPassableStatic as the passability
// check, queueing improved neighbors into queue2 (path_queue_scratch[0x2000/0x3000], dynamic_queue_count).
// 597290 (client: 5666e0) - Expand path_cost cost grid from (x,y), gated by IsCellPassableStatic, queueing improved cells into queue2
void TerrainMap::ExpandStaticCostsToDynamicQueue(Unit* unit, uint8_t x, uint8_t y) {
    this->ExpandCostGridNeighbors(unit, x, y, &TerrainMap::IsCellPassableStatic, this->path_queue_scratch + 0x2000, this->path_queue_scratch + 0x3000, this->dynamic_queue_count);
}

// expands the static-path cost grid from (x,y) using IsCellPassableStatic as the passability
// check, queueing improved neighbors into queue1 (path_queue_scratch[0/0x1000], static_queue_count).
// 5974b0 (client: 566900) - Expand path_cost cost grid from (x,y), gated by IsCellPassableStatic, queueing improved cells into queue1
void TerrainMap::ExpandStaticCostsToStaticQueue(Unit* unit, uint8_t x, uint8_t y) {
    this->ExpandCostGridNeighbors(unit, x, y, &TerrainMap::IsCellPassableStatic, this->path_queue_scratch, this->path_queue_scratch + 0x1000, this->static_queue_count);
}

// expands the dynamic-path cost grid from (x,y) using IsCellPassableDynamic as the passability
// check, queueing improved neighbors into queue2 (path_queue_scratch[0x2000/0x3000], dynamic_queue_count).
// 5976d0 (client: 566b20) - Expand path_cost cost grid from (x,y), gated by IsCellPassableDynamic, queueing improved cells into queue2
void TerrainMap::ExpandDynamicCostsToDynamicQueue(Unit* unit, uint8_t x, uint8_t y) {
    this->ExpandCostGridNeighbors(unit, x, y, &TerrainMap::IsCellPassableDynamic, this->path_queue_scratch + 0x2000, this->path_queue_scratch + 0x3000, this->dynamic_queue_count);
}

// expands the dynamic-path cost grid from (x,y) using IsCellPassableDynamic as the passability
// check, queueing improved neighbors into queue1 (path_queue_scratch[0/0x1000], static_queue_count).
// 597990 (client: 566de0) - Expand path_cost cost grid from (x,y), gated by IsCellPassableDynamic, queueing improved cells into queue1
void TerrainMap::ExpandDynamicCostsToStaticQueue(Unit* unit, uint8_t x, uint8_t y) {
    this->ExpandCostGridNeighbors(unit, x, y, &TerrainMap::IsCellPassableDynamic, this->path_queue_scratch, this->path_queue_scratch + 0x1000, this->static_queue_count);
}

// Shared by BuildCoarsePath/BuildLocalPath: walks backward from (x,y) toward (cur_x,cur_y) through the
// path_cost cost grid, picking the cheapest neighbor at each step (its cost weighted by
// walk_cost_map at the current work position), appending each visited cell to `path`. On
// success (reached (cur_x,cur_y) within 1000 steps) drops the initial (x,y) entry from the
// front of `path`; on failure (gave up) clears `path` entirely.
// split from 5890cc (client: 55857c)
void TerrainMap::WalkCostPath(Unit* unit, uint8_t cur_x, uint8_t cur_y, uint8_t x, uint8_t y, std::list<PosYX>& path) {
    path.push_front(PosYX(x, y));

    uint8_t wx = x;
    uint8_t wy = y;
    int8_t best_dx = 0;
    int8_t best_dy = 0;
    uint16_t attempts = 0;

    while (wx != cur_x || wy != cur_y) {
        uint16_t best_cost = 0xFFFF;
        attempts++;
        if (attempts > 1000) {
            path.clear();
            return;
        }

        for (int8_t dx = -1; dx <= 1; dx++) {
            for (int8_t dy = -1; dy <= 1; dy++) {
                int32_t nx = (int32_t)wx + dx;
                int32_t ny = (int32_t)wy + dy;
                if (nx < 8 || nx > this->map_width + 8 || ny < 8 || ny > this->map_height + 8) {
                    continue;
                }

                uint16_t cost = *this->GetCostGridAt((uint8_t)nx, (uint8_t)ny);
                if (cost == 0xFFFF) {
                    continue;
                }

                if (dx == 0 || dy == 0) {
                    if (unit->MovementType() == 1) {
                        cost += *this->GetWalkCostMapAt(wx, wy);
                    } else {
                        cost += 2;
                    }
                    if (cost <= best_cost) {
                        best_cost = cost;
                        best_dx = dx;
                        best_dy = dy;
                    }
                } else {
                    if (unit->MovementType() == 1) {
                        uint8_t wc = *this->GetWalkCostMapAt(wx, wy);
                        cost += wc + (wc / 2);
                    } else {
                        cost += 3;
                    }
                    if (cost < best_cost) {
                        best_cost = cost;
                        best_dx = dx;
                        best_dy = dy;
                    }
                }
            }
        }

        wx += best_dx;
        wy += best_dy;
        path.push_front(PosYX(wx, wy));
    }

    path.pop_front();
}

// 5890cc (client: 55857c) - Builds unit->coarse_path with a cost-grid-guided path from (x,y) back to (cur_x,cur_y)
void TerrainMap::BuildCoarsePath(Unit* unit, uint8_t cur_x, uint8_t cur_y, uint8_t x, uint8_t y) {
    this->WalkCostPath(unit, cur_x, cur_y, x, y, unit->coarse_path);
}

// builds unit->local_path with a cost-grid-guided path from (x,y) back to (cur_x,cur_y).
// Similar to BuildCoarsePath, but uses list2 instead of list1.
// 5893c6 (client: 558876) - Builds unit->local_path with a cost-grid-guided path from (x,y) back to (cur_x,cur_y)
void TerrainMap::BuildLocalPath(Unit* unit, uint8_t cur_x, uint8_t cur_y, uint8_t x, uint8_t y) {
    this->WalkCostPath(unit, cur_x, cur_y, x, y, unit->local_path);
}

// split from 592831 (client: 561ce1) - Classifies 16-way direction/octant from target toward unit. `this` is unused.
uint8_t TerrainMap::ClassifyDirection16(Unit* target, Unit* unit) {
    int32_t dx = unit->GetRightXx() - target->GetRightXx();
    int32_t dy = unit->GetBottomYy() - target->GetBottomYy();
    return this->ClassifyDirection16(dx, dy);
}

// find the lowest-cost cell in an expanding box around target, walking along the box
// perimeter starting from where the unit->target line of sight crosses it.
// 592a48 (client: 561ef8)
uint16_t TerrainMap::PickAttackPosition(Unit* unit, Unit* target) {
    int32_t box_max_x = target->position->GetX() + target->GetTokenSize();
    int32_t box_max_y = target->position->GetY() + target->GetTokenSize();
    int32_t box_min_x = target->position->GetX() - unit->GetTokenSize();
    int32_t box_min_y = target->position->GetY() - unit->GetTokenSize();

    uint8_t direction = this->ClassifyDirection16(target, unit);
    int32_t quadrant = (((direction + 2) & 0xC) >> 2) + 4; // 4..7
    
    float dx = (int32_t)target->GetRightXx() - unit->GetRightXx();
    float dy = (int32_t)target->GetBottomYy() - unit->GetBottomYy();

    float slope;
    int32_t intercept;
    if (quadrant & 1) {
        // Quadrants 5,7: line expressed as Y = slope*X + intercept.
        if (dx == 0.0f) {
            dx = 1.0f;
        }
        slope = dy / dx;
        intercept = target->GetBottomYy() - target->GetRightXx() * slope;
    } else {
        // Quadrants 4,6: line expressed as X = slope*Y + intercept.
        slope = dx / dy;
        intercept = target->GetRightXx() - target->GetBottomYy() * slope;
    }

    uint16_t best_cost = 0xFFFF;
    uint16_t best_x = 0;
    uint16_t best_y = 0;
    int32_t attempts = 0;

    while (best_cost == 0xFFFF && attempts < 8) {
        attempts++;

        // Find where the line crosses the current box edge facing `quadrant`; that's the shared
        // starting point for the two perimeter-walking cursors below.
        uint16_t seed_x, seed_y;
        int32_t edge;
        switch (quadrant) {
        case 4:
            edge = (box_min_y << 8) + 0x80;
            seed_x = ((int)(edge * slope + intercept)) >> 8;
            seed_y = box_min_y;
            break;
        case 5:
            edge = (box_max_x << 8) + 0x80;
            seed_x = box_max_x;
            seed_y = ((int)(edge * slope + intercept)) >> 8;
            break;
        case 6:
            edge = (box_max_y << 8) + 0x80;
            seed_x = ((int)(edge * slope + intercept)) >> 8;
            seed_y = box_max_y;
            break;
        case 7:
            edge = (box_min_x << 8) + 0x80;
            seed_x = box_min_x;
            seed_y = ((int)(edge * slope + intercept)) >> 8;
            break;
        }

        // Two cursors walk the box perimeter from the seed point in opposite directions,
        // meeting roughly halfway around, checking the map cost at every cell visited.
        int32_t dir_a = quadrant;
        int32_t dir_b = quadrant;
        uint16_t x_a = seed_x, y_a = seed_y;
        uint16_t x_b = seed_x, y_b = seed_y;

        int32_t perimeter_len = (box_max_x - box_min_x) + (box_max_y - box_min_y) + 1;

        for (int32_t step = 0; step < perimeter_len; step++) {
            uint16_t cost_a = *this->GetCostGridAt((uint8_t)x_a, (uint8_t)y_a);
            if (cost_a < best_cost) {
                best_cost = cost_a;
                best_x = x_a;
                best_y = y_a;
            }

            uint16_t cost_b = *this->GetCostGridAt((uint8_t)x_b, (uint8_t)y_b);
            if (cost_b < best_cost) {
                best_cost = cost_b;
                best_x = x_b;
                best_y = y_b;
            }

            switch (dir_a % 4) {
            case 0: if (x_a == box_max_x) { dir_a++; } break;
            case 1: if (y_a == box_max_y) { dir_a++; } break;
            case 2: if (x_a == box_min_x) { dir_a++; } break;
            case 3: if (y_a == box_min_y) { dir_a++; } break;
            }

            switch (dir_b % 4) {
            case 0: if (x_b == box_min_x) { dir_b--; } break;
            case 1: if (y_b == box_min_y) { dir_b--; } break;
            case 2: if (x_b == box_max_x) { dir_b--; } break;
            case 3: if (y_b == box_max_y) { dir_b--; } break;
            }

            x_a += this->line_walk_delta[dir_a][0];
            y_a += this->line_walk_delta[dir_a][1];
            x_b -= this->line_walk_delta[dir_b][0];
            y_b -= this->line_walk_delta[dir_b][1];

            if (step > 100) {
                break;
            }
        }

        // Grow the search box and try again if nothing was found yet.
        box_min_x--;
        box_min_y--;
        box_max_x++;
        box_max_y++;
    }

    if (best_cost == 0xFFFF) {
        return 0;
    }
    return PosYX((uint8_t)best_x, (uint8_t)best_y).val;
}

// search outward ring by ring (up to `radius` rings) from `yx` for the cell with the
// lowest path_cost cost-grid value. Returns 0 if none found within range.
// 593134 (client: 5625e4)
int16_t TerrainMap::FindCheapestCellNear(Unit* unit, int32_t zero, uint16_t yx, uint32_t radius) {
    uint16_t best_cost = 0xFFFF;
    uint16_t best_yx = 0;

    for (int32_t ring = 1; ring < (int32_t)(radius & 0xFFFF); ring++) {
        for (int32_t offset = -ring; offset < ring + 1; offset++) {
            uint16_t pos = yx + (ring << 8) + offset;
            if (this->path_cost[pos] < best_cost) {
                best_cost = this->path_cost[pos];
                best_yx = pos;
            }

            pos = yx - (ring << 8) + offset;
            if (this->path_cost[pos] < best_cost) {
                best_cost = this->path_cost[pos];
                best_yx = pos;
            }

            pos = yx + (offset << 8) + ring;
            if (this->path_cost[pos] < best_cost) {
                best_cost = this->path_cost[pos];
                best_yx = pos;
            }

            pos = yx + (offset << 8) - ring;
            if (this->path_cost[pos] < best_cost) {
                best_cost = this->path_cost[pos];
                best_yx = pos;
            }
        }
        if (best_cost < 0xFFFF) {
            break;
        }
    }

    return best_cost == 0xFFFF ? 0 : (int16_t)best_yx;
}

// 5936d2 (client: 562b82) - Project a point `range` tiles away from unit along the line from packed_yyxx through the unit, clamped to the map with an 8-tile border.
int16_t TerrainMap::ClampPosToMap(Unit* unit, uint32_t packed_yyxx, uint8_t range) {
    uint16_t target_xx = packed_yyxx & 0xFFFF;
    uint16_t target_yy = packed_yyxx >> 16;
    uint16_t unit_xx = unit->position->GetXx();
    uint16_t unit_yy = unit->position->GetYy();

    int32_t dxx = unit_xx - target_xx;
    int32_t dyy = unit_yy - target_yy;
    if (dxx == 0) {
        dxx = 1;
    }
    if (dyy == 0) {
        dyy = 1;
    }

    int32_t out_x;
    int32_t out_y;
    if (abs(dxx) > abs(dyy)) {
        float slope = (float)dyy / (float)dxx;
        float intercept = (float)unit_yy - (float)unit_xx * slope;
        if (dxx > 0) {
            out_x = unit_xx + (range << 8);
        } else {
            out_x = unit_xx - (range << 8);
        }
        out_y = (int32_t)((float)out_x * slope + intercept);
    } else {
        float slope = (float)dxx / (float)dyy;
        float intercept = (float)unit_xx - (float)unit_yy * slope;
        if (dyy > 0) {
            out_y = unit_yy + (range << 8);
        } else {
            out_y = unit_yy - (range << 8);
        }
        out_x = (int32_t)((float)out_y * slope + intercept);
    }

    out_x >>= 8;
    out_y >>= 8;

    if (out_x < 8) {
        out_x = 8;
    }
    if (out_x > this->GetWidth() - 9) {
        out_x = this->GetWidth() - 9;
    }
    if (out_y < 8) {
        out_y = 8;
    }
    if (out_y > this->GetHeight() - 9) {
        out_y = this->GetHeight() - 9;
    }

    return PosYX((uint8_t)out_x, (uint8_t)out_y).val;
}

// 59a6f0 (client: 5699e0) - Get pointer into walk_cost_map for (x,y) - get pointer into walk_cost_map for (x, y)
uint8_t* TerrainMap::GetWalkCostMapAt(uint8_t x, uint8_t y) {
    return &this->WalkCostAt(PosYX(x, y));
}

// 59a670 (client: 569960) - Get pointer into path_cost cost grid for (x,y) - get pointer into path_cost cost grid for (x, y)
uint16_t* TerrainMap::GetCostGridAt(uint8_t x, uint8_t y) {
    return &this->path_cost[PosYX(x, y).val];
}

// 5946bf (client: 563b6f) - get building at (x, y); callers use the result as Unit*
Unit* TerrainMap::GetBuildingUnitAt(uint8_t x, uint8_t y) {
    return (Unit*)this->GetBuildingAt(PosYX(x, y).val);
}

// 594768 (client: 563c18) - set bit 0x10 in both obstacle maps at (x, y)
void TerrainMap::BlockCell(uint8_t x, uint8_t y) {
    PosYX yx(x, y);
    this->ObstacleAt(yx).SetBits(obstacle_flag::dynamic_block);
    this->DynamicObstacleAt(yx).SetBits(obstacle_flag::dynamic_block);
}

// 594e65 (client: 564315) - register area effect at (x, y)
void TerrainMap::RegisterAreaEffectAt(AreaEffect* ae, uint8_t x, uint8_t y) {
    this->RegisterAreaEffectCell(ae, PosYX(x, y).val);
}

// 59501e (client: 5644ce) - remove area effect from (x, y)
void TerrainMap::PlaceAreaEffectAt(AreaEffect* ae, uint8_t x, uint8_t y) {
    this->RemoveAreaEffectAt(ae, PosYX(x, y).val);
}

// 594709 (client: 563bb9)
Building* TerrainMap::GetBuildingAt(uint16_t yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return nullptr;
    }
    if (!MapLookup(this->cell_states, yx, this->scratch_cell_state)) {
        return nullptr;
    }
    return this->scratch_cell_state.building;
}

// 58bfa3 (client: 55b453) - Chebyshev distance between two (x,y) points. - Chebyshev distance between two (x, y) points
int32_t TerrainMap::ChebyshevDistanceXY(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2) {
    return (std::max)(abs(x1 - x2), abs(y1 - y2));
}

// 593c9a (client: 56314a) - Returns unit's speed, overridden by group_sub->speed_override if nonzero. `this` is unused.
int32_t TerrainMap::GetEffectiveSpeed(Unit* unit) {
    uint8_t override_speed = unit->group->order_state->speed_override;
    if (override_speed != 0) {
        return override_speed;
    }
    if (unit->speed < 1) {
        return 1;
    }
    return unit->speed;
}

// 594c87 (client: 564137) - Walk cost at yx, adjusted for area effects when the cell is occupied.
uint8_t TerrainMap::GetWalkCost(uint16_t yx) {
    if (!this->ObstacleAt(yx).TestBits(obstacle_flag::cell_state)) {
        return this->WalkCostAt(yx);
    }

    CellState cell;
    if (!MapLookup(this->cell_states, yx, cell)) {
        return this->WalkCostAt(yx);
    }

    if (cell.effect_count == 0) {
        return this->WalkCostAt(yx);
    }

    for (int i = 0; i < 6; ++i) {
        // In vanilla, they do `if (FUN_0059a050())`, but this function always returned true.
        this->WalkCostAt(yx) >>= 2;
        break;
    }

    return this->WalkCostAt(yx);
}

// 593cd5 (client: 563185) - Computes movement step magnitude/heading toward yx.
int32_t TerrainMap::CalcMoveStep(Unit* unit, uint16_t yx, uint8_t val) {
    uint8_t dir = (val + 0x10) >> 5;
    uint16_t yx2 = yx + this->neighbor_yx[dir];

    int32_t speed;
    if (unit->MovementType() == 1) {
        int8_t height_delta = this->height_map[yx] - this->height_map[yx2];
        if (abs(height_delta) > 32) {
            height_delta = (height_delta < 0) ? -32 : 32;
        }

        speed = this->GetEffectiveSpeed(unit) * this->speed_multiplier;
        if (height_delta < 0) {
            speed -= speed * abs(height_delta) >> 6;
        } else {
            speed += speed * height_delta >> 6;
        }

        uint8_t walk_cost1 = this->GetWalkCost(yx);
        uint8_t walk_cost2 = this->GetWalkCost(yx2);
        // The sum is truncated to a byte before it is halved (593e33 / 593e39 SHR AL,1).
        uint8_t avg_walk_cost = (uint8_t)(walk_cost1 + walk_cost2) >> 1;
        if (avg_walk_cost == 0) {
            avg_walk_cost = 8;
        }
        speed /= avg_walk_cost;
    } else {
        speed = this->GetEffectiveSpeed(unit);
    }

    int8_t dir_dx = this->neighbor_dx[dir];
    int8_t dir_dy = this->neighbor_dy[dir];

    // Keep abs(move_dx/move_dy) >= 2 so move_step_total <= 128 and never
    // overflows the uint8_t segments field in UNIT_MOVE (256 -> 0 drops the step).
    int32_t min_speed = (dir_dx * dir_dy != 0) ? 3 : 2;
    if (speed < min_speed) {
        speed = min_speed;
    }
    if (speed > 63) {
        speed = 63;
    }

    unit->eye->move_speed = (uint16_t)speed;
    unit->eye->move_dir = (uint16_t)dir;

    if (dir_dx * dir_dy != 0) {
        unit->eye->move_dx = (int8_t)((double)(speed * dir_dx) * 0.707);
        unit->eye->move_dy = (int8_t)((double)(speed * dir_dy) * 0.707);
    } else {
        unit->eye->move_dx = speed * dir_dx;
        unit->eye->move_dy = speed * dir_dy;
    }

    int8_t abs_component;
    if (unit->eye->move_dx == 0) {
        abs_component = abs(unit->eye->move_dy);
    } else {
        abs_component = abs(unit->eye->move_dx);
    }
    if (abs_component == 0) {
        abs_component = 1;
    }

    unit->eye->move_step_total = (uint16_t)(256 / abs_component);
    if (256 % abs_component != 0) {
        unit->eye->move_step_total += 1;
    }

    return speed;
}

// 596f80 (client: 566430) - checks whether unit can occupy the size x size box of cells at yx, per obstacle_map
int32_t TerrainMap::IsCellPassableStatic(Unit* unit, uint16_t yx) {
    int8_t size = unit->GetTokenSize();
    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < size; j++) {
            if (this->ObstacleAt(PosYX(yx + PosYX(i, j).val)).TestBits(unit->eye->path_mask)) {
                return 0;
            }
        }
    }
    return 1;
}

// 5978f0 (client: 566d40) - Passability check used by ExpandDynamicCostsToDynamicQueue/ExpandDynamicCostsToStaticQueue - Passability check used by ExpandDynamicCostsToDynamicQueue/ExpandDynamicCostsToStaticQueue; same as IsCellPassableStatic but against obstacle_map2
int32_t TerrainMap::IsCellPassableDynamic(Unit* unit, uint16_t yx) {
    int8_t size = unit->GetTokenSize();
    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < size; j++) {
            if (this->DynamicObstacleAt(PosYX(yx + PosYX(i, j).val)).TestBits(unit->eye->path_mask)) {
                return 0;
            }
        }
    }
    return 1;
}

int32_t TerrainMap::IsCellPassableDynamicIgnoringSelf(Unit* unit, uint16_t yx) {
    int8_t size = unit->GetTokenSize();
    bool is_flying = (unit->GetMovementType() & 0xff) == 3;
    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < size; j++) {
            PosYX cell(yx + PosYX(i, j).val);
            if (!this->DynamicObstacleAt(cell).TestBits(unit->eye->path_mask)) {
                continue;
            }
            if (this->ObstacleAt(cell).TestBits(unit->eye->path_mask)) {
                return 0;
            }
            CellState cs;
            if (!MapLookup(this->cell_states, cell.val, cs)) {
                return 0;
            }
            Unit* blocker = is_flying ? cs.dynamic_blocker : cs.static_blocker;
            if (blocker != unit) {
                return 0;
            }
        }
    }
    return 1;
}

// classifies direction/octant (0-7, shifted << 5) from unit's position toward yx.
// If yx is exactly at the unit's current position, keeps the unit's current eye angle instead.
// 58a158 (client: 559608) - Classifies direction/octant from unit's position toward yx.
int32_t TerrainMap::ClassifyDirection8(Unit* unit, uint16_t yx) {
    PosYX target(yx);
    int32_t dxx = (target.x << 8) + 0x80 - unit->position->GetXx();
    int32_t dyy = (target.y << 8) + 0x80 - unit->position->GetYy();

    uint8_t dir = unit->eye->facing;
    if (dxx > 0) {
        if (dyy > 0) {
            dir = 3;
        } else if (dyy == 0) {
            dir = 2;
        } else {
            dir = 1;
        }
    } else if (dxx < 0) {
        if (dyy > 0) {
            dir = 5;
        } else if (dyy == 0) {
            dir = 6;
        } else {
            dir = 7;
        }
    } else {
        if (dyy > 0) {
            dir = 4;
        } else if (dyy < 0) {
            dir = 0;
        }
    }

    return dir << 5;
}

// 591a96 (client: 560f46) - Chebyshev-like distance between yx1 and yx2 for a unit of a given size.
uint8_t TerrainMap::BoxDistance(uint16_t yx1, uint16_t yx2, int32_t size) {
    PosYX p1(yx1);
    PosYX p2(yx2);

    int32_t dx;
    if (p1.x < p2.x) {
        dx = (std::max)(0, (p2.x - p1.x) - size + 1);
    } else {
        dx = p1.x - p2.x;
    }

    int32_t dy;
    if (p1.y < p2.y) {
        dy = (std::max)(0, (p2.y - p1.y) - size + 1);
    } else {
        dy = p1.y - p2.y;
    }

    return (std::max)(dx, dy);
}

#ifdef A2CLIENT
// 4a952b (client: 4ad552)
void Scenario::UpdateTerrainShading(int32_t x, int32_t y, uint32_t w, uint32_t h) {
    this->inv_sun_angle = g_DeltaCLR.sun_angle;
    this->abrightness = (uint8_t)g_DeltaCLR.brightness;
    this->contrast = (uint8_t)g_DeltaCLR.contrast;

    if ((w | h) == 0) {
        w = this->width - 2;
        h = this->height - 2;
    }

    const double mid = static_cast<double>(this->abrightness + this->contrast / 2 + 32);
    ComputeTerrainShading(
        this->width,
        this->height,
        reinterpret_cast<const int8_t*>(this->map_heights),
        this->overlay_map,
        x,
        y,
        static_cast<int32_t>(x + w),
        static_cast<int32_t>(y + h),
        this->inv_sun_angle,
        mid,
        static_cast<double>(this->contrast),
        94.0,
        94.0);
}

// 4a7b79 (client: 4abba9)
double Scenario::GetRenderSunAngle() {
    double result;
    if (this->inv_sun_angle >= 0.0 || this->inv_sun_angle <= -0.05) {
        if (this->inv_sun_angle <= 0.0 || this->inv_sun_angle >= 0.05) {
            result = this->inv_sun_angle / 1.5;
        } else {
            result = 0.05;
        }
    } else {
        result = -0.05;
    }
    return result;
}

// 41ef60 (client: 4202a0)
int32_t Scenario::IsInShadedBounds(int32_t x, int32_t y) {
    if (x < 7 || y < 7 || this->width - 7 <= x || this->height - 7 <= y) {
        return 0;
    }
    return 1;
}

// 4a9468 (client: 4ad48f)
Scenario::~Scenario() {
    if (this->landscape != nullptr) {
        free(this->landscape);
    }
    if (this->map_heights != nullptr) {
        free(this->map_heights);
    }
    if (this->object_map != nullptr) {
        free(this->object_map);
    }
    if (this->overlay_map != nullptr) {
        free(this->overlay_map);
    }
}

// 4a7a50 (client: 4aba80)
Scenario::Scenario() {
    this->landscape = nullptr;
    this->map_heights = nullptr;
    this->object_map = nullptr;
    this->overlay_map = nullptr;
}

// 4a7bec (client: 4abc1c)
Scenario::Scenario(const char* fname) {
    MainWindow* mwnd = GetMainWindow();

    // Remote network clients (HAT/frontend connection, no local server) must
    // not show map-file units at their authored positions before the server
    // sends visibility updates. Park them at (0,0); the server will send the
    // real position when a unit becomes visible.
    const bool park_hidden_units = (mwnd->sessionMode == SESSION_SINGLEPLAYER && g_Director->server == nullptr);

    MapAlm* alm = new MapAlm(fname);

    this->width = alm->map_width;
    this->height = alm->map_height;
    this->inv_sun_angle = alm->inv_sun_angle;
    this->daytime_minutes = alm->day_time_minutes;
    this->abrightness = (uint8_t)alm->a_brightness;
    this->contrast = (uint8_t)alm->contrast;
    this->terrain_tile_mask = LandscapeTile::CLIENT_TERRAIN_MASK;

    this->landscape = (uint16_t*)malloc(this->width * this->height * 2);
    if (alm->landscape != nullptr) {
        memcpy(this->landscape, alm->landscape, this->width * this->height * 2);
    } else {
        memset(this->landscape, 0, this->width * this->height * 2);
    }

    this->map_heights = (int8_t*)malloc(this->width * this->height);
    this->object_map = (uint8_t*)malloc(this->width * this->height);
    memset(this->object_map, 0, this->width * this->height);
    if (alm->map_heights != nullptr) {
        memcpy(this->map_heights, alm->map_heights, this->width * this->height);
    } else {
        memset(this->map_heights, 0, this->width * this->height);
    }
    if (alm->map_objects != nullptr && this->width > 0x10) {
        for (int32_t i = 8; i < this->height - 4; i++) {
            memcpy(this->object_map + i * this->width + 8, alm->map_objects + i * this->width + 8, this->width - 0x10);
        }
    }

    this->overlay_map = (uint8_t*)malloc(this->width * this->height);
    memset(this->overlay_map, 0, this->width * this->height);

    for (MapBuildingData* bld : alm->map_buildings) {

        CGameObject* structure;
        if ((int16_t)bld->type_id == Building::TYPE_BRIDGE_VERT) {
            structure = new CVerticalWoodenBridge((int16_t)bld->bridge_width, (int16_t)bld->bridge_height);
        } else if ((int16_t)bld->type_id == Building::TYPE_BRIDGE_HORIZ) {
            structure = new CHorisontalWoodenBridge((int16_t)bld->bridge_width, (int16_t)bld->bridge_height);
        } else {
            structure = new CStructure();
        }

        structure->unit_id = (uint16_t)(bld->building_id + 0x6000);
        mwnd->vis_map_context->objects[structure->unit_id] = structure;
        structure->typeId = (int16_t)bld->type_id;
        structure->x_pos = ((int16_t)bld->x << 8) + 0x80;
        structure->y_pos = ((int16_t)bld->y << 8) + 0x80;
        structure->z_pos = 0;

        structure->map_player = mwnd->vis_map_context->map_players[0];
        for (int32_t j = 1; j < IntSize(mwnd->vis_map_context->map_players); j++) {
            MapPlayerData* player = mwnd->vis_map_context->map_players[j];
            if (player != nullptr && (int16_t)bld->player_id == player->token_id) {
                structure->map_player = player;
            }
        }

        BuildingInfo& binfo = GetGameDataRes().buildings[(int16_t)bld->type_id];
        structure->scan_range = (int16_t)(binfo.values[2] << 8);
        structure->hp_max = (int16_t)binfo.values[3];
        structure->hp = structure->hp_max;
        if (structure->hp_max == 0) {
            structure->hp_max = 1000;
            structure->hp = 1000;
        }
        if (bld->health == 0) {
            structure->hp = 0;
        }
        structure->render_x = structure->x_pos;
        structure->render_y = structure->y_pos;
#ifdef A2CLIENT
        structure->tileX = structure->render_x >> 8;
        structure->tileY = structure->render_y >> 8;
#endif
    }

    for (MapUnitData* unit_data : alm->units_datas) {

        Unit* temp_unit = nullptr;
        CUnit* unit = nullptr;
        bool is_human = (unit_data->flags1 & MapUnitData::FLAG_IS_HUMAN) != 0;
#ifdef A2CLIENT
        int32_t monster_idx = GetGameDataRes().FindMonsterByServerId(unit_data->server_id);
        int32_t human_idx = GetGameDataRes().FindHumanByServerId(unit_data->server_id);
        if (is_human && human_idx == 0 && monster_idx != 0) {
            is_human = false;
            std::string msg;
            msg = StrFormat("WARNING! Unit %d (server_id=%d) is reset to a monster.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (!is_human && monster_idx == 0 && human_idx != 0) {
            is_human = true;
            std::string msg;
            msg = StrFormat("WARNING! Unit %d (server_id=%d) is reset to a human.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (monster_idx == 0 && human_idx == 0) {
            std::string msg;
            msg = StrFormat("WARNING! : Unknown unit %d (server_id=%d) during scenario loading, skipping.",
                       unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
            continue;
        }
#endif
        if (!is_human) {
            temp_unit = new Unit();
            temp_unit->itemDataID = (int16_t)GetGameDataRes().FindMonsterByServerId(unit_data->server_id);
            temp_unit->monster_info = &GetGameDataRes().monsters[(uint16_t)temp_unit->itemDataID];
            temp_unit->ApplyMonsterInfo(temp_unit->monster_info->Values());
            if ((IntSize(temp_unit->monster_info->values) - 1) > 0x36) {
                temp_unit->server_id = (uint16_t)temp_unit->monster_info->values[0x37];
            }
            if (mwnd->sessionMode == SESSION_LOCAL_BATTLE && g_Director->server != nullptr && g_Director->server->difficulty != DIFFICULTY_NORMAL) {
                if (g_Director->server->difficulty == DIFFICULTY_EASY) {
                    temp_unit->hp_max = temp_unit->hp_max / 2.0;
                    temp_unit->hp = temp_unit->hp_max;
                } else {
                    temp_unit->hit_values.attack += 50;
                    temp_unit->protections.defense += 50;
                    temp_unit->hp_max = temp_unit->hp_max * 1.5;
                    temp_unit->hp = temp_unit->hp_max;
                }
            }
            if (0 < unit_data->max_hp) {
                temp_unit->hp_max = unit_data->max_hp;
            }
            if (unit_data->hp != -1) {
                temp_unit->hp = unit_data->hp;
            }
            UnitVFXInfo* vfx = g_VFX_info[unit_data->type_id];
            if (vfx->z == 0) {
                unit = new CUnit();
            } else {
                unit = new CAirUnit();
            }
        } else {
            Human* human = new Human();
            temp_unit = human;
            human->itemDataID = (int16_t)GetGameDataRes().FindHumanByServerId(unit_data->server_id);
            human->monster_info = (MonsterInfo*)&GetGameDataRes().humans[(uint16_t)human->itemDataID];
            human->ApplyHumanInfo(human->monster_info->ValuesAs<HumanInfoData>());
            if ((IntSize(human->monster_info->values) - 1) > 0x17) {
                human->server_id = (uint16_t)human->monster_info->values[0x18];
            }
            if (human->server_id > 10000) {
                human->server_id = (uint16_t)(human->server_id / 10 % 1000);
            }
            if (human->monster_info->values[0x12] != 0) {
                human->face |= 0x80;
            }
            human->RecalcExperienceFromSkills();
            human->RecalcStats();
            if (unit_data->max_hp != -1 && unit_data->max_hp == unit_data->hp) {
                unit_data->hp = -1;
                unit_data->max_hp = -1;
            }
            if (0 < unit_data->max_hp) {
                human->hp_max = unit_data->max_hp;
            }
            if (unit_data->hp != -1) {
                human->hp = unit_data->hp;
            }
            if (0 < human->mp_max) {
                human->unit_attrs |= Unit::ATTR_MAGE;
            }
            for (int32_t j = 0; j < 10; j++) {
                HumanInfo* info = &GetGameDataRes().humans[(uint16_t)human->itemDataID];
                std::string& item_name = info->equipped_items[j];
                if (!item_name.empty()) {
                    if (j == 0) {
                        human->UseItemOrStash(new Weapon(item_name));
                    } else if (j == 1) {
                        human->UseItemOrStash(new Shield(item_name));
                    } else {
                        human->UseItemOrStash(new Armor(item_name));
                    }
                }
            }
            unit = new CUnit();
        }

        unit->unit_id = (uint16_t)(unit_data->unit_id + 0x6000);
        unit->questFlags = unit_data->group_id;
        if (0x15 <= temp_unit->server_id && temp_unit->server_id <= 0x17) {
            temp_unit->typeId = (uint16_t)(temp_unit->monster_info->values[0x12] + (0 < temp_unit->mp_max) * 2 + unit_type::hero_fighter_male);
            temp_unit->face &= 0x3F;
        }
        unit->CopyFromUnit(*temp_unit);
        if (park_hidden_units) {
            unit->x_pos = 0;
            unit->y_pos = 0;
        } else {
            unit->x_pos = unit_data->x;
            unit->y_pos = unit_data->y;
        }
        unit->render_x = unit->x_pos;
        unit->render_y = unit->y_pos;
#ifdef A2CLIENT
        unit->tileX = unit->render_x >> 8;
        unit->tileY = unit->render_y >> 8;
#endif

        unit->map_player = mwnd->vis_map_context->map_players[0];
        for (int32_t j = 1; j < IntSize(mwnd->vis_map_context->map_players); j++) {
            MapPlayerData* player = mwnd->vis_map_context->map_players[j];
            if (player != nullptr && (int16_t)unit_data->player_id == player->token_id) {
                unit->map_player = player;
            }
        }

        delete temp_unit;

        mwnd->vis_map_context->objects[unit->unit_id] = unit;
        unit->unitFlags |= UNIT_FLAG_HIDDEN;
    }

    if ((int32_t)alm->default_music.melody_type_id[0] >= 0) {
        MapMusicInfo* music = new MapMusicInfo();
        memcpy(music, &alm->default_music, 0x1C);
        g_mapmusicinfos.push_back(music);
    }
    VecAppend(g_mapmusicinfos, alm->music_info);
    alm->music_info.clear();

    delete alm;

    for (int32_t i = 0; i < this->width; i++) {
        for (int32_t j = 0; j < this->height; j++) {
            this->landscape[j * this->width + i] &= ~LandscapeTile::SCORCHED_OR_IMP_FLAG;
        }
    }
}

// 44ec40 (client: 451f65)
bool Scenario::ReadAlmInfo(NetMapInfo* info) {
    ResArchiveFile* file = new ResArchiveFile();
    file->Open(info->mapid.c_str(), BinaryFile::kRead, NULL);

    uint8_t line[0x40];
    ReadRecord((char*)line, file);
    uint32_t version;
    memcpy(&version, line + 0xC, 4);
    uint32_t build;
    memcpy(&build, line + 0x10, 4);
    if (strcmp((char*)line, "M7R") == 0 && version >= 2) {
        while (file->GetPosition() < file->GetLength()) {
            ReadRecord((char*)line, file);
            uint32_t skip;
            memcpy(&skip, line + 8, 4);
            uint32_t type;
            memcpy(&type, line + 0xC, 4);
            if (type != 0) {
                file->Seek(skip, BinaryFile::kCurrent);
                continue;
            }

            int32_t dummy;
            file->Read(&info->width, 4);
            file->Read(&info->height, 4);
            file->Read(&dummy, 4);
            for (int32_t i = 0; i < 9; i++) {
                file->Read(&dummy, 4);
            }
            if (build >= 0x47E) {
                file->Read(&dummy, 4);
            }
            if (build >= 0x4CE) {
                file->Read(&dummy, 4);
                file->Read(&dummy, 4);
                file->Read(&dummy, 4);
            }
            if (build >= 0x514) {
                file->Read(&dummy, 4);
            }
            char name[0x40];
            file->Read(name, 0x40);
            info->name = name;
            file->Read(&info->players, 4);
            file->Read(&info->maplevel, 4);
            if (build >= 0x488) {
                file->Read(&dummy, 4);
                file->Read(&dummy, 4);
            }
            char tooltip[0x200];
            file->Read(tooltip, 0x200);
            for (char* p = tooltip; *p != '\0'; p++) {
                if (*p == '\n') {
                    *p = '#';
                }
            }
            info->tooltip = tooltip;
            file->Close();
            delete file;
            return info->players > 1;
        }
    }
    file->Close();
    delete file;
    return false;
}
#endif // A2CLIENT

// 4a7b3c (client: 4abb6c)
void __cdecl ReadRecord(char* buf, ResArchiveFile* file) {
    uint32_t header[2] = { 0, 0 };
    file->Read(header, 8);
    file->Seek(-8, BinaryFile::kCurrent);
    uint32_t read_len = (header[1] > 0x40) ? 0x40 : header[1];
    file->Read(buf, read_len);
    if (header[1] > read_len) {
        file->Seek(header[1] - read_len, BinaryFile::kCurrent);
    }
}
