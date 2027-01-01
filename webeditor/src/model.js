// The map model: src/editor/editor_objects.h and editor_mapdata.h, field for field, with the
// member functions the loader and the savers call.
import { copyText, textFrom, idiv } from './bytes.js';
import { g, isInn, isPointer, isShop, structureSize, unitTileSize } from './globals.js';
import { rand } from './random.js';
import { fieldString } from './text.js';
import { TILE_SPECIAL_TABLE, TILE_ROAD_MASK1, TILE_ROAD_MASK2, TILE_VARIANT_GROUPS, TILE_TRANSITIONS,
    TILE_TRANSITIONS_COLS } from './tile_tables.js';

// Playable map limits supported by the Allods 2 engine (1..240 playable + 16-tile border).
export const MIN_MAP_DIM = 17;
export const MAX_MAP_DIM = 256;

// Whether an object at shifted world coordinates (wx, wy) fits inside the playable area of a
// (width x height) map (matching addBridge, addStructureFromLoad, unitInPlayable, tileInPlayable).
function objectFitsInPlayable(obj, wx, wy, width, height) {
    const tx = idiv(wx - 128, 256);
    const ty = idiv(wy - 128, 256);
    if (obj instanceof Bridge) {
        const bw = obj.getTileWidth();
        const bh = obj.getTileHeight();
        return tx >= 8 && ty >= 8 && tx + bw < width - 8 && ty + bh < height - 8;
    }
    if (obj instanceof Structure) {
        const info = structureSize(obj.type_id);
        return tx >= 8 && ty >= 8 && tx + info[0] < width - 8 && ty + info[1] < height - 8;
    }
    if (obj instanceof Unit) {
        const size = unitTileSize(obj.type_id);
        return tx >= 8 && ty >= 8 && tx + size <= width - 8 && ty + size <= height - 8;
    }
    return tx >= 8 && ty >= 8 && tx < width - 8 && ty < height - 8;
}

// EditorItem (editor: 4054d0, copy at 4054f0). Fixed size 0x1A, the padding is always zero.
export class EditorItem {
    constructor(other) {
        if (other === undefined) {
            this.item_id = 0;
            this.count = 0;
            this.flags_08 = 0;
            this.flags_09 = 0;
            this.price = 0;
            this.effect1 = 0;
            this.effect2 = 0;
        } else {
            this.item_id = other.item_id;
            this.count = other.count;
            this.flags_08 = other.flags_08;
            this.flags_09 = other.flags_09;
            this.price = other.price;
            this.effect1 = other.effect1;
            this.effect2 = other.effect2;
        }
    }
}

// CPlayer (editor: 405540, copy at 405610, CPlayer(id, color) at 4056c0)
export class Player {
    constructor(id, color) {
        if (id instanceof Player) {
            this.id = id.id;
            this.color_idx = id.color_idx;
            this.flags = id.flags;
            this.money = id.money;
            this.name = copyText(new Uint8Array(32), id.name);
            this.diplomacy = id.diplomacy.slice();
            return;
        }
        this.name = new Uint8Array(32);
        // diplomacy.SetSize(32, -1): thirty-two WORDs of 0xFFFF.
        this.diplomacy = new Array(32).fill(0xffff);
        if (id === undefined) {
            // CPlayer() never writes id, colour and name.
            this.id = 0;
            this.color_idx = 0;
            this.flags = 0;
            this.money = 0;
            return;
        }
        this.id = id;
        this.color_idx = color;
        this.flags = 0;
        this.money = 0;
        this.name = textFrom('Self', 32);
        for (let i = 0; i < 16; i++) {
            this.diplomacy[i] = (i === id - 1) ? 0x12 : 1;
        }
    }
}

// A value stored into an int16 field.
export function toI16(value) {
    return (value & 0xffff) << 16 >> 16;
}

// MapTileSpecial (editor: 427050): one of the three special tiles turns into one of its six
// variants: the next one in order, or a random one with the random tiles on. Anything else
// comes back as it is.
export function mapTileSpecial(tile, randomize) {
    let foundRow = -1;
    let foundCol = -1;
    for (let r = 0; r < 3 && foundRow < 0; r++) {
        for (let c = 0; c < 7 && foundRow < 0; c++) {
            if (TILE_SPECIAL_TABLE[r * 7 + c] === toI16(tile)) {
                foundRow = r;
                foundCol = c;
            }
        }
    }
    if (foundRow >= 0) {
        const row = foundRow * 7;
        if (g.randomTiles !== 0 && randomize !== 0) {
            return TILE_SPECIAL_TABLE[row + Math.trunc(rand() * 6 / 0x7fff)] & 0xffff;
        }
        if (foundCol < 6 && randomize !== 0) {
            return TILE_SPECIAL_TABLE[row + foundCol + 1] & 0xffff;
        }
        return TILE_SPECIAL_TABLE[row] & 0xffff;
    }
    return tile;
}

// NormalizeTile (editor: 427120): a tile reduced to the base tile of its variant group, a
// special tile to its first variant, and with remap_road a road tile of the second mask
// table to its counterpart of the first. A tile in no group is 0x11, unless it keeps a
// hump (0x1000): that is 0x11 too, as is 0x35.
export function normalizeTile(tile, remapRoad) {
    let t = mapTileSpecial(tile & 0x0fff, 0);
    if (remapRoad !== 0) {
        let remapped = false;
        for (let r = 0; r < 8 && !remapped; r++) {
            for (let c = 1; c < 10; c++) {
                if (toI16(t) === TILE_ROAD_MASK2[r * 10 + c]) {
                    t = TILE_ROAD_MASK1[r * 10 + c] & 0xffff;
                    remapped = true;
                    break;
                }
            }
        }
    }
    for (let r = 0; r < 130; r++) {
        for (let c = 0; c < 7; c++) {
            const value = TILE_VARIANT_GROUPS[r * 7 + c];
            if (value === -1) {
                break;
            }
            if (value === toI16(t)) {
                return TILE_VARIANT_GROUPS[r * 7] & 0xffff;
            }
        }
    }
    if ((t & 0x1000) !== 0 || t === 0x35) {
        t = 0x11;
    }
    return t;
}

// RandomizeTileVariant (editor: 4271d0): the base tile of the tile's variant group, or with
// the random tiles on any variant of the group. A tile in no group is 0x11.
export function randomizeTileVariant(tile) {
    const masked = tile & 0x0fff;
    let row = 0;
    while (row < 130 && (TILE_VARIANT_GROUPS[row * 7] & 0xffff) !== masked) {
        row++;
    }
    let cnt = 0;
    if (row < 130) {
        while (cnt < 7 && TILE_VARIANT_GROUPS[row * 7 + cnt] !== -1) {
            cnt++;
        }
    }
    if (row === 130 || (TILE_VARIANT_GROUPS[row * 7] & 0xffff) !== masked) {
        return 0x11;
    }
    if (g.randomTiles !== 0) {
        if (cnt === 7) {
            cnt = 6;
        }
        let pick = 0;
        do {
            pick = Math.trunc(rand() * cnt / 0x7fff);
        } while (TILE_VARIANT_GROUPS[row * 7 + pick] === -1);
        return TILE_VARIANT_GROUPS[row * 7 + pick] & 0xffff;
    }
    return TILE_VARIANT_GROUPS[row * 7] & 0xffff;
}

// LookupTransitionCell (editor: 427660): the tile the row of the two tiles holds for the
// col-th neighbour, or 0xFFFF when there is no such row.
export function lookupTransitionCell(fromTile, toTile, col) {
    for (let r = 0; r < 317; r++) {
        if (TILE_TRANSITIONS[r * TILE_TRANSITIONS_COLS] === fromTile &&
            TILE_TRANSITIONS[r * TILE_TRANSITIONS_COLS + 1] === toTile) {
            return TILE_TRANSITIONS[r * TILE_TRANSITIONS_COLS + col];
        }
    }
    return 0xffff;
}

