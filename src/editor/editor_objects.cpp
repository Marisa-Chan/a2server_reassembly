#include "editor/editor_objects.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "editor/editor_assets.h"

int32_t g_DrawOverlay = 1;       // editor: 47a5c0
int32_t g_AnimateStructures = 0; // editor: 49f294

IMPLEMENT_DYNAMIC(CPlayer, CObject)
IMPLEMENT_DYNAMIC(CGameObject, CObject)
IMPLEMENT_DYNAMIC(CBackPack, CGameObject)
IMPLEMENT_DYNAMIC(CStructure, CGameObject)
IMPLEMENT_DYNAMIC(CBridge, CStructure)
IMPLEMENT_DYNAMIC(CVerticalWoodenBridge, CBridge)
IMPLEMENT_DYNAMIC(CHorisontalWoodenBridge, CBridge)
IMPLEMENT_DYNAMIC(CUnit, CGameObject)
IMPLEMENT_DYNAMIC(CAirUnit, CUnit)

// ============================================================================
// EditorItem
// ============================================================================

EditorItem::EditorItem() {
    this->item_id = 0;
    this->count = 0;
    this->flags_08 = 0;
    this->flags_09 = 0;
    memset(this->pad_0a, 0, sizeof(this->pad_0a));
    this->price = 0;
    this->effect1 = 0;
    this->effect2 = 0;
}

// editor: 4054f0
EditorItem::EditorItem(const EditorItem& other) {
    this->item_id = other.item_id;
    this->count = other.count;
    this->flags_08 = other.flags_08;
    this->flags_09 = other.flags_09;
    memset(this->pad_0a, 0, sizeof(this->pad_0a));
    this->price = other.price;
    this->effect1 = other.effect1;
    this->effect2 = other.effect2;
}

// editor: 4054d0
EditorItem::~EditorItem() {
}

// ============================================================================
// CPlayer
// ============================================================================

// editor: 405540
CPlayer::CPlayer() {
    this->flags = 0;
    this->money = 0;
    this->diplomacy.SetSize(32, -1);
}

// editor: 405610
CPlayer::CPlayer(const CPlayer& other) {
    this->id = other.id;
    this->color_idx = other.color_idx;
    this->flags = other.flags;
    this->money = other.money;
    strcpy(this->name, other.name);
    this->diplomacy.Copy(other.diplomacy);
}

// editor: 4056c0
CPlayer::CPlayer(int32_t player_id, int32_t color) {
    this->id = player_id;
    this->color_idx = color;
    this->flags = 0;
    this->money = 0;
    strcpy(this->name, "Self");
    this->diplomacy.SetSize(32, -1);
    for (int32_t i = 0; i < 16; i++) {
        if (i == player_id - 1) {
            this->diplomacy[i] = 0x12;
        } else {
            this->diplomacy[i] = 1;
        }
    }
}

// editor: 4055d0
CPlayer::~CPlayer() {
}

// editor: 405780
void CPlayer::Dump(CDumpContext& dc) const {
    dc << "CPlayer";
}

// ============================================================================
// CGameObject
// ============================================================================

// editor: 40a380
CGameObject::CGameObject() {
    this->id = 0;
    this->x = 0;
    this->y = 0;
    this->draw_x = 0;
    this->draw_y = 0;
    this->z = 0;
    this->angle = 0;
    this->anim_frame = 0;
    this->speed = 0;
    this->hp = 0;
    this->max_hp = 0;
    this->group_id = -1;
    this->control_group_mask = 0;
    this->is_selected = 0;
    this->is_blocked = 0;
    this->action_segments = 0;
    this->state = 0;
    this->action = 0;
    this->scan_range = 0;
    this->action_x = 0;
    this->action_y = 0;
    this->action_z = 0;
    this->action_dir = 0;
    this->action_phase = 0;
    this->move_accum_x = 0;
    this->move_accum_y = 0;
    this->action_spell = 0;
    this->available_spell_mask = 0;
    this->spells = 0;
    this->active_spell_effect_mask = 0;
    this->walk_cycle_index = 0;
    this->action_target = 0;
    this->turn_angle = 0;
    this->hp_regen = 0;
    this->carrying_weight_100g = 0;
    this->dirty = 1;
    this->active_spell = 0;
    this->view = nullptr;
    this->sack_idx = 0;
    this->unit_name[0] = '\0';
    this->clan_name[0] = '\0';
}

// editor: 40a500
CGameObject::CGameObject(const CGameObject& other) {
    this->id = other.id;
    this->x = other.x;
    this->y = other.y;
    this->z = other.z;
    this->player = other.player;
    this->type_id = other.type_id;
    this->face = other.face;
    this->draw_x = other.draw_x;
    this->draw_y = other.draw_y;
    this->walk_cycle_index = other.walk_cycle_index;
    this->tile_x = other.tile_x;
    this->tile_y = other.tile_y;
    this->grid_min_x = other.grid_min_x;
    this->grid_min_y = other.grid_min_y;
    this->grid_max_x = other.grid_max_x;
    this->grid_max_y = other.grid_max_y;
    this->visible = other.visible;
    this->screen_center_x = other.screen_center_x;
    this->screen_center_y = other.screen_center_y;
    this->screen_x = other.screen_x;
    this->screen_y = other.screen_y;
    this->altitude = other.altitude;
    this->angle = other.angle;
    this->anim_frame = other.anim_frame;
    this->state = other.state;
    this->is_blocked = other.is_blocked;
    this->is_selected = other.is_selected;
    this->group_id = other.group_id;
    this->control_group_mask = other.control_group_mask;
    this->action = other.action;
    this->action_x = other.action_x;
    this->action_y = other.action_y;
    this->action_z = other.action_z;
    this->action_dir = other.action_dir;
    this->action_phase = other.action_phase;
    this->action_target = other.action_target;
    this->move_accum_x = other.move_accum_x;
    this->move_accum_y = other.move_accum_y;
    this->action_spell = other.action_spell;
    this->available_spell_mask = other.available_spell_mask;
    this->spells = other.spells;
    this->active_spell_effect_mask = other.active_spell_effect_mask;
    this->action_segments = other.action_segments;
    this->turn_angle = other.turn_angle;
    this->sack_idx = other.sack_idx;
    this->view = other.view;
    this->hp = other.hp;
    this->hp_regen = other.hp_regen;
    this->max_hp = other.max_hp;
    this->scan_range = other.scan_range;
    this->speed = other.speed;
    this->carrying_weight_100g = other.carrying_weight_100g;
    this->dirty = other.dirty;
    this->active_spell = other.active_spell;

    for (int32_t i = 0; i < other.items.GetSize(); i++) {
        EditorItem* copy = new EditorItem(*other.items[i]);
        this->items.Add(copy);
    }

    strcpy(this->unit_name, other.unit_name);
    strcpy(this->clan_name, other.clan_name);
}

