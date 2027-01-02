#include "constants.h"
#include "director.h"
#include "core/math.h"
#include "core/treasures.h"
#include "gameobj.h"
#include "main_window.h"
#include "core/time_util.h"
#include "item.h"
#include "game_app.h"
#include "spell.h"
#include "unit.h"
#include "packet.h"
#include "gfx.h"
#include "gfx_sprite_gl3.h"
#include "gfx_terrain_gl3.h"
#include "ingame.h"
#include "map_stuff.h"
#include "render_flags.h"
#include "quest.h"
#include "quest_map.h"
#include "sound.h"
#include "mouse.h"
#include "file.h"
#include "patch/itempng.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "gameplay.h"
#include "vis_playing_area.h"
#include "vis_char.h"
#include "vis_inventory.h"

std::vector<std::string> g_CUnitMaterialSpritePaths; //660e70

char g_Destination[0x400]; //659558 TokenEntry::GetHintText hint buffer
char g_StatsHintBuf[1024]; //65f630 CUnit::GetStatsHint spell-list hint buffer

// Client game object runtime types (CGameObject hierarchy uses standard C++ RTTI).

// 4610b0 (client: 464cc0)
CGameObject::CGameObject() {
    this->unit_id = 0;
    this->x_pos = 0;
    this->y_pos = 0;
    this->render_x = 0;
    this->render_y = 0;
    this->z_pos = 0;
    this->map_player = nullptr;
    this->tileX = 0;
    this->tileY = 0;
    this->mapBoundsLeft = 0;
    this->mapBoundsTop = 0;
    this->mapBoundsRight = 0;
    this->mapBoundsBottom = 0;
    this->mapLayerActive = 0;
    this->screenX = 0;
    this->screenY = 0;
    this->centerWorldX8 = 0;
    this->centerWorldY8 = 0;
    this->centerScreenX = 0;
    this->centerScreenY = 0;
    this->terrainHeightOffset = 0;
    this->dir = 0;
    this->phase = 0;
    this->speed = 0;
    this->hp = 0;
    this->hp_max = 0;
    this->gap_0x84 = -1;
    this->controlGroupMask = 0;
    this->m_bSelected = 0;
    this->bIsBlocked = 0;
    this->action_segments = 0;
    this->last_action = ACTION_NONE;
    this->action = ACTION_NONE;
    this->scan_range = 0;
    this->action_x = 0;
    this->action_y = 0;
    this->action_z = 0;
    this->action_dir = 0;
    this->action_phase = 0;
    this->move_accum_x = 0;
    this->move_accum_y = 0;
    this->action_spell = 0;
    this->availableSpellMask = 0;
    this->spells = 0;
    this->activeSpellEffectMask = 0;
    this->m_bSelectionDirty = 1;
    this->active_spell = 0;

    MainWindow* wnd = GetMainWindow();
    if (wnd) {
        this->pMapObject = wnd->vis_map_context;
    }

    this->shopInventoryVisibleStart = 0;
    this->unit_name[0] = 0;
    this->clan_name[0] = 0;
}

// 4612f2 (client: 464f02)
CGameObject::CGameObject(const CGameObject* obj) {
    this->unit_id = obj->unit_id;
    this->x_pos = obj->x_pos;
    this->y_pos = obj->y_pos;
    this->z_pos = obj->z_pos;
    this->map_player = obj->map_player;
    this->typeId = obj->typeId;
    this->face = obj->face;
    this->render_x = obj->render_x;
    this->render_y = obj->render_y;
    this->walk_cycle_index = obj->walk_cycle_index;
    this->tileX = obj->tileX;
    this->tileY = obj->tileY;
    this->mapBoundsLeft = obj->mapBoundsLeft;
    this->mapBoundsTop = obj->mapBoundsTop;
    this->mapBoundsRight = obj->mapBoundsRight;
    this->mapBoundsBottom = obj->mapBoundsBottom;
    this->mapLayerActive = obj->mapLayerActive;
    this->centerScreenX = obj->centerScreenX;
    this->centerScreenY = obj->centerScreenY;
    this->screenX = obj->screenX;
    this->screenY = obj->screenY;
    this->terrainHeightOffset = obj->terrainHeightOffset;
    this->dir = obj->dir;
    this->phase = obj->phase;
    this->last_action = obj->last_action;
    this->bIsBlocked = obj->bIsBlocked;
    this->m_bSelected = obj->m_bSelected;
    this->gap_0x84 = obj->gap_0x84;
    this->controlGroupMask = obj->controlGroupMask;
    this->action = obj->action;
    this->action_x = obj->action_x;
    this->action_y = obj->action_y;
    this->action_z = obj->action_z;
    this->action_dir = obj->action_dir;
    this->action_phase = obj->action_phase;
    this->action_target = obj->action_target;
    this->move_accum_x = obj->move_accum_x;
    this->move_accum_y = obj->move_accum_y;
    this->action_spell = obj->action_spell;
    this->availableSpellMask = obj->availableSpellMask;
    this->action_segments = obj->action_segments;
    this->turn_angle = obj->turn_angle;
    this->shopInventoryVisibleStart = obj->shopInventoryVisibleStart;
    this->pMapObject = obj->pMapObject;
    this->hp = obj->hp;
    this->gap_0x106 = obj->gap_0x106;
    this->hp_max = obj->hp_max;
    this->scan_range = obj->scan_range;
    this->speed = obj->speed;
    this->carrying_weight_100g = obj->carrying_weight_100g;
    this->m_bSelectionDirty = obj->m_bSelectionDirty;

    this->effect_timers = obj->effect_timers;
    this->transientVisualElements = obj->transientVisualElements;
    this->actionTargets = obj->actionTargets;

    for (int i = 0; i < IntSize(obj->tokenEntries); i++) {
        this->tokenEntries.push_back(new TokenEntry(obj->tokenEntries[i]));
    }

    strcpy(this->unit_name, obj->unit_name);
    strcpy(this->clan_name, obj->clan_name);
}


// 461dfa (client: 465a0a)
void CGameObject::AssertValid() const {
    MainWindow* mwnd = GetMainWindow();

    if ((mwnd->dialogsMask & DIALOG_MASK_INGAME) != 0 &&
        (this->x_pos < 1792 || this->y_pos < 1792 ||
        (this->pMapObject->map_width - 7) * 256 <= this->x_pos ||
        (this->pMapObject->map_height - 7) * 256 <= this->y_pos ||
         this->typeId < 0 || this->typeId > 256 ||
         this->action_x < -256 || this->action_y < -256 ||
         (this->pMapObject->map_width - 8) * 256 <= this->action_x ||
         (this->pMapObject->map_height - 8) * 256 <= this->action_y)) {
        std::string str;
        str = StrFormat("Shit! Invalid GameObject #%d coordinates X:%d Y:%d player:%d picture:%d", this->unit_id, this->x_pos >> 8, this->y_pos >> 8, this->map_player->index, this->typeId);

        ShowMessageBox(str.c_str());
    }
}

// 46178a (client: 46539a)
CGameObject::~CGameObject() {
    for (auto* item : this->tokenEntries) {
        delete item;
    }

    this->tokenEntries.clear();
}


// 41f180 (client: 420db0)
void CGameObject::AddControlGroup(int32_t grp) {
    this->controlGroupMask |= 1 << grp;
    this->m_bSelectionDirty = 1;
}


// 46190d (client: 46551d)
void CGameObject::UpdateMapPosition() {
    VisPlayingArea* map = this->pMapObject;

    this->tileX = this->render_x >> 8;
    this->tileY = this->render_y >> 8;

    this->mapBoundsLeft = ((this->render_x - 0x80) >> 8) - map->view_x;
    this->mapBoundsTop = ((this->render_y - 0x80) >> 8) - map->view_y;
    this->mapBoundsRight = ((this->render_x + 127 + (this->GetTileWidth() - 1) * 0x100) >> 8) - map->view_x;
    this->mapBoundsBottom = ((this->render_y + 127 + (this->GetTileHeight() - 1) * 0x100) >> 8) - map->view_y;

    this->mapLayerActive = 1;
    if (this->mapBoundsLeft < -3) {
        this->mapBoundsLeft = -3;
    }
    if (this->mapBoundsLeft >= map->view_tiles_x + 3) {
        this->mapLayerActive = 0;
    }
    if (this->mapBoundsRight < -3) {
        this->mapLayerActive = 0;
    }
    if (this->mapBoundsRight >= map->view_tiles_x + 3) {
        this->mapBoundsRight = map->view_tiles_x + 2;
    }
    if (this->mapBoundsTop < -3) {
        this->mapBoundsTop = -3;
    }
    if (this->mapBoundsTop >= map->view_tiles_y + 7) {
        this->mapLayerActive = 0;
    }
    if (this->mapBoundsBottom < -3) {
        this->mapLayerActive = 0;
    }
    if (this->mapBoundsBottom >= map->view_tiles_y + 7) {
        this->mapBoundsBottom = map->view_tiles_y + 6;
    }

    this->screenX = (this->render_x >> 3) - map->view_x * 32;
    this->screenY = (this->render_y >> 3) - map->view_y * 32;

    this->centerWorldX8 = this->render_x - 128 + this->GetTileWidth() * 128;
    this->centerWorldY8 = this->render_y - 128 + this->GetTileHeight() * 128;

    this->centerScreenX = (this->centerWorldX8 >> 3) - map->view_x * 32;
    this->centerScreenY = (this->centerWorldY8 >> 3) - map->view_y * 32;

    int32_t fracX = (this->centerWorldX8 >> 3) & 0x1f;
    int32_t fracY = (this->centerWorldY8 >> 3) & 0x1f;
    int32_t tx = this->centerWorldX8 >> 8;
    int32_t ty = this->centerWorldY8 >> 8;
    const int8_t* heights = map->scenario->GetMapHeights();

    // CRASH_fix_4657AD (client 4657AD): missing height array or out-of-map
    // position skips the terrain height interpolation entirely
    if (heights == nullptr || tx < 0 || ty < 0 || tx + 1 >= map->map_width || ty + 1 >= map->map_height) {
        return;
    }
    int32_t idx = tx + ty * map->map_width;
    int32_t h00 = heights[idx];
    int32_t h10 = heights[idx + 1];
    int32_t h01 = heights[idx + map->map_width];
    int32_t h11 = heights[idx + 1 + map->map_width];

    int32_t top = h00 + (h10 - h00) * fracX / 32;
    int32_t bottom = h01 + (h11 - h01) * fracX / 32;
    this->terrainHeightOffset = top + (bottom - top) * fracY / 32;
}


// 461c41 (client: 465851)
void CGameObject::SetTileLayerCell(int32_t layer_id, CGameObject* obj) {
    if (this->mapLayerActive == 0) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;
    CGameObject** layer;
    switch (layer_id) {
    case 0:
        layer = map->tile_backpacks;
        break;
    case 1:
        layer = map->tile_structures;
        for (int32_t x = this->mapBoundsLeft; x <= this->mapBoundsRight; x++) {
            for (int32_t y = this->mapBoundsTop; y <= this->mapBoundsBottom; y++) {
                layer[x + 3 + (y + 3) * (map->view_tiles_x + 6)] = obj;
            }
        }
        return;
    case 2:
        layer = map->tile_units;
        break;
    case 3:
        layer = map->tile_air_units;
        break;
    case 4:
        layer = map->tile_special_units;
        break;
    default:
        return;
    }

    int32_t x = ((this->render_x - 0x80 + this->GetTileWidth() * 0x80) >> 8) - map->view_x;
    int32_t y = ((this->render_y - 0x80 + this->GetTileHeight() * 0x80) >> 8) - map->view_y;
    if (x >= -3 && y >= -3 && x < map->view_tiles_x + 3 && y < map->view_tiles_y + 7) {
        layer[x + 3 + (y + 3) * (map->view_tiles_x + 6)] = obj;
    }
}


// 461f8e (client: 465b9e)
int32_t CGameObject::GetDirTo(int32_t x, int32_t y) {
    int32_t dx = x - this->x_pos;
    int32_t dy = y - this->y_pos;
    int32_t adx = abs(dx);
    int32_t ady = abs(dy);

    int32_t dir;
    if (adx >= ady * 4) {
        dir = 0;
    } else if (adx * 3 >= ady * 4) {
        dir = 1;
    } else if (ady >= adx * 4) {
        dir = 4;
    } else if (ady * 3 >= adx * 4) {
        dir = 3;
    } else {
        dir = 2;
    }

    if (dy > 0) {
        if (dx > 0) {
            dir += 4;
        } else {
            dir = 12 - dir;
        }
    } else {
        if (dx < 0) {
            dir += 12;
        } else {
            dir = 4 - dir;
        }
    }
    return dir & 0xf;
}


// 462405 (client: 46600b)
int32_t CGameObject::FindEffectTimer(int32_t effect_id) {
    for (int32_t i = 0; i < IntSize(this->effect_timers); i++) {
        if ((this->effect_timers[i] >> 16) == effect_id) {
            return i;
        }
    }
    return -1;
}


// 41f220 (client: 420e70)
int32_t CGameObject::GetControlGroup() {
    for (int32_t grp = 0; grp < 0x20; grp++) {
        if (this->controlGroupMask & (1 << grp)) {
            return grp;
        }
    }
    return -1;
}


// 41f1f0 (client: 420d80)
void CGameObject::RemoveControlGroup(int32_t grp) {
    this->controlGroupMask &= ~(1 << grp);
}


// 41f150 (client: 420d50)
void CGameObject::SetControlGroup(int32_t grp) {
    this->controlGroupMask = 1 << grp;
    this->m_bSelectionDirty = 1;
}


// 41f130 (client: 4206c0)
int32_t CGameObject::IsBlocked() {
    return this->bIsBlocked;
}



// 46f430 (client: 472c30)
void CGameObject::SetSelected(int32_t selected) {
    this->m_bSelected = selected;
    this->m_bSelectionDirty = 1;
}


// 46f460 (client: 472c60)
int32_t CGameObject::GetPixelWidth() {
    return 0;
}


// 46f470 (client: 472c70)
int32_t CGameObject::GetPixelHeight() {
    return 0;
}


// 46f480 (client: 472c80)
int32_t CGameObject::GetTileWidth() {
    return 0;
}


// 46f490 (client: 472c90)
int32_t CGameObject::GetTileHeight() {
    return 0;
}


// 46f4a0 (client: 472ca0)
void CGameObject::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
}


// 46f4b0 (client: 472cb0)
void CGameObject::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
}

// GPU-варианты (базовые — пустые). Переопределяются в потомках и вызывают SpriteGL3.
void CGameObject::DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    (void)tile_x;
    (void)tile_y;
    (void)light;
}

void CGameObject::DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    (void)tile_x;
    (void)tile_y;
    (void)light;
}


// 46f4c0 (client: 472cc0)
void CGameObject::DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt) {
}

void CGameObject::DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt) {
}


// 46f4d0 (client: 472cd0)
void CGameObject::DrawMinimapRect(int32_t x, int32_t y, int32_t zoom) {
}

void CGameObject::DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom) {
}


// 46f4e0 (client: 472ce0)
void CGameObject::UpdateTileLayer() {
}


// 461f73 (client: 465b83)
int32_t CGameObject::Update() {
    this->UpdateOccupancy();
    return 1;
}


// 46f4f0 (client: 472cf0)
void CGameObject::UpdateLight() {
}


// 462190 (client: 465da0)
void CGameObject::UpdateOccupancy() {
    if (this->scan_range != 0 && this->pMapObject->my_main_unit != nullptr && this->map_player != nullptr && this->pMapObject->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0 && (this->screenX & 0x1f) == 0x10 && (this->screenY & 0x1f) == 0x10 && (this->x_pos != this->occupiedLocation.x || this->y_pos != this->occupiedLocation.y)) {
        this->MarkOccupancy();
    }
}


// 462226 (client: 465e36)
void CGameObject::MarkOccupancy() {
    if (this->scan_range != 0 && this->pMapObject->my_main_unit != nullptr && this->map_player != nullptr && this->pMapObject->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0) {
        this->pMapObject->minimap_dirty = 1;

        uint16_t* land = this->pMapObject->scenario->GetLandscape();
        int32_t iVar6 = this->GetTileWidth();
        int32_t iVar2 = this->tileX;
        int32_t iVar7 = this->GetTileHeight();
        int32_t iVar3 = this->tileY;

        this->pMapObject->BuildShadowField(this);

        for (int j = 0; j < 41; j++) {
            int32_t mx = iVar2 + iVar6 / 2 - 20 + j;
            if (mx < 0 || mx + 1 >= this->pMapObject->map_width) {
                continue;
            }
            for (int i = 0; i < 41; i++) {
                int32_t my = iVar3 + iVar7 / 2 - 20 + i;
                if (my < 0 || my + 1 >= this->pMapObject->map_height) {
                    continue;
                }
                int32_t idx = mx + my * this->pMapObject->map_width;
                if (this->pMapObject->shadow_light[j][i] > 0) {
                    land[idx] |= LandscapeTile::FOW_VISIBLE;
                    idx++;

                    land[idx] |= LandscapeTile::FOW_VISIBLE;
                    idx += this->pMapObject->map_width;

                    land[idx] |= LandscapeTile::FOW_VISIBLE;
                    land[idx - 1] |= LandscapeTile::FOW_VISIBLE;
                }
            }
        }

        this->occupiedLocation.x = this->x_pos;
        this->occupiedLocation.y = this->y_pos;
    }
}


// 46207a (client: 465c8a)
int32_t CGameObject::UpdateBlockedState() {
    if (A2_RENDER_ALL_WORLD_OBJECTS) {
        this->bIsBlocked = 0;
        return 0;
    }

    uint16_t* land = this->pMapObject->scenario->GetLandscape();

    if (this->tileX < 0 || this->tileY < 0 ||
        this->tileX + 1 >= this->pMapObject->map_width ||
        this->tileY + 1 >= this->pMapObject->map_height) {
        this->bIsBlocked = 1;
    } else {
        int32_t idx = this->tileX + this->pMapObject->map_width * this->tileY;
        this->bIsBlocked = ((land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK) | (land[idx + this->pMapObject->map_width] & LandscapeTile::FOW_MASK) | (land[idx + this->pMapObject->map_width + 1] & LandscapeTile::FOW_MASK)) != LandscapeTile::FOW_VISIBLE;
    }

    if (this->bIsBlocked == 0 || this->m_bSelected == 0) {
        return 0;
    }

    this->m_bSelected = 0;
    this->m_bSelectionDirty = 1;
    return 1;
}

// 46f500 (client: 472d00)
void CGameObject::UpdateTransientVisualElements() {
}

// 46187d (client: 46548d)
void CGameObject::SetVals(uint16_t uni_id, int type_id, int32_t xpos, int32_t ypos, int32_t unk1, int32_t unk2, int32_t _phase, int32_t _speed, int32_t _hp) {
    this->unit_id = uni_id;
    this->x_pos = xpos;
    this->render_x = xpos;
    this->y_pos = ypos;
    this->render_y = ypos;
    this->z_pos = unk1;
    this->dir = unk2;
    this->phase = _phase;
    this->speed = _speed;
    this->hp_max = _hp;
    this->hp = _hp;
    this->typeId = type_id;
}





// 4394bf (client: 43b7dd)
TokenEntry::~TokenEntry() {
    if (this->mods) {
        free(this->mods);
    }
}

// 438f90 (client: 43b2b0)
TokenEntry::TokenEntry() = default;


// 439009 (client: 43b329)
TokenEntry::TokenEntry(int id1) {
    this->match_id = id1;
}


// 439465 (client: 43b783)
TokenEntry::TokenEntry(const TokenEntry* obj) {
    operator=(*obj);
}

// 439102 (client: 43b422)
TokenEntry::TokenEntry(uint8_t** data, int id1) {
    this->slot_code = 0;
    this->gap_0x14 = 0;
    this->gap_0x1c = -1;
    this->list_index = -1;
    this->mods_count = 0;
    this->mods_size = 0;
    this->mods = nullptr;

    uint8_t* pdata = *data;

    this->item_id = *(uint16_t*)pdata;
    pdata += 2;

    ItemWireFlags wire_flags = *pdata;
    this->flg = wire_flags;
    pdata++;

    ItemNamePktEntry* pkt = nullptr;
    if (this->item_id < ItemId::GOLD_PSEUDO_MIN) {
#ifdef A2TANGAR_HAT
        pkt = LookupItemNamePkt(this->item_id);
        if (pkt == nullptr) {
            *data = pdata;
            return;
        }
#else
        if (MapLookup(g_ItemNamePktMap, this->item_id, *(void**)&pkt) == 0) {
            *data = pdata;
            return;
        }
#endif

        this->mods_size = pkt->data_len;
        this->mods_count = pkt->mods_count;
    }

    uint32_t pkt_data_len = (pkt != nullptr) ? pkt->data_len : 0;

    if (!wire_flags.is_compact_count) {
        if (!wire_flags.has_magic_effects) {
            this->count = *(uint16_t*)pdata;
            pdata += 2;

            if (this->mods_size > 0) {
                this->mods = malloc(this->mods_size);
                if (pkt != nullptr && pkt_data_len > 0) {
                    memcpy(this->mods, pkt->data, pkt_data_len);
                }
            }
        } else {
            int esz = wire_flags.effect_pair_count;
            this->mods_count += esz + 1;
            this->mods_size += (esz + 1) * 2;

            int local_18 = *(uint32_t*)pdata;
            pdata += 4;

            this->mods = malloc(this->mods_size);
            if (pkt != nullptr && pkt_data_len > 0) {
                memcpy(this->mods, pkt->data, pkt_data_len);
            }

            uint8_t* ot = (uint8_t*)this->mods + pkt_data_len;
            ot[0] = modifier::wire_effects_delimiter;
            ot[1] = 0;
            if (esz > 0) {
                memcpy(ot + 2, pdata, esz * 2);
            }

            pdata += esz * 2;

            if (this->mods_size >= 5) {
                memcpy((uint8_t*)this->mods + 1, &local_18, 4);
            }

            this->flg &= (ItemWireFlags::FLAG_MAGIC_EFFECTS | ItemWireFlags::FLAG_NEWLY_PICKED);
            this->count = 1;
        }
    } else {
        this->count = wire_flags.compact_count;
        if (this->mods_size > 0) {
            this->mods = malloc(this->mods_size);
            if (pkt != nullptr && pkt_data_len > 0) {
                memcpy(this->mods, pkt->data, pkt_data_len);
            }
        }
        this->flg &= ItemWireFlags::FLAG_NEWLY_PICKED;
    }

    if (pkt) {
        this->flg |= pkt->flags;
    }

    if (id1 != 0) {
        int val = *pdata;
        pdata++;

        if (val == 0) {
            this->slot_code = 2;
        } else {
            this->slot_code = val + 4;
        }
    }

    *data = pdata;
}

// 43a3cd (client: 43c6cb)
void TokenEntry::operator=(const TokenEntry& obj) {
    this->match_id = obj.match_id;
    this->item_id = obj.item_id;
    this->flg = obj.flg;
    this->mods_count = obj.mods_count;
    this->count = obj.count;
    this->gap_0x14 = obj.gap_0x14;
    this->slot_code = obj.slot_code;
    this->mods_size = obj.mods_size;

    if (this->mods_size == 0) {
        this->mods = nullptr;
    } else {
        this->mods = malloc(this->mods_size);
        memcpy(this->mods, obj.mods, this->mods_size);
    }

    this->gap_0x1c = obj.gap_0x1c;
    this->list_index = obj.list_index;

}


#ifdef A2TANGAR_HAT
namespace {

void AppendQuestTreasureHint(char* dst, uint8_t treasure_id) {
    if (g_ConnectedServerID < NIGHTMARE || g_ConnectedServerID > QUEST_T4) {
        return;
    }

    if (const treasures::TreasureDef* def = treasures::FindById(treasure_id)) {
        char line[0x80];
        sprintf(line, "#%s", def->map_label);
        strcat(dst, line);
    }

    auto append_plus_stat = [&](uint8_t attr_id) {
        const char* stat_name = txt_stats.GetLine(attr_id);
        if (stat_name == nullptr || stat_name[0] == '\0') {
            return;
        }
        char line[0x80];
        sprintf(line, "#+%s", stat_name);
        strcat(dst, line);
    };

    auto append_stat_delta = [&](uint8_t attr_id, int32_t delta) {
        if (delta <= 0) {
            return false;
        }
        const char* stat_name = txt_stats.GetLine(attr_id);
        if (stat_name == nullptr || stat_name[0] == '\0') {
            return false;
        }
        char line[0x80];
        sprintf(line, "#%s +%d", stat_name, delta);
        strcat(dst, line);
        return true;
    };

    if (g_HasPlayerProgress && treasures::IsValidId(treasure_id)) {
        const uint64_t bit = treasures::BitForId(treasure_id);
        if ((g_PlayerCollectedTreasures & bit) != 0) {
            // Already collected previously: no additional stat gain.
            return;
        }

        bool is_female = false;
        CUnit* my_unit = nullptr;
        MainWindow* wnd = GetMainWindow();
        if (wnd != nullptr && wnd->vis_map_context != nullptr && wnd->vis_map_context->my_unit != nullptr) {
            my_unit = wnd->vis_map_context->my_unit;
            is_female = (my_unit->unitFlags & UNIT_FLAG_FEMALE) != 0;
        }

        const uint64_t before_mask = g_PlayerCollectedTreasures;
        const uint64_t after_mask = before_mask | bit;
        const treasures::TargetStats before = treasures::ComputeTargetStats(before_mask, is_female);
        const treasures::TargetStats after = treasures::ComputeTargetStats(after_mask, is_female);

        const uint8_t cur_body = (my_unit != nullptr && my_unit->stat_body > 0)
            ? my_unit->stat_body
            : static_cast<uint8_t>((before.body > 0) ? before.body : 50);
        const int32_t s6_before = treasures::Popcount(before_mask & treasures::kServer6Mask);
        const int32_t s6_after = treasures::Popcount(after_mask & treasures::kServer6Mask);
        const uint8_t next_body = treasures::NextBodyAfterS6(cur_body, s6_before, s6_after, is_female);

        const int32_t base_mind = (my_unit != nullptr && my_unit->stat_mind > 0)
            ? my_unit->stat_mind
            : ((before.mind > 0) ? before.mind : 50);
        const int32_t base_spirit = (my_unit != nullptr && my_unit->stat_spirit > 0)
            ? my_unit->stat_spirit
            : ((before.spirit > 0) ? before.spirit : 50);
        const int32_t base_reaction = (my_unit != nullptr && my_unit->stat_reaction > 0)
            ? my_unit->stat_reaction
            : ((before.reaction > 0) ? before.reaction : 50);

        bool any_printed = false;
        any_printed |= append_stat_delta(modifier::body, static_cast<int32_t>(next_body) - static_cast<int32_t>(cur_body));
        any_printed |= append_stat_delta(modifier::mind, static_cast<int32_t>(after.mind) - base_mind);
        any_printed |= append_stat_delta(modifier::spirit, static_cast<int32_t>(after.spirit) - base_spirit);
        any_printed |= append_stat_delta(modifier::reaction, static_cast<int32_t>(after.reaction) - base_reaction);
        if (any_printed) {
            return;
        }
        // Uncollected treasure on a fractional step (e.g. odd S6 Body step): still show +Stat.
    }

    switch (g_ConnectedServerID) {
    case NIGHTMARE:
        append_plus_stat(modifier::body);
        break;
    case QUEST_T1:
        append_plus_stat(modifier::mind);
        break;
    case QUEST_T2:
        append_plus_stat(modifier::spirit);
        break;
    case QUEST_T3:
        append_plus_stat(modifier::reaction);
        break;
    case QUEST_T4: {
        const char* mind = txt_stats.GetLine(modifier::mind);
        const char* spirit = txt_stats.GetLine(modifier::spirit);
        const char* reaction = txt_stats.GetLine(modifier::reaction);
        if (mind != nullptr && spirit != nullptr && reaction != nullptr) {
            char line[0xC0];
            sprintf(line, "#+%s/%s/%s", mind, spirit, reaction);
            strcat(dst, line);
        }
        break;
    }
    default:
        break;
    }
}

} // namespace
#endif