// The fields CGameObject's copy constructor copies (editor: 40a500).
const COPIED_GAME_OBJECT_FIELDS = [
    'id', 'x', 'y', 'z', 'type_id', 'face', 'draw_x', 'draw_y', 'walk_cycle_index',
    'tile_x', 'tile_y', 'grid_min_x', 'grid_min_y', 'grid_max_x', 'grid_max_y', 'visible', 'screen_x', 'screen_y',
    'center_world_x', 'center_world_y', 'screen_center_x', 'screen_center_y', 'altitude', 'angle', 'anim_frame',
    'state', 'is_blocked', 'is_selected', 'group_id', 'control_group_mask', 'action', 'action_x', 'action_y',
    'action_z', 'action_dir', 'action_phase', 'action_target', 'move_accum_x', 'move_accum_y', 'action_spell',
    'available_spell_mask', 'spells', 'active_spell_effect_mask', 'action_segments', 'turn_angle', 'sack_idx',
    'view', 'hp', 'hp_regen', 'max_hp', 'scan_range', 'speed', 'carrying_weight_100g', 'dirty', 'active_spell',
];

function copyGameObject(source, target) {
    for (const field of COPIED_GAME_OBJECT_FIELDS) {
        target[field] = source[field];
    }
    target.player = source.player;
    target.items = source.items.map((item) => new EditorItem(item));
    // word_array is left empty by the copy constructor.
    copyText(target.unit_name, source.unit_name);
    copyText(target.clan_name, source.clan_name);
}

// CGameObject (editor: 40a380). The fields of the header in its order.
export class GameObject {
    constructor() {
        this.id = 0;
        this.x = 0;
        this.y = 0;
        this.z = 0;
        this.player = null;
        this.available_spell_mask = 0;
        this.spells = 0;
        this.active_spell_effect_mask = 0;
        this.type_id = 0;
        this.face = 0;
        this.draw_x = 0;
        this.draw_y = 0;
        this.walk_cycle_index = 0;
        // Fourteen fields UpdateScreenCoords writes; zero until then.
        this.tile_x = 0;
        this.tile_y = 0;
        this.grid_min_x = 0;
        this.grid_min_y = 0;
        this.grid_max_x = 0;
        this.grid_max_y = 0;
        this.visible = 0;
        this.screen_x = 0;
        this.screen_y = 0;
        this.center_world_x = 0;
        this.center_world_y = 0;
        this.screen_center_x = 0;
        this.screen_center_y = 0;
        this.altitude = 0;
        this.angle = 0;
        this.anim_frame = 0;
        this.state = 0;
        this.is_blocked = 0;
        this.is_selected = 0;
        this.group_id = -1;
        this.control_group_mask = 0;
        this.action = 0;
        this.action_dir = 0;
        this.action_target = 0;
        this.action_x = 0;
        this.action_y = 0;
        this.action_z = 0;
        this.action_phase = 0;
        this.move_accum_x = 0;
        this.move_accum_y = 0;
        this.action_segments = 0;
        this.action_spell = 0;
        this.word_array = [];
        this.turn_angle = 0;
        this.items = [];
        this.sack_idx = 0;
        this.view = null;
        this.unit_name = new Uint8Array(12);
        this.clan_name = new Uint8Array(12);
        this.hp = 0;
        this.hp_regen = 0;
        this.max_hp = 0;
        this.scan_range = 0;
        this.speed = 0;
        this.carrying_weight_100g = 0;
        this.dirty = 1;
        this.active_spell = 0;
    }

    // CGameObject::Init (editor: 40aa80). speed and hp are int16 parameters.
    init(id, typeId, x, y, z, angle, animFrame, speed, hp) {
        this.id = id & 0xffff;
        this.x = x;
        this.draw_x = x;
        this.z = z;
        this.y = y;
        this.draw_y = y;
        this.angle = angle;
        this.anim_frame = animFrame;
        this.speed = toI16(speed);
        this.max_hp = toI16(hp);
        this.hp = toI16(hp);
        this.type_id = typeId;
    }
}

// CStructure (editor: 40b380)
export class Structure extends GameObject {
    clone() {
        const copy = new Structure();
        copyGameObject(this, copy);
        return copy;
    }
}

// CBridge (editor: 40bd70, copy at 40bee0)
export class Bridge extends Structure {
    constructor(width, height) {
        super();
        if (width !== undefined) {
            this.bridge_width = width;
            this.bridge_height = height;
        }
    }

    // CBridge::GetTileWidth / GetTileHeight (editor: 40bda0, 40bdb0)
    getTileWidth() {
        return this.bridge_width;
    }

    getTileHeight() {
        return this.bridge_height;
    }

    // CBridge::SetBridgeSize (editor: 40bdc0)
    setBridgeSize(width, height) {
        this.bridge_width = width;
        this.bridge_height = height;
    }
}

// CVerticalWoodenBridge (editor: 40bd70 + vtable 46a820)
export class VerticalBridge extends Bridge {
    clone() {
        const copy = new VerticalBridge();
        copyGameObject(this, copy);
        copy.bridge_width = this.bridge_width;
        copy.bridge_height = this.bridge_height;
        return copy;
    }
}

// CHorisontalWoodenBridge (vtable 46a868)
export class HorizontalBridge extends Bridge {
    clone() {
        const copy = new HorizontalBridge();
        copyGameObject(this, copy);
        copy.bridge_width = this.bridge_width;
        copy.bridge_height = this.bridge_height;
        return copy;
    }
}

// CBackPack (editor: 40b0a0)
export class Backpack extends GameObject {
    clone() {
        const copy = new Backpack();
        copyGameObject(this, copy);
        return copy;
    }
}

// CUnit (editor: 40c1d0, copy at 40c2a0)
export class Unit extends GameObject {
    constructor() {
        super();
        this.body = 0;
        this.reaction = 0;
        this.mind = 0;
        this.spirit = 0;
        this.max_mana = 0;
        this.mana = 0;
        this.mana_regen = 0;
        this.absorb = 0;
        this.defence = 0;
        this.attack = 0;
        this.damage_min = 0;
        this.damage_spread = 0;
        this.special_stat_kind = 0;
        this.skill_levels = new Uint8Array(5);
        this.magic_protect = new Uint8Array(5);
        this.server_id = 0;
        this.equipment = new Array(12).fill(null);
        this.custom_sprites = null;
        this.custom_spritesb = null;
        this.hero_picture = new Uint8Array(16);
        this.unit_flags = 0;
        this.quest_flags = 0;
        this.corpse_state = 0;
        this.hero_armor_material = -1;
        this.unused_133 = 0;
        this.unused_134 = 0;
        this.unused_135 = 0;
        this.legacy_server_id = 0;
        this.view_range = 0;
    }

    clone() {
        const copy = new Unit();
        copyUnit(this, copy);
        return copy;
    }
}

// CUnit::CUnit(const CUnit&) (editor: 40c2a0): the game object, then the unit fields.
function copyUnit(source, target) {
    copyGameObject(source, target);
    target.body = source.body;
    target.reaction = source.reaction;
    target.mind = source.mind;
    target.spirit = source.spirit;
    target.mana = source.mana;
    target.max_mana = source.max_mana;
    target.mana_regen = source.mana_regen;
    target.absorb = source.absorb;
    target.defence = source.defence;
    target.attack = source.attack;
    target.damage_min = source.damage_min;
    target.damage_spread = source.damage_spread;
    target.unused_135 = source.unused_135;
    target.unused_133 = source.unused_133;
    target.unused_134 = source.unused_134;
    target.special_stat_kind = source.special_stat_kind;
    target.skill_levels = source.skill_levels.slice();
    target.magic_protect = source.magic_protect.slice();
    target.equipment = source.equipment.map((item) => (item !== null ? new EditorItem(item) : null));
    target.corpse_state = source.corpse_state;
    target.unit_flags = source.unit_flags;
    target.quest_flags = source.quest_flags;
    target.server_id = source.server_id;
    target.hero_picture = copyText(new Uint8Array(16), source.hero_picture);
    target.hero_armor_material = source.hero_armor_material;
    target.legacy_server_id = source.legacy_server_id;
    target.view_range = source.view_range;
    target.custom_sprites = source.custom_sprites;
    target.custom_spritesb = source.custom_spritesb;
}