// editor: 40a9a0
CGameObject::~CGameObject() {
    while (this->items.GetSize() != 0) {
        if (this->items[0] != nullptr) {
            delete this->items[0];
        }
        this->items.RemoveAt(0, 1);
    }
}

// editor: 40a490
void CGameObject::SetSelected(int32_t val) {
    this->dirty = 1;
    this->is_selected = val;
}

// editor: 40a4b0
int32_t CGameObject::GetVMethod4() {
    return 0;
}

// editor: 40a4b0
int32_t CGameObject::GetVMethod5() {
    return 0;
}

// editor: 40a4b0
int32_t CGameObject::GetTileWidth() {
    return 0;
}

// editor: 40a4b0
int32_t CGameObject::GetTileHeight() {
    return 0;
}

// editor: 40a4c0
void CGameObject::Draw(int32_t /*tx*/, int32_t /*ty*/, int32_t /*light*/) {
}

// editor: 40a4c0
void CGameObject::DrawShadow(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
}

// editor: 40a4c0
void CGameObject::DrawSelection(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
}

// editor: 40a4c0
void CGameObject::DrawMinimap(int32_t /*ox*/, int32_t /*oy*/, int32_t /*shift*/) {
}

// editor: 40a4d0
void CGameObject::RegisterOnView() {
}

// editor: 40ae10
int32_t CGameObject::GetVMethod13() {
    return 1;
}

// editor: 40a4d0
void CGameObject::VMethod14() {
}

// editor: 40ade0
void CGameObject::Dump(CDumpContext& dc) const {
    dc << "CGameObject";
}

// editor: 40ae00
void CGameObject::VMethod16() {
}

// editor: 40aa80
void CGameObject::Init(uint16_t id, int32_t type_id, int32_t x, int32_t y, int32_t z, int32_t angle, int32_t anim_frame, int16_t speed, int16_t hp) {
    this->id = id;
    this->x = x;
    this->draw_x = x;
    this->z = z;
    this->y = y;
    this->draw_y = y;
    this->angle = angle;
    this->anim_frame = anim_frame;
    this->speed = speed;
    this->max_hp = hp;
    this->hp = hp;
    this->type_id = type_id;
}

// editor: 40aae0
void CGameObject::UpdateScreenCoords() {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    this->tile_x = this->draw_x >> 8;
    this->tile_y = this->draw_y >> 8;
    this->grid_min_x = ((this->draw_x - 0x80) >> 8) - ctx.scroll_x;
    this->grid_min_y = ((this->draw_y - 0x80) >> 8) - ctx.scroll_y;

    int32_t tw = this->GetTileWidth();
    this->grid_max_x = ((tw * 0x100 - 0x81 + this->draw_x) >> 8) - ctx.scroll_x;
    int32_t th = this->GetTileHeight();
    this->grid_max_y = ((th * 0x100 - 0x81 + this->draw_y) >> 8) - ctx.scroll_y;
    this->visible = 1;

    if (this->grid_min_x < 0) {
        this->grid_min_x = 0;
    }
    if (this->grid_min_x >= ctx.view_tiles_x) {
        this->visible = 0;
    }
    if (this->grid_max_x < 0) {
        this->visible = 0;
    }
    if (this->grid_max_x >= ctx.view_tiles_x) {
        this->grid_max_x = ctx.view_tiles_x - 1;
    }
    if (this->grid_min_y < 0) {
        this->grid_min_y = 0;
    }
    if (this->grid_min_y >= ctx.view_tiles_y + 4) {
        this->visible = 0;
    }
    if (this->grid_max_y < 0) {
        this->visible = 0;
    }
    if (this->grid_max_y >= ctx.view_tiles_y + 4) {
        this->grid_max_y = ctx.view_tiles_y + 3;
    }

    this->screen_x = (this->draw_x >> 3) - ctx.scroll_x * 32;
    this->screen_y = (this->draw_y >> 3) - ctx.scroll_y * 32;

    this->center_world_x = this->GetTileWidth() * 0x80 - 0x80 + this->draw_x;
    this->center_world_y = this->GetTileHeight() * 0x80 - 0x80 + this->draw_y;

    int32_t cx_px = this->center_world_x >> 3;
    int32_t cy_px = this->center_world_y >> 3;
    int32_t fx = cx_px & 0x1f;
    int32_t fy = cy_px & 0x1f;
    this->screen_center_x = cx_px - ctx.scroll_x * 32;
    this->screen_center_y = cy_px - ctx.scroll_y * 32;

    int32_t idx = (this->center_world_y >> 8) * ctx.map_width + (this->center_world_x >> 8);
    int32_t h00 = ctx.map_heights[idx];
    int32_t h10 = ctx.map_heights[idx + 1];
    int32_t h01 = ctx.map_heights[idx + ctx.map_width];
    int32_t h11 = ctx.map_heights[idx + ctx.map_width + 1];

    int32_t top = ((h10 - h00) * fx) / 32 + h00;
    int32_t bot = ((h11 - h01) * fx) / 32 + h01;
    this->altitude = ((bot - top) * fy) / 32 + top;
}

// editor: 40acd0
void CGameObject::RegisterOnGrid(int32_t layer, CGameObject* value) {
    if (this->visible == 0) {
        return;
    }

    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    CGameObject** grid = nullptr;
    switch (layer) {
    case 0:
        grid = ctx.grid_backpacks;
        break;
    case 1:
        for (int32_t gx = this->grid_min_x; gx <= this->grid_max_x; gx++) {
            for (int32_t gy = this->grid_min_y; gy <= this->grid_max_y; gy++) {
                ctx.grid_structures[gy * ctx.view_tiles_x + gx] = value;
            }
        }
        return;
    case 2:
        grid = ctx.grid_units;
        break;
    case 3:
        grid = ctx.grid_layer3;
        break;
    case 4:
        grid = ctx.grid_corpses;
        break;
    default:
        break;
    }

    int32_t gx = ((this->GetTileWidth() * 0x80 - 0x80 + this->draw_x) >> 8) - ctx.scroll_x;
    int32_t gy = ((this->GetTileHeight() * 0x80 - 0x80 + this->draw_y) >> 8) - ctx.scroll_y;
    if (gx >= 0 && gy >= 0 && gx < ctx.view_tiles_x && gy < ctx.view_tiles_y + 4) {
        grid[gy * ctx.view_tiles_x + gx] = value;
    }
}