// 439973 (client: 43bc8f)
const char* TokenEntry::GetHintText() {
    char buffer[0x80];

    g_Destination[0] = '\0';

    void* name = nullptr;
    if (MapLookup(g_ItemNameMap, this->item_id, name) == 0) {
        return g_Destination;
    }

    strcpy(g_Destination, (const char*)name);

    int32_t cast_spell_id = 0;
    int32_t value = 0;
    uint8_t quest_treasure_id = 0;
    const uint8_t* p = (const uint8_t*)this->mods;

    for (int32_t i = 0; i < this->mods_count; i++) {
        uint8_t attr_id = *p;
        p++;

        switch (attr_id) {
        case modifier::price:
            p += 4;
            break;

        case modifier::damagemin:
        case modifier::damagefire:
        case modifier::damagewater:
        case modifier::damageair:
        case modifier::damageearth:
        case modifier::damageastral:
            value = *p;
            p++;

            if (strlen(txt_stats.GetLine(attr_id)) != 0) {
                sprintf(buffer, "#%s %d", txt_stats.GetLine(attr_id), value);
                strcat(g_Destination, buffer);
            }

            p++;
            value += *p;
            p++;
            sprintf(buffer, "-%d", value);
            strcat(g_Destination, buffer);
            i++;
            break;

        case modifier::itemlore:
            value = *p;
            p++;

#ifdef A2TANGAR_HAT
            if (this->IsQuestTreasure() != 0 && attr_id == treasures::kTreasureModifierId) {
                quest_treasure_id = static_cast<uint8_t>(value);
                break;
            }
#endif

            if (strlen(txt_stats.GetLine(attr_id)) != 0) {
                sprintf(buffer, "#%s %d", txt_stats.GetLine(attr_id), value);
                strcat(g_Destination, buffer);
            }
            break;

        case modifier::castspell:
            value = *p;
            p++;
            cast_spell_id = value;

            if (this->GetType() == TYPE_SPELL) {
                sprintf(buffer, " %s %s%s", TxtFile::AllLines[0x5a], txt_spell.GetLine(value - 1), TxtFile::AllLines[0x5b]);
            } else {
                sprintf(buffer, "#%s %s%s", TxtFile::AllLines[0x5c], txt_spell.GetLine(value - 1), TxtFile::AllLines[0x5d]);
            }

            strcat(g_Destination, buffer);
            break;

        case modifier::teachspell:
            value = *p;
            p++;
            sprintf(buffer, " %s %s%s", TxtFile::AllLines[0x5a], txt_spell.GetLine(value - 1), TxtFile::AllLines[0x5b]);
            strcat(g_Destination, buffer);
            break;

        case modifier::wire_castspell_power: {
            value = *p;
            p++;

            Spell spell((uint8_t)cast_spell_id);
            spell.SetPower(value);
            if (cast_spell_id == spell::stone_curse) {
                spell.spell_power >>= 1;
            }

            std::string mana_str;
            std::string damage_str;
            std::string power_str;
            std::string misc_str;

            if (spell.damage_spread != 0) {
                damage_str = StrFormat("#%s: %d-%d", TxtFile::AllLines[0x76], spell.damage_min, spell.damage_min + spell.damage_spread);
            }

            if (this->GetType() == TYPE_SPELL) {
                if (spell.max_range != 0) {
                    mana_str = StrFormat("#%s: %d", TxtFile::AllLines[0x7b], spell.max_range);
                }
            } else {
                Item* item = GetGameDataRes().CreateItemById(this->item_id);
                if (Weapon* weapon = dynamic_cast<Weapon*>(item)) {
                    mana_str = StrFormat("#%s: %d", TxtFile::AllLines[0x7b], weapon->range);
                }
                delete item;
            }

            if (spell.spell_power != 0) {
                if (cast_spell_id == spell::stone_curse) {
                    power_str = StrFormat("#%s: 0.0 -%5.1f", TxtFile::AllLines[0x7c], (double)spell.spell_power / 16.0);
                } else {
                    power_str = StrFormat("#%s: %5.1f", TxtFile::AllLines[0x7c], (double)spell.spell_power / 16.0);
                }
            }

            uint8_t speed = spell.GetSpeed(value);
            if (speed != 0) {
                misc_str = StrFormat("#%s: %d", TxtFile::AllLines[0xb6], speed);
            }

            uint8_t max_prob = spell.GetMaximumDamageProbability(value);
            if (max_prob != 0) {
                misc_str = StrFormat("#%s: +%d%%", TxtFile::AllLines[0xb9], max_prob);
            }

            uint8_t min_prob = spell.GetMinimumDamageProbability(value);
            if (min_prob != 0) {
                misc_str = StrFormat("#%s: +%d%%", TxtFile::AllLines[0xbb], min_prob);
            }

            uint8_t resist = spell.GetResistance(value);
            if (resist != 0) {
                misc_str = StrFormat("#%s: +%d", TxtFile::AllLines[0xb7], resist);
            }

            uint8_t rays = spell.GetRays(value);
            if (rays != 0) {
                misc_str = StrFormat("#%s: %d", TxtFile::AllLines[0xba], rays);
            }

            int16_t sight = spell.GetSight(value);
            if (sight != 0) {
                misc_str = StrFormat("#%s: %d", TxtFile::AllLines[0xb8], sight);
            }

            strcat(g_Destination, damage_str.c_str());
            strcat(g_Destination, mana_str.c_str());
            strcat(g_Destination, power_str.c_str());
            strcat(g_Destination, misc_str.c_str());
            break;
        }

        case modifier::wire_effects_delimiter:
            value = *p;
            p++;

            if (this->GetType() != TYPE_SPELL
#ifdef A2TANGAR_HAT
                && this->IsQuestTreasure() == 0
#endif
            ) {
                strcat(g_Destination, "#");
                strcat(g_Destination, TxtFile::AllLines[0xbd]);
            }
            break;

        default:
            value = *p;
            p++;

            if (strlen(txt_stats.GetLine(attr_id)) != 0) {
                sprintf(buffer, "#%s %+d", txt_stats.GetLine(attr_id), value);
                strcat(g_Destination, buffer);
            }

            if (attr_id == modifier::manaregeneration || attr_id == modifier::healthregeneration) {
                strcat(g_Destination, "%");
            }
            break;
        }
    }

#ifdef A2TANGAR_HAT
    if (this->IsQuestTreasure() != 0) {
        AppendQuestTreasureHint(g_Destination, quest_treasure_id);
    }
#endif

    return g_Destination;
}


// 4396fb (client: 43ba17)
int32_t TokenEntry::IsTwoHandedWeapon() {
    char str[0x50];

    strcpy(str, txt_heropicture.GetLine(this->GetId() - 1));

    if (strcmp(str, "bowman") == 0) {
        return 1;
    }
    if (strcmp(str, "archer") == 0) {
        return 1;
    }
    if (strcmp(str, "xbowman") == 0) {
        return 1;
    }
    if (strcmp(str, "axeman2h") == 0) {
        return 1;
    }
    if (strcmp(str, "clubman2h") == 0) {
        return 1;
    }
    if (strcmp(str, "swordsman2h") == 0) {
        return 1;
    }
    if (strcmp(str, "mage_st") == 0) {
        return 1;
    }

    return 0;
}


// 43a5e5 (client: 43c8e3)
int32_t TokenEntry::IsQuestItem() {
    if (this->GetType() != TYPE_SPELL) {
        return 0;
    }

    MainWindow* main_wnd = GetMainWindow();
    MagicItem& item = GetGameDataRes().magic_items[this->item_id.magic_item_id];

    if (StrFind(item.name, "Crown") != -1) {
        return 1;
    }
    if (StrFind(item.name, "Documents") != -1) {
        return 1;
    }
    if (StrFind(item.name, "Treasure") == -1 || main_wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return 0;
    }

    return 1;
}


// 43a6d5 (client: 43c9d3)
int32_t TokenEntry::IsQuestTreasure() {
    if (this->GetType() != TYPE_SPELL) {
        return 0;
    }

    MagicItem& item = GetGameDataRes().magic_items[this->item_id.magic_item_id];
    return item.name == "Quest Treasure";
}

// server: none (client: 43ca26)
int32_t TokenEntry::IsPotion() {
    if (this->GetType() != TYPE_SPELL) {
        return 0;
    }

    if (this->item_id.magic_item_id >= IntSize(GetGameDataRes().magic_items)) {
        return 0;
    }

    MagicItem& item = GetGameDataRes().magic_items[this->item_id.magic_item_id];
    return StrFind(item.name, "Potion") == 0;
}

// server: none (client: 43ca7a)
int32_t TokenEntry::IsScroll() {
    if (this->GetType() != TYPE_SPELL) {
        return 0;
    }

    if (this->item_id.magic_item_id >= IntSize(GetGameDataRes().magic_items)) {
        return 0;
    }

    MagicItem& item = GetGameDataRes().magic_items[this->item_id.magic_item_id];
    if (StrFind(item.name, "Scroll") == 0 || StrFind(item.name, "SuperScroll") == 0) {
        return 1;
    }
    return 0;
}


// 4a7880 (client: 4ab960)
int32_t TokenEntry::RemoveCount(int32_t num) {
    this->count -= num;

    if ((int32_t)this->count > 0) {
        return 1;
    }

    this->count += num;
    return 0;
}


// 4a78c0 (client: 4ab860)
int32_t TokenEntry::IsDepleted() {
    if (this->IsEmpty() == 0 && this->count == 0) {
        return 1;
    }

    return 0;
}


// 4396d6 (client: 43b9f4)
int TokenEntry::HasKnownName() {
    void* ptr = nullptr;
    return MapLookup(g_ItemNameMap, this->item_id, ptr);
}


// 41f0d0 (client: 420930)
int32_t TokenEntry::IsEmpty() {
    return this->item_id == ItemId::EMPTY_EQUIP_SLOT;
}


// 4a7850 (client: 4ab8a0)
int32_t TokenEntry::AddCount(int32_t num) {
    this->count += num;
    return 1;
}


// 4394f3 (client: 43b811)
std::string TokenEntry::GetSpriteName() {
    char buffer[0x50];

    if (this->GetType() == TYPE_SPELL) {
        sprintf(buffer, "%02d%02d%03d", this->GetMaterial(), this->GetType(), this->item_id.magic_item_id);
    } else {
        sprintf(buffer, "%02d%02d%1d%02d", this->GetMaterial(), this->GetType(), this->GetShape(), this->GetId());
    }

    return std::string(buffer);
}


// 4a7900 (client: 4ab8d0)
int32_t TokenEntry::IsStackableWith(TokenEntry* other) {
    if (this == other) {
        return 1;
    }

    if (this->item_id != other->item_id) {
        return 0;
    }

    if (this->slot_code != other->slot_code
        && (this->slot_code < 5 || this->slot_code > 8
            || other->slot_code < 5 || other->slot_code > 8)) {
        return 0;
    }

    if ((this->flg & ItemWireFlags::FLAG_MAGIC_EFFECTS) != 0 || (other->flg & ItemWireFlags::FLAG_MAGIC_EFFECTS) != 0) {
        return 0;
    }

    return 1;
}


// 43988e (client: 43bbaa)
int32_t TokenEntry::GetFirstModAttrId() {
    const uint8_t* p = (const uint8_t*)this->mods;

    for (int32_t i = 0; i < this->mods_count; i++) {
        uint8_t attr_id = *p;
        p++;

        switch (attr_id) {
        case modifier::body:
        case modifier::mind:
        case modifier::reaction:
        case modifier::spirit:
        case modifier::health:
        case modifier::healthmax:
        case modifier::healthregeneration:
        case modifier::mana:
        case modifier::manamax:
        case modifier::manaregeneration:
        case modifier::protectionfire:
        case modifier::protectionwater:
        case modifier::protectionair:
        case modifier::protectionearth:
        case modifier::protectionastral:
        case modifier::skillblade:
        case modifier::skillaxe:
        case modifier::skillbludgeon:
        case modifier::skillpike:
        case modifier::skillshooting:
        case modifier::skillfire:
        case modifier::skillwater:
        case modifier::skillair:
        case modifier::skillearth:
        case modifier::skillastral:
            return attr_id;
        }

        if (attr_id == modifier::price) {
            p += 4;
        } else {
            p += 1;
        }
    }

    return 0;
}



// 46411c (client: 467de9)
CUnit::CUnit() {
    this->mp_max = 0;
    this->mp = 0;
    this->lastVoicePlaybackTick = 0;
    this->equipmentTokens.fill(nullptr);
    this->sprite = nullptr;
    this->sprite_b = nullptr;
    this->heroSpritePictureName[0] = 0;
    this->render_y = 0;
    this->render_x = 0;
    this->unitFlags = UNIT_FLAG_NONE;
    this->death_state = 0;
    this->heroSpriteArmorMaterial = -1;
    this->gap_0x161 = 0;
    this->gap_0x162 = 0;
    this->gap_0x164 = 0;
    this->serverId = 0;
    this->questFlags = -1;
    this->special_stat_kind = 0;
}

// 46459d (client: 46826a)
CUnit::~CUnit() {
    for (TokenEntry* eq : this->equipmentTokens) {
        if (eq) {
            delete eq;
        }
    }

    if (this->sprite) {
        delete this->sprite;
    }

    if (this->sprite_b) {
        delete this->sprite_b;
    }
}

// 469ffc (client: 46dd6a)
void CUnit::RenderHeroPortrait(const char* str, CBmp64* bmp1, CGameBitmap* bmp2) {
    if (bmp1 != nullptr && bmp1->GetData() != nullptr) {
        memset(bmp1->GetData(), 0, bmp1->GetWidth(0) * bmp1->GetHeight(0) * 2);
    }

    if (bmp2 != nullptr && bmp2->GetData() != nullptr) {
        memset(bmp2->GetData(), 0, bmp2->GetWidth(0) * bmp2->GetHeight(0));
    }

    char sprite_prefix[256] = { 0 };
    strcpy(sprite_prefix, "graphics\\equipment\\");

    switch (this->unitFlags & (UNIT_FLAG_MAGE | UNIT_FLAG_FEMALE)) {
    case 0:
        strcat(sprite_prefix, "mfighter\\");
        break;
    case 2:
        strcat(sprite_prefix, "mmage\\");
        break;
    case 4:
        strcat(sprite_prefix, "ffighter\\");
        break;
    case 6:
        strcat(sprite_prefix, "fmage\\");
        break;
    default:
        break;
    }

    CSprite256* item_sprites[12] = { nullptr };
    CSprite256* extra_sprites[12] = { nullptr };
    // Sprites owned by the TangarLoadItemSprite cache must not be deleted
    // below; deleting them poisons the cache and the next portrait render
    // calls Draw on freed memory.
    bool item_cached[12] = { false };
    bool extra_cached[12] = { false };
    bool unit_cached = false;

    for (int i = 0; i < 12; ++i) {
        if (this->equipmentTokens[i] != nullptr) {
            std::string base_name = sprite_prefix;
            std::string extra_name = sprite_prefix;
            std::string item_name = this->equipmentTokens[i]->GetSpriteName();
            std::string item_name2 = this->equipmentTokens[i]->GetSpriteName();

            base_name += "primary\\";
            base_name += item_name;
            base_name += ".256";

            extra_name += "secondary\\";
            extra_name += item_name2;
            extra_name += ".256";

            // Tangar ITEMPNG_loadPng (client 46E014): PNG replacement for the
            // equipment sprite, if a data\<...>.png twin exists.
            item_sprites[i] = TangarLoadItemSprite(base_name.c_str());
            item_cached[i] = (item_sprites[i] != nullptr);
            if (item_sprites[i] == nullptr)
            {
                item_sprites[i] = new CSprite256(base_name.c_str());
                item_sprites[i]->ResetPalette(1, 1, 0);
            }

            if (i == 3 || i == 8 || i == 9 || (i == 7 && (this->unitFlags & UNIT_FLAG_MAGE) != 0)) {
                extra_sprites[i] = TangarLoadItemSprite(extra_name.c_str());
                extra_cached[i] = (extra_sprites[i] != nullptr);
                if (extra_sprites[i] == nullptr)
                {
                    extra_sprites[i] = new CSprite256(extra_name.c_str());
                    if (extra_sprites[i]) {
                        extra_sprites[i]->ResetPalette(1, 1, 0);
                    }
                }
            }
        }
    }

    char sprite_name[256] = { 0 };
    sprintf(sprite_name, "%s%d.256", sprite_prefix, this->face);

    CSprite256* unit_sprite = nullptr;
    // Tangar ITEMPNG_loadPngChar (client 46E1B0): PNG replacement for the
    // character base sprite.
    unit_sprite = TangarLoadItemSprite(sprite_name);
    unit_cached = (unit_sprite != nullptr);
    if (unit_sprite == nullptr)
    {
        unit_sprite = new CSprite256(sprite_name);
        if (unit_sprite) {
            unit_sprite->ResetPalette(1, 1, 0);
        }
    }

    CBmp64* horse_sprite = nullptr;
    if (0x10 < this->typeId && this->typeId < 0x16) {
        horse_sprite = new CBmp64("graphics\\infowindow\\horse.bmp");
    }

    if (bmp1 != nullptr) {
        bmp1->SelectBitmapForDraw();
    }

    if (horse_sprite != nullptr) {
        horse_sprite->Draw(0, 0, 0, 0, 0);
    }

    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && (this->unitFlags & UNIT_FLAG_MAGE) == 0) {
        if ((this->unitFlags & UNIT_FLAG_FEMALE) == 0) {
            if (g_spr_backm != nullptr) {
                g_spr_backm->Draw(0, 0, 0, 0, 0);
            }
        } else if (g_spr_backf != nullptr) {
            g_spr_backf->Draw(0, 0, 0, 0, 0);
        }
    }

    int first_equipment_state = 0;
    if (this->equipmentTokens[0] != nullptr) {
        first_equipment_state = this->equipmentTokens[0]->IsTwoHandedWeapon();
    }

    if ((this->unitFlags & UNIT_FLAG_MAGE) == 0) {
        if (unit_sprite != nullptr) {
            unit_sprite->Draw(0, 0, 0, 0, 0);
        }

        if (item_sprites[11] != nullptr) {
            item_sprites[11]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[10] != nullptr) {
            item_sprites[10]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[6] != nullptr) {
            item_sprites[6]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[3] != nullptr) {
            item_sprites[3]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[4] != nullptr) {
            item_sprites[4]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[8] != nullptr) {
            item_sprites[8]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[9] != nullptr) {
            item_sprites[9]->Draw(0, 0, 0, 0, 0);
        }
        if (first_equipment_state == 0 && item_sprites[0] != nullptr) {
            item_sprites[0]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[7] != nullptr) {
            item_sprites[7]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[3] != nullptr) {
            extra_sprites[3]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[5] != nullptr) {
            item_sprites[5]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[8] != nullptr) {
            extra_sprites[8]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[9] != nullptr) {
            extra_sprites[9]->Draw(0, 0, 0, 0, 0);
        }
        if (first_equipment_state == 0) {
            if (item_sprites[1] != nullptr) {
                item_sprites[1]->Draw(0, 0, 0, 0, 0);
            }
        } else if (item_sprites[0] != nullptr) {
            item_sprites[0]->Draw(0, 0, 0, 0, 0);
        }

        if (bmp2 != nullptr) {
            bmp2->SelectBitmapForDraw();

            if (item_sprites[11] != nullptr) {
                item_sprites[11]->DrawIndexMask(0, 0, 0, 12);
            }
            if (item_sprites[10] != nullptr) {
                item_sprites[10]->DrawIndexMask(0, 0, 0, 11);
            }
            if (item_sprites[6] != nullptr) {
                item_sprites[6]->DrawIndexMask(0, 0, 0, 7);
            }
            if (item_sprites[3] != nullptr) {
                item_sprites[3]->DrawIndexMask(0, 0, 0, 4);
            }
            if (item_sprites[4] != nullptr) {
                item_sprites[4]->DrawIndexMask(0, 0, 0, 5);
            }
            if (item_sprites[8] != nullptr) {
                item_sprites[8]->DrawIndexMask(0, 0, 0, 9);
            }
            if (item_sprites[9] != nullptr) {
                item_sprites[9]->DrawIndexMask(0, 0, 0, 10);
            }
            if (first_equipment_state == 0 && item_sprites[0] != nullptr) {
                item_sprites[0]->DrawIndexMask(0, 0, 0, 1);
            }
            if (item_sprites[7] != nullptr) {
                item_sprites[7]->DrawIndexMask(0, 0, 0, 8);
            }
            if (extra_sprites[3] != nullptr) {
                extra_sprites[3]->DrawIndexMask(0, 0, 0, 4);
            }
            if (item_sprites[5] != nullptr) {
                item_sprites[5]->DrawIndexMask(0, 0, 0, 6);
            }
            if (extra_sprites[8] != nullptr) {
                extra_sprites[8]->DrawIndexMask(0, 0, 0, 9);
            }
            if (extra_sprites[9] != nullptr) {
                extra_sprites[9]->DrawIndexMask(0, 0, 0, 10);
            }
            if (first_equipment_state == 0) {
                if (item_sprites[1] != nullptr) {
                    item_sprites[1]->DrawIndexMask(0, 0, 0, 2);
                }
            } else if (item_sprites[0] != nullptr) {
                item_sprites[0]->DrawIndexMask(0, 0, 0, 1);
            }
        }
    } else {
        if (item_sprites[7] != nullptr) {
            item_sprites[7]->Draw(0, 0, 0, 0, 0);
        }
        unit_sprite->Draw(0, 0, 0, 0, 0);
        if (item_sprites[11] != nullptr) {
            item_sprites[11]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[9] != nullptr) {
            item_sprites[9]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[9] != nullptr) {
            extra_sprites[9]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[3] != nullptr) {
            item_sprites[3]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[3] != nullptr) {
            extra_sprites[3]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[6] != nullptr) {
            item_sprites[6]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[4] != nullptr) {
            item_sprites[4]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[0] != nullptr) {
            item_sprites[0]->Draw(0, 0, 0, 0, 0);
        }
        if (item_sprites[5] != nullptr) {
            item_sprites[5]->Draw(0, 0, 0, 0, 0);
        }
        if (extra_sprites[7] != nullptr) {
            extra_sprites[7]->Draw(0, 0, 0, 0, 0);
        }

        if (bmp2 != nullptr) {
            bmp2->SelectBitmapForDraw();

            if (item_sprites[7] != nullptr) {
                item_sprites[7]->DrawIndexMask(0, 0, 0, 8);
            }
            unit_sprite->DrawIndexMask(0, 0, 0, 0);
            if (item_sprites[11] != nullptr) {
                item_sprites[11]->DrawIndexMask(0, 0, 0, 12);
            }
            if (item_sprites[9] != nullptr) {
                item_sprites[9]->DrawIndexMask(0, 0, 0, 10);
            }
            if (extra_sprites[9] != nullptr) {
                extra_sprites[9]->DrawIndexMask(0, 0, 0, 10);
            }
            if (item_sprites[3] != nullptr) {
                item_sprites[3]->DrawIndexMask(0, 0, 0, 4);
            }
            if (extra_sprites[3] != nullptr) {
                extra_sprites[3]->DrawIndexMask(0, 0, 0, 4);
            }
            if (item_sprites[6] != nullptr) {
                item_sprites[6]->DrawIndexMask(0, 0, 0, 7);
            }
            if (item_sprites[4] != nullptr) {
                item_sprites[4]->DrawIndexMask(0, 0, 0, 5);
            }
            if (item_sprites[8] != nullptr) {
                item_sprites[8]->DrawIndexMask(0, 0, 0, 9);
            }
            if (item_sprites[0] != nullptr) {
                item_sprites[0]->DrawIndexMask(0, 0, 0, 1);
            }
            if (item_sprites[5] != nullptr) {
                item_sprites[5]->DrawIndexMask(0, 0, 0, 6);
            }
            if (extra_sprites[7] != nullptr) {
                extra_sprites[7]->DrawIndexMask(0, 0, 0, 8);
            }
        }
    }

    if (str != nullptr) {
        bmp1->FlipVertical();
        bmp1->WriteFile(str, bmp2);
    }

    uint8_t palette_data[256 * 4] = { 0 };
    for (int i = 0; i < 0x100; ++i) {
        palette_data[i * 4 + 0] = ((uint8_t)i & 0xF) * 8 - 0x80;
        palette_data[i * 4 + 1] = ((uint8_t)i & 0xF) * 8 - 0x80;
        palette_data[i * 4 + 2] = ((uint8_t)i & 0xF) * 8 - 0x80;
    }

    if (bmp2 != nullptr) {
        bmp2->palette_data = palette_data;
        bmp2->ResetPalette(1, 1, 0);
    }

    for (int i = 0; i < 12; ++i) {
        if (!item_cached[i]) {
            delete item_sprites[i];
        }
        item_sprites[i] = nullptr;

        if (!extra_cached[i]) {
            delete extra_sprites[i];
        }
        extra_sprites[i] = nullptr;
    }

    if (unit_sprite != nullptr && !unit_cached) {
        delete unit_sprite;
    }

    if (str != nullptr) {
        this->unitFlags &= ~UNIT_FLAG_EQUIP_CHANGED;
    }

    if (this->action == ACTION_ATTACK || this->action == ACTION_SHOOT || this->action == ACTION_CAST) {
        this->action = ACTION_NONE;
        this->phase = 0;
        this->walk_cycle_index = -1;
        this->action_phase = 0;
        this->action_segments = 0;
    }

    if (horse_sprite != nullptr) {
        delete horse_sprite;
    }
}