// CAirUnit (editor_objects.h): a unit subtype without fields of its own.
export class AirUnit extends Unit {
    clone() {
        const copy = new AirUnit();
        copyUnit(this, copy);
        return copy;
    }
}

// SackData (editor: 412840)
export class SackData {
    constructor(other) {
        this.item_ids = [];
        this.effect_indices = [];
        this.item_flags = [];
        this.owner_id = 0;
        this.x = 0;
        this.y = 0;
        this.money = 0;
        if (other !== undefined) {
            this.owner_id = other.owner_id;
            this.x = other.x;
            this.y = other.y;
            this.money = other.money;
            for (let i = 0; i < other.item_ids.length; i++) {
                this.item_ids.push(other.item_ids[i]);
                this.item_flags.push(other.item_flags[i]);
                this.effect_indices.push(other.effect_indices[i]);
            }
        }
    }
}

// EffectData (editor: 412a00). target_id shares its bytes with damage_min/damage_spread.
export class EffectData {
    constructor() {
        this.item_idx = 0;
        this.sack_ptr = null;
        this.x = 0;
        this.y = 0;
        this.type = 0;
        this.target_id = 0;
        this.spell_id = 0;
        this.spell_strength = 0;
        this.sub_items = [];
    }

    // EffectData::EffectData(const EffectData&) (editor: 412a40): the sack pointer too, and a
    // copy of every sub-item's six bytes.
    clone() {
        const copy = new EffectData();
        copy.item_idx = this.item_idx;
        copy.x = this.x;
        copy.y = this.y;
        copy.type = this.type;
        copy.target_id = this.target_id;
        copy.spell_id = this.spell_id;
        copy.spell_strength = this.spell_strength;
        copy.sack_ptr = this.sack_ptr;
        copy.sub_items = this.sub_items.map((sub) => sub.slice());
        return copy;
    }

    // The item magic's two words over target_id's bytes (the union of the C++ class).
    get damage_min() {
        return this.target_id & 0xffff;
    }

    set damage_min(value) {
        this.target_id = (((this.target_id >>> 16) << 16) | (value & 0xffff)) >>> 0;
    }

    get damage_spread() {
        return (this.target_id >>> 16) & 0xffff;
    }

    set damage_spread(value) {
        this.target_id = ((this.target_id & 0xffff) | ((value & 0xffff) << 16)) >>> 0;
    }
}

// EffectSubItem is six bytes: w0, then value, of which w1 and w2 are the two halves. The
// loader keeps each as its six bytes.
export function newSubItem(w0 = 0, w1 = 0, w2 = 0) {
    const bytes = new Uint8Array(6);
    const view = new DataView(bytes.buffer);
    view.setUint16(0, w0 & 0xffff, true);
    view.setUint16(2, w1 & 0xffff, true);
    view.setUint16(4, w2 & 0xffff, true);
    return bytes;
}

export function subW0(sub) {
    return new DataView(sub.buffer, sub.byteOffset, 6).getUint16(0, true);
}

export function subW1(sub) {
    return new DataView(sub.buffer, sub.byteOffset, 6).getUint16(2, true);
}

export function subW2(sub) {
    return new DataView(sub.buffer, sub.byteOffset, 6).getUint16(4, true);
}

export function setSubW0(sub, value) {
    new DataView(sub.buffer, sub.byteOffset, 6).setUint16(0, value & 0xffff, true);
}

export function setSubW1(sub, value) {
    new DataView(sub.buffer, sub.byteOffset, 6).setUint16(2, value & 0xffff, true);
}

export function setSubW2(sub, value) {
    new DataView(sub.buffer, sub.byteOffset, 6).setUint16(4, value & 0xffff, true);
}

// value: the int32 the two halves make (little endian).
export function subValue(sub) {
    return new DataView(sub.buffer, sub.byteOffset, 6).getInt32(2, true);
}

export function setSubValue(sub, value) {
    new DataView(sub.buffer, sub.byteOffset, 6).setInt32(2, value | 0, true);
}

// GroupData, InnData, PointerData and MusicData are plain records; ShopData carries twenty ints.
export function newGroupData() {
    return { group_id: 0, repop_time: 0, flags: 0, instance_id: 0 };
}

export function newInnData() {
    return { struct_id: 0, flags: 0, delivery_item_id: 0 };
}

export function newPointerData() {
    return { struct_id: 0, flags: 0, instance_id: 0 };
}

export function newShopData() {
    return { struct_id: 0, data: new Array(20).fill(0) };
}

export function newMusicData() {
    return { data: new Array(7).fill(0) };
}

// LogicItem (editor_templates.h): name[64], then the ints of the file record.
export function newLogicItem() {
    return {
        name: new Uint8Array(64),
        type_id: 0,
        id: 0,
        values: new Array(10).fill(0),
        param_types: new Array(10).fill(0),
        param_names: Array.from({ length: 10 }, () => new Uint8Array(64)),
        run_once: 0,
    };
}

// TriggerEntry is a 0xB8 byte record: name[128] and fourteen ints.
export function newTriggerEntry() {
    return {
        name: new Uint8Array(128),
        ints: new Array(14).fill(0),
    };
}

export const TRIGGER_INTS = ['check1_a', 'check1_b', 'check2_a', 'check2_b', 'check3_a', 'check3_b', 'inst0', 'inst1',
    'inst2', 'inst3', 'op1', 'op2', 'op3', 'run_once'];

// MapDataBase + MapData (editor_mapdata.h).
export class MapData {
    constructor() {
        // The start of the file constructor (editor: 422dd0); createNewMap() has its own set.
        this.width = 16;
        this.height = 16;
        this.version = 0;
        this.tiles = null;
        this.objects = null;
        this.heights = null;
        this.sun_angle = 0;
        this.time_in_minutes = 0;
        this.darkness = 32;
        this.contrast = 32;
        this.players = [];
        this.self_player = null;
        this.instances = [];
        this.checks = [];
        this.triggers = [];
        this.next_id = 1;
        this.max_group_id = 0;
        this.use_tiles = 0;
        this.map_name = new Uint8Array(64);
        this.rec_players = 1;
        this.level = 1;
        this.map_flags = 0;
        this.id0_unk2 = 0;
        this.author = new Uint8Array(512);
        this.sacks = [];
        this.effects = [];
        this.groups = [];
        this.shops = [];
        this.inns = [];
        this.pointers = [];
        this.music = [];
        this.global_music = [0, 0, 0, -1, -1, -1, -1];
        this.objects_by_id = new Map();
        this.light_map = null;
        this.dyn_light_map = null;
        this.light_dirty = 0;
        // Every message box the editor would have shown while working on this map.
        this.messages = [];
        // Set when the file ended before the loader expected (the editor reads on into old memory).
        this.truncated = false;
    }

    // MapDataBase::MapDataBase(width, height, tile, height) (editor: 421dd0) and MapData (42a190)
    static create(width, height, defaultTile, defaultHeight) {
        const map = new MapData();
        const count = width * height;
        map.width = width;
        map.height = height;
        map.heights = new Int8Array(count).fill(defaultHeight);
        map.tiles = new Uint16Array(count).fill(defaultTile);
        map.objects = new Uint8Array(count);
        map.sun_angle = Math.fround(0.785398185);
        map.time_in_minutes = 360;
        map.darkness = 21;
        map.contrast = 63;
        map.next_id = 1;
        map.use_tiles = 0;
        map.max_group_id = 0;
        map.self_player = new Player(1, 1);
        map.players.push(map.self_player);
        map.level = 1;
        map.rec_players = 1;
        map.map_flags = 0;
        map.id0_unk2 = 60000000;
        map.global_music = [0, 0, 0, -1, -1, -1, -1];
        map.version = 5;
        map.light_map = new Uint8Array(count);
        map.dyn_light_map = new Uint8Array(count);
        map.light_dirty = 1;
        return map;
    }