// editor: 40ae20
void CGameObject::DrawHealthBar(int32_t x1, int32_t x2, int32_t y, int32_t filled_w, uint16_t c_hi, uint16_t c_mid, uint16_t c_lo) {
    int32_t bx0 = x1 + 4;
    int32_t bx1 = x2 - 4;
    FillRect16(bx0, y - 2, bx1, y + 2, MakeRgb16(0x40, 0x40, 0x40));
    FillRect16(bx0, y - 1, bx1, y, MakeRgb16(0x80, 0x80, 0x80));
    FillRect16(bx0, y, bx1, y + 1, MakeRgb16(0x60, 0x60, 0x60));

    int32_t fx1 = bx0 + filled_w;
    FillRect16(bx0, y - 2, fx1, y + 2, c_lo);
    FillRect16(bx0, y - 1, fx1, y, c_hi);
    FillRect16(bx0, y, fx1, y + 1, c_mid);
}

// editor: 40afc0
void CGameObject::DrawIdLabel(int32_t /*unused1*/, int32_t /*unused2*/) {
    char buf[16];
    int32_t px = 0;
    int32_t py = 0;
    if (this->IsKindOf(RUNTIME_CLASS(CStructure))) {
        StructureInfo* info = g_StructureInfos[this->type_id];
        px = this->screen_center_x - info->tile_width * 16;
        py = this->screen_center_y - info->tile_height * 16 - this->altitude;
        sprintf(buf, "%d", static_cast<uint32_t>(this->id));
    } else {
        UnitInfo* info = g_UnitInfos[this->type_id];
        px = (info->selection_x1 - info->center_x) + this->screen_center_x;
        py = (info->selection_y1 - info->center_y) - this->altitude - this->z + this->screen_center_y;
        sprintf(buf, "%d   %d", static_cast<uint32_t>(this->id), this->group_id);
    }
    g_font3->DrawTextWithShadow(px, py + 8, buf, 0, clrsh_ShockingBlack, 1);
}

// ============================================================================
// CBackPack
// ============================================================================

// editor: 40b0a0
CBackPack::CBackPack() : CGameObject() {
}

// editor: 40b1c0
CBackPack::CBackPack(const CBackPack& other) : CGameObject(other) {
}

// editor: 40b0e0
CBackPack::~CBackPack() {
}

// editor: 4040e0
int32_t CBackPack::GetTileWidth() {
    return 1;
}

// editor: 4040e0
int32_t CBackPack::GetTileHeight() {
    return 1;
}

// editor: 40b1e0
void CBackPack::Draw(int32_t /*tx*/, int32_t /*ty*/, int32_t light) {
    int32_t w = g_BackpackSprites->GetWidth(0);
    int32_t h = g_BackpackSprites->GetHeight(0);
    int32_t px = this->screen_center_x - w / 2;
    int32_t py = this->screen_center_y - this->altitude - h / 2 - 4;
    g_BackpackSprites->Draw(px, py, this->type_id, light, 0);
    if (g_DrawOverlay != 0) {
        g_BackpackSpritesB->DrawWithPaletteBlend(px, py, this->type_id, light, &g_BackpackSprites->palette, 0);
    }
}

// editor: 40b270
void CBackPack::DrawShadow(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    double ang = (g_ShowTimeOfDay != 0)
        ? GetTimeOfDayRenderSunAngle()
        : (static_cast<double>(ctx.sun_angle) * (2.0 / 3.0));
    int32_t tilt = static_cast<int32_t>(tan(ang) * 65536.0);
    int32_t shift = static_cast<int32_t>(static_cast<double>(g_BackpackSprites->GetHeight(0) / 2) * tan(ang));
    int32_t w = g_BackpackSprites->GetWidth(0);
    int32_t h = g_BackpackSprites->GetHeight(0);
    int32_t px = this->screen_center_x - w / 2 - shift;
    int32_t py = this->screen_center_y - this->altitude - h / 2 - 4;

    g_BackpackSprites->DrawShadowed(px, py, this->type_id, g_ShadowLevel, tilt, 0);
    g_BackpackSpritesB->DrawShadowed(px, py, this->type_id, g_ShadowLevelB, tilt, 0);
}

// editor: 40b350
void CBackPack::RegisterOnView() {
    this->RegisterOnGrid(0, this);
}

// editor: 40b360
void CBackPack::Dump(CDumpContext& dc) const {
    dc << "CBackPack";
}

// ============================================================================
// CStructure
// ============================================================================

// editor: 40b380
CStructure::CStructure() : CGameObject() {
}

// editor: 40b4a0
CStructure::CStructure(const CStructure& other) : CGameObject(other) {
}

// editor: 40b3c0
CStructure::~CStructure() {
}

// editor: 40bc60
int32_t CStructure::GetTileWidth() {
    return g_StructureInfos[this->type_id]->tile_width;
}

// editor: 40bc70
int32_t CStructure::GetTileHeight() {
    return g_StructureInfos[this->type_id]->tile_height;
}

// editor: 40b4c0
void CStructure::RegisterOnView() {
    this->RegisterOnGrid(1, this);
}

// editor: 40bc40
void CStructure::Dump(CDumpContext& dc) const {
    dc << "CStructure";
}

// editor: 40b4d0
int32_t CStructure::IsShop() const {
    int32_t t = this->type_id;
    if (t != 0x22 && t != 0x23 && t != 0x5d && t != 0x5e && t != 0x5f && t != 0x69 && t != 0x6a && t != 0x6b) {
        return 0;
    }
    return 1;
}

// editor: 40b510
int32_t CStructure::IsInn() const {
    int32_t t = this->type_id;
    if (t != 0x43 && t != 0x44 && t != 0x45 && t != 99 && t != 100 && t != 0x65 && t != 0x6f && t != 0x70 && t != 0x71) {
        return 0;
    }
    return 1;
}

// editor: 40b550
int32_t CStructure::IsPointer() const {
    if (this->type_id > 0x45 && this->type_id < 0x4e) {
        return 1;
    }
    return 0;
}