// 46b0d7 (client: 46ee45)
void CUnit::CopyFromUnit(const Unit& uni) {
    this->typeId = uni.typeId;
    this->ApplyFace(uni.face);
    this->body = uni.body;
    this->mind = uni.mind;
    this->reaction = uni.reaction;
    this->spirit = uni.spirit;
    this->hp = uni.hp;
    this->hp_max = uni.hp_max;
    this->mp = uni.mp;
    this->mp_max = uni.mp_max;
    this->attack = uni.hit_values.attack;
    this->defence = uni.protections.defense;
    this->absorb = uni.protections.absorption;
    this->damage_min = uni.hit_values.physical_damage_min;
    this->damage_spread = uni.hit_values.physical_damage_spread;
    this->speed = uni.speed;
    this->scan_range = uni.scan_range;
    this->serverId = uni.server_id;
    this->carrying_weight_100g = uni.carrying_weight_100g;

    if (((Unit&)uni).IsHumanoid() == 0) { //FIXME when this method become const
        this->skill_levels[0] = uni.protections.weapon_protections[weapon_attack::blade];
        this->skill_levels[1] = uni.protections.weapon_protections[weapon_attack::axe];
        this->skill_levels[2] = uni.protections.weapon_protections[weapon_attack::bludgeon];
        this->skill_levels[3] = uni.protections.weapon_protections[weapon_attack::pike];
        this->skill_levels[4] = uni.protections.weapon_protections[weapon_attack::shooting];
    } else {
        Humanoid& hum = (Humanoid&)uni;
        this->skill_levels[0] = hum.hit_values.skill_levels[1];
        this->skill_levels[1] = hum.hit_values.skill_levels[2];
        this->skill_levels[2] = hum.hit_values.skill_levels[3];
        this->skill_levels[3] = hum.hit_values.skill_levels[4];
        this->skill_levels[4] = hum.hit_values.skill_levels[5];

        this->experience_per_sphere[0] = hum.experience_per_sphere[0];
        this->experience_per_sphere[1] = hum.experience_per_sphere[1];
        this->experience_per_sphere[2] = hum.experience_per_sphere[2];
        this->experience_per_sphere[3] = hum.experience_per_sphere[3];
        this->experience_per_sphere[4] = hum.experience_per_sphere[4];

        this->exp_summary = this->experience_per_sphere[0] + this->experience_per_sphere[1] + this->experience_per_sphere[2] + this->experience_per_sphere[3] + this->experience_per_sphere[4];

        PacketUnitStateVec* local_20 = &g_Director->packets.packet_unit_state_vec;
        local_20->entry_count = 0;
        local_20->start_index = 0;
        local_20->data_size = 0;

        if (uni.weapon) {
            uni.weapon->StoreToPacket(local_20, 0);
        } else {
            Item itm;
            itm.StoreToPacket(local_20, 0);
        }

        if (uni.shield) {
            uni.shield->StoreToPacket(local_20, 0);
        } else {
            Item itm;
            itm.StoreToPacket(local_20, 0);
        }

        for (int i = 3; i < 13; i++) {
            if (hum.equipment[i]) {
                hum.equipment[i]->StoreToPacket(local_20, 0);
            } else {
                Item itm;
                itm.StoreToPacket(local_20, 0);
            }
        }

        uint8_t* pdata = local_20->data;
        for (int i = 0; i < 12; i++) {
            if (this->equipmentTokens[i]) {
                delete this->equipmentTokens[i];
            }

            TokenEntry* te = new TokenEntry(&pdata, 0);
            if (te->item_id == 0) {
                delete te;
                this->equipmentTokens[i] = nullptr;
            } else {
                te->slot_code = 1;
                this->equipmentTokens[i] = te;
            }
        }
    }

    this->magic_protect[0] = uni.protections.magic_protections[1];
    this->magic_protect[1] = uni.protections.magic_protections[2];
    this->magic_protect[2] = uni.protections.magic_protections[3];
    this->magic_protect[3] = uni.protections.magic_protections[4];
    this->magic_protect[4] = uni.protections.magic_protections[5];

    if (this->typeId == unit_type::bee || this->typeId == unit_type::spider || this->typeId == unit_type::bat) {
        this->special_stat_kind = 2;
    } else {
        this->special_stat_kind = 0;
    }

    this->ReloadSprite();
}

// 46b7d2 (client: 46f540)
void CUnit::ApplyFace(int32_t _face) {

    this->face = _face;

    if (this->typeId >= unit_type::hero_sprite_base && this->typeId < unit_type::monster_first) {
        this->unitFlags &= UNIT_FLAG_HIDDEN;
        this->unitFlags |=(UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_EQUIP_CHANGED);

        this->typeId -= unit_type::hero_fighter_male;

        if ((this->typeId & 1) != 0) {
            this->unitFlags |= UNIT_FLAG_FEMALE;
        }

        if ((this->typeId & 2) != 0) {
            this->unitFlags |= UNIT_FLAG_MAGE;
        }

        this->typeId = 1;
    } else if (this->typeId < unit_type::boss_a) {
        this->unitFlags &= UNIT_FLAG_HIDDEN;
        this->unitFlags |=(UNIT_FLAG_CREATURE | UNIT_FLAG_EQUIP_CHANGED);

        if ((this->face & 0x80) != 0) {
            this->unitFlags |= UNIT_FLAG_FEMALE;
        }

        this->face &= ~0x80;

        if (this->typeId == unit_type::npc_mage || this->typeId == unit_type::npc_druid) {
            this->unitFlags |= UNIT_FLAG_MAGE;
        }
    }
}

static bool HasClubman2hSprites(const char* armor_dir) {
    std::string base;
    base = StrFormat("graphics\\units\\%s\\clubman2h\\sprites", armor_dir);
    ResArchiveFile spr;
    ResArchiveFile sprb;
    return spr.Open((base + ".256").c_str(), BinaryFile::kRead) != FALSE &&
           sprb.Open((base + "b.256").c_str(), BinaryFile::kRead) != FALSE;
}

// 46b91c (client: 46f688)
void CUnit::ReloadSprite() {
    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        std::string sname;

        if (this->action == ACTION_DIE) {
            sname = "unarmed";
            if ((this->unitFlags & UNIT_FLAG_MAGE) != 0 /* && strcmp(local_c8, "unarmed") == 0 */) {
                sname = "mage_st";
            }
        } else {
            int32_t hero_id = 0;

            if (this->equipmentTokens[0] != nullptr) {
                hero_id = this->equipmentTokens[0]->GetId() - 1;
            }

            sname = txt_heropicture.GetLine(hero_id);

            if (this->equipmentTokens[1] != NULL) {
                sname += "_";
            }

            // War Hammer (weapon id 12 -> heropicture line 11) shares "axeman2h" in
            // retail heropicture.txt. Prefer the dedicated "clubman2h" sprite set when
            // present, falling back to "axeman2h" if the assets are not installed.
            if (hero_id == 11 && sname == "axeman2h") {
                const char* armor_dir = "heroes_l";
                if ((this->unitFlags & UNIT_FLAG_MAGE) != 0) {
                    armor_dir = "heroes";
                } else if (this->equipmentTokens[7] != nullptr) {
                    armor_dir = g_CUnitMaterialSpritePaths[this->equipmentTokens[7]->GetMaterial()].c_str();
                }
                if (HasClubman2hSprites(armor_dir)) {
                    sname = "clubman2h";
                }
            }

            if ((this->unitFlags & UNIT_FLAG_MAGE) != 0 && sname == "unarmed") {
                sname = "mage";
            }
        }

        bool do_reload = sname != this->heroSpritePictureName;

        if ((this->unitFlags & UNIT_FLAG_MAGE) == 0) {
            if (this->equipmentTokens[7] == nullptr) {
                if (this->heroSpriteArmorMaterial != -1) {
                    do_reload = true;
                }
            } else if (this->heroSpriteArmorMaterial == -1) {
                do_reload = true;
            }
        }

        if (do_reload) {
            if (this->sprite) {
                delete this->sprite;
            }

            if (this->sprite_b) {
                delete this->sprite_b;
            }

            std::string sprite_name = "graphics\\units\\";

            if (this->unitFlags & UNIT_FLAG_MAGE) {
                sprite_name += "heroes";
            } else if (this->equipmentTokens[7] == nullptr) {
                this->heroSpriteArmorMaterial = -1;
                sprite_name += "heroes_l";
            } else {
                sprite_name += g_CUnitMaterialSpritePaths[this->equipmentTokens[7]->GetMaterial()];
                this->heroSpriteArmorMaterial = this->equipmentTokens[7]->GetMaterial();
            }

            sprite_name += "\\";
            sprite_name += sname;

            std::string sprite_name_b = sprite_name;

            sprite_name += "\\sprites.256";
            sprite_name_b += "\\spritesb.256";

            this->sprite = new CSprite256(sprite_name.c_str());
            this->sprite_b = new CSprite256(sprite_name_b.c_str());

            strcpy(this->heroSpritePictureName, sname.c_str());

            if (strcmp(this->heroSpritePictureName, "unarmed") == 0) {
                this->typeId = 1;
            } else if (strcmp(this->heroSpritePictureName, "unarmed_") == 0) {
                this->typeId = 2;
            } else if (strcmp(this->heroSpritePictureName, "swordsman") == 0) {
                this->typeId = 3;
            } else if (strcmp(this->heroSpritePictureName, "swordsman_") == 0) {
                this->typeId = 4;
            } else if (strcmp(this->heroSpritePictureName, "swordsman2h") == 0) {
                this->typeId = 5;
            } else if (strcmp(this->heroSpritePictureName, "axeman") == 0) {
                this->typeId = 7;
            } else if (strcmp(this->heroSpritePictureName, "axeman_") == 0) {
                this->typeId = 8;
            } else if (strcmp(this->heroSpritePictureName, "axeman2h") == 0) {
                this->typeId = 9;
            } else if (strcmp(this->heroSpritePictureName, "clubman2h") == 0) {
                this->typeId = 9;
            } else if (strcmp(this->heroSpritePictureName, "clubman") == 0) {
                this->typeId = 10;
            } else if (strcmp(this->heroSpritePictureName, "clubman_") == 0) {
                this->typeId = 11;
            } else if (strcmp(this->heroSpritePictureName, "pikeman") == 0) {
                this->typeId = 12;
            } else if (strcmp(this->heroSpritePictureName, "pikeman_") == 0) {
                this->typeId = 13;
            } else if (strcmp(this->heroSpritePictureName, "archer") == 0) {
                this->typeId = 14;
            } else if (strcmp(this->heroSpritePictureName, "bowman") == 0) {
                this->typeId = 14;
            } else if (strcmp(this->heroSpritePictureName, "xbowman") == 0) {
                this->typeId = 15;
            } else if (strcmp(this->heroSpritePictureName, "mage") == 0) {
                this->typeId = unit_type::npc_mage;
            } else if (strcmp(this->heroSpritePictureName, "mage_st") == 0) {
                this->typeId = unit_type::npc_druid;
            }
        }
    }
}

// 46246b (client: 466071)
void CGameObject::DrawBarFill(int32_t left, int32_t right, int32_t y, int32_t fill_width, uint16_t color_lo, uint16_t color_mid, uint16_t color_hi) {
    VisPlayingArea* map = this->pMapObject;
    if (map->show_hp != 0 && this->IsSelected() == 0) {
        ShadowRect(Rect(left + 4, y - 2, left + fill_width + 4, y + 2), shadow_level::char_selected);
        FillRectClipped(left + 4, y - 2, left + fill_width + 4, y - 1, color_hi);
        FillRectClipped(left + 4, y - 1, left + fill_width + 4, y, color_lo);
        FillRectClipped(left + 4, y, left + fill_width + 4, y + 1, color_mid);
        FillRectClipped(left + 4, y + 1, left + fill_width + 4, y + 2, color_hi);
        return;
    }

    FillRectColorSimple(left + 4, y - 2, right - 4, y + 2, GetColorRGB(0x40, 0x40, 0x40));
    FillRectColorSimple(left + 4, y - 1, right - 4, y, GetColorRGB(0x80, 0x80, 0x80));
    FillRectColorSimple(left + 4, y, right - 4, y + 1, GetColorRGB(0x60, 0x60, 0x60));
    FillRectColorSimple(left + 4, y - 2, left + fill_width + 4, y + 2, color_hi);
    FillRectColorSimple(left + 4, y - 1, left + fill_width + 4, y, color_lo);
    FillRectColorSimple(left + 4, y, left + fill_width + 4, y + 1, color_mid);
}

void CGameObject::DrawBarFillGPU(int32_t left, int32_t right, int32_t y, int32_t fill_width, uint16_t color_lo, uint16_t color_mid, uint16_t color_hi) {
    VisPlayingArea* map = this->pMapObject;
    if (map->show_hp != 0 && this->IsSelected() == 0) {
        GetSpriteGL3().DrawDarkenRect(left + 4, y - 2, fill_width, 4, shadow_level::char_selected);
        GetSpriteGL3().DrawRectAdd(left + 4, y - 2, fill_width, 1, color_hi);
        GetSpriteGL3().DrawRectAdd(left + 4, y - 1, fill_width, 1, color_lo);
        GetSpriteGL3().DrawRectAdd(left + 4, y, fill_width, 1, color_mid);
        GetSpriteGL3().DrawRectAdd(left + 4, y + 1, fill_width, 1, color_hi);
        return;
    }

    int32_t bar_w = right - left - 8;
    GetSpriteGL3().DrawRect(left + 4, y - 2, bar_w, 4, GetColorRGB(0x40, 0x40, 0x40));
    GetSpriteGL3().DrawRect(left + 4, y - 1, bar_w, 1, GetColorRGB(0x80, 0x80, 0x80));
    GetSpriteGL3().DrawRect(left + 4, y, bar_w, 1, GetColorRGB(0x60, 0x60, 0x60));
    GetSpriteGL3().DrawRect(left + 4, y - 2, fill_width, 4, color_hi);
    GetSpriteGL3().DrawRect(left + 4, y - 1, fill_width, 1, color_lo);
    GetSpriteGL3().DrawRect(left + 4, y, fill_width, 1, color_mid);
}

// 4627bb (client: 4663b3)
void CGameObject::DrawControlGroupNumber(int32_t x, int32_t y) {
    VisPlayingArea* map = this->pMapObject;
    int32_t group = this->GetControlGroup();
    if (group < 0) {
        return;
    }

    char buf[20];
    sprintf(buf, "%d", group);

    uint16_t* shadow = clrsh_ShockingBlack;
    if (map->show_hp != 0 && this->IsSelected() == 0) {
        shadow = clrsh_TechBlack;
    }
    g_font3->DrawTextWithShadow(x, y, buf, CGameFont::ALIGN_LEFT_TOP, shadow, 1);
}

// 466a78 (client: 46a757)
void CUnit::DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt) {
    this->DrawHealthBarImpl(tile_x, tile_y, hgt, false);
}

void CUnit::DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt) {
    this->DrawHealthBarImpl(tile_x, tile_y, hgt, true);
}

void CUnit::DrawHealthBarImpl(int32_t tile_x, int32_t tile_y, int32_t hgt, bool gpu) {
    if (this->death_state >= 5) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;

    if (this->FindEffectTimer(0x20) >= 0 && map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
        return;
    }

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    int32_t left = this->centerScreenX - vfx->center_x + vfx->selection.left;
    int32_t top = this->centerScreenY - vfx->center_y - this->terrainHeightOffset + vfx->selection.top - this->z_pos;
    int32_t bottom = this->centerScreenY - vfx->center_y - this->terrainHeightOffset + vfx->selection.bottom - this->z_pos;
    int32_t right = this->centerScreenX - vfx->center_x + vfx->selection.right;

    int32_t y = top;

    if (gpu) {
        GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, left, y - 2, 0, 0, 4, 4);
        GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, right - 4, y - 2, 0, 0, 4, 4);
    } else {
        gfx_ball->DrawSubRectMasked(left, y - 2, 0, 0, 4, 4);
        gfx_ball->DrawSubRectMasked(right - 4, y - 2, 0, 0, 4, 4);
    }

    uint16_t color_lo;
    uint16_t color_mid;
    uint16_t color_hi;
    if (this->hp < this->hp_max / 4) {
        color_lo = GetColorRGB(0xFF, 0, 0);
        color_mid = GetColorRGB(0xC0, 0, 0);
        color_hi = GetColorRGB(0x80, 0, 0);
    } else if (this->hp < this->hp_max / 2) {
        color_lo = GetColorRGB(0xFF, 0xFF, 0);
        color_mid = GetColorRGB(0xC0, 0xC0, 0);
        color_hi = GetColorRGB(0x80, 0x80, 0);
    } else {
        color_lo = GetColorRGB(0, 0xFF, 0);
        color_mid = GetColorRGB(0, 0xC0, 0);
        color_hi = GetColorRGB(0, 0x80, 0);
    }

    uint16_t add_mask = g_ColorAddMask;
    if (map->show_hp != 0 && this->IsSelected() == 0) {
        color_lo = (color_lo >> 1) & add_mask;
        color_mid = (color_mid >> 1) & add_mask;
        color_hi = (color_hi >> 1) & add_mask;
    }

    // CRASH_fix_46AD10 (client 46AD10): clamp hp to hp_max; hp_max == 0 -> fill 0
    if (this->hp > this->hp_max) {
        this->hp = this->hp_max;
    }
    int32_t fill = this->hp_max != 0 ? this->hp * (right - left - 8) / this->hp_max : 0;
    if (fill == 0 && this->hp != 0) {
        fill = 1;
    }
    if (gpu) {
        this->DrawBarFillGPU(left, right, y, fill, color_lo, color_mid, color_hi);
    } else {
        this->DrawBarFill(left, right, y, fill, color_lo, color_mid, color_hi);
    }

    if (this->mp_max > 0) {
        y += 4;
        color_lo = GetColorRGB(0, 0, 0xFF);
        color_mid = GetColorRGB(0, 0, 0xC0);
        color_hi = GetColorRGB(0, 0, 0x80);
        if (map->show_hp != 0 && this->IsSelected() == 0) {
            color_lo = (color_lo >> 1) & add_mask;
            color_mid = (color_mid >> 1) & add_mask;
            color_hi = (color_hi >> 1) & add_mask;
        }

        int32_t mp_fill = this->mp * (right - left - 8) / this->mp_max;
        if (mp_fill == 0) {
            mp_fill = 1;
        }

        if (gpu) {
            GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, left, y - 2, 0, 0, 4, 4);
            GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, right - 4, y - 2, 0, 0, 4, 4);
            this->DrawBarFillGPU(left, right, y, mp_fill, color_lo, color_mid, color_hi);
        } else {
            gfx_ball->DrawSubRectMasked(left, y - 2, 0, 0, 4, 4);
            gfx_ball->DrawSubRectMasked(right - 4, y - 2, 0, 0, 4, 4);
            this->DrawBarFill(left, right, y, mp_fill, color_lo, color_mid, color_hi);
        }
    }

    // rawgl3: подписи (номер контрольной группы, имя/клан, квест) — на GPU,
    // если health-bar рисуется через SpriteGL3 (иначе остаётся CPU-блит).
    this->DrawControlGroupNumber(left, y + 4);

    MainWindow* main_wnd = GetMainWindow();
    if (main_wnd->net_session.internet_game != 0 && main_wnd->hat_settings.ishat != 0 &&
        main_wnd->hat_settings.deathmatch == 2 && (this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        if (map->cursor_over_obj_last_index == this->map_player->index) {
            if (gpu) {
                GetSpriteGL3().DrawSprite(right - 0xa, bottom - 0x40, 0, g_ca16_yourflag, nullptr, 0, false);
            } else {
                g_ca16_yourflag->Draw(right - 0xa, bottom - 0x40, 0, 0, 0);
            }
        }
        if (map->last_focus_obj_index == this->map_player->index) {
            if (gpu) {
                GetSpriteGL3().DrawSprite(right, bottom - 0x3d, 0, g_ca16_missionflag, nullptr, 0, false);
            } else {
                g_ca16_missionflag->Draw(right, bottom - 0x3d, 0, 0, 0);
            }
        }
    }
    int32_t session_mode = main_wnd->sessionMode;
    if (session_mode == SESSION_LOCAL_BATTLE || g_settings.ClanNames == 0 || this->unit_name[0] == 0 || (this->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0) {
        if (session_mode != SESSION_LOCAL_BATTLE && g_settings.ClanNames != 0) {
            int32_t quest_flag = 0;
            auto pos = map->quest_map->quests_map.begin();
            while (pos != map->quest_map->quests_map.end()) {
                uint32_t quest_id;
                Quest* quest;
                auto _cur_pos = pos++; quest_id = _cur_pos->first; quest = _cur_pos->second;

                if (quest->IsInWork() != 0) {
                    uint32_t obj = quest->GetObj();
                    if (this->unit_id == obj) {
                        if (quest->Kind() != Quest::KIND_KILL_GROUP && quest->Kind() != Quest::KIND_INTERCEPT_GROUP) {
                            quest_flag = 1;
                        }
                    } else if (this->typeId == static_cast<int32_t>(obj & 0xFF) && this->face == static_cast<int32_t>(obj >> 8) && quest->Kind() == Quest::KIND_KILL_N) {
                        quest_flag = 1;
                    } else if (this->questFlags == obj && (quest->Kind() == Quest::KIND_KILL_GROUP || quest->Kind() == Quest::KIND_INTERCEPT_GROUP)) {
                        quest_flag = 1;
                    } else if (this->map_player->index == obj && quest->Kind() == Quest::KIND_KILL_INN_DEFENDERS) {
                        quest_flag = 1;
                    }
                }
            }

            if (quest_flag != 0) {
                g_font2->DrawTxt((left + right) / 2, y - 0xF, TxtFile::AllLines[0x15A], CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
                g_font2->DrawTxt((left + right) / 2, y - 0x19, TxtFile::AllLines[0x159], CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
            }
        }
        return;
    }

    if (this->clan_name[0] != 0) {
        g_font2->DrawTxt((left + right) / 2, y - 0xF, this->clan_name, CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
        g_font2->DrawTxt((left + right) / 2, y - 0x19, this->unit_name, CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
    } else {
        // Admin nicknames ("Administrator <char>" etc.) draw as a
        // title line above the character name instead of one long line.
        const char* mp_name = this->map_player->name;
        const char* title = nullptr;
        const char* char_name = mp_name;
        if (strncmp(mp_name, "Administrator ", 14) == 0) {
            title = "Administrator";
            char_name = mp_name + 14;
        } else if (strncmp(mp_name, "GameMaster ", 11) == 0) {
            title = "GameMaster";
            char_name = mp_name + 11;
        } else if (strncmp(mp_name, "TournamentMaster ", 17) == 0) {
            title = "TournamentMaster";
            char_name = mp_name + 17;
        } else if (strncmp(mp_name, "BalanceMaker ", 13) == 0) {
            title = "BalanceMaker";
            char_name = mp_name + 13;
        }
        if (title != nullptr) {
            g_font2->DrawTxt((left + right) / 2, y - 0xF, char_name, CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
            g_font2->DrawTxt((left + right) / 2, y - 0x19, title, CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
            return;
        }
        g_font2->DrawTxt((left + right) / 2, y - 0xF, this->unit_name, CGameFont::ALIGN_HCENTER, g_colors_human_pals[this->map_player->color]);
    }
}

// 464974 (client: 468640)
void CUnit::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->death_state >= 5) {
        return;
    }

    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * 65536.0);
    (void)sun_angle; // computed but never used in the original binary

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    int32_t file_idx = vfx->file;
    int32_t palette_id = vfx->palette;
    int32_t flip = 0;
    int32_t base_phases = vfx->move_phases + vfx->move_begin_phases;
    int32_t dir8 = ((this->dir - 8) & 0xE) >> 1;
    if (vfx->flip != 0 && dir8 > 4) {
        dir8 = 8 - dir8;
        flip = 1;
    }

    int32_t vfx_idx = this->typeId;

    for (int32_t i = 0; i < IntSize(this->transientVisualElements); i++) {
        TransientVisualElement* elem = &this->transientVisualElements[i];
        if (elem->z > 0) {
            ProjectileInfo* proj = g_ProjectileInfos[elem->vfx_type];
            int32_t x = this->centerScreenX + elem->x - proj->width / 2;
            int32_t y = this->centerScreenY - this->terrainHeightOffset - this->z_pos + elem->y - proj->height / 2 - elem->z;
            proj->GetSprite()->Draw(x, y, elem->phase, 0, 0);
        }
    }

    int32_t frame = 0;
    switch (this->last_action) {
    case 0:
        if (this->death_state == 0 && vfx->idle_phases != 0) {
            int32_t idle_frame = 0;
            if (vfx->idle_anim_frame_cnt > 0) {
                int32_t idle_phase = (std::max)(this->phase, 0) % vfx->idle_anim_frame_cnt;
                idle_frame = vfx->idle_anim_frames[idle_phase];
            }
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 0x10 + idle_frame;
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + idle_frame;
            }
        } else if (this->death_state == 1) {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases) * 5 + (dir8 + 1) * dying_vfx->dying_phases + 8;
            } else {
                frame = (dir8 + 1) * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 0xF;
            }
        } else if (this->death_state <= 1 || g_VFX_info[vfx->dying]->bone_phases == 0) {
            frame = (this->dir - 8) & 0xF;
            if (vfx->flip != 0 && frame > 8) {
                frame = 0x10 - frame;
                flip = 1;
            }
        } else {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            // boneidle.xck (468bd9, 468c34): units with both idle and bone phases (e.g. Demon/star)
            // interleave them per direction, so stride by idle_phases when present, else bone_phases.
            int32_t corpse_dir_phases = dying_vfx->idle_phases != 0 ? dying_vfx->idle_phases : dying_vfx->bone_phases;
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 5 + dir8 * corpse_dir_phases + 9 + this->death_state - 2;
            } else {
                frame = dir8 * corpse_dir_phases + (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 8 + 0x10 + this->death_state - 2;
            }
        }
        break;
    case 1:
        {
            int32_t move_frame = 0;
            if (vfx->move_anim_frame_cnt > 0) {
                int32_t move_phase = (std::max)(this->phase, 0) % vfx->move_anim_frame_cnt;
                move_frame = vfx->move_anim_frames[move_phase];
            }
            if (vfx->flip != 0) {
                frame = dir8 * base_phases + vfx->move_begin_phases + 9 + move_frame;
            } else {
                frame = dir8 * base_phases + vfx->move_begin_phases + 0x10 + move_frame;
            }
        }
        break;
    case 3:
    case 7:
    case 8:
        {
            int32_t attack_frame = 0;
            if (vfx->attack_anim_frame_cnt > 0) {
                int32_t attack_phase = (std::min)((std::max)(this->phase, 0), vfx->attack_anim_frame_cnt - 1);
                attack_frame = vfx->attack_anim_frames[attack_phase];
            }
            if (vfx->flip != 0) {
                frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + attack_frame;
            } else {
                frame = dir8 * vfx->attack_phases + base_phases * 8 + 0x10 + attack_frame;
            }
        }
        break;
    case 5:
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 0x10 - frame;
            flip = 1;
        }
        break;
    case 6: {
        vfx_idx = vfx->dying;
        UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
        file_idx = dying_vfx->file;
        base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
        dir8 = ((this->dir - 8) & 0xE) >> 1;
        if (dying_vfx->flip != 0 && dir8 > 4) {
            dir8 = 8 - dir8;
            flip = 1;
        }
        if (dying_vfx->flip != 0) {
            frame = (base_phases + dying_vfx->attack_phases) * 5 + dir8 * dying_vfx->dying_phases + 9 + this->phase / 2;
        } else {
            frame = dir8 * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 0x10 + this->phase / 2;
        }
        break;
    }
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 0x10 - frame;
            flip = 1;
        }
    }

    CGamePalette tmp_palette;
    CGamePalette* palette;
    if (palette_id == 0) {
        int32_t color = this->map_player->color;
        if (color < 0 || color >= IntSize(g_Human_palettes)) {
            color = 0xF;
        }
        palette = g_Human_palettes[color];
    } else if (palette_id == 1) {
        palette = g_VFX_info[vfx_idx]->GetPalette(0);
    } else {
        palette = g_VFX_info[vfx_idx]->GetPalette(this->face - 1);
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        if (palette_id == 0) {
            palette = g_Human_palettes[0x10];
        } else {
            palette = &tmp_palette;
            tmp_palette.SetPalette((RGBQUAD*)g_VFX_info[vfx_idx]->GetPaletteData(0), 0x10, 5, 0);
        }
    }

    if (map->hovered_unit == this && main_wnd->drag_entry == NULL) {
        light = 0;
    }

    UnitVFXInfo* draw_vfx = g_VFX_info[vfx_idx];
    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        if (this->sprite->GetFrameCount() <= frame) {
            return;
        }
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (this->FindEffectTimer(0x20) < 0) {
            this->sprite->DrawWithPalette(x, y, frame, light, palette, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            this->sprite->DrawWithPaletteBlend(x, y, frame, light, palette, flip);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite_b->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite_b->GetHeight(frame) / 2;
        x = this->centerScreenX - cx;
        y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (g_settings.Smoothing != 0) {
            this->sprite_b->DrawWithPaletteBlend(x, y, frame, light, palette, flip);
        }
    } else {
        // result unused in the original binary (was IsKindOf(CAirUnit))
        UnitGfxFile* gfx_file = g_UnitGfxFiles[file_idx];
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSprite()->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSprite()->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (this->FindEffectTimer(0x20) < 0) {
            gfx_file->GetSprite()->DrawWithPalette(x, y, frame, light, palette, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            gfx_file->GetSprite()->DrawWithPaletteBlend(x, y, frame, light, palette, flip);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSpriteB()->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSpriteB()->GetHeight(frame) / 2;
        x = this->centerScreenX - cx;
        y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (g_settings.Smoothing != 0 || this->typeId == unit_type::ghost) {
            gfx_file->GetSpriteB()->DrawWithPaletteBlend(x, y, frame, light, palette, flip);
        }
    }

    for (int32_t i = 0; i < IntSize(this->transientVisualElements); i++) {
        TransientVisualElement* elem = &this->transientVisualElements[i];
        if (elem->z <= 0) {
            ProjectileInfo* proj = g_ProjectileInfos[elem->vfx_type];
            int32_t x = this->centerScreenX + elem->x - proj->width / 2;
            int32_t y = this->centerScreenY - this->terrainHeightOffset - this->z_pos + elem->y - proj->height / 2 - elem->z;
            proj->GetSprite()->Draw(x, y, elem->phase, 0, 0);
        }
    }
}

// 465b5a (client: 469826)
void CUnit::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->death_state >= 5) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * 65536.0);

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    int32_t file_idx = vfx->file;
    int32_t flip = 0;
    int32_t base_phases = vfx->move_phases + vfx->move_begin_phases;
    int32_t dir8 = ((this->dir - 8) & 0xE) >> 1;
    if (vfx->flip != 0 && dir8 > 4) {
        dir8 = 8 - dir8;
        flip = 1;
    }

    int32_t vfx_idx = this->typeId;

    int32_t frame = 0;
    switch (this->last_action) {
    case 0:
        if (this->death_state == 0 && vfx->idle_phases != 0) {
            int32_t idle_frame = 0;
            if (vfx->idle_anim_frame_cnt > 0) {
                this->phase = (std::max)(this->phase, 0) % vfx->idle_anim_frame_cnt;
                idle_frame = vfx->idle_anim_frames[this->phase];
            }
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 16 + idle_frame;
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + idle_frame;
            }
        } else if (this->death_state == 1) {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases) * 5 + (dir8 + 1) * dying_vfx->dying_phases + 8;
            } else {
                frame = (dir8 + 1) * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 15;
            }
        } else if (this->death_state <= 1 || g_VFX_info[vfx->dying]->bone_phases == 0) {
            frame = (this->dir - 8) & 0xF;
            if (vfx->flip != 0 && frame > 8) {
                frame = 16 - frame;
                flip = 1;
            }
        } else {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            // boneidle.xck (469c2f, 469c87): units with both idle and bone phases (e.g. Demon/star)
            // interleave them per direction, so stride by idle_phases when present, else bone_phases.
            int32_t corpse_dir_phases = dying_vfx->idle_phases != 0 ? dying_vfx->idle_phases : dying_vfx->bone_phases;
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 5 + dir8 * corpse_dir_phases + 7 + this->death_state;
            } else {
                frame = dir8 * corpse_dir_phases + (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 8 + 14 + this->death_state;
            }
        }
        break;
    case 1:
        {
            int32_t move_frame = 0;
            if (vfx->move_anim_frame_cnt > 0) {
                int32_t move_phase = (std::max)(this->phase, 0) % vfx->move_anim_frame_cnt;
                move_frame = vfx->move_anim_frames[move_phase];
            }
            if (vfx->flip != 0) {
                frame = dir8 * base_phases + vfx->move_begin_phases + 9 + move_frame;
            } else {
                frame = dir8 * base_phases + vfx->move_begin_phases + 16 + move_frame;
            }
        }
        break;
    case 3:
    case 7:
    case 8:
        {
            int32_t attack_frame = 0;
            if (vfx->attack_anim_frame_cnt > 0) {
                int32_t attack_phase = (std::min)((std::max)(this->phase, 0), vfx->attack_anim_frame_cnt - 1);
                attack_frame = vfx->attack_anim_frames[attack_phase];
            }
            if (vfx->flip != 0) {
                frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + attack_frame;
            } else {
                frame = dir8 * vfx->attack_phases + base_phases * 8 + 16 + attack_frame;
            }
        }
        break;
    case 5:
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 16 - frame;
            flip = 1;
        }
        break;
    case 6: {
        vfx_idx = vfx->dying;
        UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
        file_idx = dying_vfx->file;
        base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
        dir8 = ((this->dir - 8) & 0xE) >> 1;
        if (dying_vfx->flip != 0 && dir8 > 4) {
            dir8 = 8 - dir8;
            flip = 1;
        }
        if (dying_vfx->flip != 0) {
            frame = (base_phases + dying_vfx->attack_phases) * 5 + dir8 * dying_vfx->dying_phases + 9 + this->phase / 2;
        } else {
            frame = dir8 * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 16 + this->phase / 2;
        }
        break;
    }
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 16 - frame;
            flip = 1;
        }
    }

    UnitVFXInfo* draw_vfx = g_VFX_info[vfx_idx];
    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        if (this->sprite->GetFrameCount() <= frame) {
            return;
        }
        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * (this->sprite->GetHeight(frame) / 2 + draw_vfx->height / 2 - draw_vfx->center_y));
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx - shadow_offset;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0) {
            this->sprite->DrawShadowed(x, y, frame, g_DeltaCLR.shade_delta, sun_angle, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            this->sprite->DrawShadowed(x, y, frame, g_DeltaCLR.lit_delta, sun_angle, flip);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite_b->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite_b->GetHeight(frame) / 2;
        x = this->centerScreenX - cx - shadow_offset;
        y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0 && g_settings.Smoothing != 0) {
            this->sprite_b->DrawShadowed(x, y, frame, g_DeltaCLR.lit_delta, sun_angle, flip);
        }
    } else {
        UnitGfxFile* gfx_file = g_UnitGfxFiles[file_idx];
        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * (gfx_file->GetSprite()->GetHeight(frame) / 2 + draw_vfx->height / 2 - draw_vfx->center_y));
        int32_t is_air = (dynamic_cast<const CAirUnit*>(this) != nullptr) ? 1 : 0;
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSprite()->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSprite()->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx - shadow_offset;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0) {
            if (is_air) {
                gfx_file->GetSprite()->DrawBrightened(x + shadow_offset + sun_angle / 2000, y, frame, g_DeltaCLR.shade_delta, flip);
            } else {
                gfx_file->GetSprite()->DrawShadowed(x, y, frame, g_DeltaCLR.shade_delta, sun_angle, flip);
            }
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            if (is_air) {
                gfx_file->GetSprite()->DrawBrightened(x + shadow_offset + sun_angle / 2000, y, frame, g_DeltaCLR.lit_delta, flip);
            } else {
                gfx_file->GetSprite()->DrawShadowed(x, y, frame, g_DeltaCLR.lit_delta, sun_angle, flip);
            }
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSpriteB()->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSpriteB()->GetHeight(frame) / 2;
        x = this->centerScreenX - cx - shadow_offset;
        y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0 && g_settings.Smoothing != 0) {
            if (is_air) {
                gfx_file->GetSpriteB()->DrawBrightened(x + shadow_offset + sun_angle / 2000, y, frame, g_DeltaCLR.lit_delta, flip);
            } else {
                gfx_file->GetSpriteB()->DrawShadowed(x, y, frame, g_DeltaCLR.lit_delta, sun_angle, flip);
            }
        }
    }
}