    // MapDataBase::GetTile / GetHeight / GetObject (editor: 422db0, 424a40, 424a60)
    getTile(x, y) {
        if (this.tiles === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return 0;
        }
        return this.tiles[this.width * y + x];
    }

    getHeight(x, y) {
        if (this.heights === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return 0;
        }
        return this.heights[this.width * y + x];
    }

    getObject(x, y) {
        if (this.objects === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return 0;
        }
        return this.objects[this.width * y + x];
    }

    // SetHeight / SetObject / SetTile (editor: 424a80, 424aa0, 426be0)
    setHeight(x, y, height) {
        if (this.heights === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return;
        }
        this.heights[this.width * y + x] = height;
    }

    setObject(x, y, object) {
        if (this.objects === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return;
        }
        this.objects[this.width * y + x] = object;
    }

    setTile(x, y, tile) {
        if (this.tiles === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return;
        }
        this.tiles[this.width * y + x] = tile;
    }

    // MapDataBase::SmoothHeights (editor: 426c00): the rings around the tile up to the brush
    // radius. With the smooth brush on, a ring takes a cosine share of the way to the centre's
    // height; then a tile that is more than 30 above its neighbour towards the viewer is pulled
    // back to 31 above it. The rings are walked in place, so a later step reads what the
    // earlier ones wrote.
    smoothHeights(cx, cy) {
        if (this.heights === null || cx < 0 || cx >= this.width || cy < 0 || cy >= this.height) {
            return;
        }
        const width = this.width;
        const heights = this.heights;
        const centerIdx = width * cy + cx;
        const rings = g.brushRadius < 1 ? 1 : g.brushRadius;
        for (let ring = 1; ring <= rings; ring++) {
            for (let dx = -ring; dx <= ring; dx++) {
                if (cx + dx < 0 || cx + dx >= width) {
                    continue;
                }
                for (let dy = 0; dy >= -ring - 4; dy--) {
                    const ny = cy + dy;
                    if (ny < 0 || ny >= this.height) {
                        continue;
                    }
                    const idx = centerIdx + width * dy + dx;
                    const d2 = dy * dy + dx * dx;
                    if (g.smoothBrush !== 0 && d2 <= ring * ring && d2 > (ring - 1) * (ring - 1)) {
                        const curH = heights[idx];
                        const factor = Math.cos(Math.sqrt(d2) * 3.1415926 / (g.brushRadius * 2));
                        heights[idx] = curH + (heights[centerIdx] - curH) * factor;
                    }
                    if (Math.abs(dx) < Math.abs(dy) && dy < 0) {
                        if (ny + 1 < this.height) {
                            const below = heights[idx + width];
                            if (below - heights[idx] > 30) {
                                heights[idx] = below - 31;
                            }
                        }
                    }
                }
                for (let dy = 1; dy <= ring + 4; dy++) {
                    const ny = cy + dy;
                    if (ny < 0 || ny >= this.height) {
                        continue;
                    }
                    const idx = centerIdx + width * dy + dx;
                    const d2 = dx * dx + dy * dy;
                    if (g.smoothBrush !== 0 && d2 <= ring * ring && d2 > (ring - 1) * (ring - 1)) {
                        const curH = heights[idx];
                        const factor = Math.cos(Math.sqrt(d2) * 3.1415926 / (g.brushRadius * 2));
                        heights[idx] = curH + (heights[centerIdx] - curH) * factor;
                    }
                    if (Math.abs(dx) < Math.abs(dy)) {
                        if (ny - 1 >= 0) {
                            const above = heights[idx - width];
                            if (heights[idx] - above > 30) {
                                heights[idx] = above + 31;
                            }
                        }
                    }
                }
            }
        }
    }

    // MapDataBase::FlattenStructuresNear (editor: 426e80): every structure on a tile the rings
    // touch gets the height of its origin tile all over, one row and column past its footprint
    // included (the editor's loops are inclusive).
    flattenStructuresNear(cx, cy) {
        const rings = g.brushRadius < 1 ? 1 : g.brushRadius;
        for (let ring = 1; ring <= rings; ring++) {
            for (let dx = -ring; dx <= ring; dx++) {
                for (let dy = ring + 4; dy >= -ring - 4; dy--) {
                    const key = this.findObjectAtTile(cx + dx, cy + dy);
                    if (key === 0) {
                        continue;
                    }
                    const object = this.lookupObject(key);
                    if (object === null || !(object instanceof Structure)) {
                        continue;
                    }
                    const size = structureSize(object.type_id);
                    const ox = (object.x - 128) >> 8;
                    const oy = (object.y - 128) >> 8;
                    const baseH = this.heights[this.width * oy + ox];
                    for (let yy = oy; yy <= oy + size[1]; yy++) {
                        for (let xx = ox; xx <= ox + size[0]; xx++) {
                            this.heights[this.width * yy + xx] = baseH;
                        }
                    }
                }
            }
        }
    }

    // MapDataBase::CycleTileVariant (editor: 4272a0): the tile's variant group turns over. The
    // 0x2000 flag survives; returns the new tile.
    cycleTileVariant(x, y) {
        if (this.tiles === null || x < 0 || x >= this.width || y < 0 || y >= this.height) {
            return null;
        }
        const tiles = this.tiles;
        const idx = this.width * y + x;
        const orig = tiles[idx];
        const flag2000 = orig & 0x2000;
        tiles[idx] = orig & 0x0fff;

        let found = false;
        let foundRow = 0;
        let foundCol = 0;
        for (let r = 0; r < 130 && !found; r++) {
            for (let c = 0; c < 7; c++) {
                if (TILE_VARIANT_GROUPS[r * 7 + c] === tiles[idx]) {
                    found = true;
                    foundRow = r;
                    foundCol = c;
                }
            }
        }
        if (found) {
            const row = foundRow * 7;
            if (g.randomTiles === 0) {
                const nextCol = (foundCol < 6 && TILE_VARIANT_GROUPS[row + foundCol + 1] !== -1) ? foundCol + 1 : 0;
                tiles[idx] = TILE_VARIANT_GROUPS[row + nextCol] & 0xffff;
            } else {
                tiles[idx] = randomizeTileVariant(TILE_VARIANT_GROUPS[row] & 0xffff);
            }
        }
        tiles[idx] |= flag2000;
        return tiles[idx];
    }