// editor: 40b570
void CStructure::Draw(int32_t tx, int32_t ty, int32_t light) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    StructureInfo* info = g_StructureInfos[this->type_id];
    int32_t col = (ctx.scroll_x - this->tile_x) + tx;
    int32_t local_y = (ctx.scroll_y - this->tile_y) + ty;
    int32_t row_end = (info->full_height - info->tile_height) + local_y;
    int32_t row_start = (local_y == 0) ? 0 : row_end;

    int32_t px = tx << 5;
    int32_t py = ty * 32 - this->altitude - this->z;

    int32_t phase = 0;
    if (info->anim_length != 0) {
        phase = static_cast<int32_t>(info->anim_frames[this->anim_frame]);
    }
    if (g_AnimateStructures == 0) {
        phase = 0;
    }

    if (info->loaded == 0) {
        info->Load();
    }
    CSprite256* base_spr = info->sprites;

    for (int32_t row = row_end; row >= row_start; row--) {
        int32_t cell = info->tile_width * row + col;
        int32_t frame = cell;
        if (this->hp < 1 && info->indestructible == 0) {
            if (info->loaded == 0) {
                info->Load();
            }
            frame = static_cast<int32_t>(info->sprites->frames_count) - info->full_height * info->tile_width + cell;
        } else if (phase != 0) {
            int32_t base_frame = (phase - 1) * info->anim_mask_count + info->tile_width * info->full_height;
            if (info->anim_mask[cell] != '-') {
                frame = base_frame;
                for (int32_t k = 0; k < cell; k++) {
                    if (info->anim_mask[k] != '-') {
                        frame++;
                    }
                }
            }
        }

        if (info->loaded == 0) {
            info->Load();
        }
        info->sprites->Draw(px, py, frame, light, 0);
        if (g_DrawOverlay != 0) {
            if (info->loaded == 0) {
                info->Load();
            }
            info->spritesb->DrawWithPaletteBlend(px, py, frame, light, &base_spr->palette, 0);
        }
        py -= 32;
    }
}

// editor: 40b730
void CStructure::DrawShadow(int32_t tx, int32_t ty, int32_t /*param3*/) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    double ang = (g_ShowTimeOfDay != 0)
        ? GetTimeOfDayRenderSunAngle()
        : (static_cast<double>(ctx.sun_angle) * (2.0 / 3.0));
    int32_t tilt = static_cast<int32_t>(tan(ang) * 65536.0);

    StructureInfo* info = g_StructureInfos[this->type_id];
    int32_t col = (ctx.scroll_x - this->tile_x) + tx;
    int32_t local_y = (ctx.scroll_y - this->tile_y) + ty;
    int32_t row_end = (info->full_height - info->tile_height) + local_y;
    int32_t row_start = (local_y == 0) ? 0 : row_end;

    int32_t py = ty * 32 - this->altitude - this->z;

    int32_t phase = 0;
    if (info->anim_length != 0) {
        phase = static_cast<int32_t>(info->anim_frames[this->anim_frame]);
    }
    if (g_AnimateStructures == 0) {
        phase = 0;
    }

    for (int32_t row = row_end; row >= row_start; row--) {
        int32_t cell = info->tile_width * row + col;
        int32_t frame = cell;
        if (this->hp < 1) {
            if (info->loaded == 0) {
                info->Load();
            }
            frame = static_cast<int32_t>(info->sprites->frames_count) - info->full_height * info->tile_width + cell;
        } else if (phase != 0) {
            int32_t base_frame = (phase - 1) * info->anim_mask_count + info->full_height * info->tile_width;
            if (info->anim_mask[cell] != '-') {
                frame = base_frame;
                for (int32_t k = 0; k < cell; k++) {
                    if (info->anim_mask[k] != '-') {
                        frame++;
                    }
                }
            }
        }

        double y_off = static_cast<double>(info->full_height - row) * 32.0 - static_cast<double>(info->shadow_y);
        int32_t shift = static_cast<int32_t>(tan(ang) * y_off);
        if (info->loaded == 0) {
            info->Load();
        }
        int32_t px = tx * 32 + shift;
        info->sprites->DrawShadowed(px, py, frame, g_ShadowLevel, tilt, 0);
        if (g_DrawOverlay != 0) {
            if (info->loaded == 0) {
                info->Load();
            }
            info->spritesb->DrawShadowed(px, py, frame, g_ShadowLevelB, tilt, 0);
        }
        py -= 32;
    }
}

// editor: 40b930
void CStructure::DrawSelection(int32_t tx, int32_t ty, int32_t /*param3*/) {
    if (tx != this->grid_min_x || ty != this->grid_min_y) {
        return;
    }

    StructureInfo* info = g_StructureInfos[this->type_id];
    if (info->indestructible != 0) {
        return;
    }

    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    int32_t base_x = (this->tile_x - ctx.scroll_x) * 32;
    int32_t x1 = info->selection_x1 + base_x;
    int32_t x2 = info->selection_x2 + base_x;
    int32_t y = ((info->tile_height - ctx.scroll_y - info->full_height + this->tile_y) * 32) - this->altitude + info->selection_y1;

    g_BallBmp->DrawSubRectMasked(x1, y - 2, 0, 0, 4, 4);
    g_BallBmp->DrawSubRectMasked(x2 - 4, y - 2, 0, 0, 4, 4);

    int32_t max_hp = this->max_hp;
    int32_t hp = this->hp;
    uint16_t c_hi;
    uint16_t c_mid;
    uint16_t c_lo;
    if (hp < max_hp / 4) {
        c_hi = MakeRgb16(0xff, 0, 0);
        c_mid = MakeRgb16(0xc0, 0, 0);
        c_lo = MakeRgb16(0x80, 0, 0);
    } else if (hp < max_hp / 2) {
        c_hi = MakeRgb16(0xff, 0xff, 0);
        c_mid = MakeRgb16(0xc0, 0xc0, 0);
        c_lo = MakeRgb16(0x80, 0x80, 0);
    } else {
        c_hi = MakeRgb16(0, 0xff, 0);
        c_mid = MakeRgb16(0, 0xc0, 0);
        c_lo = MakeRgb16(0, 0x80, 0);
    }

    int32_t bar_w = ((x2 - x1 - 8) * hp) / max_hp;
    if (bar_w == 0 && hp != 0) {
        bar_w = 1;
    }
    this->DrawHealthBar(x1, x2, y, bar_w, c_hi, c_mid, c_lo);
}

// editor: 40bc80
void CStructure::DrawMinimap(int32_t ox, int32_t oy, int32_t shift) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    int32_t tx = this->x >> 8;
    int32_t ty = this->y >> 8;
    int32_t idx = ty * ctx.map_width + tx;
    uint16_t mask = ctx.map_tiles[idx] | ctx.map_tiles[idx + 1] | ctx.map_tiles[idx + ctx.map_width] | ctx.map_tiles[idx + ctx.map_width + 1];
    if ((mask & 0xc000) == 0xc000) {
        int32_t rx;
        int32_t ry;
        int32_t rw;
        int32_t rh;
        if (shift < 0) {
            rx = (tx - 8) >> 1;
            ry = (ty - 8) >> 1;
            rw = this->GetTileWidth();
            rh = this->GetTileHeight();
        } else {
            rx = (tx - 8) << shift;
            ry = (ty - 8) << shift;
            rw = this->GetTileWidth() << shift;
            rh = this->GetTileHeight() << shift;
        }
        uint16_t color = g_PlayerPalettes[this->player->color_idx]->colors[8 * 256 + 164];
        FillRect16(ox + rx, oy + ry, ox + rx + rw, oy + ry + rh, color);
    }
}