void __thiscall CUnit::DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->death_state >= 5) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * 65536.0);

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    int32_t file_idx = vfx->file;
    int32_t palette_id = vfx->palette;
    int32_t flip = 0;
    int32_t base_phases = vfx->move_phases + vfx->move_begin_phases;
    int32_t dir8 = ((this->dir - 8) & 0xE) >> 1;
    if (vfx->flip != 0 && dir8 > 4) {
        dir8 = 8 - dir8;
        flip = 1;
    }

    int32_t vfx_idx = this->typeId;

    // Переходные визуальные эффекты (z > 0) — отдельные прожектили,
    // рисуются через SpriteGL3 в том же FBO, что и спрайт юнита.
    for (int32_t i = 0; i < IntSize(this->transientVisualElements); i++) {
        TransientVisualElement* elem = &this->transientVisualElements[i];
        if (elem->z > 0) {
            if ((int32_t)elem->vfx_type >= IntSize(g_ProjectileInfos)) {
                continue;
            }
            ProjectileInfo* proj = g_ProjectileInfos[elem->vfx_type];
            if (proj == nullptr) {
                continue;
            }
            CSprite256* spr = proj->GetSprite();
            if (spr == nullptr) {
                continue;
            }
            int32_t x = this->centerScreenX + elem->x - proj->width / 2;
            int32_t y = this->centerScreenY - this->terrainHeightOffset - this->z_pos + elem->y - proj->height / 2 - elem->z;
            GetSpriteGL3().DrawSprite(x, y, elem->phase, spr, nullptr, 0, false);
        }
    }

    int32_t frame = 0;
    switch (this->last_action) {
    case 0:
#ifdef A2CLIENT
        if (this->death_state == 0 && vfx->idle_phases != 0) {
#else
        if (vfx->idle_phases != 0) {
#endif
#ifdef A2CLIENT
            int32_t idle_frame = 0;
            if (vfx->idle_anim_frame_cnt > 0) {
                int32_t idle_phase = (std::max)(this->phase, 0) % vfx->idle_anim_frame_cnt;
                idle_frame = vfx->idle_anim_frames[idle_phase];
            }
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 0x10 + idle_frame;
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + idle_frame;
            }
#else
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 0x10 + vfx->idle_anim_frames[this->phase];
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + vfx->idle_anim_frames[this->phase];
            }
#endif
        } else if (this->death_state == 1) {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases) * 5 + (dir8 + 1) * dying_vfx->dying_phases + 8;
            } else {
                frame = (dir8 + 1) * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 0xF;
            }
        } else if (this->death_state <= 1 || g_VFX_info[vfx->dying]->bone_phases == 0) {
            frame = (this->dir - 8) & 0xF;
            if (vfx->flip != 0 && frame > 8) {
                frame = 0x10 - frame;
                flip = 1;
            }
        } else {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
#ifdef A2CLIENT
            int32_t corpse_dir_phases = dying_vfx->idle_phases != 0 ? dying_vfx->idle_phases : dying_vfx->bone_phases;
#else
            int32_t corpse_dir_phases = dying_vfx->bone_phases;
#endif
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 5 + dir8 * corpse_dir_phases + 9 + this->death_state - 2;
            } else {
                frame = dir8 * corpse_dir_phases + (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 8 + 0x10 + this->death_state - 2;
            }
        }
        break;
    case 1:
#ifdef A2CLIENT
        {
            int32_t move_frame = 0;
            if (vfx->move_anim_frame_cnt > 0) {
                int32_t move_phase = (std::max)(this->phase, 0) % vfx->move_anim_frame_cnt;
                move_frame = vfx->move_anim_frames[move_phase];
            }
            if (vfx->flip != 0) {
                frame = dir8 * base_phases + vfx->move_begin_phases + 9 + move_frame;
            } else {
                frame = dir8 * base_phases + vfx->move_begin_phases + 0x10 + move_frame;
            }
        }
#else
        if (vfx->flip != 0) {
            frame = dir8 * base_phases + vfx->move_begin_phases + 9 + vfx->move_anim_frames[this->phase % vfx->move_anim_frame_cnt];
        } else {
            frame = dir8 * base_phases + vfx->move_begin_phases + 0x10 + vfx->move_anim_frames[this->phase % vfx->move_anim_frame_cnt];
        }
#endif
        break;
    case 3:
    case 7:
    case 8:
#ifdef A2CLIENT
        {
            int32_t attack_frame = 0;
            if (vfx->attack_anim_frame_cnt > 0) {
                int32_t attack_phase = (std::min)((std::max)(this->phase, 0), vfx->attack_anim_frame_cnt - 1);
                attack_frame = vfx->attack_anim_frames[attack_phase];
            }
            if (vfx->flip != 0) {
                frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + attack_frame;
            } else {
                frame = dir8 * vfx->attack_phases + base_phases * 8 + 0x10 + attack_frame;
            }
        }
#else
        if (vfx->flip != 0) {
            frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + vfx->attack_anim_frames[this->phase];
        } else {
            frame = dir8 * vfx->attack_phases + base_phases * 8 + 0x10 + vfx->attack_anim_frames[this->phase];
        }
#endif
        break;
    case 5:
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 0x10 - frame;
            flip = 1;
        }
        break;
    case 6: {
        vfx_idx = vfx->dying;
        UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
        file_idx = dying_vfx->file;
        base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
        dir8 = ((this->dir - 8) & 0xE) >> 1;
        if (dying_vfx->flip != 0 && dir8 > 4) {
            dir8 = 8 - dir8;
            flip = 1;
        }
        if (dying_vfx->flip != 0) {
            frame = (base_phases + dying_vfx->attack_phases) * 5 + dir8 * dying_vfx->dying_phases + 9 + this->phase / 2;
        } else {
            frame = dir8 * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 0x10 + this->phase / 2;
        }
        break;
    }
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 0x10 - frame;
            flip = 1;
        }
    }

    CGamePalette tmp_palette;
    CGamePalette* palette;
    if (palette_id == 0) {
#ifdef A2CLIENT
        int32_t color = this->map_player->color;
        if (color < 0 || color >= IntSize(g_Human_palettes)) {
            color = 0xF;
        }
        palette = g_Human_palettes[color];
#else
        palette = g_Human_palettes[this->map_player->color];
#endif
    } else if (palette_id == 1) {
        palette = g_VFX_info[vfx_idx]->GetPalette(0);
    } else {
        palette = g_VFX_info[vfx_idx]->GetPalette(this->face - 1);
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        if (palette_id == 0) {
            palette = g_Human_palettes[0x10];
        } else {
            palette = &tmp_palette;
            tmp_palette.SetPalette((RGBQUAD*)g_VFX_info[vfx_idx]->GetPaletteData(0), 0x10, 5, 0);
        }
    }

    if (map->hovered_unit == this) {
        light = 0;
    }

    UnitVFXInfo* draw_vfx = g_VFX_info[vfx_idx];
    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        if (this->sprite->GetFrameCount() <= frame) {
            return;
        }
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (this->FindEffectTimer(0x20) < 0) {
            GetSpriteGL3().DrawSprite(x, y, frame, this->sprite, palette, light, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            GetSpriteGL3().DrawSprite(x, y, frame, this->sprite, palette, light, flip, 0.5f);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite_b->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite_b->GetHeight(frame) / 2;
        x = this->centerScreenX - cx;
        y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (g_settings.Smoothing != 0) {
            GetSpriteGL3().DrawSprite(x, y, frame, this->sprite_b, palette, light, flip, 0.5f);
        }
    } else {
        UnitGfxFile* gfx_file = g_UnitGfxFiles[file_idx];
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSprite()->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSprite()->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (this->FindEffectTimer(0x20) < 0) {
            GetSpriteGL3().DrawSprite(x, y, frame, gfx_file->GetSprite(), palette, light, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            GetSpriteGL3().DrawSprite(x, y, frame, gfx_file->GetSprite(), palette, light, flip, 0.5f);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSpriteB()->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSpriteB()->GetHeight(frame) / 2;
        x = this->centerScreenX - cx;
        y = this->centerScreenY - cy - this->terrainHeightOffset - this->z_pos;
        if (g_settings.Smoothing != 0 || this->typeId == unit_type::ghost) {
            GetSpriteGL3().DrawSprite(x, y, frame, gfx_file->GetSpriteB(), palette, light, flip, 0.5f);
        }
    }

    // Как в CPU CUnit::Draw: элементы с z <= 0 рисуются после спрайта юнита.
    for (int32_t i = 0; i < IntSize(this->transientVisualElements); i++) {
        TransientVisualElement* elem = &this->transientVisualElements[i];
        if (elem->z <= 0) {
            if ((int32_t)elem->vfx_type >= IntSize(g_ProjectileInfos)) {
                continue;
            }
            ProjectileInfo* proj = g_ProjectileInfos[elem->vfx_type];
            if (proj == nullptr) {
                continue;
            }
            CSprite256* spr = proj->GetSprite();
            if (spr == nullptr) {
                continue;
            }
            int32_t px = this->centerScreenX + elem->x - proj->width / 2;
            int32_t py = this->centerScreenY - this->terrainHeightOffset - this->z_pos + elem->y - proj->height / 2 - elem->z;
            GetSpriteGL3().DrawSprite(px, py, elem->phase, spr, nullptr, 0, false);
        }
    }
}

void __thiscall CUnit::DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->death_state >= 5) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * 65536.0);

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    int32_t file_idx = vfx->file;
    int32_t flip = 0;
    int32_t base_phases = vfx->move_phases + vfx->move_begin_phases;
    int32_t dir8 = ((this->dir - 8) & 0xE) >> 1;
    if (vfx->flip != 0 && dir8 > 4) {
        dir8 = 8 - dir8;
        flip = 1;
    }

    int32_t vfx_idx = this->typeId;

    int32_t frame = 0;
    switch (this->last_action) {
    case 0:
#ifdef A2CLIENT
        if (this->death_state == 0 && vfx->idle_phases != 0) {
#else
        if (vfx->idle_phases != 0) {
#endif
#ifdef A2CLIENT
            int32_t idle_frame = 0;
            if (vfx->idle_anim_frame_cnt > 0) {
                this->phase = (std::max)(this->phase, 0) % vfx->idle_anim_frame_cnt;
                idle_frame = vfx->idle_anim_frames[this->phase];
            }
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 16 + idle_frame;
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + idle_frame;
            }
#else
            frame = dir8 * vfx->idle_phases + (base_phases + vfx->attack_phases + vfx->dying_phases) * 8 + 16 + vfx->idle_anim_frames[this->phase];
            if (vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (vfx->flip != 0) {
                frame = (base_phases + vfx->attack_phases + vfx->dying_phases) * 5 + dir8 * vfx->idle_phases + 9 + vfx->idle_anim_frames[this->phase];
            }
#endif
        } else if (this->death_state == 1) {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases) * 5 + (dir8 + 1) * dying_vfx->dying_phases + 8;
            } else {
                frame = (dir8 + 1) * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 15;
            }
        } else if (this->death_state <= 1 || g_VFX_info[vfx->dying]->bone_phases == 0) {
            frame = (this->dir - 8) & 0xF;
            if (vfx->flip != 0 && frame > 8) {
                frame = 16 - frame;
                flip = 1;
            }
        } else {
            vfx_idx = vfx->dying;
            UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
            file_idx = dying_vfx->file;
            base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
            dir8 = ((this->dir - 8) & 0xE) >> 1;
            if (dying_vfx->flip != 0 && dir8 > 4) {
                dir8 = 8 - dir8;
                flip = 1;
            }
#ifdef A2CLIENT
            int32_t corpse_dir_phases = dying_vfx->idle_phases != 0 ? dying_vfx->idle_phases : dying_vfx->bone_phases;
#else
            int32_t corpse_dir_phases = dying_vfx->bone_phases;
#endif
            if (dying_vfx->flip != 0) {
                frame = (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 5 + dir8 * corpse_dir_phases + 7 + this->death_state;
            } else {
                frame = dir8 * corpse_dir_phases + (base_phases + dying_vfx->attack_phases + dying_vfx->dying_phases) * 8 + 14 + this->death_state;
            }
        }
        break;
    case 1:
#ifdef A2CLIENT
        {
            int32_t move_frame = 0;
            if (vfx->move_anim_frame_cnt > 0) {
                int32_t move_phase = (std::max)(this->phase, 0) % vfx->move_anim_frame_cnt;
                move_frame = vfx->move_anim_frames[move_phase];
            }
            if (vfx->flip != 0) {
                frame = dir8 * base_phases + vfx->move_begin_phases + 9 + move_frame;
            } else {
                frame = dir8 * base_phases + vfx->move_begin_phases + 16 + move_frame;
            }
        }
#else
        if (vfx->flip != 0) {
            frame = dir8 * base_phases + vfx->move_begin_phases + 9 + vfx->move_anim_frames[this->phase % vfx->move_anim_frame_cnt];
        } else {
            frame = dir8 * base_phases + vfx->move_begin_phases + 16 + vfx->move_anim_frames[this->phase % vfx->move_anim_frame_cnt];
        }
#endif
        break;
    case 3:
    case 7:
    case 8:
#ifdef A2CLIENT
        {
            int32_t attack_frame = 0;
            if (vfx->attack_anim_frame_cnt > 0) {
                int32_t attack_phase = (std::min)((std::max)(this->phase, 0), vfx->attack_anim_frame_cnt - 1);
                attack_frame = vfx->attack_anim_frames[attack_phase];
            }
            if (vfx->flip != 0) {
                frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + attack_frame;
            } else {
                frame = dir8 * vfx->attack_phases + base_phases * 8 + 16 + attack_frame;
            }
        }
#else
        if (vfx->flip != 0) {
            frame = base_phases * 5 + dir8 * vfx->attack_phases + 9 + vfx->attack_anim_frames[this->phase];
        } else {
            frame = dir8 * vfx->attack_phases + base_phases * 8 + 16 + vfx->attack_anim_frames[this->phase];
        }
#endif
        break;
    case 5:
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 16 - frame;
            flip = 1;
        }
        break;
    case 6: {
        vfx_idx = vfx->dying;
        UnitVFXInfo* dying_vfx = g_VFX_info[vfx_idx];
        file_idx = dying_vfx->file;
        base_phases = dying_vfx->move_phases + dying_vfx->move_begin_phases;
        dir8 = ((this->dir - 8) & 0xE) >> 1;
        if (dying_vfx->flip != 0 && dir8 > 4) {
            dir8 = 8 - dir8;
            flip = 1;
        }
        if (dying_vfx->flip != 0) {
            frame = (base_phases + dying_vfx->attack_phases) * 5 + dir8 * dying_vfx->dying_phases + 9 + this->phase / 2;
        } else {
            frame = dir8 * dying_vfx->dying_phases + (base_phases + dying_vfx->attack_phases) * 8 + 16 + this->phase / 2;
        }
        break;
    }
    }

    if (this->FindEffectTimer(0x2C) >= 0 && this->death_state <= 2) {
        frame = (this->dir - 8) & 0xF;
        if (vfx->flip != 0 && frame > 8) {
            frame = 16 - frame;
            flip = 1;
        }
    }

    UnitVFXInfo* draw_vfx = g_VFX_info[vfx_idx];
    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
        if (this->sprite->GetFrameCount() <= frame) {
            return;
        }
        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * (this->sprite->GetHeight(frame) / 2 + draw_vfx->height / 2 - draw_vfx->center_y));
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx - shadow_offset;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0) {
            GetSpriteGL3().DrawShadow(x, y, frame, this->sprite, &this->sprite->palette, g_DeltaCLR.shade_delta, sun_angle, flip);
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            GetSpriteGL3().DrawShadow(x, y, frame, this->sprite, &this->sprite->palette, g_DeltaCLR.lit_delta, sun_angle, flip);
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + this->sprite_b->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + this->sprite_b->GetHeight(frame) / 2;
        x = this->centerScreenX - cx - shadow_offset;
        y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0 && g_settings.Smoothing != 0) {
            GetSpriteGL3().DrawShadow(x, y, frame, this->sprite_b, &this->sprite_b->palette, g_DeltaCLR.lit_delta, sun_angle, flip);
        }
    } else {
        UnitGfxFile* gfx_file = g_UnitGfxFiles[file_idx];
        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * (gfx_file->GetSprite()->GetHeight(frame) / 2 + draw_vfx->height / 2 - draw_vfx->center_y));
        int32_t is_air = (dynamic_cast<const CAirUnit*>(this) != nullptr) ? 1 : 0;
        int32_t cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSprite()->GetWidth(frame) / 2;
        int32_t cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSprite()->GetHeight(frame) / 2;
        int32_t x = this->centerScreenX - cx - shadow_offset;
        int32_t y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0) {
            if (is_air) {
                GetSpriteGL3().DrawShadow(x + shadow_offset + sun_angle / 2000, y, frame, gfx_file->GetSprite(), &gfx_file->GetSprite()->palette, g_DeltaCLR.shade_delta, 0, flip);
            } else {
                GetSpriteGL3().DrawShadow(x, y, frame, gfx_file->GetSprite(), &gfx_file->GetSprite()->palette, g_DeltaCLR.shade_delta, sun_angle, flip);
            }
        } else {
            if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
                return;
            }
            if (is_air) {
                GetSpriteGL3().DrawShadow(x + shadow_offset + sun_angle / 2000, y, frame, gfx_file->GetSprite(), &gfx_file->GetSprite()->palette, g_DeltaCLR.lit_delta, 0, flip);
            } else {
                GetSpriteGL3().DrawShadow(x, y, frame, gfx_file->GetSprite(), &gfx_file->GetSprite()->palette, g_DeltaCLR.lit_delta, sun_angle, flip);
            }
        }
        cx = draw_vfx->center_x - draw_vfx->width / 2 + gfx_file->GetSpriteB()->GetWidth(frame) / 2;
        cy = draw_vfx->center_y - draw_vfx->height / 2 + gfx_file->GetSpriteB()->GetHeight(frame) / 2;
        x = this->centerScreenX - cx - shadow_offset;
        y = this->centerScreenY - cy - this->terrainHeightOffset;
        if (this->FindEffectTimer(0x20) < 0 && g_settings.Smoothing != 0) {
            if (is_air) {
                GetSpriteGL3().DrawShadow(x + shadow_offset + sun_angle / 2000, y, frame, gfx_file->GetSpriteB(), &gfx_file->GetSpriteB()->palette, g_DeltaCLR.lit_delta, 0, flip);
            } else {
                GetSpriteGL3().DrawShadow(x, y, frame, gfx_file->GetSpriteB(), &gfx_file->GetSpriteB()->palette, g_DeltaCLR.lit_delta, sun_angle, flip);
            }
        }
    }
}