    // MapDataBase::ApplyRoadPattern (editor: 4273b0): a road tile put down on a road turns the
    // 3x3 block around it into the piece of the pattern its neighbours ask for.
    applyRoadPattern(x, y) {
        if (this.tiles === null || x < 1 || x >= this.width - 1 || y < 1 || y >= this.height - 1) {
            return;
        }
        const tiles = this.tiles;
        const idx = this.width * y + x;
        const orig = tiles[idx];
        tiles[idx] = mapTileSpecial(orig, 1);
        if (tiles[idx] === orig) {
            tiles[idx] = mapTileSpecial(normalizeTile(orig, 1), 1);
        }

        const norm0 = normalizeTile(orig, 0);
        const low6 = norm0 & 0x3f;
        const hiBits = norm0 & 0xffc0;

        let row = 0;
        for (; row < 8; row++) {
            if ((TILE_ROAD_MASK1[row * 10] & 0xffff) === low6 || (TILE_ROAD_MASK2[row * 10] & 0xffff) === low6) {
                break;
            }
        }

        if (row < 8 && (orig < 0x201 || orig > 0x2ff)) {
            const isMask2 = (TILE_ROAD_MASK2[row * 10] & 0xffff) === low6;
            if (!isMask2) {
                for (let dy = -1; dy <= 1; dy++) {
                    for (let dx = -1; dx <= 1; dx++) {
                        const patIdx = row * 10 + (dy + 1) * 3 + (dx + 1) + 1;
                        const expected = TILE_ROAD_MASK1[patIdx];
                        if (expected !== -1) {
                            const n = normalizeTile(tiles[idx + this.width * dy + dx], 0);
                            if ((n & 0x3f) !== (expected & 0xffff)) {
                                return;
                            }
                        }
                    }
                }
            }

            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    const patIdx = row * 10 + (dy + 1) * 3 + (dx + 1) + 1;
                    if (isMask2) {
                        if (TILE_ROAD_MASK2[patIdx] !== -1) {
                            tiles[idx + this.width * dy + dx] = randomizeTileVariant((TILE_ROAD_MASK1[patIdx] + hiBits) & 0xffff);
                        }
                    } else {
                        if (TILE_ROAD_MASK1[patIdx] !== -1) {
                            tiles[idx + this.width * dy + dx] = (TILE_ROAD_MASK2[patIdx] + hiBits) & 0xffff;
                        }
                    }
                }
            }
        }
    }

    // MapDataBase::AutoTile (editor: 427610): after a tile was painted, the eight neighbours
    // get the transition tiles towards it. A corner whose two edges do not both agree is
    // deferred: the block is painted with the pending fallbacks, the corner is auto-tiled
    // from there, and the block is restored without its flags (the editor's restore masks
    // with 0x0FFF, so the 0x2000 and 0x4000 flags of the nine tiles are lost).
    autoTile(x, y) {
        if (x < 2 || y < 2 || x > this.width - 2 || y > this.height - 2) {
            return;
        }
        const tiles = this.tiles;
        const width = this.width;
        const centerIdx = width * y + x;
        const centerNorm = normalizeTile(tiles[centerIdx], 1);

        const saved3x3 = new Array(9).fill(0xffff);
        const pending = new Array(9).fill(0xffff);

        let anyDeferred = false;
        let col = 2;
        for (let dy = -1; dy <= 1; dy++) {
            for (let dx = -1; dx <= 1; dx++, col++) {
                const nidx = centerIdx + width * dy + dx;
                const nNorm = normalizeTile(tiles[nidx], 1);
                if (centerNorm === nNorm) {
                    continue;
                }

                const nMasked = normalizeTile(tiles[nidx] & 0x0fff, 1);
                const trans = lookupTransitionCell(centerNorm & 0x0fff, nMasked & 0x0fff, col);
                if (trans !== 0xffff) {
                    tiles[nidx] = randomizeTileVariant(trans & 0x0fff);
                    if ((trans & 0x1000) !== 0) {
                        this.autoTile(x + dx, y + dy);
                    }
                    continue;
                }

                let fallback = 0x14;
                if (centerNorm === 0x14 || centerNorm === 0x1d1) {
                    fallback = 0x111;
                } else if (centerNorm === 0x191) {
                    fallback = 0x11;
                }

                const cellIdx = (dy + 1) * 3 + (dx + 1);
                pending[cellIdx] = fallback;
                const fbTrans = lookupTransitionCell(centerNorm & 0x0fff, fallback, col);
                if (fbTrans === 0xffff) {
                    this.messages.push('Unresolved Jump at (' + x + ',' + y + '): ' +
                        (centerNorm & 0x0fff).toString(16) + ' to ' + fallback.toString(16) + '!');
                    continue;
                }

                if (col === 3 || col === 5 || col === 7 || col === 9) {
                    tiles[nidx] = randomizeTileVariant(fbTrans & 0x0fff);
                    pending[cellIdx] = 0xffff;
                } else if (col === 2 || col === 4 || col === 8 || col === 10) {
                    const hCol = (col === 2 || col === 8) ? 5 : 7;
                    const vCol = (col === 2 || col === 4) ? 3 : 9;
                    const hTile = normalizeTile(tiles[centerIdx + width * dy + dx * 2] & 0x0fff, 1);
                    const hRes = lookupTransitionCell(fallback, hTile & 0x0fff, hCol);
                    let matchesBoth = false;
                    if (hRes === fbTrans) {
                        const vTile = normalizeTile(tiles[centerIdx + width * dy * 2 + dx] & 0x0fff, 1);
                        const vRes = lookupTransitionCell(fallback, vTile & 0x0fff, vCol);
                        if (vRes === fbTrans) {
                            matchesBoth = true;
                        }
                    }
                    tiles[nidx] = randomizeTileVariant(fbTrans & 0x0fff);
                    if (matchesBoth) {
                        pending[cellIdx] = 0xffff;
                    } else {
                        anyDeferred = true;
                        pending[cellIdx] = (fbTrans & 0x1000) | fallback;
                    }
                } else {
                    tiles[nidx] = randomizeTileVariant(fbTrans & 0x0fff);
                    anyDeferred = true;
                    pending[cellIdx] = (fbTrans & 0x1000) | fallback;
                }
            }
        }

        if (anyDeferred) {
            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    saved3x3[(dy + 1) * 3 + (dx + 1)] = tiles[centerIdx + width * dy + dx] & 0x0fff;
                }
            }

            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    const cellIdx = (dy + 1) * 3 + (dx + 1);
                    if (Math.abs(dx) > 0 && Math.abs(dy) > 0 && pending[cellIdx] !== 0xffff) {
                        const nidx = centerIdx + width * dy + dx;
                        const origN = normalizeTile(tiles[nidx], 1);
                        for (let yy = -1; yy <= 1; yy++) {
                            for (let xx = -1; xx <= 1; xx++) {
                                const pv = pending[(yy + 1) * 3 + (xx + 1)];
                                if (pv !== 0xffff) {
                                    tiles[centerIdx + width * yy + xx] = pv & 0x0fff;
                                }
                            }
                        }
                        this.autoTile(x + dx, y + dy);
                        tiles[nidx] = origN;
                    }
                }
            }

            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    tiles[centerIdx + width * dy + dx] = saved3x3[(dy + 1) * 3 + (dx + 1)] & 0x0fff;
                }
            }

            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    const pv = pending[(dy + 1) * 3 + (dx + 1)];
                    if (pv !== 0xffff && (pv & 0x1000) !== 0) {
                        this.autoTile(x + dx, y + dy);
                    }
                }
            }
        }

        tiles[centerIdx] = randomizeTileVariant(centerNorm);
    }

    // CMap<uint16_t, CGameObject*> lookups. Keys are ascending where the editor walks them.
    lookupObject(key) {
        const object = this.objects_by_id.get(key);
        return object === undefined ? null : object;
    }

    sortedKeys() {
        const keys = Array.from(this.objects_by_id.keys());
        keys.sort((a, b) => a - b);
        return keys;
    }

    // The private player of a new object: CPlayer(1, 1) when the map has none yet.
    ensureSelfPlayer() {
        if (this.self_player === null) {
            const player = new Player(1, 1);
            this.self_player = player;
            this.players.push(player);
        }
        return this.self_player;
    }

    // MapDataBase::AddStructureFromTemplate (editor: 424ac0)
    addStructureFromTemplate(tmpl) {
        const structure = new Structure();
        if (g.flattenUnderStruct !== 0) {
            const savedRadius = g.brushRadius;
            g.brushRadius = 1;
            const info = structureSize(tmpl.type_id);
            const baseX = tmpl.x;
            const baseY = tmpl.y;
            // base_x/base_y are world pixels here, so the sample is far outside the plane and
            // SetHeight rejects every coordinate: the retail loop changes nothing.
            for (let yy = baseY; yy <= baseY + info[1]; yy++) {
                for (let xx = baseX; xx <= baseX + info[0]; xx++) {
                    this.setHeight(xx, yy, this.heights[this.width * baseY + baseX]);
                }
            }
            g.brushRadius = savedRadius;
        }

        let assignId;
        if (tmpl.id === 0xffff) {
            let k = 1;
            while (this.objects_by_id.has(k)) {
                k++;
            }
            if (this.next_id <= k) {
                this.next_id = k + 1;
            }
            assignId = k;
        } else {
            assignId = tmpl.id;
        }

        structure.init(assignId, tmpl.type_id, tmpl.x, tmpl.y, 0, 0, 0, 0, tmpl.hp);
        structure.player = tmpl.player;
        this.objects_by_id.set(assignId, structure);

        let record = null;
        if (isInn(structure.type_id)) {
            record = { ...g.defaultInn };
        } else if (isShop(structure.type_id)) {
            record = { struct_id: g.defaultShop.struct_id, data: g.defaultShop.data.slice() };
        } else if (isPointer(structure.type_id)) {
            record = { ...g.defaultPointer };
        }
        if (record !== null) {
            record.struct_id = assignId;
            const list = isInn(structure.type_id) ? this.inns : (isShop(structure.type_id) ? this.shops : this.pointers);
            let replaced = false;
            for (let i = 0; i < list.length && !replaced; i++) {
                if (list[i].struct_id === assignId) {
                    list[i] = record;
                    replaced = true;
                }
            }
            if (!replaced) {
                list.push(record);
            }
        } else {
            // An ordinary building drops the settings left by whatever stood at its id.
            for (const list of [this.inns, this.shops, this.pointers]) {
                for (let i = 0; i < list.length; i++) {
                    if (list[i].struct_id === assignId) {
                        list.splice(i, 1);
                        i--;
                    }
                }
            }
        }

        this.updateOccupancyFlags(1);
    }

    // MapDataBase::AddStructureFromLoad (editor: 424f80)
    addStructureFromLoad(tx, ty, typeId, hp, playerId, id) {
        if (tx < 8 || ty < 8) {
            return;
        }
        const info = structureSize(typeId);
        if (((tx + info[0]) >>> 0) >= ((this.width - 8) >>> 0)) {
            return;
        }
        if (((ty + info[1]) >>> 0) >= ((this.height - 8) >>> 0)) {
            return;
        }

        const structure = new Structure();
        structure.init(id, typeId, tx * 256 + 128, ty * 256 + 128, 0, 0, 0, 0, hp);

        if (playerId > this.players.length || playerId < 1) {
            structure.player = this.ensureSelfPlayer();
        } else {
            structure.player = this.players[playerId - 1];
        }

        this.objects_by_id.set(id, structure);
    }

    // MapDataBase::AddBackpack (editor: 4251f0)
    addBackpack(id, tx, ty, sack) {
        const backpack = new Backpack();
        const worldX = tx * 256 + 128;
        const worldY = ty * 256 + 128;
        backpack.init(id, 3, worldX, worldY, 0, 0, 0, 0, 0);

        backpack.player = this.ensureSelfPlayer();

        const index = this.sacks.push(sack) - 1;
        backpack.sack_idx = index;
        sack.owner_id = id;
        sack.x = worldX;
        sack.y = worldY;

        const mapKey = this.firstFreeKey();
        this.objects_by_id.set(mapKey, backpack);
    }

    // The shared tail of AddBackpack, AddUnit, AddBridge and the ownerless-sack fix-up:
    // the first unused key, next_id raised past it.
    firstFreeKey() {
        let mapKey = 1;
        while (this.objects_by_id.has(mapKey)) {
            mapKey++;
        }
        if (this.next_id <= mapKey) {
            this.next_id = mapKey + 1;
        }
        return mapKey;
    }

    // MapDataBase::FindFreeId (editor: 425410): the lowest number no object's id field has.
    findFreeId() {
        let candidate = 1;
        for (;;) {
            let free = true;
            for (const object of this.objects_by_id.values()) {
                if (object.id === candidate) {
                    free = false;
                    break;
                }
            }
            if (free) {
                return candidate;
            }
            candidate++;
        }
    }

    // MapDataBase::AddUnit (editor: 4254e0)
    addUnit(unit) {
        unit.draw_x = unit.x;
        unit.draw_y = unit.y;
        unit.anim_frame = 0;
        unit.z = 0;
        unit.action = 0;
        unit.state = 0;

        const copy = unit.clone();
        const mapKey = this.firstFreeKey();
        copy.id = mapKey & 0xffff;
        this.objects_by_id.set(mapKey, copy);
        this.updateOccupancyFlags(1);
    }

    // MapDataBase::AddUnitFromLoad (editor: 4256d0): the unit's template fills in what the
    // file never kept, the server id and the view range.
    addUnitFromLoad(unit) {
        unit.draw_x = unit.x;
        unit.draw_y = unit.y;
        unit.anim_frame = 0;
        unit.z = 0;
        unit.action = 0;
        unit.state = 0;

        const copy = unit.clone();
        if (this.objects_by_id.has(unit.id)) {
            this.messages.push('Duplicate ID=' + unit.id + ' Found at (' + idiv(unit.x, 256) + ', ' + idiv(unit.y, 256) +
                ')\nUnit will be turnicated.');
            return;
        }

        const templates = g.assets;
        if (copy.server_id === 0) {
            for (const monster of templates.monster_templates) {
                if (monster[0] === copy.face && monster[1] === copy.type_id) {
                    copy.server_id = monster[2];
                    copy.view_range = monster[3];
                    break;
                }
            }
        } else if ((copy.unit_flags & 0x10) === 0 && copy.type_id < 64) {
            copy.view_range = 5;
            for (const human of templates.human_templates) {
                if (human[0] === copy.type_id && human[1] >= 100 && human[1] < 2000) {
                    copy.server_id = human[1];
                    if (human[2] === (0xaaaaaaaa | 0)) {
                        copy.view_range = human[4];
                    } else {
                        copy.view_range = Math.trunc((human[3] + human[2]) * 0.04 + 4.0);
                    }
                    copy.unit_flags = (copy.unit_flags | 0x10) >>> 0;
                    break;
                }
            }
        } else {
            copy.view_range = 5;
            for (const monster of templates.monster_templates) {
                if (monster[2] === copy.server_id) {
                    copy.view_range = monster[3];
                    break;
                }
            }
            for (const human of templates.human_templates) {
                if (human[1] === copy.server_id) {
                    copy.view_range = Math.trunc((human[2] + human[3]) * 0.04 + 4.0);
                    break;
                }
            }
        }

        this.objects_by_id.set(unit.id, copy);
    }

    // MapDataBase::AddBridge (editor: 425ab0). Returns null when the bridge does not fit.
    addBridge(tx, ty, hp, playerId, width, height, typeId) {
        if (tx < 8 || ty < 8 || ((tx + width) >>> 0) >= ((this.width - 8) >>> 0) ||
            ((ty + height) >>> 0) >= ((this.height - 8) >>> 0)) {
            return null;
        }

        let bridge;
        let actualType;
        if (width < height || typeId === 0x21) {
            bridge = new VerticalBridge(width, height);
            actualType = 0x21;
        } else {
            bridge = new HorizontalBridge(width, height);
            actualType = 0x25;
        }

        const objectId = this.findFreeId();
        bridge.init(objectId, actualType, tx * 256 + 128, ty * 256 + 128, 0, 0, 0, 0, hp);

        if (playerId > this.players.length) {
            bridge.player = this.ensureSelfPlayer();
        } else {
            bridge.player = this.players[playerId - 1];
        }

        const mapKey = this.firstFreeKey();
        this.objects_by_id.set(mapKey, bridge);
        return bridge;
    }

    // MapDataBase::UpdateOccupancyFlags (editor: 426470): the 0x4000 tile flag of every tile a
    // structure covers and of the view_range square around every unit.
    updateOccupancyFlags(markOccupied) {
        const tiles = this.tiles;
        const width = this.width;
        for (let i = 0; i < width * this.height; i++) {
            tiles[i] &= 0xbfff;
        }

        if (markOccupied === 0) {
            return;
        }

        for (const object of this.objects_by_id.values()) {
            if (object instanceof Structure) {
                const info = structureSize(object.type_id);
                const ox = idiv(object.x, 256);
                const oy = idiv(object.y, 256);
                for (let dx = 0; dx < info[0]; dx++) {
                    for (let dy = 0; dy < info[1]; dy++) {
                        tiles[(oy + dy) * width + (ox + dx)] |= 0x4000;
                    }
                }
            }
            if (object instanceof Unit) {
                const ux = idiv(object.x, 256);
                const uy = idiv(object.y, 256);
                const radius = object.view_range;
                for (let dx = -radius; dx <= radius; dx++) {
                    for (let dy = -radius; dy <= radius; dy++) {
                        const nx = ux + dx;
                        const ny = uy + dy;
                        if (nx > 0 && ny > 0 && nx < width && ny < this.height) {
                            tiles[ny * width + nx] |= 0x4000;
                        }
                    }
                }
            }
        }
    }

    // MapDataBase::FindObjectById (editor: 426690)
    findObjectById(id) {
        for (const object of this.objects_by_id.values()) {
            if (object.id === id) {
                return object;
            }
        }
        return null;
    }

    // MapDataBase::FindObjectAtTile (editor: 4269f0): keys from 0 up, the first hit wins.
    findObjectAtTile(tx, ty) {
        const worldX = tx * 256 + 129;
        const worldY = ty * 256 + 129;
        const total = this.objects_by_id.size;
        if (total === 0) {
            return 0;
        }
        let seen = 0;
        let key = 0;
        while (seen < total) {
            const object = this.lookupObject(key);
            if (object !== null) {
                seen++;
                if (object instanceof Structure) {
                    const info = structureSize(object.type_id);
                    if (worldX >= object.x && worldY >= object.y && worldX <= object.x + info[0] * 256 &&
                        worldY <= object.y + info[1] * 256) {
                        return key;
                    }
                }
                if (object instanceof Bridge) {
                    const width = object.getTileWidth();
                    const height = object.getTileHeight();
                    if (worldX >= object.x && worldY >= object.y && worldX <= object.x + width * 256 &&
                        worldY <= object.y + height * 256) {
                        return key;
                    }
                }
                if (object instanceof Unit) {
                    const size = unitTileSize(object.type_id) * 256;
                    if (worldX >= object.x && worldY >= object.y && worldX <= object.x + size &&
                        worldY <= object.y + size) {
                        return key;
                    }
                }
                if (object instanceof Backpack) {
                    if (worldX >= object.x && worldY >= object.y && worldX <= object.x + 256 &&
                        worldY <= object.y + 256) {
                        return key;
                    }
                }
            }
            key = (key + 1) & 0xffff;
        }
        return 0;
    }

    // MapDataBase::RemoveStructureAt (editor: 425e40)
    removeStructureAt(tx, ty) {
        const key = this.findObjectAtTile(tx, ty);
        if (key === 0) {
            return;
        }
        const object = this.lookupObject(key);
        if (object === null || !(object instanceof Structure)) {
            return;
        }

        for (let i = 0; i < this.effects.length; i++) {
            const effect = this.effects[i];
            if (effect.sack_ptr === null && effect.type === 4 && effect.target_id === object.id) {
                removeEffectAt(this.effects, i);
                i--;
            }
        }

        if (isInn(object.type_id)) {
            this.dropSettings(this.inns, key);
        }
        if (isShop(object.type_id)) {
            this.dropSettings(this.shops, key);
        }
        if (isPointer(object.type_id)) {
            this.dropSettings(this.pointers, key);
        }

        this.objects_by_id.delete(key);
    }

    // The RemoveAt(i); --i loops of the three removals.
    dropSettings(list, key) {
        for (let i = 0; i < list.length; i++) {
            if (list[i].struct_id === key) {
                list.splice(i, 1);
                i--;
            }
        }
    }

    // MapDataBase::RemoveUnitAt (editor: 426110)
    removeUnitAt(tx, ty) {
        const key = this.findObjectAtTile(tx, ty);
        if (key === 0) {
            return;
        }
        const unit = this.lookupObject(key);
        if (unit === null || !(unit instanceof Unit)) {
            return;
        }

        if (unit.sack_idx !== -1 && this.sacks[unit.sack_idx].owner_id === unit.id) {
            const sack = this.sacks[unit.sack_idx];
            sack.item_ids.length = 0;
            sack.item_flags.length = 0;
            for (let j = 0; j < sack.effect_indices.length; j++) {
                const effectIndex = sack.effect_indices[j];
                if (effectIndex !== 0) {
                    removeEffectAt(this.effects, effectIndex - 1);
                }
            }
            sack.effect_indices.length = 0;
            this.sacks.splice(unit.sack_idx, 1);
        }

        for (let i = 0; i < this.sacks.length; i++) {
            const owner = this.findObjectById(this.sacks[i].owner_id);
            if (owner !== null) {
                owner.sack_idx = i;
            }
        }

        for (let i = 0; i < this.effects.length; i++) {
            const effect = this.effects[i];
            if (effect.sack_ptr === null && effect.type === 8 && effect.target_id === unit.id) {
                removeEffectAt(this.effects, i);
                i--;
            }
        }

        this.objects_by_id.delete(key);
        this.updateOccupancyFlags(1);
    }

    // Count entities, tile effects, and music regions that would fall outside the playable area
    // after resizing by (deltaTop, deltaBottom, deltaLeft, deltaRight).
    countCroppedAfterResize(deltaTop, deltaBottom, deltaLeft, deltaRight) {
        const top = Math.trunc(deltaTop);
        const bottom = Math.trunc(deltaBottom);
        const left = Math.trunc(deltaLeft);
        const right = Math.trunc(deltaRight);
        const newW = this.width + left + right;
        const newH = this.height + top + bottom;
        const dxWorld = left * 256;
        const dyWorld = top * 256;
        let units = 0;
        let structures = 0;
        let backpacks = 0;
        let effects = 0;
        let music = 0;

        for (const obj of this.objects_by_id.values()) {
            if (!objectFitsInPlayable(obj, obj.x + dxWorld, obj.y + dyWorld, newW, newH)) {
                if (obj instanceof Unit) {
                    units++;
                } else if (obj instanceof Backpack) {
                    backpacks++;
                } else if (obj instanceof Structure) {
                    structures++;
                }
            }
        }
        for (const eff of this.effects) {
            if (eff.sack_ptr === null && eff.type <= 3 && (eff.x !== 0 || eff.y !== 0)) {
                const nx = eff.x + left;
                const ny = eff.y + top;
                if (nx < 8 || nx >= newW - 8 || ny < 8 || ny >= newH - 8) {
                    effects++;
                }
            }
        }
        for (const entry of this.music) {
            const nx = entry.data[0] + left;
            const ny = entry.data[1] + top;
            if (nx < 8 || nx >= newW - 8 || ny < 8 || ny >= newH - 8) {
                music++;
            }
        }
        return { units, structures, backpacks, effects, music,
            total: units + structures + backpacks + effects + music };
    }

    // Resize the map by adding (positive) or cropping (negative) rows/columns on any side.
    // Existing cells shift by (deltaLeft, deltaTop); newly added cells copy the nearest edge
    // cell (or fillTile / fillHeight when given). Entities, effects, and music regions that
    // remain inside the playable area shift with the terrain; those cropped out are removed.
    resize(deltaTop, deltaBottom, deltaLeft, deltaRight, fillTile = null, fillHeight = null) {
        const top = Math.trunc(deltaTop);
        const bottom = Math.trunc(deltaBottom);
        const left = Math.trunc(deltaLeft);
        const right = Math.trunc(deltaRight);
        if (top === 0 && bottom === 0 && left === 0 && right === 0) {
            return false;
        }
        const oldW = this.width;
        const oldH = this.height;
        const newW = oldW + left + right;
        const newH = oldH + top + bottom;
        if (newW < MIN_MAP_DIM || newH < MIN_MAP_DIM) {
            throw new RangeError('playable map size must be at least 1 x 1');
        }
        if (newW > MAX_MAP_DIM || newH > MAX_MAP_DIM) {
            throw new RangeError('map size cannot exceed ' + (MAX_MAP_DIM - 16) + ' x ' + (MAX_MAP_DIM - 16) +
                ' playable tiles');
        }

        const oldTiles = this.tiles;
        const oldHeights = this.heights;
        const oldObjects = this.objects;
        const count = newW * newH;
        const newTiles = new Uint16Array(count);
        const newHeights = new Int8Array(count);
        const newObjects = new Uint8Array(count);

        for (let ny = 0; ny < newH; ny++) {
            const oy = ny - top;
            const cy = Math.max(0, Math.min(oldH - 1, oy));
            const dstRow = ny * newW;
            const srcRow = cy * oldW;
            const insideY = oy >= 0 && oy < oldH;
            for (let nx = 0; nx < newW; nx++) {
                const ox = nx - left;
                if (insideY && ox >= 0 && ox < oldW) {
                    const srcIdx = srcRow + ox;
                    newTiles[dstRow + nx] = oldTiles[srcIdx] & 0xbfff;
                    newHeights[dstRow + nx] = oldHeights[srcIdx];
                    newObjects[dstRow + nx] = oldObjects[srcIdx];
                } else {
                    const cx = Math.max(0, Math.min(oldW - 1, ox));
                    const srcIdx = srcRow + cx;
                    newTiles[dstRow + nx] = fillTile === null ? (oldTiles[srcIdx] & 0x0fff) : (fillTile & 0x0fff);
                    newHeights[dstRow + nx] = fillHeight === null ? oldHeights[srcIdx] : fillHeight;
                    newObjects[dstRow + nx] = 0;
                }
            }
        }

        this.width = newW;
        this.height = newH;
        this.tiles = newTiles;
        this.heights = newHeights;
        this.objects = newObjects;
        this.light_map = new Uint8Array(count);
        this.dyn_light_map = new Uint8Array(count);

        const dxWorld = left * 256;
        const dyWorld = top * 256;

        // Shift entities and drop any that fall outside the new playable area.
        const toRemove = [];
        for (const [key, obj] of this.objects_by_id) {
            const nx = obj.x + dxWorld;
            const ny = obj.y + dyWorld;
            if (!objectFitsInPlayable(obj, nx, ny, newW, newH)) {
                toRemove.push([key, obj]);
            } else if (dxWorld !== 0 || dyWorld !== 0) {
                obj.x = nx;
                obj.y = ny;
                obj.draw_x += dxWorld;
                obj.draw_y += dyWorld;
                obj.dirty = 1;
            }
        }

        for (const [key, obj] of toRemove) {
            if (obj instanceof Structure) {
                for (let i = 0; i < this.effects.length; i++) {
                    const effect = this.effects[i];
                    if (effect.sack_ptr === null && effect.type === 4 && effect.target_id === obj.id) {
                        removeEffectAt(this.effects, i);
                        i--;
                    }
                }
                if (isInn(obj.type_id)) {
                    this.dropSettings(this.inns, key);
                }
                if (isShop(obj.type_id)) {
                    this.dropSettings(this.shops, key);
                }
                if (isPointer(obj.type_id)) {
                    this.dropSettings(this.pointers, key);
                }
                this.objects_by_id.delete(key);
            } else if (obj instanceof Unit || obj instanceof Backpack) {
                if (obj.sack_idx !== -1 && obj.sack_idx < this.sacks.length &&
                    this.sacks[obj.sack_idx].owner_id === obj.id) {
                    const sack = this.sacks[obj.sack_idx];
                    for (let j = 0; j < sack.effect_indices.length; j++) {
                        const effectIndex = sack.effect_indices[j];
                        if (effectIndex !== 0) {
                            removeEffectAt(this.effects, effectIndex - 1);
                        }
                    }
                    this.sacks.splice(obj.sack_idx, 1);
                    for (let i = 0; i < this.sacks.length; i++) {
                        const owner = this.findObjectById(this.sacks[i].owner_id);
                        if (owner !== null) {
                            owner.sack_idx = i;
                        }
                    }
                }
                if (obj instanceof Unit) {
                    for (let i = 0; i < this.effects.length; i++) {
                        const effect = this.effects[i];
                        if (effect.sack_ptr === null && effect.type === 8 && effect.target_id === obj.id) {
                            removeEffectAt(this.effects, i);
                            i--;
                        }
                    }
                }
                this.objects_by_id.delete(key);
            }
        }

        if (dxWorld !== 0 || dyWorld !== 0) {
            for (const sack of this.sacks) {
                if (sack.x !== 0 || sack.y !== 0) {
                    sack.x += dxWorld;
                    sack.y += dyWorld;
                }
            }
        }

        for (let i = 0; i < this.effects.length; i++) {
            const eff = this.effects[i];
            if (eff.sack_ptr !== null) {
                continue;
            }
            if (eff.x !== 0 || eff.y !== 0) {
                eff.x += left;
                eff.y += top;
            }
            if (eff.type <= 3) {
                if (eff.x < 8 || eff.x >= newW - 8 || eff.y < 8 || eff.y >= newH - 8) {
                    removeEffectAt(this.effects, i);
                    i--;
                    continue;
                }
                for (let s = 0; s < 2 && s < eff.sub_items.length; s++) {
                    const sx = Math.max(0, Math.min(newW - 1, subW0(eff.sub_items[s]) + left));
                    const sy = Math.max(0, Math.min(newH - 1, subW1(eff.sub_items[s]) + top));
                    setSubW0(eff.sub_items[s], sx);
                    setSubW1(eff.sub_items[s], sy);
                }
            }
        }

        for (let i = 0; i < this.music.length; i++) {
            const entry = this.music[i];
            entry.data[0] += left;
            entry.data[1] += top;
            if (entry.data[0] < 8 || entry.data[0] >= newW - 8 || entry.data[1] < 8 || entry.data[1] >= newH - 8) {
                this.music.splice(i, 1);
                i--;
            }
        }

        if (left !== 0 || top !== 0 || newW < oldW || newH < oldH) {
            for (const list of [this.checks, this.instances]) {
                for (const item of list) {
                    for (let p = 0; p < 10; p++) {
                        const name = fieldString(item.param_names[p]);
                        if (name === 'Const' || name === '<None>' || name === '') {
                            continue;
                        }
                        if (item.param_types[p] === 5) {
                            item.values[p] = Math.max(0, Math.min(newW - 1, item.values[p] + left));
                        } else if (item.param_types[p] === 6) {
                            item.values[p] = Math.max(0, Math.min(newH - 1, item.values[p] + top));
                        }
                    }
                }
            }
        }

        this.updateOccupancyFlags(1);
        return true;
    }

    // MapDataBase::RemoveBackpackAt (editor: 426730)
    removeBackpackAt(tx, ty) {
        const key = this.findObjectAtTile(tx, ty);
        if (key === 0) {
            return;
        }
        const backpack = this.lookupObject(key);
        if (backpack === null || !(backpack instanceof Backpack)) {
            return;
        }

        const sackIndex = backpack.sack_idx;
        const sack = this.sacks[sackIndex];
        sack.item_ids.length = 0;
        sack.item_flags.length = 0;
        for (let j = 0; j < sack.effect_indices.length; j++) {
            const effectIndex = sack.effect_indices[j];
            if (effectIndex !== 0) {
                removeEffectAt(this.effects, effectIndex - 1);
            }
        }
        sack.effect_indices.length = 0;
        this.sacks.splice(sackIndex, 1);

        for (let i = sackIndex; i < this.sacks.length; i++) {
            const owner = this.findObjectById(this.sacks[i].owner_id);
            if (owner !== null) {
                owner.sack_idx = i;
            }
        }

        this.objects_by_id.delete(key);
    }
}

// Remove an effect at `index` and update all subsequent sack back-pointers (1-based).
export function removeEffectAt(effects, index) {
    effects.splice(index, 1);
    for (let i = index; i < effects.length; i++) {
        const later = effects[i];
        if (later.sack_ptr !== null) {
            later.sack_ptr.effect_indices[later.item_idx] = i + 1;
        }
    }
}

export function cloneTriggerEntry(source) {
    const copy = newTriggerEntry();
    copy.name.set(source.name);
    copy.ints = source.ints.slice();
    return copy;
}