// ============================================================================
// CBridge, CVerticalWoodenBridge, CHorisontalWoodenBridge
// ============================================================================

// editor: 40bd70
CBridge::CBridge(int32_t w, int32_t h) : CStructure() {
    this->bridge_width = w;
    this->bridge_height = h;
}

// editor: 40bee0
CBridge::CBridge(const CBridge& other) : CStructure(other) {
    this->bridge_width = other.bridge_width;
    this->bridge_height = other.bridge_height;
}

// editor: 40be00
CBridge::~CBridge() {
}

// editor: 40bda0
int32_t CBridge::GetTileWidth() {
    return this->bridge_width;
}

// editor: 40bdb0
int32_t CBridge::GetTileHeight() {
    return this->bridge_height;
}

// editor: 40bdc0
void CBridge::SetBridgeSize(int32_t w, int32_t h) {
    this->bridge_width = w;
    this->bridge_height = h;
}

// editor: 40bf20
void CVerticalWoodenBridge::Draw(int32_t tx, int32_t ty, int32_t light) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    StructureInfo* info = g_StructureInfos[this->type_id];
    int32_t col = (ctx.scroll_x - this->tile_x) + tx;
    int32_t row = (ctx.scroll_y - this->tile_y) + ty;

    int32_t frame;
    if (col == 0 && row == 0) {
        frame = 0;
    } else {
        int32_t last_col = this->bridge_width - 1;
        if (col == last_col && row == 0) {
            frame = 2;
        } else if (row == 0) {
            frame = 1;
        } else if (col == 0 && row == this->bridge_height - 1) {
            frame = 6;
        } else if (col == last_col && row == this->bridge_height - 1) {
            frame = 8;
        } else if (row == this->bridge_height - 1) {
            frame = 7;
        } else if (col == 0) {
            frame = 3;
        } else {
            frame = (col == last_col) ? 5 : 4;
        }
    }

    int32_t px = tx << 5;
    int32_t py = ty * 32 - this->altitude - this->z;
    if (info->loaded == 0) {
        info->Load();
    }
    CGamePalette* pal = &info->sprites->palette;
    info->sprites->Draw(px, py, frame, light, 0);
    if (g_DrawOverlay != 0) {
        if (info->loaded == 0) {
            info->Load();
        }
        info->spritesb->DrawWithPaletteBlend(px, py, frame, light, pal, 0);
    }
}

// editor: 40c070
void CVerticalWoodenBridge::DrawShadow(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
}

// editor: 40c080
void CHorisontalWoodenBridge::Draw(int32_t tx, int32_t ty, int32_t light) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    StructureInfo* info = g_StructureInfos[this->type_id];
    int32_t col = (ctx.scroll_x - this->tile_x) + tx;
    int32_t row = (ctx.scroll_y - this->tile_y) + ty;

    int32_t frame;
    if (col == 0 && row == 0) {
        frame = 0;
    } else {
        int32_t last_col = this->bridge_width - 1;
        if (col == last_col && row == 0) {
            frame = 3;
        } else if (row == 0) {
            frame = (col & 1) + 1;
        } else if (col == 0 && row == this->bridge_height - 1) {
            frame = 7;
        } else if (col == last_col && row == this->bridge_height - 1) {
            frame = 13;
        } else if (row == this->bridge_height - 1) {
            frame = ((col & 1) | 2) << 2;
        } else if (col == 0) {
            frame = 4;
        } else {
            frame = (col == last_col) ? 6 : 5;
        }
    }

    int32_t px = tx << 5;
    int32_t py = ty * 32 - this->altitude - this->z;
    if (info->loaded == 0) {
        info->Load();
    }
    CGamePalette* pal = &info->sprites->palette;
    info->sprites->Draw(px, py, frame, light, 0);
    if (g_DrawOverlay != 0) {
        if (info->loaded == 0) {
            info->Load();
        }
        info->spritesb->DrawWithPaletteBlend(px, py, frame, light, pal, 0);
    }
}

// editor: 40c070
void CHorisontalWoodenBridge::DrawShadow(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
}

// ============================================================================
// CUnit & CAirUnit
// ============================================================================

// editor: 40c1d0
CUnit::CUnit() : CGameObject() {
    this->body = 0;
    this->reaction = 0;
    this->mind = 0;
    this->spirit = 0;
    this->max_mana = 0;
    this->mana = 0;
    this->mana_regen = 0;
    this->absorb = 0;
    this->defence = 0;
    this->attack = 0;
    this->damage_min = 0;
    this->damage_spread = 0;
    this->special_stat_kind = 0;
    memset(this->skill_levels, 0, sizeof(this->skill_levels));
    memset(this->magic_protect, 0, sizeof(this->magic_protect));
    this->server_id = 0;
    memset(this->equipment, 0, sizeof(this->equipment));
    this->custom_sprites = nullptr;
    this->custom_spritesb = nullptr;
    this->hero_picture[0] = '\0';
    this->draw_y = 0;
    this->draw_x = 0;
    this->unit_flags = 0;
    this->quest_flags = 0;
    this->corpse_state = 0;
    this->hero_armor_material = -1;
    this->unused_133 = 0;
    this->unused_134 = 0;
    this->unused_135 = 0;
    this->legacy_server_id = 0;
    this->view_range = 0;
}

// editor: 40c2a0
CUnit::CUnit(const CUnit& other) : CGameObject(other) {
    this->body = other.body;
    this->reaction = other.reaction;
    this->mind = other.mind;
    this->spirit = other.spirit;
    this->mana = other.mana;
    this->max_mana = other.max_mana;
    this->mana_regen = other.mana_regen;
    this->absorb = other.absorb;
    this->defence = other.defence;
    this->attack = other.attack;
    this->damage_min = other.damage_min;
    this->damage_spread = other.damage_spread;
    this->unused_135 = other.unused_135;
    this->unused_133 = other.unused_133;
    this->unused_134 = other.unused_134;
    this->special_stat_kind = other.special_stat_kind;
    memcpy(this->skill_levels, other.skill_levels, sizeof(this->skill_levels));
    memcpy(this->magic_protect, other.magic_protect, sizeof(this->magic_protect));

    for (int32_t i = 0; i < 12; i++) {
        if (other.equipment[i] == nullptr) {
            this->equipment[i] = nullptr;
        } else {
            this->equipment[i] = new EditorItem(*other.equipment[i]);
        }
    }

    this->corpse_state = other.corpse_state;
    this->unit_flags = other.unit_flags;
    this->quest_flags = other.quest_flags;
    this->server_id = other.server_id;

    if (other.custom_sprites == nullptr) {
        this->custom_sprites = nullptr;
    } else {
        this->custom_sprites = new CSprite256(*other.custom_sprites);
    }

    if (other.custom_spritesb == nullptr) {
        this->custom_spritesb = nullptr;
    } else {
        this->custom_spritesb = new CSprite256(*other.custom_spritesb);
    }

    strcpy(this->hero_picture, other.hero_picture);
    this->hero_armor_material = other.hero_armor_material;
    this->legacy_server_id = other.legacy_server_id;
    this->view_range = other.view_range;
}