// 4cb0a0 (client: 4cfa20)
TransientVisualEffectBuilder::TransientVisualEffectBuilder() {
    this->visual_elements.clear();
}

// 4cb190 (client: 4cfb10)
TransientVisualEffectBuilder::~TransientVisualEffectBuilder() {
    this->visual_elements.clear();
}

// 46f390 (client: 473270)
void TransientVisualEffectBuilder::Clear() {
    this->arc_x.clear();
    this->arc_y.clear();
    this->visual_elements.clear();
}

// 4cced2 (client: 4d181e)
void TransientVisualEffectBuilder::AddElement(int16_t height, uint8_t phase) {
    this->visual_elements.push_back(TransientVisualElement(0, -height, 0, 0x14, phase));
}

// 4cce04 (client: 4d1754)
void TransientVisualEffectBuilder::AddOffsetElement(int16_t height, uint8_t effect_type, uint8_t phase) {
    int16_t x_offset = 0;
    int16_t y_offset = 0;
    switch (effect_type) {
    case 0x10:
        x_offset = 6;
        break;
    case 0x18:
        x_offset = -6;
        break;
    case 0x22:
        y_offset = 6;
        break;
    case 0x2e:
        y_offset = -6;
        break;
    }
    this->visual_elements.push_back(TransientVisualElement(-x_offset, -height - y_offset, 0, effect_type, phase));
}

// 4cd4b0 (client: 4d1e00)
double DegToRad(int32_t degrees) {
    return degrees * kDegToRad;
}

// 4ccaf2 (client: 4d1452)
void TransientVisualEffectBuilder::BuildGroundRing(int16_t height, float radius, uint32_t phase) {
    for (int32_t angle = 0x59; angle > 0; angle -= 0x12) {
        double rad = DegToRad(angle + (phase & 0xFF) * 0x12);
        int16_t x = (int16_t)(std::cos(rad) * radius);
        int16_t z = (int16_t)(std::sin(rad) * radius);
        uint8_t anim_phase = 4 - angle / 0x12;
        this->visual_elements.push_back(TransientVisualElement(x, -height, z, 0x30, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(z, -height, -x, 0x30, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(-x, -height, -z, 0x30, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(-z, -height, x, 0x30, anim_phase));
    }
}

// 4cc798 (client: 4d110c)
void TransientVisualEffectBuilder::BuildTiltedRing(int32_t x, int32_t y, int32_t height, float speed, float radius, int32_t angle) {
    float y_scale = speed / radius;
    double rad = DegToRad(angle);
    double cos_a = std::cos(rad);
    double sin_a = std::sin(rad);
    double anim_scale = 5.0 / speed;

    this->BuildCirclePoints(x, y, (int32_t)radius, 4);

    for (int32_t i = 0; i < IntSize(this->circle_points); i++) {
        Point* pt = &this->circle_points[i];
        int16_t cos_x = (int16_t)(pt->x * cos_a);
        int16_t sin_x = (int16_t)(pt->x * sin_a);
        int16_t y_pos = -(int16_t)(pt->y * y_scale);
        uint8_t anim_phase = std::abs(4 - (int32_t)(std::abs(pt->y) * anim_scale));
        this->visual_elements.push_back(TransientVisualElement(x + cos_x, y + y_pos, height + sin_x, 0x3E, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(x - sin_x, y + y_pos, height + cos_x, 0x3E, anim_phase));
    }
}

// 4cc5d1 (client: 4d0f45)
void TransientVisualEffectBuilder::BuildCirclePoints(int32_t x, int32_t y, int32_t radius, int32_t step) {
    int32_t px = 0;
    int32_t py = radius;
    int32_t decision = (1 - radius) * 2;
    int32_t counter = step;
    this->circle_points.clear();

    while (py > 0) {
        if (counter >= step) {
            this->circle_points.push_back(Point(x + px, y + py));
            this->circle_points.push_back(Point(x - px, y + py));
            this->circle_points.push_back(Point(x + px, y - py));
            this->circle_points.push_back(Point(x - px, y - py));
            counter = 0;
        }
        counter += 1;
        if (decision < 0) {
            int32_t threshold = (decision + py) * 2 - 1;
            if (threshold <= 0) {
                px += 1;
                decision = decision + px * 2 + 1;
            } else {
                px += 1;
                py -= 1;
                decision = decision + (px - py) * 2 + 2;
            }
        } else if (decision == 0) {
            px += 1;
            py -= 1;
            decision = decision + (px - py) * 2 + 2;
        } else {
            int32_t threshold = (decision - px) * 2 - 1;
            if (threshold <= 0) {
                px += 1;
                py -= 1;
                decision = decision + (px - py) * 2 + 2;
            } else {
                py -= 1;
                decision = decision + 1 - py * 2;
            }
        }
    }
}

// 4cb85f (client: 4d01d9)
void TransientVisualEffectBuilder::SampleQuadraticArc(double px0, double py0, double px1, double py1, double px2, double py2) {
    double x0_sq = px0 * px0;
    double x1_sq = px1 * px1;
    double x2_sq = px2 * px2;
    double det = (px2 - px1) * x0_sq + (px0 - px2) * x1_sq + (px1 - px0) * x2_sq;
    double quad = -((py2 - py1) * px0 + (py0 - py2) * px1 + (py1 - py0) * px2) / det;
    double lin = ((py2 - py1) * x0_sq + (py0 - py2) * x1_sq + (py1 - py0) * x2_sq) / det;
    double cst = -((px1 * py2 - px2 * py1) * x0_sq + (px2 * py0 - px0 * py2) * x1_sq + (px0 * py1 - px1 * py0) * x2_sq) / det;

    for (double t = px0; t < px2; t += 6.0) {
        double y = (quad * t + lin) * t + cst;
        this->arc_x.push_back(t);
        this->arc_y.push_back(y);
    }
}

// 4cb993 (client: 4d030d)
void TransientVisualEffectBuilder::BuildJitterWalk(double x0, double y0, double x1, double y1) {
    double y_tolerance = this->line_length * 0.15;
    double dx = x1 - x0;
    double dy = y1 - y0;
    for (int32_t attempt = 0; attempt < 32; attempt++) {
    double y_accum = 0.0;
    double x_accum = 0.0;
    std::vector<double> xs;
    std::vector<double> ys;

    this->Clear();
    this->wobble_scale = this->line_length * 0.03;

    double dir;
    if (std::rand() & 1) {
        dir = 1.0;
    } else {
        dir = -1.0;
    }

    this->jitter_progress.clear();
    this->jitter_wobble.clear();
    this->jitter_progress.push_back(0.0);
    this->jitter_wobble.push_back(0.0);

    do {
        double jitter_x = (double)(std::rand() % 7) * dir;
        double jitter_y = (double)(std::rand() % 50) * 0.01;
        if (std::fabs(jitter_x) <= 2.0 || jitter_y <= 0.15) {
            continue;
        }
        x_accum += jitter_x;
        if (x_accum > 3.0) {
            x_accum = 3.0;
        }
        if (x_accum < -3.0) {
            x_accum = -3.0;
        }
        this->jitter_wobble.push_back(x_accum);
        y_accum += jitter_y;
        this->jitter_progress.push_back(y_accum);
        dir = -dir;
    } while (y_accum < 0.7);

    if (this->jitter_progress.back() >= 1.0) {
        this->jitter_progress.pop_back();
        this->jitter_wobble.pop_back();
    }

    this->jitter_progress.push_back(1.0);
    this->jitter_wobble.push_back(0.0);

    xs.push_back(x0);
    ys.push_back(y0);

    int32_t n = 0;
    double px = this->jitter_progress[1] * dx + x0;
    xs.push_back(px);
    double py = this->jitter_progress[1] * dy + y0;
    py = this->jitter_wobble[1] * this->wobble_scale + py;
    ys.push_back(py);
    n = 1;

    for (int32_t i = 2; i < IntSize(this->jitter_progress) - 1; i++) {
        px = this->jitter_progress[i] * dx + x0;
        py = this->jitter_progress[i] * dy + y0;
        py = this->jitter_wobble[i] * this->wobble_scale + py;
        double mid_x = (px - xs[n]) / 2.0 + xs[n];
        xs.push_back(mid_x);
        double mid_y = (py - ys[n]) / 2.0 + ys[n];
        ys.push_back(mid_y);
        n++;
        xs.push_back(px);
        ys.push_back(py);
        n++;
    }

    xs.push_back(x1);
    ys.push_back(y1);

    for (int32_t i = 2; i < IntSize(xs); i += 2) {
        this->SampleQuadraticArc(xs[i - 2], ys[i - 2], xs[i - 1], ys[i - 1], xs[i], ys[i]);
    }

    bool within_tolerance = true;
    for (int32_t i = 0; i < IntSize(this->arc_x); i++) {
        if (std::fabs(this->arc_y[i] - y0) > y_tolerance) {
            within_tolerance = false;
            break;
        }
    }
    if (within_tolerance) {
        break;
    }
    }
}

// 4cc059 (client: 4d09d3)
void TransientVisualEffectBuilder::BuildLightningLine(double x0, double y0, double x1, double y1, uint8_t vfx_type) {
    double dx = x1 - x0;
    double dy = y1 - y0;
    this->line_length = std::hypot(dx, dy);
    if (this->line_length < 1.0) {
        return;
    }

    this->BuildJitterWalk(x0, y0, x0 + this->line_length, y0);

    double step_x = dx / this->line_length;
    double step_y = dy / this->line_length;

    for (int32_t i = 0; i < IntSize(this->arc_x); i++) {
        double px_f = (this->arc_x[i] - this->arc_x[0]) * step_x + this->arc_x[0];
        int32_t px = (int32_t)(px_f - (this->arc_y[i] - this->arc_y[0]) * step_y);
        double py_f = (this->arc_x[i] - this->arc_x[0]) * step_y + this->arc_y[0];
        int32_t py = (int32_t)((this->arc_y[i] - this->arc_y[0]) * step_x + py_f);
        this->visual_elements.push_back(TransientVisualElement((int16_t)px, (int16_t)py, 0, vfx_type, 0));
    }
}

// 4cc22d (client: 4d0ba1)
int32_t TransientVisualEffectBuilder::BuildRisingParticles(std::vector<TransientVisualElement>* existing, int16_t x_radius, int16_t y_radius, int16_t z_radius, uint16_t visual_id) {
    int16_t age_step = (int16_t)(z_radius / 7.0 + 1.0);
    for (int32_t i = 0; i < IntSize(*existing); i++) {
        TransientVisualElement* elem = &(*existing)[i];
        if (elem->vfx_type == 0x38 && elem->phase < 7) {
            elem->phase += 1;
            elem->y -= age_step;
            this->visual_elements.push_back(*elem);
        }
    }

    if (visual_id < 8) {
        return 0;
    }

    int32_t count = std::rand() % 3 + 3;
    for (int32_t i = 0; i < count; i++) {
        double rad = DegToRad(std::rand() % 360);
        TransientVisualElement elem;
        elem.x = (int16_t)(std::cos(rad) * x_radius);
        elem.y = 0;
        elem.z = (int16_t)(std::sin(rad) * y_radius);
        elem.vfx_type = 0x38;
        elem.phase = 0;
        this->visual_elements.push_back(elem);
    }
    return 1;
}

// 4cc3fd (client: 4d0d71)
int32_t TransientVisualEffectBuilder::BuildFallingParticles(std::vector<TransientVisualElement>* existing, int16_t x_radius, int16_t y_radius, int16_t z_radius, uint16_t visual_id) {
    int16_t age_step = (int16_t)(z_radius / 7.0 + 1.0);
    for (int32_t i = 0; i < IntSize(*existing); i++) {
        TransientVisualElement* elem = &(*existing)[i];
        if (elem->vfx_type == 0x3C && elem->phase < 7) {
            elem->phase += 1;
            elem->y += age_step;
            this->visual_elements.push_back(*elem);
        }
    }

    if (visual_id < 8) {
        return 0;
    }

    int32_t count = std::rand() % 3 + 3;
    for (int32_t i = 0; i < count; i++) {
        double rad = DegToRad(std::rand() % 0x168);
        TransientVisualElement elem;
        elem.x = (int16_t)(std::cos(rad) * x_radius);
        elem.y = -z_radius;
        elem.z = (int16_t)(std::sin(rad) * y_radius);
        elem.vfx_type = 0x3C;
        elem.phase = 0;
        this->visual_elements.push_back(elem);
    }
    return 1;
}

// 4cc944 (client: 4d12b4)
void TransientVisualEffectBuilder::BuildEnergyColumn(int16_t height, float speed, float radius, uint32_t phase) {
    this->BuildTiltedRing(0, 0, height, speed, radius, (phase & 0xFF) << 2);

    int32_t y_offset = (int32_t)std::fabs(speed * ((int32_t)(phase & 0xFF) * 0.02222222222222222 - 1.0));
    int32_t span = (int32_t)(std::sin(std::acos(y_offset / (double)speed)) * radius);
    uint8_t anim_phase = 4 - std::abs((int32_t)(phase & 0xFF) - 0x2D) / 9;

    this->BuildCirclePoints(0, 0, span, anim_phase * 2);

    for (int32_t i = 0; i < IntSize(this->circle_points); i++) {
        Point* pt = &this->circle_points[i];
        int16_t x = pt->x;
        int16_t z = pt->y;
        int16_t y_top = -(int16_t)(height + y_offset);
        this->visual_elements.push_back(TransientVisualElement(x, y_top, z, 0x3E, anim_phase));
        int16_t y_bottom = -(int16_t)(height - y_offset);
        this->visual_elements.push_back(TransientVisualElement(x, y_bottom, z, 0x3E, anim_phase));
    }
}

// 4ccc7b (client: 4d15d3)
void TransientVisualEffectBuilder::BuildGroundRingReversed(int16_t height, float radius, uint32_t phase) {
    for (int32_t angle = 0; angle < 0x5A; angle += 0x12) {
        double rad = DegToRad(angle + (phase & 0xFF) * 0x12);
        int16_t x = (int16_t)(std::cos(rad) * radius);
        int16_t z = (int16_t)(std::sin(rad) * radius);
        uint8_t anim_phase = 4 - angle / 0x12;
        this->visual_elements.push_back(TransientVisualElement(x, -height, z, 0x40, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(z, -height, -x, 0x40, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(-x, -height, -z, 0x40, anim_phase));
        this->visual_elements.push_back(TransientVisualElement(-z, -height, x, 0x40, anim_phase));
    }
}

// 4cb269 (client: 4cfbe9)
int __cdecl CompareVisualElements(const void* left, const void* right) {
    const TransientVisualElement* lhs = (const TransientVisualElement*)left;
    const TransientVisualElement* rhs = (const TransientVisualElement*)right;

    if (lhs->y < rhs->y) {
        return 1;
    }
    if (rhs->y < lhs->y) {
        return -1;
    }
    return 0;
}

// 468dcb (client: 46cb51)
void CUnit::UpdateTransientVisualElements() {
    std::vector<TransientVisualElement> visual_elements;

    for (int32_t i = 0; i < IntSize(this->effect_timers);) {
        uint32_t effect = this->effect_timers[i];
        uint16_t effect_timer = (uint16_t)effect;
        uint32_t effect_type = effect >> 16;

        switch (effect_type) {
        case 0x10:
        case 0x18:
        case 0x22:
        case 0x2e: {
            TransientVisualEffectBuilder builder;
            builder.AddOffsetElement(this->GetTileWidth() << 5, effect_type, effect_timer % 6);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x14: {
            TransientVisualEffectBuilder builder;
            builder.AddElement(this->GetTileWidth() << 5, effect_timer % 6);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x30: {
            TransientVisualEffectBuilder builder;
            builder.BuildGroundRing(this->GetTileWidth() << 5, 20.0f, effect_timer % 5);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x38: {
            TransientVisualEffectBuilder builder;
            int16_t z_radius = this->GetTileWidth() << 5;
            int16_t y_radius = this->GetTileWidth() << 3;
            int16_t x_radius = this->GetTileWidth() << 4;
            builder.BuildRisingParticles(&this->transientVisualElements, x_radius, y_radius, z_radius, effect_timer);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x3c: {
            TransientVisualEffectBuilder builder;
            int16_t z_radius = this->GetTileWidth() << 5;
            int16_t y_radius = this->GetTileWidth() << 3;
            int16_t x_radius = this->GetTileWidth() << 4;
            builder.BuildFallingParticles(&this->transientVisualElements, x_radius, y_radius, z_radius, effect_timer);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x3e: {
            TransientVisualEffectBuilder builder;
            uint32_t phase = effect_timer % 90;
            float radius = this->GetTileWidth() << 4;
            float speed = this->GetTileWidth() * 28;
            int16_t height = this->GetTileWidth() * 11;
            builder.BuildEnergyColumn(height, speed, radius, phase);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        case 0x40: {
            TransientVisualEffectBuilder builder;
            builder.BuildGroundRingReversed(this->GetTileWidth() << 5, 20.0f, effect_timer % 5);
            VecAppend(visual_elements, builder.visual_elements);
            break;
        }
        }

        uint32_t remaining = (uint32_t)effect_timer - 1;
        this->effect_timers[i] = (effect & 0xffff0000) | remaining;
        if (remaining == 0) {
            VecRemoveAt(this->effect_timers, i);
        } else {
            i++;
        }
    }

    if (!visual_elements.empty()) {
        std::qsort(visual_elements.data(), IntSize(visual_elements), sizeof(TransientVisualElement), CompareVisualElements);
    }
    this->transientVisualElements = visual_elements;
}

// 46785f (client: 46b5ef)
int32_t CUnit::Update() {
    // CRASH_fix_46B685 (client 46B685): guard a stale unit pointer before
    // the UpdateTransientVisualElements virtual call
    if (this == nullptr) {
        return 0;
    }
    MainWindow* main_wnd = GetMainWindow();
    if (this->typeId < 0 || this->typeId >= IntSize(g_VFX_info) || g_VFX_info[this->typeId] == nullptr) {
        return 1;
    }
    UnitVFXInfo* vfx = g_VFX_info[this->typeId];

    if (this->death_state >= 5) {
        return 1;
    }

    this->UpdateTransientVisualElements();

    if (this->action_segments == 0) {
        if (this->last_action != ACTION_NONE || !this->effect_timers.empty() || vfx->idle_phases > 0) {
            this->m_bSelectionDirty = 1;
        }
        this->last_action = ACTION_NONE;
        if (vfx->idle_phases == 0) {
            this->walk_cycle_index = -1;
            this->phase = 0;
            this->action_phase = 0;
        } else {
            this->action_phase = this->action_phase + 1;
            this->phase = this->action_phase % vfx->idle_anim_frame_cnt;
        }
        this->UpdateOccupancy();
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        return 1;
    }

    this->m_bSelectionDirty = 1;
    switch (this->action) {
    case ACTION_MOVE: {
        int32_t dx = this->action_x / this->action_segments;
        int32_t dy = this->action_y / this->action_segments;
        this->action_x -= dx;
        this->move_accum_x += std::abs(dx);
        this->action_y -= dy;
        this->move_accum_y += std::abs(dy);
        this->x_pos += dx;
        this->y_pos += dy;
        this->dir = this->action_dir;
        this->action_phase = (int32_t)(std::sqrt((double)(dx * dx) + (double)(dy * dy) + 0.0) + this->action_phase);

        if (this->typeId >= 0) {
            this->render_x = this->x_pos;
            this->render_y = this->y_pos;
            this->phase = this->action_phase / 16;
            break;
        }

        switch (this->dir) {
        case 0:
        case 8: {
            int32_t sway = this->dir == 8 ? 8 : -8;
            switch ((this->move_accum_y / 26) & 7) {
            case 0:
                if (this->walk_cycle_index != 0) {
                    this->walk_cycle_index = 0;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 1:
                if (this->walk_cycle_index != 1) {
                    this->walk_cycle_index = 1;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 2:
                if (this->walk_cycle_index != 2) {
                    this->walk_cycle_index = 2;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 3:
                if (this->walk_cycle_index != 3) {
                    this->walk_cycle_index = 3;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 4:
                if (this->walk_cycle_index != 4) {
                    this->walk_cycle_index = 4;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos - sway;
                }
                break;
            case 5:
                if (this->walk_cycle_index != 5) {
                    this->walk_cycle_index = 5;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos + sway;
                }
                break;
            case 6:
                if (this->walk_cycle_index != 6) {
                    this->walk_cycle_index = 6;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 7:
                if (this->walk_cycle_index != 7) {
                    this->walk_cycle_index = 7;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            }
            break;
        }
        case 4:
        case 12: {
            int32_t sway = this->dir == 4 ? 8 : -8;
            switch ((this->move_accum_x / 32) & 7) {
            case 0:
                if (this->walk_cycle_index != 0) {
                    this->walk_cycle_index = 0;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 1:
                if (this->walk_cycle_index != 1) {
                    this->walk_cycle_index = 1;
                    this->render_x = this->x_pos - sway;
                    this->render_y = this->y_pos;
                }
                break;
            case 2:
                if (this->walk_cycle_index != 2) {
                    this->walk_cycle_index = 2;
                    this->render_x = this->x_pos - sway;
                    this->render_y = this->y_pos;
                }
                break;
            case 3:
                if (this->walk_cycle_index != 3) {
                    this->walk_cycle_index = 3;
                    this->render_x = this->x_pos + sway;
                    this->render_y = this->y_pos;
                }
                break;
            case 4:
                if (this->walk_cycle_index != 4) {
                    this->walk_cycle_index = 4;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 5:
                if (this->walk_cycle_index != 5) {
                    this->walk_cycle_index = 5;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 6:
                if (this->walk_cycle_index != 6) {
                    this->walk_cycle_index = 6;
                    this->render_x = this->x_pos + sway * 2;
                    this->render_y = this->y_pos;
                }
                break;
            case 7:
                if (this->walk_cycle_index != 7) {
                    this->walk_cycle_index = 7;
                    this->render_x = this->x_pos + sway;
                    this->render_y = this->y_pos;
                }
                break;
            }
            break;
        }
        default: {
            int32_t sway_x = this->dir < 8 ? 8 : -8;
            int32_t sway_y = (this->dir == 6 || this->dir == 10) ? 8 : -8;
            switch ((this->move_accum_x / 25) & 7) {
            case 0:
                if (this->walk_cycle_index != 0) {
                    this->walk_cycle_index = 0;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 1:
                if (this->walk_cycle_index != 1) {
                    this->walk_cycle_index = 1;
                    this->render_x = this->x_pos - sway_x;
                    this->render_y = this->y_pos - sway_y;
                }
                break;
            case 2:
                if (this->walk_cycle_index != 2) {
                    this->walk_cycle_index = 2;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 3:
                if (this->walk_cycle_index != 3) {
                    this->walk_cycle_index = 3;
                    this->render_x = this->x_pos + sway_x * 2;
                    this->render_y = this->y_pos + sway_y * 2;
                }
                break;
            case 4:
                if (this->walk_cycle_index != 4) {
                    this->walk_cycle_index = 4;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 5:
                if (this->walk_cycle_index != 5) {
                    this->walk_cycle_index = 5;
                    this->render_x = this->x_pos;
                    this->render_y = this->y_pos;
                }
                break;
            case 6:
                if (this->walk_cycle_index != 6) {
                    this->walk_cycle_index = 6;
                    this->render_x = this->x_pos + sway_x;
                    this->render_y = this->y_pos + sway_y;
                }
                break;
            case 7:
                if (this->walk_cycle_index != 7) {
                    this->walk_cycle_index = 7;
                    this->render_x = this->x_pos + sway_x;
                    this->render_y = this->y_pos + sway_y;
                }
                break;
            }
            break;
        }
        }
        this->phase = this->walk_cycle_index;
        break;
    }
    case ACTION_ATTACK:
        if (this->action_phase == vfx->attack_delay) {
            this->PlayAttackSound();
        }
        this->dir = this->action_dir;
        this->phase = this->action_phase;
        this->action_phase = this->action_phase + 1;
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        break;
    case ACTION_TURN: {
        int32_t turn = this->action_dir * 16 - this->turn_angle;
        if (turn < -0x7F) {
            turn += 0x100;
        }
        if (turn > 0x80) {
            turn -= 0x100;
        }
        this->turn_angle += turn / this->action_segments;
        if (this->turn_angle < 0) {
            this->turn_angle += 0x100;
        }
        this->dir = this->turn_angle >> 4;
        this->action_phase = this->action_phase + 1;
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        break;
    }
    case ACTION_DIE:
        this->x_pos = this->action_x;
        this->y_pos = this->action_y;
        this->action_phase = this->action_phase + 1;
        this->phase = this->action_phase - 1;
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        break;
    case ACTION_SHOOT:
        if (this->action_phase == vfx->shoot_delay && vfx->projectile != 0) {
            this->SpawnAttackProjectile();
        }
        if (this->action_phase == vfx->attack_delay) {
            this->PlayAttackSound();
        }
        this->dir = this->action_dir;
        this->phase = this->action_phase;
        this->action_phase = this->action_phase + 1;
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        break;
    case ACTION_CAST:
        if (this->action_phase == vfx->attack_delay) {
            this->PlayCastSound();
        }
        if (this->action_spell == 0x36) {
            if (this->action_phase == 0) {
                this->SpawnSpellProjectile();
            }
        } else if (this->action_phase == vfx->shoot_delay) {
            this->SpawnSpellProjectile();
        }
        this->phase = this->action_phase;
        this->action_phase = this->action_phase + 1;
        this->render_x = this->x_pos;
        this->render_y = this->y_pos;
        break;
    }

    this->last_action = this->action;
    this->action_segments = this->action_segments - 1;
    this->UpdateOccupancy();

    if (this->m_bSelected != 0) {
        main_wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        main_wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
    }

    return 1;
}

// 468765 (client: 46c4f1)
void CUnit::SpawnSpellProjectile() {
    VisPlayingArea* map = this->pMapObject;
    CGameObject* xd90_target = nullptr;
    if (this->action_target != 0 && MapLookup(map->objects, this->action_target, xd90_target) == 0) {
        return;
    }

    CUnit* target = (CUnit*)(xd90_target);

    CProjectile* proj = new CProjectile();
    proj->typeId = this->action_spell;
    int32_t dir_idx = (this->dir - 8) & 0xE;
    proj->action_dir = this->dir;
    proj->dir = this->dir;

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    if (vfx->shoot_offset.empty() || this->action_spell == 0x36) {
        proj->x_pos = this->centerWorldX8 - vfx->center_x + (vfx->selection.right - vfx->selection.left) / 2;
        proj->y_pos = this->centerWorldY8 - vfx->center_y + (vfx->selection.bottom - vfx->selection.top) / 2;
    } else {
        proj->x_pos = this->centerWorldX8 + (vfx->center_x - vfx->shoot_offset[dir_idx]) * -8;
        proj->y_pos = this->centerWorldY8 + (vfx->center_y - vfx->shoot_offset[dir_idx + 1]) * -8;
    }

    proj->render_x = proj->x_pos;
    proj->render_y = proj->y_pos;
    proj->action_target = this->action_target;
    proj->map_player = this->map_player;

    if (this->action_target != 0) {
        proj->action_x = target->centerWorldX8;
        proj->action_y = target->centerWorldY8;
        proj->action_z = target->z_pos;
        proj->action_dir = (uint8_t)this->GetDirTo(this->action_x, this->action_y);
    } else {
        proj->action_x = this->action_x;
        proj->action_y = this->action_y;
        proj->action_z = this->action_z;
    }

    proj->actionTargets = this->actionTargets;

    double dx = proj->action_x - this->x_pos;
    double dy = proj->action_y - this->y_pos;
    int32_t dist = (int32_t)std::sqrt(dx * dx + dy * dy);

    switch (proj->typeId) {
    case 0xA:
    case 0x12:
    case 0x28:
        proj->action_segments = dist / 200;
        break;
    case 0xC:
        proj->action_segments = dist / 0x180;
        break;
    case 0x1C:
    case 0x1E:
        proj->action_segments = 0xD;
        break;
    case 0x36:
        proj->action_segments = 0x15;
        break;
    case 0x38:
    case 0x3C:
        proj->action_segments = 1;
        break;
    }

    proj->action = ACTION_MOVE;
    proj->action_phase = 0;
    proj->UpdateMapPosition();
    map->projectiles[map->next_projectile_id] = proj;
    map->next_projectile_id++;

    if (proj->typeId != 0x36) {
        return;
    }

    CProjectile* ghost = new CProjectile(proj);
    ghost->x_pos = ghost->action_x - vfx->center_x + (vfx->selection.right - vfx->selection.left) / 2;
    ghost->y_pos = ghost->action_y - vfx->center_y + (vfx->selection.bottom - vfx->selection.top) / 2;
    ghost->z_pos = ghost->action_z;
    ghost->UpdateMapPosition();
    map->projectiles[map->next_projectile_id] = ghost;
    map->next_projectile_id++;
}

// 469535 (client: 46d2b5)
void CUnit::PlayHitSound(int32_t kind) {
    if (0 < kind && kind < 3) {
        uint32_t now = GetTicksMs();
        if (now - this->lastVoicePlaybackTick < 1500) {
            return;
        }
        this->lastVoicePlaybackTick = now;
    }

    SfxSample* sample = nullptr;
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;

    if (kind == 0) {
        if (g_VFX_info[this->typeId]->sound[1] != 0) {
            sample = g_SfxArray[g_VFX_info[this->typeId]->sound[1]];
        }

        map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);
        if (sample != nullptr) {
            sample->Play(vol + g_SoundSettings.sfx_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
        }
    } else {
        if ((this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) != 0 || this->serverId <= 0x17) {
            switch (kind) {
            case 1:
                sample = this->GetSfxBank()->easy;
                break;
            case 2:
                sample = this->GetSfxBank()->hard;
                break;
            case 3:
                sample = this->GetSfxBank()->dead;
                break;
            }
        } else if (g_VFX_info[this->typeId]->sound[kind + 1] != 0) {
            sample = g_SfxArray[g_VFX_info[this->typeId]->sound[kind + 1]];
        }

        map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);
        if (sample != nullptr) {
            sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
        }
    }
}

// 4684fb (client: 46c28b)
void CUnit::SpawnAttackProjectile() {
    VisPlayingArea* map = this->pMapObject;
    CGameObject* target = nullptr;
    if (MapLookup(map->objects, this->action_target, target) == 0) {
        return;
    }

    CProjectile* proj = new CProjectile();

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];
    proj->typeId = vfx->projectile;
    int32_t dir_idx = (this->dir - 8) & 0xE;
    proj->x_pos = this->x_pos + (vfx->center_x - vfx->shoot_offset[dir_idx]) * -8;
    proj->y_pos = this->y_pos + (vfx->center_y - vfx->shoot_offset[dir_idx + 1]) * -8;

    proj->render_x = proj->x_pos;
    proj->render_y = proj->y_pos;
    proj->action_target = this->action_target;
    proj->map_player = this->map_player;

    double dx = this->x_pos - target->x_pos;
    double dy = this->y_pos - target->y_pos;
    int32_t dist = (int32_t)std::sqrt(dx * dx + dy * dy);

    proj->action_segments = dist / 200;
    proj->action = ACTION_MOVE;
    proj->action_phase = 0;
    proj->UpdateMapPosition();
    map->projectiles[map->next_projectile_id] = proj;
    map->next_projectile_id++;
}

// 46761e (client: 46b3b2)
void CUnit::DrawMinimapRect(int32_t x, int32_t y, int32_t zoom) {
    if (this->death_state > 1) {
        return;
    }

    if ((this->unitFlags & UNIT_FLAG_HIDDEN) != 0 && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;

    if (this->FindEffectTimer(0x20) >= 0 && map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
        return;
    }

    uint16_t* land = map->scenario->GetLandscape();
    int32_t tx = this->x_pos >> 8;
    int32_t ty = this->y_pos >> 8;
    if (tx < 0 || ty < 0 || tx + 1 >= map->map_width || ty + 1 >= map->map_height) {
        return;
    }
    int32_t idx = tx + map->map_width * ty;

    uint16_t mask = (land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK);
    if (mask != LandscapeTile::FOW_VISIBLE && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }

    int32_t size;
    if (zoom < 0) {
        zoom = 0;
        x += ((this->x_pos >> 8) - map->MapMinX()) >> 1;
        y += ((this->y_pos >> 8) - map->MapMinX()) >> 1;
        size = 1;
    } else {
        x += ((this->x_pos >> 8) - map->MapMinX()) << zoom;
        y += ((this->y_pos >> 8) - map->MapMinX()) << zoom;
        size = 1 << zoom;
    }

    uint16_t color = g_Human_palettes[this->map_player->color]->GetPalette(8)[0xa4];
    GetSpriteGL3().DrawRect(x, y, size, size, color);
}

void CUnit::DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom) {
    if (this->death_state > 1) {
        return;
    }
    if ((this->unitFlags & UNIT_FLAG_HIDDEN) != 0 && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }
    VisPlayingArea* map = this->pMapObject;
    if (this->FindEffectTimer(0x20) >= 0 && map->my_main_unit->SharesVisionWithUs(this->map_player->index) == 0) {
        return;
    }
    uint16_t* land = map->scenario->GetLandscape();
    int32_t idx = (this->x_pos >> 8) + map->map_width * (this->y_pos >> 8);
    uint16_t mask = (land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK)
        | (land[idx + map->map_width] & LandscapeTile::FOW_MASK)
        | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK);
    if (mask != LandscapeTile::FOW_VISIBLE && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }
    int32_t size;
    if (zoom < 0) {
        zoom = 0;
        x += ((this->x_pos >> 8) - map->MapMinX()) >> 1;
        y += ((this->y_pos >> 8) - map->MapMinX()) >> 1;
        size = 1;
    } else {
        x += ((this->x_pos >> 8) - map->MapMinX()) << zoom;
        y += ((this->y_pos >> 8) - map->MapMinX()) << zoom;
        size = 1 << zoom;
    }
    uint16_t color = g_Human_palettes[this->map_player->color]->GetPalette(8)[0xa4];
    GetSpriteGL3().DrawRect(x, y, size, size, color);
}

// 469e67 (client: 46dbd5)
int32_t CUnit::UpdateBlockedState() {
    if (A2_RENDER_ALL_WORLD_OBJECTS) {
        this->bIsBlocked = 0;
        return 0;
    }

    VisPlayingArea* map = this->pMapObject;

    if ((this->unitFlags & UNIT_FLAG_HIDDEN) != 0) {
        this->bIsBlocked = 1;
        if (this->m_bSelected == 0) {
            return 0;
        }
        this->m_bSelected = 0;
        this->m_bSelectionDirty = 1;
        return 1;
    }

    if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0) {
        this->bIsBlocked = 0;
        return 0;
    }

    uint16_t* land = map->scenario->GetLandscape();
    int32_t idx = this->tileX + map->map_width * this->tileY;
    this->bIsBlocked = ((land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK)) != LandscapeTile::FOW_VISIBLE;

    if (this->bIsBlocked == 0 || this->m_bSelected == 0) {
        return 0;
    }

    this->m_bSelected = 0;
    this->m_bSelectionDirty = 1;
    return 1;
}

// 464765 (client: 468432)
void CUnit::UpdateTileLayer() {
    if ((this->unitFlags & UNIT_FLAG_HIDDEN) == 0 || A2_RENDER_ALL_WORLD_OBJECTS) {
        if (this->death_state < 2) {
            this->SetTileLayerCell(2, this);
        } else if (this->death_state < 5) {
            this->SetTileLayerCell(4, this);
        }
    }

    if (g_Animation == 0 && this->IsBlocked() == 0 && this->m_bSelectionDirty != 0) {
        VisPlayingArea* map = this->pMapObject;
        UnitVFXInfo* vfx = g_VFX_info[this->typeId];
        int32_t x = this->centerScreenX - vfx->center_x;
        int32_t y = this->centerScreenY - vfx->center_y - this->terrainHeightOffset - this->z_pos;
        Rect rect(x & 0xffffffe0, y, ((x + vfx->width) & 0xffffffe0) + 0x20, y + vfx->height);
        map->dirty_rect |= rect;
    }

    this->m_bSelectionDirty = 0;
}

// 4698c0 (client: 46d63c)
void CUnit::PlayAttackVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxBank* bank = this->GetSfxBank();
    if (bank->attack_count == 0) {
        return;
    }

    SfxSample* sample = bank->attack[Random0N(bank->attack_count - 1)];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 46999f (client: 46d719)
void CUnit::PlayMoveVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxBank* bank = this->GetSfxBank();
    if (bank->move_count == 0) {
        return;
    }

    SfxSample* sample = bank->move[Random0N(bank->move_count - 1)];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 469a7e (client: 46d7f6)
void CUnit::PlaySwarmVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxBank* bank = this->GetSfxBank();
    if (bank->swarm_count == 0) {
        return;
    }

    SfxSample* sample = bank->swarm[Random0N(bank->swarm_count - 1)];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 469b5d (client: 46d8d3)
void CUnit::PlaySelectVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 2000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxBank* bank = this->GetSfxBank();
    if (bank->select_count == 0) {
        return;
    }

    SfxSample* sample = bank->select[Random0N(bank->select_count - 1)];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 4693c1 (client: 46d145)
void CUnit::PlayAttackSound() {
    int32_t sound_id = g_VFX_info[this->typeId]->sound[0];
    if (strcmp(this->heroSpritePictureName, "clubman2h") == 0 && 120 < IntSize(g_SfxArray)) {
        // War Hammer shares typeId 9 (axeman2h) animation timing but plays the club swing SFX.
        sound_id = 120;
    }
    if (sound_id == 0) {
        return;
    }

    SfxSample* sample = g_SfxArray[sound_id];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.sfx_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 4646c1 (client: 46838e)
void CUnit::InitState(int16_t unit_id, int32_t typeId, int32_t x_pos, int32_t y_pos, int32_t z_pos, MapPlayerData* map_player, int32_t dir, int32_t phase, int16_t speed, int16_t hp) {
    this->unit_id = unit_id;
    this->x_pos = x_pos;
    this->y_pos = y_pos;
    this->render_x = this->x_pos;
    this->render_y = this->y_pos;
    this->z_pos = z_pos;
    this->dir = dir;
    this->phase = phase;
    this->speed = speed;
    this->hp = hp;
    this->typeId = typeId;
    this->face = this->typeId;
    this->map_player = map_player;
    this->unitFlags = UNIT_FLAG_NONE;
}

// 46f600 (client: 472f40)
void CUnit::UpdateOccupancy() {
    if (this->death_state < 3) {
        CGameObject::UpdateOccupancy();
    }
}

// 46f630 (client: 472f70)
void CUnit::MarkOccupancy() {
    if (this->death_state < 3) {
        CGameObject::MarkOccupancy();
    }
}

// 4648a1 (client: 46856d)
int32_t CUnit::GetTileWidth() {
    return g_VFX_info[this->typeId]->tile_size;
}

// 4648c5 (client: 468591)
int32_t CUnit::GetTileHeight() {
    return g_VFX_info[this->typeId]->tile_size;
}

// 46f5e0 (client: 472f20)
int32_t CUnit::GetPixelWidth() {
    return 0x30;
}

// 46f5f0 (client: 472f30)
int32_t CUnit::GetPixelHeight() {
    return 0x50;
}

// 46978b (client: 46d507)
SfxBank* CUnit::GetSfxBank() {
    switch (this->serverId) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
        return &SoundBank_other[this->serverId + 5];
    case 0x15:
        return &SoundBank_other[((this->unitFlags & UNIT_FLAG_FEMALE) != 0) + ((this->unitFlags & UNIT_FLAG_MAGE) != 0) * 2];
    case 0x16:
        return &SoundBank_other[4];
    case 0x17:
        return &SoundBank_other[5];
    default:
        break;
    }

    int32_t is_hero = (this->unitFlags & UNIT_FLAG_FEMALE) != 0;
    if ((this->unitFlags & UNIT_FLAG_MAGE) != 0) {
        return &SoundBank_mage[is_hero];
    }
    if (this->equipmentTokens[0] != nullptr) {
        return &SoundBank_fighter[is_hero];
    }
    return &SoundBank_peasant[is_hero];
}

// 46C124
// Tangar info_experience_spaces: format a number with thousands separators.
static void TangarFormatWithSpaces(int32_t number, char* out_buf, size_t buf_size) {
    char temp[32];
    snprintf(temp, sizeof(temp), "%d", number);

    size_t len = strlen(temp);
    size_t out_i = 0;
    int32_t digits = 0;

    for (size_t i = len; i-- > 0;) {
        if (out_i + 2 >= buf_size) {
            break;
        }
        out_buf[out_i++] = temp[i];
        digits++;
        if (digits % 3 == 0 && i != 0 && temp[i - 1] != '-') {
            if (out_i + 2 >= buf_size) {
                break;
            }
            out_buf[out_i++] = ' ';
        }
    }

    out_buf[out_i] = 0;

    for (size_t i = 0, j = out_i - 1; i < j; ++i, --j) {
        char t = out_buf[i];
        out_buf[i] = out_buf[j];
        out_buf[j] = t;
    }
}

// 46c124 (client: 46fe90)
void CUnit::DrawStatsPanel(Rect* rect) {
    VisPlayingArea* map = this->pMapObject;
    uint16_t* label_color = clrsh_DullGold;
    uint16_t* value_color = clrsh_Oxley;
    uint16_t* section_color = clrsh_CharlieBrown;

    // 0 = nothing, 7 = full stats; grows with kills on this unit type
    int32_t view_level = 0;
    if (this->serverId != 0 && this->serverId < 0xa00) {
        view_level = map->kill_stats[this->serverId] / 2;
    }
    if (this->map_player->index == 0) {
        view_level = 7;
    } else if (map->my_main_unit != nullptr && map->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0) {
        view_level = 7;
    }

    char buf1[16];
    char buf2[16];

    if (strlen(this->unit_name) == 0) {
        if ((this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) != 0) {
            if (map->my_main_unit != nullptr && map->my_main_unit->IsHostile(this->map_player->index) == 0) {
                g_font2->DrawTextWithShadow(rect->right - 0x58, rect->top + 0x12, TxtFile::AllLines[0x54], CGameFont::ALIGN_HCENTER, label_color, 1);
            } else if (this->typeId < unit_type::monster_first) {
                g_font2->DrawTextWithShadow(rect->right - 0x58, rect->top + 0x12, TxtFile::AllLines[0x53], CGameFont::ALIGN_HCENTER, label_color, 1);
            }
        }
        g_font2->DrawTextWithShadow(rect->right - 0x58, rect->top + 0x1c, txt_unitname.GetLine(this->typeId), CGameFont::ALIGN_HCENTER, label_color, 1);
    } else {
        g_font2->DrawTextWithShadow(rect->right - 0x58, rect->top + 0x12, this->unit_name, CGameFont::ALIGN_HCENTER, label_color, 1);
        g_font2->DrawTextWithShadow(rect->right - 0x58, rect->top + 0x1c, this->clan_name, CGameFont::ALIGN_HCENTER, label_color, 1);
    }

    if (view_level > 4) {
        g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x2c, TxtFile::AllLines[0xf], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x36, TxtFile::AllLines[0x10], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x40, TxtFile::AllLines[0x11], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x4a, TxtFile::AllLines[0x12], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        sprintf(buf1, "%d", this->body);
        sprintf(buf2, "%d", this->reaction);
        g_font2->DrawTextWithShadow(rect->left + 0x50, rect->top + 0x2c, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x50, rect->top + 0x36, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
        sprintf(buf1, "%d", this->mind);
        sprintf(buf2, "%d", this->spirit);
        g_font2->DrawTextWithShadow(rect->left + 0x50, rect->top + 0x40, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x50, rect->top + 0x4a, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
    }

    if (view_level > 0) {
        g_font2->DrawTextWithShadow(rect->left + 0x73, rect->top + 0x2c, TxtFile::AllLines[0x13], CGameFont::ALIGN_HCENTER, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x73, rect->top + 0x40, TxtFile::AllLines[0x14], CGameFont::ALIGN_HCENTER, label_color, 1);
        sprintf(buf1, "%d/%d", this->hp, this->hp_max);
        sprintf(buf2, "%d/%d", this->mp, this->mp_max);
        g_font2->DrawTextWithShadow(rect->left + 0x73, rect->top + 0x36, buf1, CGameFont::ALIGN_HCENTER, value_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x73, rect->top + 0x4a, buf2, CGameFont::ALIGN_HCENTER, value_color, 1);
    }

    if (view_level > 2) {
        if ((this->unitFlags & UNIT_FLAG_MAGE) == 0) {
            g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x58, TxtFile::AllLines[0x17], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
            g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x62, TxtFile::AllLines[0x19], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
            uint32_t dmg_min = this->damage_min;
            uint32_t dmg_spread = this->damage_spread;
            if ((this->damage_min & Unit::PHYSICAL_DAMAGE_15X_FLAG) != 0 && (this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0) {
                dmg_min = (dmg_min & Unit::PHYSICAL_DAMAGE_VALUE_MASK) * Unit::PHYSICAL_DAMAGE_15X_MULT;
                dmg_spread = dmg_spread * Unit::PHYSICAL_DAMAGE_15X_MULT;
            }
            sprintf(buf1, "%d", this->attack);
            sprintf(buf2, "%d-%d", dmg_min, dmg_min + dmg_spread);
            g_font2->DrawTextWithShadow(rect->left + 0x46, rect->top + 0x62, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
            g_font2->DrawTextWithShadow(rect->left + 0x46, rect->top + 0x58, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
        } else if (this->equipmentTokens[0] != nullptr && this->equipmentTokens[0]->mods_count != 0) {
            Spell spell((uint8_t)this->equipmentTokens[0]->GetCastSpellId());
            // p10stf.xck (470452 -> 6e20c0): skip SetPower and damage draw when spell_info is null
            if (spell.spell_info != nullptr)
            {
                spell.SetPower(this->equipmentTokens[0]->GetAttribute('2'));
                std::string str;
                if (spell.damage_min + spell.damage_spread != 0) {
                    // NB: the binary formats this string but never draws it
                    str = StrFormat("#%s: %d-%d", TxtFile::AllLines[0x76], spell.damage_min, spell.damage_min + spell.damage_spread);
                    g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x58, TxtFile::AllLines[0x17], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
                    sprintf(buf2, "%d-%d", spell.damage_min, spell.damage_min + spell.damage_spread);
                    g_font2->DrawTextWithShadow(rect->left + 0x46, rect->top + 0x58, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
                }
            }
        }
    }

    if (view_level > 3) {
        g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0x58, TxtFile::AllLines[0x18], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0x62, TxtFile::AllLines[0x1a], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        sprintf(buf1, "%d", this->absorb);
        sprintf(buf2, "%d", this->defence);
        g_font2->DrawTextWithShadow(rect->left + 0x8c, rect->top + 0x58, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x8c, rect->top + 0x62, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
    }

    if (view_level > 1) {
        g_font2->DrawTextWithShadow(rect->left + 0x28, rect->top + 200, TxtFile::AllLines[0x15], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x28, rect->top + 0xd2, TxtFile::AllLines[0x16], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        sprintf(buf1, "%d.%d", this->scan_range >> 8, ((this->scan_range & 0xff) * 10) >> 8);
        sprintf(buf2, "%d", this->speed);
        g_font2->DrawTextWithShadow(rect->left + 0x6a, rect->top + 200, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x6a, rect->top + 0xd2, buf2, CGameFont::ALIGN_RIGHT, value_color, 1);
    }

    if (view_level > 6) {
        if ((this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0) {
            g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x70, TxtFile::AllLines[0x1c], CGameFont::ALIGN_LEFT_TOP, section_color, 1);
        } else {
            g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x70, TxtFile::AllLines[0x1b], CGameFont::ALIGN_LEFT_TOP, section_color, 1);
        }
        for (int32_t i = 0; i < 5; i++) {
            if (this->typeId == unit_type::npc_druid || this->typeId == unit_type::npc_mage
                || ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && (this->unitFlags & UNIT_FLAG_MAGE) != 0)) {
                g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x7a + i * 10, TxtFile::AllLines[i + 0x24], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
            } else {
                g_font2->DrawTextWithShadow(rect->left + 6, rect->top + 0x7a + i * 10, TxtFile::AllLines[i + 0x1e], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
            }
            sprintf(buf1, "%d", this->skill_levels[i]);
            g_font2->DrawTextWithShadow(rect->left + 0x46, rect->top + 0x7a + i * 10, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        }
    }

    if (view_level > 5) {
        g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0x70, TxtFile::AllLines[0x1c], CGameFont::ALIGN_LEFT_TOP, section_color, 1);
        for (int32_t i = 0; i < 5; i++) {
            g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0x7a + i * 10, TxtFile::AllLines[i + 0x29], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
            sprintf(buf1, "%d", this->magic_protect[i]);
            g_font2->DrawTextWithShadow(rect->left + 0x8c, rect->top + 0x7a + i * 10, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        }
    }

    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && view_level == 7) {
        sprintf(buf1, "%d.%d", this->carrying_weight_100g / 10, this->carrying_weight_100g % 10);
        g_font2->DrawTextWithShadow(rect->left + 0x10, rect->top + 0xae, TxtFile::AllLines[0x23], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x7f, rect->top + 0xae, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
        // Tangar info_experience_spaces (470D13).
        TangarFormatWithSpaces(this->exp_summary, buf1, sizeof(buf1));
        g_font2->DrawTextWithShadow(rect->left + 0x10, rect->top + 0xba, TxtFile::AllLines[0x2e], CGameFont::ALIGN_LEFT_TOP, label_color, 1);
        g_font2->DrawTextWithShadow(rect->left + 0x7f, rect->top + 0xba, buf1, CGameFont::ALIGN_RIGHT, value_color, 1);
    }

    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0 && this->spells != 0 && view_level == 7) {
        g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0xae, TxtFile::AllLines[0xbe], CGameFont::ALIGN_HCENTER, label_color, 1);
    }

    if ((this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0 && this->special_stat_kind != 0 && view_level == 7) {
        g_font2->DrawTextWithShadow(rect->left + 0x4a, rect->top + 0xba, TxtFile::AllLines[0xbf], CGameFont::ALIGN_HCENTER, label_color, 1);
    }
}

// 46d0f7 (client: 470e63)
const char* CUnit::GetStatsHint(int32_t x, int32_t y) {
    if (x >= 0x9f) {
        return nullptr;
    }

    VisPlayingArea* map = this->pMapObject;

    int32_t view_level = 0;
    if (this->serverId != 0 && this->serverId < 0xa00) {
        view_level = map->kill_stats[this->serverId] / 2;
    }
    if (this->map_player->index == 0) {
        view_level = 7;
    } else if (map->my_main_unit != nullptr && map->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0) {
        view_level = 7;
    }

    if (view_level >= 5 && x <= 0x4f && y >= 0x2c && y <= 0x53) {
        return TxtFile::AllLines[(y - 0x2c) / 10 + 0x9b];
    }
    if (view_level >= 1 && x >= 0x50 && y >= 0x2c && y <= 0x53) {
        return TxtFile::AllLines[(y - 0x2c) / 0x14 + 0x9f];
    }
    if (view_level >= 3 && x <= 0x49 && y >= 0x58 && y <= 0x6b) {
        return TxtFile::AllLines[(y - 0x58) / 10 + 0xa1];
    }
    if (view_level >= 4 && x >= 0x4b && y >= 0x58 && y <= 0x6b) {
        return TxtFile::AllLines[(y - 0x58) / 10 + 0xa3];
    }
    if (view_level >= 2 && x >= 0x29 && x <= 0x77 && y >= 200 && y <= 0xdb) {
        return TxtFile::AllLines[(y - 0xbe) / 10 + 0xa5];
    }

    if (view_level > 6) {
        if (this->typeId == unit_type::npc_druid || this->typeId == unit_type::npc_mage) {
            if (x < 0x50 && y > 0x79 && y < 0xac) {
                return TxtFile::AllLines[(y - 0x7a) / 10 + 0xb0];
            }
        } else if (x < 0x50 && y > 0x79 && y < 0xac) {
            return TxtFile::AllLines[(y - 0x7a) / 10 + 0xab];
        }
    }

    if (view_level > 5) {
        if ((this->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0) {
            if (x < 0x4a && y > 0x6f && y < 0x7a) {
                return TxtFile::AllLines[0xbc];
            }
        } else if (x < 0x4a && y > 0x6f && y < 0x7a) {
            return TxtFile::AllLines[0xa8];
        }
        if (x >= 0x4a && y > 0x6f && y < 0x7a) {
            return TxtFile::AllLines[0xa9];
        }
        if (x >= 0x4a && y > 0x79 && y < 0xac) {
            return TxtFile::AllLines[(y - 0x7a) / 10 + 0xb0];
        }
    }

    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && this->map_player == map->my_main_unit) {
        if (x > 0xf && x < 0x90 && y > 0xad && y < 0xb8) {
            return TxtFile::AllLines[0xa5];
        }
        if (x > 0xf && x < 0x90 && y > 0xb9 && y < 0xc4) {
            return TxtFile::AllLines[0xaa];
        }
    }

    if ((this->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0 && this->spells != 0 && x > 0xf && x < 0x90 && y > 0xad && y < 0xb8) {
        std::string str(TxtFile::AllLines[0xc0]);
        str += '#';

        int32_t count = 0;
        for (int32_t i = 0; i < 0x20; i++) {
            if ((this->spells & (1 << i)) != 0) {
                count++;
            }
        }
        int32_t per_column = (count - 1) / 7 + 1;

        int32_t column = 0;
        int32_t seen = 0;
        for (int32_t i = 0; i < 0x20; i++) {
            if ((this->spells & (1 << i)) != 0) {
                seen++;
                str += txt_spell.GetLine(i - 1);
                column++;
                if (seen < count) {
                    if (column == per_column) {
                        str += ",#";
                        column = 0;
                    } else {
                        str += ", ";
                    }
                }
            }
        }
        strcpy(g_StatsHintBuf, str.c_str());
        return g_StatsHintBuf;
    }

    return nullptr;
}

// 46c0c9 (client: 46fe35)
int32_t CUnit::IsItemRestricted(TokenEntry* entry) {
    if ((entry->flg & 2) != 0 && (this->unitFlags & UNIT_FLAG_MAGE) == 0) {
        return 1;
    }
    if ((entry->flg & 4) != 0 && (this->unitFlags & UNIT_FLAG_MAGE) != 0) {
        return 1;
    }
    return 0;
}

// 4648e9 (client: 4685b5)
void CUnit::SetSelected(int32_t selected) {
    VisPlayingArea* map = this->pMapObject;
    MainWindow* wnd = GetMainWindow();
    if (selected == 0 && map->primary_selected_object == this && wnd->drag_entry != nullptr) {
        g_Cursors[CURSOR_DEFAULT]->Use();
        wnd->vis_invtype1->PlaceDraggedItem(wnd->vis_invtype1->GetVisibleStart());
        wnd->ResetItemCursor();
    }
    CGameObject::SetSelected(selected);
}

// 469c3c (client: 46d9b0)
void CUnit::PlayDefendVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxSample* sample = this->GetSfxBank()->defend;
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 469cf5 (client: 46da67)
void CUnit::PlayRetreatVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxSample* sample = this->GetSfxBank()->retreat;
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 469dae (client: 46db1e)
void CUnit::PlayPickupVoice() {
    uint32_t now = GetTicksMs();
    if (now - this->lastVoicePlaybackTick < 3000) {
        return;
    }
    this->lastVoicePlaybackTick = now;

    SfxSample* sample = this->GetSfxBank()->pickup;
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.speech_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 469499 (client: 46d21b)
void CUnit::PlayCastSound() {
    SfxSample* sample = g_SfxArray[this->action_spell + sfx_id::projectile_base];
    VisPlayingArea* map = this->pMapObject;
    int32_t vol;
    int32_t pan;
    map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);

    if (sample != nullptr) {
        sample->Play(vol + g_SoundSettings.sfx_pos, pan, 0, (10000 - abs(vol)) / 100, 0);
    }
}

// 473b80 (client: 4778d0)
void EnterableStructures::RebuildFromMap() {
    MainWindow* main_wnd = GetMainWindow();
    VisPlayingArea* map = main_wnd->vis_map_context;
    auto it = map->objects.begin();
    this->ClearGroups();
    while (it != map->objects.end()) {
        uint16_t key;
        CGameObject* value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        if (dynamic_cast<const CUnit*>(value) == nullptr) {
            continue;
        }
        CUnit* unit = (CUnit*)value;
        if (unit->map_player != map->my_main_unit) {
            continue;
        }
        if ((unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && unit->death_state == 0) {
            this->AddStructureUnit(unit);
        } else if ((unit->unitFlags & UNIT_FLAG_CREATURE) != 0 && unit->death_state == 0) {
            this->AddPartyMember(unit);
        }
    }
}

// 473d10 (client: 477a60)
int32_t EnterableStructures::FindFlaggedStructureUnit() {
    for (int32_t i = 0; i < IntSize(this->structure_list); i++) {
        CUnit* unit = this->structure_list[i];
        if ((unit->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0) {
            return i;
        }
    }
    return -1;
}

// 475080 (client: 477f70)
void EnterableStructures::AddPartyMember(CUnit* unit) {
    this->party_list.push_back(unit);
    if ((unit->unitFlags & UNIT_FLAG_MAGE) != 0) {
        this->male_party_count++;
    } else {
        this->female_party_count++;
    }
}

// 475010 (client: 477b90)
void EnterableStructures::ClearGroups() {
    this->structure_list.clear();
    this->party_list.clear();
    this->male_party_count = 0;
    this->female_party_count = 0;
}

// 474ff0 (client: none)
void EnterableStructures::AddStructureUnit(CUnit* unit) {
    this->structure_list.push_back(unit);
}

// 474f20 (client: 477ac0)
EnterableStructures::EnterableStructures() {
    this->female_party_count = 0;
    this->male_party_count = 0;
}

// 474f90 (client: 477b30)
EnterableStructures::~EnterableStructures() {
    this->ClearGroups();
}

EnterableStructures g_StructEnter;

// 4631f3 (client: 466eca)
void CStructure::DrawHealthBar(int32_t tile_x, int32_t tile_y, int32_t hgt) {
    this->DrawHealthBarImpl(tile_x, tile_y, hgt, false);
}

void CStructure::DrawHealthBarGPU(int32_t tile_x, int32_t tile_y, int32_t hgt) {
    this->DrawHealthBarImpl(tile_x, tile_y, hgt, true);
}

void CStructure::DrawHealthBarImpl(int32_t tile_x, int32_t tile_y, int32_t hgt, bool gpu) {
    if (tile_x != this->mapBoundsLeft || tile_y != this->mapBoundsTop) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];
    if (info->indestructible != 0) {
        return;
    }

    int32_t left = (this->tileX - map->view_x) * 0x20 + info->selection.left;
    int32_t right = (this->tileX - map->view_x) * 0x20 + info->selection.right;
    int32_t y = ((this->tileY - map->view_y) + info->tile_height - info->full_height) * 0x20 + info->selection.top - this->terrainHeightOffset;

    if (gpu) {
        GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, left, y - 2, 0, 0, 4, 4);
        GetSpriteGL3().DrawBmpSubRectMasked(gfx_ball, right - 4, y - 2, 0, 0, 4, 4);
    } else {
        gfx_ball->DrawSubRectMasked(left, y - 2, 0, 0, 4, 4);
        gfx_ball->DrawSubRectMasked(right - 4, y - 2, 0, 0, 4, 4);
    }

    uint16_t color_lo;
    uint16_t color_mid;
    uint16_t color_hi;
    if (this->hp < this->hp_max / 4) {
        color_lo = GetColorRGB(0xFF, 0, 0);
        color_mid = GetColorRGB(0xC0, 0, 0);
        color_hi = GetColorRGB(0x80, 0, 0);
    } else if (this->hp < this->hp_max / 2) {
        color_lo = GetColorRGB(0xFF, 0xFF, 0);
        color_mid = GetColorRGB(0xC0, 0xC0, 0);
        color_hi = GetColorRGB(0x80, 0x80, 0);
    } else {
        color_lo = GetColorRGB(0, 0xFF, 0);
        color_mid = GetColorRGB(0, 0xC0, 0);
        color_hi = GetColorRGB(0, 0x80, 0);
    }

    int32_t fill_width = this->hp * (right - left - 8) / this->hp_max;
    if (fill_width == 0 && this->hp != 0) {
        fill_width = 1;
    }

    uint16_t add_mask = g_ColorAddMask;
    if (map->show_hp != 0 && this->IsSelected() == 0) {
        color_lo = (color_lo >> 1) & add_mask;
        color_mid = (color_mid >> 1) & add_mask;
        color_hi = (color_hi >> 1) & add_mask;
    }

    if (gpu) {
        this->DrawBarFillGPU(left, right, y, fill_width, color_lo, color_mid, color_hi);
    } else {
        this->DrawBarFill(left, right, y, fill_width, color_lo, color_mid, color_hi);
    }
}

// 462f58 (client: 466c2f)
void CStructure::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * 65536.0);

    StructureInfo* info = g_StructuresInfo[this->typeId];
    int32_t x_offset = (tile_x + map->view_x) - this->tileX;
    int32_t row_end = (tile_y + map->view_y) - this->tileY;
    int32_t row_last = row_end + info->full_height - info->tile_height;
    int32_t row_first = row_last;
    if (row_end == 0) {
        row_first = 0;
    }

    int32_t x = tile_x * 0x20;
    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;

    int32_t anim_frame = 0;
    if (info->frame_count != 0) {
        anim_frame = info->frames[this->phase];
    }
    if (g_Animation == 0) {
        anim_frame = 0;
    }

    for (int32_t row = row_last; row >= row_first; row--) {
        int32_t tile_idx = row * info->tile_width + x_offset;
        int32_t frame = tile_idx;
        if (this->hp <= 0) {
            CGameBitmap* bmp = info->GetSprite();
            frame = tile_idx + bmp->GetFrameCount() - info->tile_width * info->full_height;
        } else {
            if (anim_frame != 0) {
                frame = info->tile_width * info->full_height + (anim_frame - 1) * info->anim_frame_stride;
                char* anim_mask = info->anim_mask;
                if (anim_mask[tile_idx] == '-') {
                    frame = tile_idx;
                } else {
                    for (int32_t i = 0; i < tile_idx; i++) {
                        if (anim_mask[i] != '-') {
                            frame++;
                        }
                    }
                }
            }
        }

        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * ((info->full_height - row) * 32.0 - info->shadow_y));

        info->GetSprite()->DrawShadowed(x + shadow_offset, y, frame, g_DeltaCLR.shade_delta, sun_angle, 0);
        if (g_settings.Smoothing != 0) {
            info->GetSpriteB()->DrawShadowed(x + shadow_offset, y, frame, g_DeltaCLR.lit_delta, sun_angle, 0);
        }

        y -= 0x20;
    }
}

void __thiscall CStructure::DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;

    int32_t sun_angle = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * 65536.0);

    StructureInfo* info = g_StructuresInfo[this->typeId];
    int32_t x_offset = (tile_x + map->view_x) - this->tileX;
    int32_t row_end = (tile_y + map->view_y) - this->tileY;
    int32_t row_last = row_end + info->full_height - info->tile_height;
    int32_t row_first = row_last;
    if (row_end == 0) {
        row_first = 0;
    }

    int32_t x = tile_x * 0x20;
    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;

    int32_t anim_frame = 0;
    if (info->frame_count != 0) {
        anim_frame = info->frames[this->phase];
    }
    if (g_Animation == 0) {
        anim_frame = 0;
    }

    for (int32_t row = row_last; row >= row_first; row--) {
        int32_t tile_idx = row * info->tile_width + x_offset;
        int32_t frame = tile_idx;
        if (this->hp <= 0) {
            CGameBitmap* bmp = info->GetSprite();
            frame = tile_idx + bmp->GetFrameCount() - info->tile_width * info->full_height;
        } else {
            if (anim_frame != 0) {
                frame = info->tile_width * info->full_height + (anim_frame - 1) * info->anim_frame_stride;
                char* anim_mask = info->anim_mask;
                if (anim_mask[tile_idx] == '-') {
                    frame = tile_idx;
                } else {
                    for (int32_t i = 0; i < tile_idx; i++) {
                        if (anim_mask[i] != '-') {
                            frame++;
                        }
                    }
                }
            }
        }

        int32_t shadow_offset = (int32_t)(std::tan(map->scenario->GetRenderSunAngle()) * ((info->full_height - row) * 32.0 - info->shadow_y));

        CSprite256* spr = info->GetSprite();
        GetSpriteGL3().DrawShadow(x + shadow_offset, y, frame, spr, &spr->palette, g_DeltaCLR.shade_delta, sun_angle, 0, false);
        if (g_settings.Smoothing != 0) {
            CSprite256* spr_b = info->GetSpriteB();
            GetSpriteGL3().DrawShadow(x + shadow_offset, y, frame, spr_b, &spr_b->palette, g_DeltaCLR.lit_delta, sun_angle, 0, false);
        }

        y -= 0x20;
    }
}

// 462d11 (client: 4669e8)
void CStructure::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];

    int32_t x_offset = (tile_x + map->view_x) - this->tileX;
    int32_t row_end = (tile_y + map->view_y) - this->tileY;
    int32_t row_last = row_end + info->full_height - info->tile_height;
    int32_t row_first = row_last;
    if (row_end == 0) {
        row_first = 0;
    }

    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;

    int32_t anim_frame = 0;
    if (info->frame_count != 0) {
        anim_frame = info->frames[this->phase];
    }
    if (g_Animation == 0) {
        anim_frame = 0;
    }

    CGamePalette* palette = &info->GetSprite()->palette;

    for (int32_t row = row_last; row >= row_first; row--) {
        int32_t tile_idx = row * info->tile_width + x_offset;
        int32_t frame = tile_idx;
        if (this->hp <= 0 && info->indestructible == 0) {
            frame = tile_idx + info->GetSprite()->GetFrameCount() - info->tile_width * info->full_height;
        } else {
            if (anim_frame != 0) {
                frame = info->tile_width * info->full_height + (anim_frame - 1) * info->anim_frame_stride;
                char* anim_mask = info->anim_mask;
                if (anim_mask[tile_idx] == '-') {
                    frame = tile_idx;
                } else {
                    for (int32_t i = 0; i < tile_idx; i++) {
                        if (anim_mask[i] != '-') {
                            frame++;
                        }
                    }
                }
            }
        }

        info->GetSprite()->Draw(tile_x * 0x20, y, frame, light, 0);
        if (g_settings.Smoothing != 0) {
            info->GetSpriteB()->DrawWithPaletteBlend(tile_x * 0x20, y, frame, light, palette, 0);
        }

        y -= 0x20;
    }
}

void __thiscall CStructure::DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];

    int32_t x_offset = (tile_x + map->view_x) - this->tileX;
    int32_t row_end = (tile_y + map->view_y) - this->tileY;
    int32_t row_last = row_end + info->full_height - info->tile_height;
    int32_t row_first = row_last;
    if (row_end == 0) {
        row_first = 0;
    }

    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;

    int32_t anim_frame = 0;
    if (info->frame_count != 0) {
        anim_frame = info->frames[this->phase];
    }
    if (g_Animation == 0) {
        anim_frame = 0;
    }

    CGamePalette* palette = &info->GetSprite()->palette;

    for (int32_t row = row_last; row >= row_first; row--) {
        int32_t tile_idx = row * info->tile_width + x_offset;
        int32_t frame = tile_idx;
        if (this->hp <= 0 && info->indestructible == 0) {
            frame = tile_idx + info->GetSprite()->GetFrameCount() - info->tile_width * info->full_height;
        } else {
            if (anim_frame != 0) {
                frame = info->tile_width * info->full_height + (anim_frame - 1) * info->anim_frame_stride;
                char* anim_mask = info->anim_mask;
                if (anim_mask[tile_idx] == '-') {
                    frame = tile_idx;
                } else {
                    for (int32_t i = 0; i < tile_idx; i++) {
                        if (anim_mask[i] != '-') {
                            frame++;
                        }
                    }
                }
            }
        }

        CSprite256* spr = info->GetSprite();
        GetSpriteGL3().DrawSprite(tile_x * 0x20, y, frame, spr, palette, light, false);
        if (g_settings.Smoothing != 0) {
            CSprite256* spr_b = info->GetSpriteB();
            GetSpriteGL3().DrawSprite(tile_x * 0x20, y, frame, spr_b, palette, light, false, 0.5f);
        }

        y -= 0x20;
    }
}

// 463a58 (client: 467725)
void CStructure::UpdateLight() {
    if (g_Lightning == 0) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];
    if (info->light_radius == 0 || this->hp <= 0) {
        return;
    }

    int32_t pulse_val;
    if (info->light_pulse == 0) {
        pulse_val = 0x20;
    } else {
        if (map->anim_tick % (info->light_pulse << 1) < info->light_pulse) {
            pulse_val = 0x20 - info->light_pulse / 2 + map->anim_tick % info->light_pulse;
        } else {
            pulse_val = 0x20 + info->light_pulse / 2 - map->anim_tick % info->light_pulse;
        }
    }

    for (int32_t x = this->mapBoundsLeft + info->light_radius - 1; x <= this->mapBoundsRight + info->light_radius; x++) {
        for (int32_t y = this->mapBoundsTop + info->light_radius - 1; y <= this->mapBoundsBottom + info->light_radius; y++) {
            if (x > -4 && x < map->view_tiles_x + 3 && y > -4 && y < map->view_tiles_y + 3) {
                map->corner_light[x + 3 + (y + 3) * (map->view_tiles_x + 7)] = pulse_val;
            }
        }
    }

    map->lightning_active++;

    Rect rect((this->mapBoundsLeft - 2) * 0x20, (this->mapBoundsTop - 2) * 0x20, (this->mapBoundsRight + 3) * 0x20, (this->mapBoundsBottom + 3) * 0x20);
    map->dirty_rect |= rect;
}

// 46380c (client: 4674dd)
void CStructure::DrawMinimapRect(int32_t x, int32_t y, int32_t zoom) {
    VisPlayingArea* map = this->pMapObject;

    uint16_t* land = map->scenario->GetLandscape();
    int32_t tx = this->x_pos >> 8;
    int32_t ty = this->y_pos >> 8;
    if (tx < 0 || ty < 0 || tx + 1 >= map->map_width || ty + 1 >= map->map_height) {
        return;
    }
    int32_t idx = tx + map->map_width * ty;

    uint16_t mask = (land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK);
    if (mask != LandscapeTile::FOW_VISIBLE && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }

    int32_t width;
    int32_t height;
    if (zoom < 0) {
        x += ((this->x_pos >> 8) - map->MapMinX()) >> 1;
        y += ((this->y_pos >> 8) - map->MapMinX()) >> 1;
        width = this->GetTileWidth();
        height = this->GetTileHeight();
    } else {
        x += ((this->x_pos >> 8) - map->MapMinX()) << zoom;
        y += ((this->y_pos >> 8) - map->MapMinX()) << zoom;
        width = this->GetTileWidth() << zoom;
        height = this->GetTileHeight() << zoom;
    }

    uint16_t color = g_Human_palettes[this->map_player->color]->GetPalette(8)[0xa4];
    FillRectColorSimple(x, y, x + width, y + height, color);
}

void CStructure::DrawMinimapRectGPU(int32_t x, int32_t y, int32_t zoom) {
    VisPlayingArea* map = this->pMapObject;
    uint16_t* land = map->scenario->GetLandscape();
    int32_t idx = (this->x_pos >> 8) + map->map_width * (this->y_pos >> 8);
    uint16_t mask = (land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK)
        | (land[idx + map->map_width] & LandscapeTile::FOW_MASK)
        | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK);
    if (mask != LandscapeTile::FOW_VISIBLE && !A2_RENDER_ALL_WORLD_OBJECTS) {
        return;
    }
    int32_t width;
    int32_t height;
    if (zoom < 0) {
        x += ((this->x_pos >> 8) - map->MapMinX()) >> 1;
        y += ((this->y_pos >> 8) - map->MapMinX()) >> 1;
        width = this->GetTileWidth();
        height = this->GetTileHeight();
    } else {
        x += ((this->x_pos >> 8) - map->MapMinX()) << zoom;
        y += ((this->y_pos >> 8) - map->MapMinX()) << zoom;
        width = this->GetTileWidth() << zoom;
        height = this->GetTileHeight() << zoom;
    }
    uint16_t color = g_Human_palettes[this->map_player->color]->GetPalette(8)[0xa4];
    GetSpriteGL3().DrawRect(x, y, width, height, color);
}

// 462b28 (client: 4667ff)
int32_t CStructure::UpdateBlockedState() {
    if (A2_RENDER_ALL_WORLD_OBJECTS) {
        this->bIsBlocked = 0;
        return 0;
    }

    VisPlayingArea* map = this->pMapObject;

    if (map->my_main_unit->SharesVisionWithUs(this->map_player->index) != 0) {
        this->bIsBlocked = 0;
        return 0;
    }

    uint16_t* land = map->scenario->GetLandscape();
    this->bIsBlocked = 2;

    for (int32_t x = 0; x < this->GetTileWidth(); x++) {
        StructureInfo* info = g_StructuresInfo[this->typeId];
        int32_t mx = this->tileX + x;
        if (mx < 0 || mx + 1 >= map->map_width) {
            continue;
        }
        for (int32_t y = this->GetTileHeight() - info->full_height; y < this->GetTileHeight(); y++) {
            int32_t my = this->tileY + y;
            if (my < 0 || my + 1 >= map->map_height) {
                continue;
            }
            int32_t idx = mx + map->map_width * my;
            uint16_t u = (land[idx] & LandscapeTile::FOW_MASK) | (land[idx + 1] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width] & LandscapeTile::FOW_MASK) | (land[idx + map->map_width + 1] & LandscapeTile::FOW_MASK);
            if (u == LandscapeTile::FOW_EXPLORED) {
                this->bIsBlocked = 1;
            }
            if (u == LandscapeTile::FOW_VISIBLE) {
                this->bIsBlocked = 0;
                break;
            }
        }
    }

    if (this->bIsBlocked == 0 || this->m_bSelected == 0) {
        return 0;
    }

    this->m_bSelected = 0;
    this->m_bSelectionDirty = 1;
    return 1;
}

// 463a05 (client: 4676d2)
int32_t CStructure::Update() {
    StructureInfo* info = g_StructuresInfo[this->typeId];
    if (info->frame_count != 0) {
        if (this->IsBlocked() == 0) {
            this->phase = (this->phase + 1) % info->frame_count;
        }
    }
    return 1;
}

// 4637ca (client: 46749b)
int32_t CStructure::GetTileWidth() {
    return g_StructuresInfo[this->typeId]->tile_width;
}

// 4637eb (client: 4674bc)
int32_t CStructure::GetTileHeight() {
    return g_StructuresInfo[this->typeId]->tile_height;
}

// 462b0f (client: 4667e6)
void CStructure::UpdateTileLayer() {
    this->SetTileLayerCell(1, this);
}

// 46f5a0 (client: 472de0)
CStructure::~CStructure() {
}

// 462acb (client: 4667a2)
CStructure::CStructure() {
}

// 462aea (client: 4667c1)
CStructure::CStructure(const CStructure* obj) : CGameObject(obj) {
}

// 46f550 (client: 472ea0)
void CBridge::SetSize(int32_t width, int32_t height) {
    this->bridge_width = width;
    this->bridge_height = height;
}

// 46f510 (client: 472e60) - (returns bridge_width)
int32_t CBridge::GetTileWidth() {
    return this->bridge_width;
}

// 46f530 (client: 472e80) - (returns bridge_height)
int32_t CBridge::GetTileHeight() {
    return this->bridge_height;
}

// 46f580 (client: 472f00)
CBridge::~CBridge() {
}

// 463c7f (client: 46794c)
CBridge::CBridge(int32_t width, int32_t height) {
    this->SetSize(width, height);
}

// 463d26 (client: 4679f3)
void CVerticalWoodenBridge::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];

    int32_t dx = (tile_x + map->view_x) - this->tileX;
    int32_t dy = (tile_y + map->view_y) - this->tileY;

    int32_t piece;
    if (dx == 0 && dy == 0) {
        piece = 0;
    } else if (dx == this->bridge_width - 1 && dy == 0) {
        piece = 2;
    } else if (dy == 0) {
        piece = 1;
    } else if (dx == 0 && dy == this->bridge_height - 1) {
        piece = 6;
    } else if (dx == this->bridge_width - 1 && dy == this->bridge_height - 1) {
        piece = 8;
    } else if (dy == this->bridge_height - 1) {
        piece = 7;
    } else if (dx == 0) {
        piece = 3;
    } else if (dx == this->bridge_width - 1) {
        piece = 5;
    } else {
        piece = 4;
    }

    int32_t x = tile_x * 0x20;
    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;
    CGamePalette* palette = &info->GetSprite()->palette;

    info->GetSprite()->Draw(x, y, piece, light, 0);
    if (g_settings.Smoothing != 0) {
        info->GetSpriteB()->DrawWithPaletteBlend(x, y, piece, light, palette, 0);
    }
}

// 463f01 (client: 467bce) - (stub)
void CVerticalWoodenBridge::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
}

// 4a9ef0 (client: 4adc60)
CVerticalWoodenBridge::~CVerticalWoodenBridge() {
}

// 4a9e90 (client: 4adc00)
CVerticalWoodenBridge::CVerticalWoodenBridge(int32_t width, int32_t height) : CBridge(width, height) {
}

// 463f0e (client: 467bdb)
void CHorisontalWoodenBridge::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    VisPlayingArea* map = this->pMapObject;
    StructureInfo* info = g_StructuresInfo[this->typeId];

    int32_t dx = (tile_x + map->view_x) - this->tileX;
    int32_t dy = (tile_y + map->view_y) - this->tileY;

    int32_t piece;
    if (dx == 0 && dy == 0) {
        piece = 0;
    } else if (dx == this->bridge_width - 1 && dy == 0) {
        piece = 3;
    } else if (dy == 0) {
        piece = (dx & 1) + 1;
    } else if (dx == 0 && dy == this->bridge_height - 1) {
        piece = 7;
    } else if (dx == this->bridge_width - 1 && dy == this->bridge_height - 1) {
        piece = 13;
    } else if (dy == this->bridge_height - 1) {
        if ((dx & 1) != 0) {
            piece = 12;
        } else {
            piece = (map->anim_tick & 3) + 8;
        }
    } else if (dx == 0) {
        piece = 4;
    } else if (dx == this->bridge_width - 1) {
        piece = 6;
    } else {
        piece = 5;
    }

    int32_t x = tile_x * 0x20;
    int32_t y = (tile_y * 0x20) - this->z_pos - this->terrainHeightOffset;
    CGamePalette* palette = &info->GetSprite()->palette;

    info->GetSprite()->Draw(x, y, piece, light, 0);
    if (g_settings.Smoothing != 0) {
        info->GetSpriteB()->DrawWithPaletteBlend(x, y, piece, light, palette, 0);
    }
}

// 46410f (client: 467ddc) - (stub)
void CHorisontalWoodenBridge::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
}

// 4a9f70 (client: 4adce0)
CHorisontalWoodenBridge::~CHorisontalWoodenBridge() {
}

// 4a9f10 (client: 4adc80)
CHorisontalWoodenBridge::CHorisontalWoodenBridge(int32_t width, int32_t height) : CBridge(width, height) {
}

// 46295a (client: 466629)
void CBackPack::DrawShadow(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->typeId > 5) {
        return;
    }

    int32_t sun_angle = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * 65536.0);

    int32_t half_height = g_spr_backpack->GetHeight(0) / 2;
    int32_t shadow_offset = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * half_height);

    int32_t half_width = g_spr_backpack->GetWidth(0) / 2;
    int32_t half_height2 = g_spr_backpack->GetHeight(0) / 2;

    int32_t x = this->centerScreenX - half_width - shadow_offset;
    int32_t y = this->centerScreenY - half_height2 - this->terrainHeightOffset - 4;

    g_spr_backpack->DrawShadowed(x, y, this->typeId, g_DeltaCLR.shade_delta, sun_angle, 0);
    g_spr_backpackb->DrawShadowed(x, y, this->typeId, g_DeltaCLR.lit_delta, sun_angle, 0);
}

// 462887 (client: 46647f)
void CBackPack::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (this->typeId == 6) {
        g_ca16_yourflag->Draw(this->centerScreenX - 0x14, this->centerScreenY - 0x3c, 0, 0, 0);
        return;
    }
    else if (this->typeId == 7) {
        g_ca16_missionflag->Draw(this->centerScreenX - 5, this->centerScreenY - 0x39, 0, 0, 0);
        return;
    }
    else if (this->typeId == 8) {
        g_ca16_yourflag->Draw(this->centerScreenX - 0x14, this->centerScreenY - 0x3c, 0, 0, 0);
        g_ca16_missionflag->Draw(this->centerScreenX - 5, this->centerScreenY - 0x39, 0, 0, 0);
        return;
    }

    int32_t half_width = g_spr_backpack->GetWidth(0) / 2;
    int32_t half_height = g_spr_backpack->GetHeight(0) / 2;

    int32_t x = this->centerScreenX - half_width;
    int32_t y = this->centerScreenY - half_height - this->terrainHeightOffset - 4;

    g_spr_backpack->Draw(x, y, this->typeId, light, 0);
    if (g_settings.Smoothing != 0) {
        CGamePalette* palette = &g_spr_backpack->palette;
        g_spr_backpackb->DrawWithPaletteBlend(x, y, this->typeId, light, palette, 0);
    }
}

void __thiscall CBackPack::DrawShadowGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
#ifdef A2CLIENT
    if (this->typeId > 5) {
        return;
    }
#endif

    int32_t sun_angle = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * 65536.0);

    int32_t half_height = g_spr_backpack->GetHeight(0) / 2;
    int32_t shadow_offset = (int32_t)(std::tan(this->pMapObject->scenario->GetRenderSunAngle()) * half_height);

    int32_t half_width = g_spr_backpack->GetWidth(0) / 2;
    int32_t half_height2 = g_spr_backpack->GetHeight(0) / 2;

    int32_t sx = this->centerScreenX - half_width - shadow_offset;
    int32_t sy = this->centerScreenY - half_height2 - this->terrainHeightOffset - 4;

    GetSpriteGL3().DrawShadow(sx, sy, this->typeId, g_spr_backpack, &g_spr_backpack->palette, g_DeltaCLR.shade_delta, sun_angle, 0, false);
    GetSpriteGL3().DrawShadow(sx, sy, this->typeId, g_spr_backpackb, &g_spr_backpackb->palette, g_DeltaCLR.lit_delta, sun_angle, 0, false);
}

void __thiscall CBackPack::DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
#ifdef A2CLIENT
    if (this->typeId == 6) {
        GetSpriteGL3().DrawSprite(this->centerScreenX - 0x14, this->centerScreenY - 0x3c, 0, g_ca16_yourflag, nullptr, 0, false);
        return;
    }
    else if (this->typeId == 7) {
        GetSpriteGL3().DrawSprite(this->centerScreenX - 5, this->centerScreenY - 0x39, 0, g_ca16_missionflag, nullptr, 0, false);
        return;
    }
    else if (this->typeId == 8) {
        GetSpriteGL3().DrawSprite(this->centerScreenX - 0x14, this->centerScreenY - 0x3c, 0, g_ca16_yourflag, nullptr, 0, false);
        GetSpriteGL3().DrawSprite(this->centerScreenX - 5, this->centerScreenY - 0x39, 0, g_ca16_missionflag, nullptr, 0, false);
        return;
    }
#endif

    int32_t half_width = g_spr_backpack->GetWidth(0) / 2;
    int32_t half_height = g_spr_backpack->GetHeight(0) / 2;

    int32_t sx = this->centerScreenX - half_width;
    int32_t sy = this->centerScreenY - half_height - this->terrainHeightOffset - 4;

    CGamePalette* palette = &g_spr_backpack->palette;
    GetSpriteGL3().DrawSprite(sx, sy, this->typeId, g_spr_backpack, palette, light, 0);
    if (g_settings.Smoothing != 0) {
        GetSpriteGL3().DrawSprite(sx, sy, this->typeId, g_spr_backpackb, palette, light, 0, 0.5f);
    }
}

// 462a98 (client: 46676f)
void CBackPack::UpdateTileLayer() {
    this->SetTileLayerCell(0, this);
}

// 46d802 (client: 47156d)
CProjectile::CProjectile() {
}

// 46d85c (client: 4715c7)
CProjectile::CProjectile(CProjectile* obj) : CGameObject(obj) {
    this->path_history = obj->path_history;
}

// 46f060 (client: 4731f0)
CProjectile::~CProjectile() {
}

// 46f5c0 (client: 472d40)
int32_t CBackPack::GetTileWidth() {
    return 1;
}

// 46f660 (client: 4731a0)
int32_t CProjectile::GetTileWidth() {
    return 1;
}

// 46f5d0 (client: 472d50)
int32_t CBackPack::GetTileHeight() {
    return 1;
}

// 46f670 (client: 4731b0)
int32_t CProjectile::GetTileHeight() {
    return 1;
}

// 46ef30 (client: 472d90)
CBackPack::~CBackPack() {
}

// 462843 (client: 46643b)
CBackPack::CBackPack() {
}

// 46d8d8 (client: 471643)
int32_t CProjectile::Update() {
    VisPlayingArea* map = this->pMapObject;

    Rect rect((this->screenX - 0x40) & 0xffffffe0,
               this->screenY - this->terrainHeightOffset - 0x40,
               ((this->screenX + 0x40) & 0xffffffe0) + 0x20,
               this->screenY - this->terrainHeightOffset + 0x40);
    map->dirty_rect |= rect;

    if (this->action_segments <= 0) {
        if (this->typeId == 13) {
            map->force_full_redraw = 1;
        }
        return 0;
    }

    int32_t old_x = this->x_pos;
    int32_t old_y = this->y_pos;

    CGameObject* target = nullptr;

    ProjectileInfo* info = nullptr;
    if (IntSize(g_ProjectileInfos) > this->typeId && g_ProjectileInfos[this->typeId] != nullptr) {
        info = g_ProjectileInfos[this->typeId];
    }

    if (this->action == ACTION_MOVE) {
        if (this->action_target != 0 && MapLookup(map->objects, this->action_target, target)) {
            this->action_x = target->centerWorldX8;
            this->action_y = target->centerWorldY8;
            this->action_z = target->z_pos;
            this->action_dir = (int8_t)this->GetDirTo(this->action_x, this->action_y);
        }

        int32_t dx = (this->action_x - this->x_pos) / this->action_segments;
        int32_t dy = (this->action_y - this->y_pos) / this->action_segments;
        int32_t dz = (this->action_z - this->z_pos) / this->action_segments;
        this->dir = this->action_dir;
        this->action_phase += 1;

        switch (this->typeId) {
        case 13:
            if (this->action_phase == 8) {
                for (int32_t i = -1; i < 2; i++) {
                    int32_t tx = this->tileX + i;
                    if (tx < 0 || tx >= map->map_width) {
                        continue;
                    }
                    for (int32_t j = -1; j < 2; j++) {
                        int32_t ty = this->tileY + j;
                        if (ty < 0 || ty >= map->map_height) {
                            continue;
                        }
                        uint16_t* landscape = map->scenario->GetLandscape();
                        int32_t idx = tx + ty * map->map_width;
                        int32_t height = LandscapeTile(landscape[idx]).terrain_group;
                        uint8_t gfx_idx = map->scenario->GetObjectMap()[idx];
                        if (height < 8 || height >= 12 || gfx_idx != 0) {
                            landscape[idx] |= LandscapeTile::SCORCHED_OR_IMP_FLAG;
                        }
                    }
                }
            } else if (this->action_phase == 4) {
                for (int32_t i = -1; i < 2; i++) {
                    int32_t tx = this->tileX + i;
                    if (tx < 0 || tx >= map->map_width) {
                        continue;
                    }
                    for (int32_t j = -1; j < 2; j++) {
                        int32_t ty = this->tileY + j;
                        if (ty < 0 || ty >= map->map_height) {
                            continue;
                        }
                        uint16_t* landscape = map->scenario->GetLandscape();
                        int32_t idx = tx + ty * map->map_width;
                        if ((landscape[idx] & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0) {
                            uint16_t packed = (uint16_t)(tx | (ty << 8));
                            uint8_t gfx_idx = map->scenario->GetObjectMap()[idx];
                            if (gfx_idx != 0 && gfx_idx - 1 < IntSize(g_GfxObjects) && g_GfxObjects[gfx_idx - 1]->dead_object != -1) {
                                map->lightning_cells[packed] = 0;
                            }
                            int32_t height = LandscapeTile(landscape[idx]).terrain_group;
                            if (height > 7 && height < 12) {
                                map->lightning_cells[packed] = 0;
                            }
                        }
                    }
                }
            }
            this->phase = (this->action_phase / 2) % info->phases;
            break;
        case 16:
        case 20:
        case 24:
        case 34:
        case 44:
        case 46:
        case 48:
        case 50:
        case 62:
        case 64:
        case 66:
            if (target != nullptr) {
                this->x_pos = this->action_x;
                this->y_pos = this->action_y;
                this->phase = this->action_phase;
                target->effect_timers.push_back(this->typeId << 0x10 | 0xffff);
            }
            break;
        case 23:
            this->x_pos += dx;
            this->y_pos += dy;
            this->z_pos += dz;
            this->dir = this->action_dir;
            this->phase = this->action_phase;
            if (this->action_phase == 8) {
                SfxSample* sample = g_SfxArray[0x20b];
                int32_t vol = 0;
                int32_t pan = 0;
                map->ComputeSoundVolumePan(this->x_pos, this->y_pos, &vol, &pan);
                int32_t priority = (10000 - std::abs(vol)) / 100;
                if (sample != nullptr) {
                    sample->Play(vol + g_SoundSettings.sfx_pos, pan, 0, (uint8_t)priority, 0);
                }
            }
            break;
        case 28:
        case 30:
            switch (this->action_phase) {
            case 1:
            case 13:
                this->phase = 4;
                break;
            case 2:
            case 12:
                this->phase = 3;
                break;
            case 3:
            case 7:
            case 11:
                this->phase = 2;
                break;
            case 4:
            case 6:
            case 8:
            case 10:
                this->phase = 1;
                break;
            case 5:
            case 9:
                this->phase = 0;
                break;
            }
            break;
        case 54:
            this->phase = this->action_phase - 1;
            break;
        case 56:
        case 60:
            if (target != nullptr) {
                this->x_pos = this->action_x;
                this->y_pos = this->action_y;
                this->phase = this->action_phase;
                int32_t idx = target->FindEffectTimer(this->typeId);
                if (idx < 0) {
                    target->effect_timers.push_back(this->typeId << 0x10 | 0x20);
                } else {
                    target->effect_timers[idx] = this->typeId << 0x10 | 0x20;
                }
            }
            break;
        default:
            this->x_pos += dx;
            this->y_pos += dy;
            this->z_pos += dz;
            this->dir = this->action_dir;
            if (info == nullptr) {
                this->phase = 0;
            } else {
                this->phase = (this->action_phase / 2) % info->phases;
            }
            break;
        }

        if (this->typeId == 10 || this->typeId == 12) {
            if (IntSize(this->path_history) > 5) {
                VecRemoveAt(this->path_history, 0);
            }
            this->path_history.push_back(old_x | old_y << 0x10);
        }

        this->UpdateTransientVisualElements();
    }

    this->last_action = (int8_t)this->action;
    this->action_segments -= 1;
    this->render_x = this->x_pos;
    this->render_y = this->y_pos;
    return 1;
}

// 46e291 (client: 471fee)
void CProjectile::Draw(int32_t tile_x, int32_t tile_y, int32_t light) {
    if (IntSize(g_ProjectileInfos) <= this->typeId || g_ProjectileInfos[this->typeId] == nullptr) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;
    ProjectileInfo* info = g_ProjectileInfos[this->typeId];

    int32_t x = this->screenX - info->width / 2;
    int32_t y = (this->screenY - info->height / 2) - this->terrainHeightOffset - this->z_pos;

    int32_t flip = 0;
    int32_t rot_idx = (this->dir - 8) & 0xf;
    if (info->flip != 0 && rot_idx > 8) {
        flip = 1;
        rot_idx = 0x10 - rot_idx;
    }

    int32_t sprite_idx = this->phase + info->phases * rot_idx;
    if (info->rotation_phases == 1) {
        sprite_idx = this->phase;
    }

    switch (this->typeId) {
    case 7:
        g_DistortMap->RenderDistort(this->screenX, this->screenY - this->terrainHeightOffset - this->z_pos);
        break;
    case 23: {
        int32_t sub_phase;
        if (this->phase < 8) {
            sub_phase = 8;
            y -= 0x1c - this->phase * 4;
        } else {
            sub_phase = this->phase - 8;
        }
        info->GetSprite()->Draw(x, y, sub_phase, light, 0);
        break;
    }
    case 28:
        for (TransientVisualElement& el : this->transientVisualElements) {
            g_ProjectileInfos[28]->GetSprite()->Draw(el.x - 8, el.y - 8, this->phase, 0, 0);
        }
        break;
    case 30:
        for (TransientVisualElement& el : this->transientVisualElements) {
            g_ProjectileInfos[30]->GetSprite()->Draw(el.x - 8, el.y - 8, this->phase + el.vfx_type * 5, 0, 0);
        }
        break;
    case 54:
        info->GetSprite()->Draw(x, y, this->phase, light, 0);
        break;
    case 56:
        break;
    default:
        if (info->palette == 0) {
            info->GetSprite()->DrawWithPalette(x, y, sprite_idx, light, g_pal_projectiles, flip);
        } else {
            info->GetSprite()->Draw(x, y, sprite_idx, light, flip);
            CSprite256* sprite2 = info->GetSpriteB();
            if (sprite2 != nullptr) {
                sprite2->DrawBlend(x, y, sprite_idx, light, flip);
            }
            if (!this->path_history.empty()) {
                int32_t smoke_idx = 0;
                if (this->typeId == 12) {
                    smoke_idx = 1;
                }
                for (int32_t i = 0; i < IntSize(this->path_history); i++) {
                    uint32_t packed = this->path_history[i];
                    int32_t sx = ((packed & 0xffff) >> 3) - map->view_x * 0x20 - g_spr_smoke[smoke_idx]->GetWidth(0) / 2;
                    int32_t sy = (packed >> 0x13) - map->view_y * 0x20 - g_spr_smoke[smoke_idx]->GetHeight(0) / 2 - this->terrainHeightOffset - this->z_pos;
                    g_spr_smoke[smoke_idx]->Draw(sx, sy, i, light, 0);
                }
            }
        }
        break;
    }
}

void __thiscall CProjectile::DrawGPU(int32_t tile_x, int32_t tile_y, int32_t light) {
    (void)tile_x;
    (void)tile_y;
    if (IntSize(g_ProjectileInfos) <= this->typeId || g_ProjectileInfos[this->typeId] == nullptr) {
        return;
    }

    VisPlayingArea* map = this->pMapObject;
    ProjectileInfo* info = g_ProjectileInfos[this->typeId];

    int32_t x = this->screenX - info->width / 2;
    int32_t y = (this->screenY - info->height / 2) - this->terrainHeightOffset - this->z_pos;

    int32_t flip = 0;
    int32_t rot_idx = (this->dir - 8) & 0xf;
    if (info->flip != 0 && rot_idx > 8) {
        flip = 1;
        rot_idx = 0x10 - rot_idx;
    }

    int32_t sprite_idx = this->phase + info->phases * rot_idx;
    if (info->rotation_phases == 1) {
        sprite_idx = this->phase;
    }

    switch (this->typeId) {
    case 7: {
        // Эффект искажения экрана (DistortMap): ставим в очередь GPU-постпрохода.
        Rect clip;
        GetClipRect(&clip);
        GetTerrainGL3().QueueDistort(this->screenX,
            this->screenY - this->terrainHeightOffset - this->z_pos, clip);
        break;
    }
    case 23: {
        int32_t sub_phase;
        if (this->phase < 8) {
            sub_phase = 8;
            y -= 0x1c - this->phase * 4;
        } else {
            sub_phase = this->phase - 8;
        }
        GetSpriteGL3().DrawSprite(x, y, sub_phase, info->GetSprite(), nullptr, light, false);
        break;
    }
    case 28:
        if (IntSize(g_ProjectileInfos) > 28 && g_ProjectileInfos[28] != nullptr) {
            CSprite256* spr = g_ProjectileInfos[28]->GetSprite();
            if (spr != nullptr) {
                for (TransientVisualElement& el : this->transientVisualElements) {
                    GetSpriteGL3().DrawSprite(el.x - 8, el.y - 8, this->phase, spr, nullptr, 0, false);
                }
            }
        }
        break;
    case 30:
        if (IntSize(g_ProjectileInfos) > 30 && g_ProjectileInfos[30] != nullptr) {
            CSprite256* spr = g_ProjectileInfos[30]->GetSprite();
            if (spr != nullptr) {
                for (TransientVisualElement& el : this->transientVisualElements) {
                    GetSpriteGL3().DrawSprite(el.x - 8, el.y - 8, this->phase + el.vfx_type * 5, spr, nullptr, 0, false);
                }
            }
        }
        break;
    case 54:
        GetSpriteGL3().DrawSprite(x, y, this->phase, info->GetSprite(), nullptr, light, false);
        break;
    case 56:
        break;
    default:
        if (info->palette == 0) {
            GetSpriteGL3().DrawSprite(x, y, sprite_idx, info->GetSprite(), g_pal_projectiles, light, flip != 0);
        } else {
            GetSpriteGL3().DrawSprite(x, y, sprite_idx, info->GetSprite(), nullptr, light, flip != 0);
            CSprite256* sprite2 = info->GetSpriteB();
            if (sprite2 != nullptr) {
                GetSpriteGL3().DrawSprite(x, y, sprite_idx, sprite2, nullptr, light, flip != 0, 0.5f);
            }
            if (!this->path_history.empty()) {
                int32_t smoke_idx = 0;
                if (this->typeId == 12) {
                    smoke_idx = 1;
                }
                for (int32_t i = 0; i < IntSize(this->path_history); i++) {
                    uint32_t packed = this->path_history[i];
                    int32_t sx = ((packed & 0xffff) >> 3) - map->view_x * 0x20 - g_spr_smoke[smoke_idx]->GetWidth(0) / 2;
                    int32_t sy = (packed >> 0x13) - map->view_y * 0x20 - g_spr_smoke[smoke_idx]->GetHeight(0) / 2 - this->terrainHeightOffset - this->z_pos;
                    GetSpriteGL3().DrawSprite(sx, sy, i, g_spr_smoke[smoke_idx], nullptr, light, false);
                }
            }
        }
        break;
    }
}

// 46e805 (client: 472562)
void CProjectile::UpdateLight() {
    VisPlayingArea* map = this->pMapObject;

    switch (this->typeId) {
    case 10:
    case 18:
    case 40:
        map->ApplyDynamicLight(this->tileX, this->tileY, 0, 0x10);
        break;
    case 12:
        map->ApplyDynamicLight(this->tileX, this->tileY, 1, 0x10);
        break;
    case 13: {
        int32_t radius = 3;
        int32_t brightness = 0;
        switch (this->phase) {
        case 0:
            radius = 1;
            brightness = 0x10;
            break;
        case 1:
            radius = 2;
            brightness = 8;
            break;
        case 4:
            brightness = 8;
            break;
        case 5:
            brightness = 0x10;
            break;
        case 6:
            brightness = 0x18;
            break;
        case 7:
            brightness = 0x20;
            break;
        case 8:
            brightness = 0x28;
            break;
        case 9:
            brightness = 0x2e;
            break;
        case 10:
            brightness = 0x2e;
            break;
        }
        map->ApplyDynamicLight(this->tileX, this->tileY, radius, brightness);
        break;
    }
    case 28:
    case 30: {
        uint8_t* lightmap = map->corner_light;
        for (TransientVisualElement& el : this->transientVisualElements) {
            int32_t lx = el.x >> 5;
            int32_t ly = map->ScreenToTileRow(el.x, el.y);
            if (lx < 0 || ly < 0 || lx > map->view_tiles_x || ly > map->view_tiles_y + 4) {
                continue;
            }
            int32_t idx1 = lx + 3 + (ly + 3) * (map->view_tiles_x + 7);
            int32_t idx2 = idx1 + 7 + map->view_tiles_x;
            lightmap[idx1] = this->phase * 10;
            lightmap[idx1 + 1] = this->phase * 10;
            lightmap[idx2] = this->phase * 10;
            lightmap[idx2 + 1] = this->phase * 10;
            map->lightning_active += 1;
            Rect rect((lx - 1) * 0x20, (ly - 1) * 0x20, (lx + 2) * 0x20, (ly + 2) * 0x20);
            map->dirty_rect |= rect;
        }
        break;
    }
    default:
        if (g_Animation == 0) {
            Rect rect((this->tileX - 2) * 0x20, (this->tileY - 2) * 0x20, (this->tileX + 3) * 0x20, (this->tileY + 3) * 0x20);
            map->dirty_rect |= rect;
        }
        break;
    }
}

// 46eb80 (client: 4728dd)
void CProjectile::UpdateTransientVisualElements() {
    VisPlayingArea* map = this->pMapObject;

    if (this->typeId == 28) {
        TransientVisualEffectBuilder builder;
        int32_t x0 = this->screenX;
        int32_t y0 = this->screenY - this->terrainHeightOffset - this->z_pos;

        CGameObject* target = nullptr;
        if (MapLookup(map->objects, this->action_target, target) && target != nullptr) {
            int32_t x1 = target->centerScreenX;
            int32_t y1 = target->centerScreenY - target->terrainHeightOffset - target->z_pos;
            builder.BuildLightningLine(x0, y0, x1, y1, 28);
            this->transientVisualElements = *builder.GetVisualElements();
        }
    } else if (this->typeId == 30) {
        TransientVisualEffectBuilder builder;
        int32_t x0 = this->screenX;
        int32_t y0 = this->screenY - this->terrainHeightOffset - this->z_pos;

        this->transientVisualElements.clear();
        for (int32_t i = 0; i < IntSize(this->actionTargets); i++) {
            CGameObject* target = nullptr;
            if (MapLookup(map->objects, this->actionTargets[i], target) && target != nullptr) {
                builder.BuildLightningLine(x0, y0, target->centerScreenX, target->centerScreenY - target->terrainHeightOffset - target->z_pos, i % 7);
                VecAppend(this->transientVisualElements, *builder.GetVisualElements());
                builder.Clear();
            }
        }
    }
}

// 46d6fb (client: 471467)
void CAirUnit::UpdateTileLayer() {
    // Vanilla bug: retail unconditionally wrote every CAirUnit into layer 3
    // (tile_air_units), allowing retained dead (death_state >= 5, unit_id >= 0x6000)
    // and UNIT_FLAG_HIDDEN flyers to overwrite live flyers on the same tile.
    if ((this->unitFlags & UNIT_FLAG_HIDDEN) == 0 || A2_RENDER_ALL_WORLD_OBJECTS) {
        if (this->death_state < 2) {
            this->SetTileLayerCell(3, this);
        } else if (this->death_state < 5) {
            this->SetTileLayerCell(4, this);
        }
    }

    if (g_Animation != 0 || this->death_state >= 5) {
        return;
    }

    if (this->IsBlocked() != 0) {
        return;
    }

    UnitVFXInfo* vfx = g_VFX_info[this->typeId];

    int32_t x = this->centerScreenX - vfx->center_x;
    int32_t y = this->centerScreenY - vfx->center_y - this->terrainHeightOffset - this->z_pos;

    Rect rect(x & 0xffffffe0,
               y,
               ((x + vfx->width) & 0xffffffe0) + 0x20,
               y + vfx->height);
    this->pMapObject->dirty_rect |= rect;
}

// 46d6ad (client: 471419)
CAirUnit::CAirUnit() {
    this->z_pos = 0x10;
}

// 46f010 (client: 473180)
CAirUnit::~CAirUnit() {
}