// editor: 40c560
CUnit::~CUnit() {
    for (int32_t i = 0; i < 12; i++) {
        if (this->equipment[i] != nullptr) {
            delete this->equipment[i];
        }
    }
    if (this->custom_sprites != nullptr) {
        delete this->custom_sprites;
    }
    if (this->custom_spritesb != nullptr) {
        delete this->custom_spritesb;
    }
}

// editor: 40c260
int32_t CUnit::GetVMethod4() {
    return 0x30;
}

// editor: 40c270
int32_t CUnit::GetVMethod5() {
    return 0x50;
}

// editor: 40c750
int32_t CUnit::GetTileWidth() {
    return g_UnitInfos[this->type_id]->tile_size;
}

// editor: 40c750
int32_t CUnit::GetTileHeight() {
    return g_UnitInfos[this->type_id]->tile_size;
}

// editor: 40c690
void CUnit::InitUnit(uint16_t id, int32_t type_id, int32_t x, int32_t y, int32_t z, CPlayer* player, int32_t angle, int32_t anim_frame, int16_t speed, int16_t hp) {
    this->id = id;
    this->x = x;
    this->draw_x = x;
    this->y = y;
    this->draw_y = y;
    this->angle = angle;
    this->speed = speed;
    this->z = z;
    this->type_id = type_id;
    this->face = type_id;
    this->anim_frame = anim_frame;
    this->player = player;
    this->hp = hp;
    this->unit_flags = 0;
    this->quest_flags = 0;
    this->view_range = 0;
}

// editor: 40c710
void CUnit::RegisterOnView() {
    if (this->corpse_state < 2 && (this->unit_flags & 0x80) == 0) {
        this->RegisterOnGrid(2, this);
        this->dirty = 0;
        return;
    }
    this->RegisterOnGrid(4, this);
    this->dirty = 0;
}

// editor: 40dcd0
void CUnit::Dump(CDumpContext& dc) const {
    dc << "CUnit";
}

// Helper computing unit sprite frame, file index, unit_info index, and flip flag
// Shared identically between CUnit::Draw (40c770) and CUnit::DrawShadow (40cf30)
static void ComputeUnitSpriteFrame(
    const CUnit* unit,
    int32_t& out_type_id,
    int32_t& out_file_idx,
    int32_t& out_frame,
    int32_t& out_flip) {
    out_flip = 0;
    out_type_id = unit->type_id;
    UnitInfo* info = g_UnitInfos[out_type_id];
    out_file_idx = info->file_idx;

    int32_t move_begin = info->move_begin_phases;
    int32_t move_total = info->move_phases + move_begin;
    int32_t raw_dir = unit->angle - 8;
    int32_t has_flip = info->flip;
    uint32_t dir8 = static_cast<uint32_t>(raw_dir >> 1) & 7;
    uint32_t dir8_f = dir8;
    if (has_flip != 0 && dir8 > 4) {
        out_flip = 1;
        dir8_f = 8 - dir8;
    }

    switch (unit->state) {
    case 0: {
        int32_t idle_phases = info->idle_phases;
        if (idle_phases == 0) {
            uint8_t corpse = unit->corpse_state;
            if (corpse == 1) {
                out_type_id = info->dying;
                UnitInfo* dinfo = g_UnitInfos[out_type_id];
                out_file_idx = dinfo->file_idx;
                int32_t dmove = dinfo->move_begin_phases + dinfo->move_phases;
                if (dinfo->flip != 0) {
                    if (dir8 > 4) {
                        out_flip = 1;
                        dir8 = 8 - dir8;
                    }
                    out_frame = dinfo->dying_phases * static_cast<int32_t>(dir8 + 1) + 8 +
                                (dinfo->attack_phases + dmove) * 5;
                } else {
                    out_frame = dinfo->dying_phases * static_cast<int32_t>(dir8 + 1) + 15 +
                                (dinfo->attack_phases + dmove) * 8;
                }
            } else if (corpse < 2 || g_UnitInfos[info->dying]->bone_phases == 0) {
                uint32_t dir16 = static_cast<uint32_t>(raw_dir) & 0xf;
                if (has_flip != 0 && dir16 > 8) {
                    out_flip = 1;
                    dir16 = 16 - dir16;
                }
                out_frame = static_cast<int32_t>(dir16);
            } else {
                out_type_id = info->dying;
                UnitInfo* dinfo = g_UnitInfos[out_type_id];
                out_file_idx = dinfo->file_idx;
                int32_t dmove = dinfo->move_begin_phases + dinfo->move_phases;
                if (dinfo->flip != 0) {
                    if (dir8 > 4) {
                        out_flip = 1;
                        dir8 = 8 - dir8;
                    }
                    out_frame = (dinfo->dying_phases + dinfo->attack_phases + dmove) * 5 +
                                dinfo->bone_phases * static_cast<int32_t>(dir8) + 7 + corpse;
                } else {
                    out_frame = dinfo->bone_phases * static_cast<int32_t>(dir8) +
                                (dinfo->dying_phases + dinfo->attack_phases + dmove) * 8 + 14 + corpse;
                }
            }
        } else {
            int32_t total_phases = info->dying_phases + info->attack_phases + move_total;
            int32_t af = static_cast<int32_t>(info->idle_anim_frames[unit->anim_frame]);
            if (has_flip != 0) {
                if (dir8_f > 4) {
                    out_flip = 1;
                    dir8_f = 8 - dir8_f;
                }
                out_frame = total_phases * 5 + 9 + af + idle_phases * static_cast<int32_t>(dir8_f);
            } else {
                out_frame = af + idle_phases * static_cast<int32_t>(dir8_f) + 16 + total_phases * 8;
            }
        }
        break;
    }
    case 1: {
        int32_t af = static_cast<int32_t>(info->move_anim_frames[unit->anim_frame % info->move_anim_length]);
        if (has_flip == 0) {
            out_frame = af + static_cast<int32_t>(dir8_f) * move_total + 16 + move_begin;
        } else {
            out_frame = af + static_cast<int32_t>(dir8_f) * move_total + 9 + move_begin;
        }
        break;
    }
    case 3:
    case 7:
    case 8: {
        int32_t af = static_cast<int32_t>(info->attack_anim_frames[unit->anim_frame]);
        if (has_flip == 0) {
            out_frame = af + info->attack_phases * static_cast<int32_t>(dir8_f) + 16 + move_total * 8;
        } else {
            out_frame = af + info->attack_phases * static_cast<int32_t>(dir8_f) + 9 + move_total * 5;
        }
        break;
    }
    case 5: {
        uint32_t dir16 = static_cast<uint32_t>(raw_dir) & 0xf;
        if (has_flip != 0 && dir16 > 8) {
            out_flip = 1;
            dir16 = 16 - dir16;
        }
        out_frame = static_cast<int32_t>(dir16);
        break;
    }
    case 6: {
        out_type_id = info->dying;
        UnitInfo* dinfo = g_UnitInfos[out_type_id];
        out_file_idx = dinfo->file_idx;
        int32_t dmove = dinfo->move_begin_phases + dinfo->move_phases;
        if (dinfo->flip != 0) {
            if (dir8 > 4) {
                out_flip = 1;
                dir8 = 8 - dir8;
            }
            out_frame = (dinfo->attack_phases + dmove) * 5 +
                        dinfo->dying_phases * static_cast<int32_t>(dir8) + 9 + unit->anim_frame / 2;
        } else {
            out_frame = dinfo->dying_phases * static_cast<int32_t>(dir8) + 16 +
                        (dinfo->attack_phases + dmove) * 8 + unit->anim_frame / 2;
        }
        break;
    }
    default:
        out_frame = 0;
        break;
    }
}

// editor: 40c770
void CUnit::Draw(int32_t /*tx*/, int32_t /*ty*/, int32_t light) {
    int32_t pal_count = g_UnitInfos[this->type_id]->palette_count;
    int32_t active_type = this->type_id;
    int32_t file_idx = 0;
    int32_t frame = 0;
    int32_t flip = 0;
    ComputeUnitSpriteFrame(this, active_type, file_idx, frame, flip);

    CGamePalette* pal = nullptr;
    if (pal_count == 0) {
        pal = g_PlayerPalettes[this->player->color_idx];
    } else if (pal_count == 1) {
        UnitInfo* u = g_UnitInfos[active_type];
        if (u->palettes[0]->colors == nullptr) {
            u->palettes[0]->SetPalette(u->raw_palettes[0], 16, 2, 1);
        }
        pal = u->palettes[0];
    } else {
        int32_t p_idx = this->face - 1;
        UnitInfo* u = g_UnitInfos[active_type];
        if (u->palettes[p_idx]->colors == nullptr) {
            u->palettes[p_idx]->SetPalette(u->raw_palettes[p_idx], 16, 2, 1);
        }
        pal = u->palettes[p_idx];
    }

    UnitInfo* uinfo = g_UnitInfos[active_type];
    if ((this->unit_flags & 1) == 0) {
        UnitSpriteFile* sf = g_UnitSpriteFiles[file_idx];
        if (sf->loaded == 0) {
            sf->Load();
        }
        int32_t w = sf->sprites->GetWidth(frame);
        int32_t h = sf->sprites->GetHeight(frame);
        int32_t dx = this->screen_center_x - (w / 2 + (uinfo->center_x - uinfo->width / 2));
        int32_t dy = this->screen_center_y - this->altitude - this->z - (h / 2 + (uinfo->center_y - uinfo->height / 2));
        sf->sprites->DrawWithPalette(dx, dy, frame, light, pal, flip);

        int32_t wb = sf->spritesb->GetWidth(frame);
        int32_t hb = sf->spritesb->GetHeight(frame);
        int32_t dxb = this->screen_center_x - (wb / 2 + (uinfo->center_x - uinfo->width / 2));
        int32_t dyb = this->screen_center_y - this->altitude - this->z - (hb / 2 + (uinfo->center_y - uinfo->height / 2));
        if (g_DrawOverlay != 0 || this->type_id == 0x45) {
            sf->spritesb->DrawWithPaletteBlend(dxb, dyb, frame, light, pal, flip);
        }
    } else if (frame < static_cast<int32_t>(this->custom_sprites->frames_count)) {
        int32_t w = this->custom_sprites->GetWidth(frame);
        int32_t h = this->custom_sprites->GetHeight(frame);
        int32_t dx = this->screen_center_x - (w / 2 + (uinfo->center_x - uinfo->width / 2));
        int32_t dy = this->screen_center_y - this->altitude - this->z - (h / 2 + (uinfo->center_y - uinfo->height / 2));
        this->custom_sprites->DrawWithPalette(dx, dy, frame, light, pal, flip);

        int32_t wb = this->custom_spritesb->GetWidth(frame);
        int32_t hb = this->custom_spritesb->GetHeight(frame);
        int32_t dxb = this->screen_center_x - (wb / 2 + (uinfo->center_x - uinfo->width / 2));
        int32_t dyb = this->screen_center_y - this->altitude - this->z - (hb / 2 + (uinfo->center_y - uinfo->height / 2));
        if (g_DrawOverlay != 0) {
            this->custom_spritesb->DrawWithPaletteBlend(dxb, dyb, frame, light, pal, flip);
        }
    }
}

// editor: 40cf30
void CUnit::DrawShadow(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    double ang = (g_ShowTimeOfDay != 0)
        ? GetTimeOfDayRenderSunAngle()
        : (static_cast<double>(ctx.sun_angle) * (2.0 / 3.0));
    int32_t tilt = static_cast<int32_t>(tan(ang) * 65536.0);

    int32_t active_type = this->type_id;
    int32_t file_idx = 0;
    int32_t frame = 0;
    int32_t flip = 0;
    ComputeUnitSpriteFrame(this, active_type, file_idx, frame, flip);

    UnitInfo* uinfo = g_UnitInfos[active_type];
    if ((this->unit_flags & 1) == 0) {
        UnitSpriteFile* sf = g_UnitSpriteFiles[file_idx];
        if (sf->loaded == 0) {
            sf->Load();
        }
        int32_t h0 = sf->sprites->GetHeight(frame);
        int32_t h_off = h0 / 2 + (uinfo->height / 2 - uinfo->center_y);
        int32_t shift = static_cast<int32_t>(static_cast<double>(h_off) * tan(ang));
        BOOL is_air = this->IsKindOf(RUNTIME_CLASS(CAirUnit));

        int32_t w = sf->sprites->GetWidth(frame);
        int32_t h = sf->sprites->GetHeight(frame);
        int32_t dx = this->screen_center_x - (w / 2 + (uinfo->center_x - uinfo->width / 2)) - shift;
        int32_t dy = this->screen_center_y - (h / 2 + (uinfo->center_y - uinfo->height / 2)) - this->altitude;
        if (is_air) {
            sf->sprites->DrawBrightened(dx + shift + tilt / 2000, dy, frame, g_ShadowLevel, flip);
        } else {
            sf->sprites->DrawShadowed(dx, dy, frame, g_ShadowLevel, tilt, flip);
        }

        int32_t wb = sf->spritesb->GetWidth(frame);
        int32_t hb = sf->spritesb->GetHeight(frame);
        int32_t dxb = this->screen_center_x - (wb / 2 + (uinfo->center_x - uinfo->width / 2)) - shift;
        int32_t dyb = this->screen_center_y - (hb / 2 + (uinfo->center_y - uinfo->height / 2)) - this->altitude;
        if (g_DrawOverlay != 0) {
            if (is_air) {
                sf->spritesb->DrawBrightened(dxb + shift + tilt / 2000, dyb, frame, g_ShadowLevelB, flip);
            } else {
                sf->spritesb->DrawShadowed(dxb, dyb, frame, g_ShadowLevelB, tilt, flip);
            }
        }
    } else if (frame < static_cast<int32_t>(this->custom_sprites->frames_count)) {
        int32_t h0 = this->custom_sprites->GetHeight(frame);
        int32_t h_off = h0 / 2 + (uinfo->height / 2 - uinfo->center_y);
        int32_t shift = static_cast<int32_t>(static_cast<double>(h_off) * tan(ang));

        int32_t w = this->custom_sprites->GetWidth(frame);
        int32_t h = this->custom_sprites->GetHeight(frame);
        int32_t dx = this->screen_center_x - (w / 2 + (uinfo->center_x - uinfo->width / 2)) - shift;
        int32_t dy = this->screen_center_y - (h / 2 + (uinfo->center_y - uinfo->height / 2)) - this->altitude;
        this->custom_sprites->DrawShadowed(dx, dy, frame, g_ShadowLevel, tilt, flip);

        int32_t wb = this->custom_spritesb->GetWidth(frame);
        int32_t hb = this->custom_spritesb->GetHeight(frame);
        int32_t dxb = this->screen_center_x - (wb / 2 + (uinfo->center_x - uinfo->width / 2)) - shift;
        int32_t dyb = this->screen_center_y - (hb / 2 + (uinfo->center_y - uinfo->height / 2)) - this->altitude;
        if (g_DrawOverlay != 0) {
            this->custom_spritesb->DrawShadowed(dxb, dyb, frame, g_ShadowLevelB, tilt, flip);
        }
    }
}

// editor: 40d7e0
void CUnit::DrawSelection(int32_t /*tx*/, int32_t /*ty*/, int32_t /*param3*/) {
    UnitInfo* info = g_UnitInfos[this->type_id];
    int32_t x1 = (info->selection_x1 - info->center_x) + this->screen_center_x;
    int32_t x2 = (info->selection_x2 - info->center_x) + this->screen_center_x;
    int32_t y = (info->selection_y1 - info->center_y) - this->altitude - this->z + this->screen_center_y;

    g_BallBmp->DrawSubRectMasked(x1, y - 2, 0, 0, 4, 4);
    g_BallBmp->DrawSubRectMasked(x2 - 4, y - 2, 0, 0, 4, 4);

    int32_t max_hp = this->max_hp;
    int32_t hp = this->hp;
    uint16_t c_hi;
    uint16_t c_mid;
    uint16_t c_lo;
    if (hp < max_hp / 4) {
        c_hi = MakeRgb16(0xff, 0, 0);
        c_mid = MakeRgb16(0xc0, 0, 0);
        c_lo = MakeRgb16(0x80, 0, 0);
    } else if (hp < max_hp / 2) {
        c_hi = MakeRgb16(0xff, 0xff, 0);
        c_mid = MakeRgb16(0xc0, 0xc0, 0);
        c_lo = MakeRgb16(0x80, 0x80, 0);
    } else {
        c_hi = MakeRgb16(0, 0xff, 0);
        c_mid = MakeRgb16(0, 0xc0, 0);
        c_lo = MakeRgb16(0, 0x80, 0);
    }

    int32_t span = x2 - x1 - 8;
    int32_t bar_w = (span * hp) / max_hp;
    if (bar_w == 0 && hp != 0) {
        bar_w = 1;
    }
    this->DrawHealthBar(x1, x2, y, bar_w, c_hi, c_mid, c_lo);

    if (this->max_mana > 0) {
        y += 4;
        uint16_t m_hi = MakeRgb16(0, 0, 0xff);
        uint16_t m_mid = MakeRgb16(0, 0, 0xc0);
        uint16_t m_lo = MakeRgb16(0, 0, 0x80);
        int32_t mana_w = (span * this->mana) / this->max_mana;
        if (mana_w == 0) {
            mana_w = 1;
        }
        g_BallBmp->DrawSubRectMasked(x1, y - 2, 0, 0, 4, 4);
        g_BallBmp->DrawSubRectMasked(x2 - 4, y - 2, 0, 0, 4, 4);
        this->DrawHealthBar(x1, x2, y, mana_w, m_hi, m_mid, m_lo);
    }
}

// editor: 40dbf0
void CUnit::DrawMinimap(int32_t ox, int32_t oy, int32_t shift) {
    if (this->corpse_state > 1 || (this->unit_flags & 0x80) != 0) {
        return;
    }

    EditorViewContext ctx;
    EditorView_GetContext(this->view, &ctx);

    int32_t tx = this->x >> 8;
    int32_t ty = this->y >> 8;
    int32_t idx = ty * ctx.map_width + tx;
    uint16_t mask = ctx.map_tiles[idx] | ctx.map_tiles[idx + 1] | ctx.map_tiles[idx + ctx.map_width] | ctx.map_tiles[idx + ctx.map_width + 1];
    if ((mask & 0xc000) == 0xc000) {
        int32_t rx;
        int32_t ry;
        int32_t sz;
        if (shift < 0) {
            rx = (tx - 8) >> 1;
            ry = (ty - 8) >> 1;
            sz = 1;
        } else {
            rx = (tx - 8) << shift;
            ry = (ty - 8) << shift;
            sz = 1 << shift;
        }
        uint16_t color = g_PlayerPalettes[this->player->color_idx]->colors[8 * 256 + 164];
        FillRect16(ox + rx, oy + ry, ox + rx + sz, oy + ry + sz, color);
    }
}
