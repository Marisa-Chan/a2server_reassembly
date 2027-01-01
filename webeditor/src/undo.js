// The undo history: src/editor/editor_undo.cpp (EditorUndoHistory). Every step is the
// difference between two full snapshots of the map, taken when a transaction commits: the
// cells that changed, the header and the players when they changed, the entities that were
// added, removed or changed, and the logic, sack, group, structure-settings and music lists
// when they changed. Undo and redo put back exactly what the step holds and nothing else (the
// light planes stay as last relit, and only a step that changed the header gives back the id
// counters), and they end with a full UpdateOccupancyFlags(1).
import { g } from './globals.js';
import { Player, Unit, Bridge, EditorItem, SackData, EffectData, newLogicItem, cloneTriggerEntry, newGroupData,
    newInnData, newPointerData, newShopData, newMusicData } from './model.js';

// kTileCompareMask: the 0x4000 occupancy flag is none of the history's business, so a change
// in it alone is no change, and a tile the history writes back comes without it.
const TILE_COMPARE_MASK = 0xbfff;

// ---------------------------------------------------------------------------
// Fixed char[] fields
// ---------------------------------------------------------------------------

// strncpy(dst, src, cap - 1) into a zeroed cap-byte array: the text up to its NUL (at most
// cap - 1 characters) and zeros behind it, so what a name field keeps behind its NUL is not
// part of a snapshot.
function strncpyFixed(source, cap) {
    const target = new Uint8Array(cap);
    let i = 0;
    while (i < cap - 1 && source[i] !== 0) {
        target[i] = source[i];
        i++;
    }
    return target;
}

// StrEqualFixed: strncmp over cap bytes, which stops at the first NUL of either side.
function strEqualFixed(a, b, cap) {
    for (let i = 0; i < cap; i++) {
        if (a[i] !== b[i]) {
            return false;
        }
        if (a[i] === 0) {
            return true;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Plain records
// ---------------------------------------------------------------------------

// A copy of a record of ints and int arrays (GroupData, ShopData, InnData, PointerData,
// MusicData, EffectSubItem).
function cloneRecord(source) {
    if (typeof source === 'number') {
        return source;
    }
    if (source instanceof Uint8Array) {
        return source.slice();
    }
    if (Array.isArray(source)) {
        return source.map(cloneRecord);
    }
    const copy = {};
    for (const key of Object.keys(source)) {
        copy[key] = cloneRecord(source[key]);
    }
    return copy;
}

// The memcmp of two such records.
function sameRecord(a, b) {
    if (typeof a === 'number' || typeof b === 'number') {
        return a === b;
    }
    if (a instanceof Uint8Array || b instanceof Uint8Array) {
        if (!(a instanceof Uint8Array) || !(b instanceof Uint8Array) || a.length !== b.length) {
            return false;
        }
        for (let i = 0; i < a.length; i++) {
            if (a[i] !== b[i]) {
                return false;
            }
        }
        return true;
    }
    if (Array.isArray(a) || Array.isArray(b)) {
        if (!Array.isArray(a) || !Array.isArray(b) || a.length !== b.length) {
            return false;
        }
        for (let i = 0; i < a.length; i++) {
            if (!sameRecord(a[i], b[i])) {
                return false;
            }
        }
        return true;
    }
    const keys = Object.keys(a);
    if (keys.length !== Object.keys(b).length) {
        return false;
    }
    for (const key of keys) {
        if (!sameRecord(a[key], b[key])) {
            return false;
        }
    }
    return true;
}

function cloneLogicItem(source) {
    const item = newLogicItem();
    item.name.set(source.name);
    item.type_id = source.type_id;
    item.id = source.id;
    item.values = source.values.slice();
    item.param_types = source.param_types.slice();
    item.param_names = source.param_names.map((name) => name.slice());
    item.run_once = source.run_once;
    return item;
}

// EditorItemEquals (editor_undo.cpp): the seven fields of the item record.
function editorItemEquals(a, b) {
    if (a === null || b === null) {
        return a === b;
    }
    return a.item_id === b.item_id && a.count === b.count && a.flags_08 === b.flags_08 && a.flags_09 === b.flags_09 &&
        a.price === b.price && a.effect1 === b.effect1 && a.effect2 === b.effect2;
}

// ---------------------------------------------------------------------------
// Entities
// ---------------------------------------------------------------------------

// CloneGameObject (editor_undo.cpp): the copy constructor of the object's class, then the
// word array the copy constructor leaves out.
function cloneGameObject(source) {
    if (source === null) {
        return null;
    }
    const target = source.clone();
    if (source.word_array.length > 0) {
        target.word_array = source.word_array.slice();
    }
    return target;
}

// The fields EntityEquals compares on every game object.
const ENTITY_GAME_OBJECT_FIELDS = [
    'id', 'x', 'y', 'z', 'type_id', 'face', 'angle', 'group_id', 'sack_idx', 'hp', 'max_hp', 'speed',
    'available_spell_mask', 'spells', 'active_spell_effect_mask', 'walk_cycle_index', 'anim_frame', 'state',
    'is_blocked', 'is_selected', 'control_group_mask', 'action', 'action_dir', 'action_target', 'action_x',
    'action_y', 'action_z', 'action_phase', 'move_accum_x', 'move_accum_y', 'action_segments', 'action_spell',
    'turn_angle', 'hp_regen', 'scan_range', 'carrying_weight_100g',
];

// The fields it compares on a unit.
const ENTITY_UNIT_FIELDS = [
    'body', 'reaction', 'mind', 'spirit', 'mana', 'max_mana', 'mana_regen', 'absorb', 'defence', 'attack',
    'damage_min', 'damage_spread', 'special_stat_kind', 'unused_133', 'unused_134', 'unused_135', 'corpse_state',
    'unit_flags', 'quest_flags', 'server_id', 'hero_armor_material', 'legacy_server_id', 'view_range',
];

function sameBytes(a, b) {
    if (a.length !== b.length) {
        return false;
    }
    for (let i = 0; i < a.length; i++) {
        if (a[i] !== b[i]) {
            return false;
        }
    }
    return true;
}

// EntityEquals (editor_undo.cpp): the class, the fields a snapshot keeps, the word array,
// the items, the size of a bridge and the unit fields. The fourteen fields the view derives
// (screen coordinates and the like) are not among them.
function entityEquals(a, b) {
    if (a.key !== b.key || a.player_id !== b.player_id) {
        return false;
    }
    const oa = a.obj;
    const ob = b.obj;
    if (oa === null || ob === null) {
        return oa === ob;
    }
    if (Object.getPrototypeOf(oa) !== Object.getPrototypeOf(ob)) {
        return false;
    }

    for (const field of ENTITY_GAME_OBJECT_FIELDS) {
        if (oa[field] !== ob[field]) {
            return false;
        }
    }
    if (!strEqualFixed(oa.unit_name, ob.unit_name, 12) || !strEqualFixed(oa.clan_name, ob.clan_name, 12)) {
        return false;
    }

    if (oa.word_array.length !== ob.word_array.length) {
        return false;
    }
    for (let i = 0; i < oa.word_array.length; i++) {
        if (oa.word_array[i] !== ob.word_array[i]) {
            return false;
        }
    }

    if (oa.items.length !== ob.items.length) {
        return false;
    }
    for (let i = 0; i < oa.items.length; i++) {
        if (!editorItemEquals(oa.items[i], ob.items[i])) {
            return false;
        }
    }

    if (oa instanceof Bridge) {
        if (oa.bridge_width !== ob.bridge_width || oa.bridge_height !== ob.bridge_height) {
            return false;
        }
    }

    if (oa instanceof Unit) {
        for (const field of ENTITY_UNIT_FIELDS) {
            if (oa[field] !== ob[field]) {
                return false;
            }
        }
        if (!sameBytes(oa.skill_levels, ob.skill_levels) || !sameBytes(oa.magic_protect, ob.magic_protect) ||
            !strEqualFixed(oa.hero_picture, ob.hero_picture, 16)) {
            return false;
        }
        for (let i = 0; i < 12; i++) {
            if (!editorItemEquals(oa.equipment[i], ob.equipment[i])) {
                return false;
            }
        }
    }
    return true;
}

function entitiesEquals(a, b) {
    if (a.entities.length !== b.entities.length) {
        return false;
    }
    for (let i = 0; i < a.entities.length; i++) {
        if (!entityEquals(a.entities[i], b.entities[i])) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Capture
// ---------------------------------------------------------------------------

function captureHeader(map) {
    return {
        sun_angle: map.sun_angle,
        time_in_minutes: map.time_in_minutes,
        darkness: map.darkness,
        contrast: map.contrast,
        use_tiles: map.use_tiles,
        next_id: map.next_id,
        max_group_id: map.max_group_id,
        map_name: strncpyFixed(map.map_name, 64),
        rec_players: map.rec_players,
        level: map.level,
        map_flags: map.map_flags,
        id0_unk2: map.id0_unk2,
        author: strncpyFixed(map.author, 512),
        global_music: map.global_music.slice(0, 7),
    };
}

// HeaderEquals leaves out use_tiles, next_id, max_group_id and level: they change on their
// own (a save recomputes them) and must not make a step of it.
function headerEquals(a, b) {
    if (a.sun_angle !== b.sun_angle || a.time_in_minutes !== b.time_in_minutes || a.darkness !== b.darkness ||
        a.contrast !== b.contrast || a.rec_players !== b.rec_players || a.map_flags !== b.map_flags ||
        a.id0_unk2 !== b.id0_unk2 || !strEqualFixed(a.map_name, b.map_name, 64) ||
        !strEqualFixed(a.author, b.author, 512)) {
        return false;
    }
    for (let i = 0; i < 7; i++) {
        if (a.global_music[i] !== b.global_music[i]) {
            return false;
        }
    }
    return true;
}

function capturePlayers(map) {
    return {
        players: map.players.map((source) => ({
            id: source.id,
            color_idx: source.color_idx,
            money: source.money,
            name: strncpyFixed(source.name, 32),
            flags: source.flags,
            diplomacy: source.diplomacy.slice(),
        })),
    };
}

function playersEquals(a, b) {
    if (a.players.length !== b.players.length) {
        return false;
    }
    for (let i = 0; i < a.players.length; i++) {
        const pa = a.players[i];
        const pb = b.players[i];
        if (pa.id !== pb.id || pa.color_idx !== pb.color_idx || pa.money !== pb.money || pa.flags !== pb.flags ||
            !strEqualFixed(pa.name, pb.name, 32) || !sameRecord(pa.diplomacy, pb.diplomacy)) {
            return false;
        }
    }
    return true;
}

// CaptureEntities: every object by key with its owner's id and a copy, sorted by key.
function captureEntities(map) {
    const entities = [];
    for (const [key, object] of map.objects_by_id) {
        if (object === null) {
            continue;
        }
        entities.push({
            key,
            player_id: object.player !== null ? object.player.id : -1,
            obj: cloneGameObject(object),
        });
    }
    entities.sort((a, b) => a.key - b.key);
    return { entities };
}

function captureLogic(map) {
    return {
        checks: map.checks.map(cloneLogicItem),
        instances: map.instances.map(cloneLogicItem),
        triggers: map.triggers.map(cloneTriggerEntry),
    };
}

function logicItemEquals(a, b) {
    if (!strEqualFixed(a.name, b.name, 64) || a.type_id !== b.type_id || a.id !== b.id || a.run_once !== b.run_once ||
        !sameRecord(a.values, b.values) || !sameRecord(a.param_types, b.param_types)) {
        return false;
    }
    for (let i = 0; i < 10; i++) {
        if (!strEqualFixed(a.param_names[i], b.param_names[i], 64)) {
            return false;
        }
    }
    return true;
}

function triggerEquals(a, b) {
    return strEqualFixed(a.name, b.name, 128) && sameRecord(a.ints, b.ints);
}

function logicEquals(a, b) {
    if (a.checks.length !== b.checks.length || a.instances.length !== b.instances.length ||
        a.triggers.length !== b.triggers.length) {
        return false;
    }
    for (let i = 0; i < a.checks.length; i++) {
        if (!logicItemEquals(a.checks[i], b.checks[i])) {
            return false;
        }
    }
    for (let i = 0; i < a.instances.length; i++) {
        if (!logicItemEquals(a.instances[i], b.instances[i])) {
            return false;
        }
    }
    for (let i = 0; i < a.triggers.length; i++) {
        if (!triggerEquals(a.triggers[i], b.triggers[i])) {
            return false;
        }
    }
    return true;
}

// CaptureSacksAndEffects: an effect's sack becomes the index of the sack.
function captureSacksAndEffects(map) {
    const sackToIdx = new Map();
    for (let i = 0; i < map.sacks.length; i++) {
        sackToIdx.set(map.sacks[i], i);
    }
    return {
        sacks: map.sacks.map((source) => ({
            owner_id: source.owner_id,
            x: source.x,
            y: source.y,
            money: source.money,
            item_ids: source.item_ids.slice(),
            effect_indices: source.effect_indices.slice(),
            item_flags: source.item_flags.slice(),
        })),
        effects: map.effects.map((source) => ({
            item_idx: source.item_idx,
            sack_index: source.sack_ptr !== null && sackToIdx.has(source.sack_ptr) ? sackToIdx.get(source.sack_ptr) : -1,
            x: source.x,
            y: source.y,
            type: source.type,
            target_id: source.target_id,
            spell_id: source.spell_id,
            spell_strength: source.spell_strength,
            sub_items: source.sub_items.map((sub) => sub.slice()),
        })),
    };
}

function sacksAndEffectsEquals(a, b) {
    if (a.sacks.length !== b.sacks.length || a.effects.length !== b.effects.length) {
        return false;
    }
    for (let i = 0; i < a.sacks.length; i++) {
        const sa = a.sacks[i];
        const sb = b.sacks[i];
        if (sa.owner_id !== sb.owner_id || sa.x !== sb.x || sa.y !== sb.y || sa.money !== sb.money ||
            !sameRecord(sa.item_ids, sb.item_ids) || !sameRecord(sa.effect_indices, sb.effect_indices) ||
            !sameRecord(sa.item_flags, sb.item_flags)) {
            return false;
        }
    }
    for (let i = 0; i < a.effects.length; i++) {
        const ea = a.effects[i];
        const eb = b.effects[i];
        if (ea.item_idx !== eb.item_idx || ea.sack_index !== eb.sack_index || ea.x !== eb.x || ea.y !== eb.y ||
            ea.type !== eb.type || ea.target_id !== eb.target_id || ea.spell_id !== eb.spell_id ||
            ea.spell_strength !== eb.spell_strength || ea.sub_items.length !== eb.sub_items.length) {
            return false;
        }
        for (let j = 0; j < ea.sub_items.length; j++) {
            if (!sameBytes(ea.sub_items[j], eb.sub_items[j])) {
                return false;
            }
        }
    }
    return true;
}

function captureGroups(map) {
    return { groups: map.groups.map(cloneRecord) };
}

function groupsEquals(a, b) {
    return a.groups.length === b.groups.length && a.groups.every((group, i) => sameRecord(group, b.groups[i]));
}

function captureStructData(map) {
    return {
        shops: map.shops.map(cloneRecord),
        inns: map.inns.map(cloneRecord),
        pointers: map.pointers.map(cloneRecord),
    };
}

function structDataEquals(a, b) {
    return a.shops.length === b.shops.length && a.inns.length === b.inns.length && a.pointers.length === b.pointers.length &&
        a.shops.every((shop, i) => sameRecord(shop, b.shops[i])) &&
        a.inns.every((inn, i) => sameRecord(inn, b.inns[i])) &&
        a.pointers.every((pointer, i) => sameRecord(pointer, b.pointers[i]));
}

function captureMusic(map) {
    return { music: map.music.map(cloneRecord) };
}

function musicEquals(a, b) {
    return a.music.length === b.music.length && a.music.every((entry, i) => sameRecord(entry, b.music[i]));
}

// CaptureFullSnapshot (editor_undo.cpp): the three planes and everything above them.
function captureFullSnapshot(map) {
    const snapshot = emptySnapshot();
    if (map === null || map.tiles === null || map.heights === null || map.objects === null) {
        return snapshot;
    }
    const count = map.width * map.height;
    snapshot.width = map.width;
    snapshot.height = map.height;
    snapshot.tiles = new Uint16Array(count);
    for (let i = 0; i < count; i++) {
        snapshot.tiles[i] = map.tiles[i] & TILE_COMPARE_MASK;
    }
    snapshot.heights = map.heights.slice();
    snapshot.objects = map.objects.slice();
    snapshot.header = captureHeader(map);
    snapshot.players = capturePlayers(map);
    snapshot.entities = captureEntities(map);
    snapshot.logic = captureLogic(map);
    snapshot.sacks_effects = captureSacksAndEffects(map);
    snapshot.groups = captureGroups(map);
    snapshot.struct_data = captureStructData(map);
    snapshot.music = captureMusic(map);
    return snapshot;
}

// Assigning a MapFullSnapshot in C++: the three planes are copied, the sections behind shared
// pointers are shared (and never written through).
function copySnapshot(snapshot) {
    return { ...snapshot, tiles: snapshot.tiles.slice(), heights: snapshot.heights.slice(),
        objects: snapshot.objects.slice() };
}

// MapFullSnapshot(): nothing in it; its lists are never read before Init puts some there.
function emptySnapshot() {
    return { width: 0, height: 0, tiles: null, heights: null, objects: null, header: null, players: null,
        entities: { entities: [] }, logic: null, sacks_effects: null, groups: null, struct_data: null, music: null };
}

function fullSnapshotsEqual(a, b) {
    if (a.width !== b.width || a.height !== b.height) {
        return false;
    }
    if (!sameBytes(a.tiles, b.tiles) || !sameBytes(a.heights, b.heights) || !sameBytes(a.objects, b.objects)) {
        return false;
    }
    // The shared pointers of the C++: the same snapshot object on both sides is equal.
    if (a.header !== b.header && !headerEquals(a.header, b.header)) {
        return false;
    }
    if (a.players !== b.players && !playersEquals(a.players, b.players)) {
        return false;
    }
    if (a.entities !== b.entities && !entitiesEquals(a.entities, b.entities)) {
        return false;
    }
    if (a.logic !== b.logic && !logicEquals(a.logic, b.logic)) {
        return false;
    }
    if (a.sacks_effects !== b.sacks_effects && !sacksAndEffectsEquals(a.sacks_effects, b.sacks_effects)) {
        return false;
    }
    if (a.groups !== b.groups && !groupsEquals(a.groups, b.groups)) {
        return false;
    }
    if (a.struct_data !== b.struct_data && !structDataEquals(a.struct_data, b.struct_data)) {
        return false;
    }
    if (a.music !== b.music && !musicEquals(a.music, b.music)) {
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Restore
// ---------------------------------------------------------------------------

// FindPlayerById (editor_undo.cpp): the player with that id, else the first one, and nobody
// on a map without players.
function findPlayerById(map, playerId) {
    if (map.players.length === 0) {
        return null;
    }
    for (const player of map.players) {
        if (player.id === playerId) {
            return player;
        }
    }
    return map.players[0];
}

function restoreHeader(map, h) {
    map.sun_angle = h.sun_angle;
    map.time_in_minutes = h.time_in_minutes;
    map.darkness = h.darkness;
    map.contrast = h.contrast;
    map.use_tiles = h.use_tiles;
    map.next_id = h.next_id;
    map.max_group_id = h.max_group_id;
    map.map_name.set(h.map_name);
    map.rec_players = h.rec_players;
    map.level = h.level;
    map.map_flags = h.map_flags;
    map.id0_unk2 = h.id0_unk2;
    map.author.set(h.author);
    map.global_music = h.global_music.slice();
}

// RestorePlayers (editor_undo.cpp): the players are rebuilt in place from the snapshot (keeping
// the array reference held by the placement bars), and every object's and placement template's
// owner becomes the new player of the old one's id.
function restorePlayers(map, ps) {
    const oldPtrToId = new Map();
    for (const player of map.players) {
        oldPtrToId.set(player, player.id);
    }

    let unitTmplPid = -1;
    let remapUnitTmpl = false;
    if (g.currentUnitTemplate !== null && g.currentUnitTemplate.player !== null &&
        oldPtrToId.has(g.currentUnitTemplate.player)) {
        unitTmplPid = oldPtrToId.get(g.currentUnitTemplate.player);
        remapUnitTmpl = true;
    }

    let structTmplPid = -1;
    let remapStructTmpl = false;
    if (g.currentStructTemplate !== null && g.currentStructTemplate.player !== null &&
        oldPtrToId.has(g.currentStructTemplate.player)) {
        structTmplPid = oldPtrToId.get(g.currentStructTemplate.player);
        remapStructTmpl = true;
    }

    const objPlayerIds = [];
    for (const object of map.objects_by_id.values()) {
        if (object !== null && object.player !== null) {
            objPlayerIds.push([object, oldPtrToId.has(object.player) ? oldPtrToId.get(object.player) : -1]);
        }
    }

    map.players.length = 0;
    map.self_player = null;

    for (const src of ps.players) {
        const player = new Player();
        player.id = src.id;
        player.color_idx = src.color_idx;
        player.money = src.money;
        player.flags = src.flags;
        player.name.set(src.name);
        player.diplomacy = src.diplomacy.slice();
        map.players.push(player);
    }

    if (map.players.length > 0) {
        map.self_player = map.players[0];
        if (map.light_dirty > map.players.length) {
            map.light_dirty = map.players.length;
        }
    }

    for (const [object, playerId] of objPlayerIds) {
        object.player = findPlayerById(map, playerId);
    }
    if (remapUnitTmpl && g.currentUnitTemplate !== null) {
        g.currentUnitTemplate.player = findPlayerById(map, unitTmplPid);
    }
    if (remapStructTmpl && g.currentStructTemplate !== null) {
        g.currentStructTemplate.player = findPlayerById(map, structTmplPid);
    }
}

// RestoreEntity (editor_undo.cpp): whatever is under the key goes, and the snapshot's object
// comes in its place as a fresh copy, which makes it the newest association of its bucket.
function restoreEntity(map, key, target) {
    if (map.objects_by_id.has(key)) {
        map.objects_by_id.delete(key);
    }
    if (target !== null && target !== undefined && target.obj !== null) {
        const cloned = cloneGameObject(target.obj);
        cloned.player = target.player_id >= 0 ? findPlayerById(map, target.player_id) : null;
        map.objects_by_id.set(key, cloned);
    }
}

// In place: the lists stay the arrays they are, as the CLists stay where they are in the
// editor — the bars and the Trigger Manager hold them (checks_ptr, instances_ptr).
function restoreLogic(map, ls) {
    for (const [name, clone] of [['checks', cloneLogicItem], ['instances', cloneLogicItem], ['triggers', cloneTriggerEntry]]) {
        map[name].length = 0;
        for (const item of ls[name]) {
            map[name].push(clone(item));
        }
    }
}

function restoreSacksAndEffects(map, se) {
    map.sacks = se.sacks.map((src) => {
        const dst = new SackData();
        dst.owner_id = src.owner_id;
        dst.x = src.x;
        dst.y = src.y;
        dst.money = src.money;
        dst.item_ids = src.item_ids.slice();
        dst.effect_indices = src.effect_indices.slice();
        dst.item_flags = src.item_flags.slice();
        return dst;
    });

    map.effects = se.effects.map((src) => {
        const dst = new EffectData();
        dst.item_idx = src.item_idx;
        dst.sack_ptr = src.sack_index >= 0 && src.sack_index < map.sacks.length ? map.sacks[src.sack_index] : null;
        dst.x = src.x;
        dst.y = src.y;
        dst.type = src.type;
        dst.target_id = src.target_id;
        dst.spell_id = src.spell_id;
        dst.spell_strength = src.spell_strength;
        dst.sub_items = src.sub_items.map((sub) => sub.slice());
        return dst;
    });
}

// In place: keep the array reference held by UnitBar.groups_ptr.
function restoreGroups(map, gs) {
    map.groups.length = 0;
    for (const group of gs.groups) {
        map.groups.push(Object.assign(newGroupData(), cloneRecord(group)));
    }
}

function restoreStructData(map, sd) {
    map.shops = sd.shops.map((shop) => Object.assign(newShopData(), cloneRecord(shop)));
    map.inns = sd.inns.map((inn) => Object.assign(newInnData(), cloneRecord(inn)));
    map.pointers = sd.pointers.map((pointer) => Object.assign(newPointerData(), cloneRecord(pointer)));
}

function restoreMusic(map, ms) {
    map.music = ms.music.map((entry) => Object.assign(newMusicData(), cloneRecord(entry)));
}

// Restore every field and plane from a full snapshot (used when undoing/redoing a map resize).
function restoreFullSnapshot(map, snap) {
    const count = snap.width * snap.height;
    map.width = snap.width;
    map.height = snap.height;
    map.tiles = snap.tiles.slice();
    map.heights = snap.heights.slice();
    map.objects = snap.objects.slice();
    map.light_map = new Uint8Array(count);
    map.dyn_light_map = new Uint8Array(count);
    restoreHeader(map, snap.header);
    restorePlayers(map, snap.players);
    map.objects_by_id.clear();
    for (const entry of snap.entities.entities) {
        restoreEntity(map, entry.key, entry);
    }
    restoreLogic(map, snap.logic);
    restoreSacksAndEffects(map, snap.sacks_effects);
    restoreGroups(map, snap.groups);
    restoreStructData(map, snap.struct_data);
    restoreMusic(map, snap.music);
    map.updateOccupancyFlags(1);
}

// ---------------------------------------------------------------------------
// The entity diff
// ---------------------------------------------------------------------------

// DiffEntities (editor_undo.cpp): a merge of the two sorted lists into one change per key
// that was added, removed or changed.
function diffEntities(before, after) {
    const changes = [];
    let i = 0;
    let j = 0;
    while (i < before.entities.length || j < after.entities.length) {
        if (j >= after.entities.length || (i < before.entities.length && before.entities[i].key < after.entities[j].key)) {
            changes.push({ key: before.entities[i].key, before: before.entities[i], after: null });
            i++;
        } else if (i >= before.entities.length || after.entities[j].key < before.entities[i].key) {
            changes.push({ key: after.entities[j].key, before: null, after: after.entities[j] });
            j++;
        } else {
            if (!entityEquals(before.entities[i], after.entities[j])) {
                changes.push({ key: before.entities[i].key, before: before.entities[i], after: after.entities[j] });
            }
            i++;
            j++;
        }
    }
    return changes;
}

// ApplyEntityChangesToSnapshot (editor_undo.cpp): the history's own list after a step was
// applied to it.
function applyEntityChangesToSnapshot(base, changes, isRedo) {
    const out = [];
    let bi = 0;
    let ci = 0;
    while (bi < base.entities.length || ci < changes.length) {
        if (ci >= changes.length || (bi < base.entities.length && base.entities[bi].key < changes[ci].key)) {
            out.push(base.entities[bi]);
            bi++;
        } else if (bi >= base.entities.length || changes[ci].key < base.entities[bi].key) {
            const target = isRedo ? changes[ci].after : changes[ci].before;
            if (target !== null) {
                out.push(target);
            }
            ci++;
        } else {
            const target = isRedo ? changes[ci].after : changes[ci].before;
            if (target !== null) {
                out.push(target);
            }
            bi++;
            ci++;
        }
    }
    return { entities: out };
}

// ---------------------------------------------------------------------------
// EditorUndoHistory
// ---------------------------------------------------------------------------

export class EditorUndoHistory {
    constructor() {
        this.clear();
    }

    clear() {
        this.initialized = false;
        this.transaction_active = false;
        this.current_revision = 0;
        this.saved_revision = 0;
        this.next_revision = 1;
        this.undo_stack = [];
        this.redo_stack = [];
        this.current = emptySnapshot();
        this.saved = emptySnapshot();
    }

    // Init (editor_undo.cpp): the map as it is now is the state everything is measured from,
    // and the saved one.
    init(map) {
        this.clear();
        if (map === null || map.tiles === null) {
            return;
        }
        this.current = captureFullSnapshot(map);
        this.saved = copySnapshot(this.current);
        this.initialized = true;
    }

    // BeginTransaction: a transaction inside a transaction commits the outer one first.
    beginTransaction(map) {
        if (map === null || map.tiles === null) {
            return;
        }
        if (!this.initialized) {
            this.init(map);
        } else if (this.transaction_active) {
            this.commitTransaction(map);
        }
        this.transaction_active = true;
    }

    // CommitTransaction (editor_undo.cpp): what changed since the last commit becomes one
    // step on the undo stack and clears the redo stack. Returns false when nothing changed;
    // such a transaction leaves no step.
    commitTransaction(map) {
        if (!this.initialized || map === null || map.tiles === null) {
            this.transaction_active = false;
            return false;
        }
        this.transaction_active = false;

        const count = map.width * map.height;
        if (map.width !== this.current.width || map.height !== this.current.height) {
            const after = captureFullSnapshot(map);
            const step = {
                full_before: copySnapshot(this.current),
                full_after: copySnapshot(after),
                before_rev: this.current_revision,
                after_rev: this.next_revision++,
            };
            this.current = after;
            this.current_revision = step.after_rev;
            this.undo_stack.push(step);
            this.redo_stack = [];
            return true;
        }

        const step = { tile_changes: [], height_changes: [], object_changes: [], before_header: null, after_header: null,
            before_players: null, after_players: null, entity_changes: [], before_logic: null, after_logic: null,
            before_sacks_effects: null, after_sacks_effects: null, before_groups: null, after_groups: null,
            before_struct_data: null, after_struct_data: null, before_music: null, after_music: null,
            before_rev: 0, after_rev: 0 };
        for (let i = 0; i < count; i++) {
            const curTile = map.tiles[i] & TILE_COMPARE_MASK;
            if (curTile !== this.current.tiles[i]) {
                step.tile_changes.push({ index: i, before: this.current.tiles[i], after: curTile });
            }
            if (map.heights[i] !== this.current.heights[i]) {
                step.height_changes.push({ index: i, before: this.current.heights[i], after: map.heights[i] });
            }
            if (map.objects[i] !== this.current.objects[i]) {
                step.object_changes.push({ index: i, before: this.current.objects[i], after: map.objects[i] });
            }
        }

        const newHeader = captureHeader(map);
        if (!headerEquals(this.current.header, newHeader)) {
            step.before_header = this.current.header;
            step.after_header = newHeader;
        }

        const newPlayers = capturePlayers(map);
        if (!playersEquals(this.current.players, newPlayers)) {
            step.before_players = this.current.players;
            step.after_players = newPlayers;
        }

        const newEntities = captureEntities(map);
        step.entity_changes = diffEntities(this.current.entities, newEntities);

        const newLogic = captureLogic(map);
        if (!logicEquals(this.current.logic, newLogic)) {
            step.before_logic = this.current.logic;
            step.after_logic = newLogic;
        }

        const newSe = captureSacksAndEffects(map);
        if (!sacksAndEffectsEquals(this.current.sacks_effects, newSe)) {
            step.before_sacks_effects = this.current.sacks_effects;
            step.after_sacks_effects = newSe;
        }

        const newGroups = captureGroups(map);
        if (!groupsEquals(this.current.groups, newGroups)) {
            step.before_groups = this.current.groups;
            step.after_groups = newGroups;
        }

        const newSd = captureStructData(map);
        if (!structDataEquals(this.current.struct_data, newSd)) {
            step.before_struct_data = this.current.struct_data;
            step.after_struct_data = newSd;
        }

        const newMusic = captureMusic(map);
        if (!musicEquals(this.current.music, newMusic)) {
            step.before_music = this.current.music;
            step.after_music = newMusic;
        }

        const anyChange = step.tile_changes.length !== 0 || step.height_changes.length !== 0 ||
            step.object_changes.length !== 0 || step.after_header !== null || step.after_players !== null ||
            step.entity_changes.length !== 0 || step.after_logic !== null || step.after_sacks_effects !== null ||
            step.after_groups !== null || step.after_struct_data !== null || step.after_music !== null;
        if (!anyChange) {
            return false;
        }

        for (const change of step.tile_changes) {
            this.current.tiles[change.index] = change.after;
        }
        for (const change of step.height_changes) {
            this.current.heights[change.index] = change.after;
        }
        for (const change of step.object_changes) {
            this.current.objects[change.index] = change.after;
        }
        if (step.after_header !== null) {
            this.current.header = step.after_header;
        }
        if (step.after_players !== null) {
            this.current.players = step.after_players;
        }
        if (step.entity_changes.length !== 0) {
            this.current.entities = newEntities;
        }
        if (step.after_logic !== null) {
            this.current.logic = step.after_logic;
        }
        if (step.after_sacks_effects !== null) {
            this.current.sacks_effects = step.after_sacks_effects;
        }
        if (step.after_groups !== null) {
            this.current.groups = step.after_groups;
        }
        if (step.after_struct_data !== null) {
            this.current.struct_data = step.after_struct_data;
        }
        if (step.after_music !== null) {
            this.current.music = step.after_music;
        }

        step.before_rev = this.current_revision;
        step.after_rev = this.next_revision++;
        this.current_revision = step.after_rev;

        this.undo_stack.push(step);
        this.redo_stack = [];
        return true;
    }

    // CancelTransaction (editor_undo.cpp): the map goes back to the last commit, section by
    // section, each one only when it differs; then the occupancy flags are computed again.
    cancelTransaction(map) {
        this.transaction_active = false;
        if (!this.initialized || map === null || map.tiles === null) {
            return;
        }
        if (map.width !== this.current.width || map.height !== this.current.height) {
            restoreFullSnapshot(map, this.current);
            return;
        }

        const count = map.width * map.height;
        for (let i = 0; i < count; i++) {
            if ((map.tiles[i] & TILE_COMPARE_MASK) !== this.current.tiles[i]) {
                map.tiles[i] = this.current.tiles[i];
            }
        }
        map.heights.set(this.current.heights);
        map.objects.set(this.current.objects);

        if (!headerEquals(this.current.header, captureHeader(map))) {
            restoreHeader(map, this.current.header);
        }

        if (!playersEquals(this.current.players, capturePlayers(map))) {
            restorePlayers(map, this.current.players);
        }

        const entityDiffs = diffEntities(this.current.entities, captureEntities(map));
        for (const diff of entityDiffs) {
            restoreEntity(map, diff.key, diff.before);
        }

        if (!logicEquals(this.current.logic, captureLogic(map))) {
            restoreLogic(map, this.current.logic);
        }

        if (!sacksAndEffectsEquals(this.current.sacks_effects, captureSacksAndEffects(map))) {
            restoreSacksAndEffects(map, this.current.sacks_effects);
        }

        if (!groupsEquals(this.current.groups, captureGroups(map))) {
            restoreGroups(map, this.current.groups);
        }

        if (!structDataEquals(this.current.struct_data, captureStructData(map))) {
            restoreStructData(map, this.current.struct_data);
        }

        if (!musicEquals(this.current.music, captureMusic(map))) {
            restoreMusic(map, this.current.music);
        }

        map.updateOccupancyFlags(1);
    }

    // MarkSaved (editor_undo.cpp): after a save the saved map is captured whole (the save
    // changed it), and it is the state the modified flag is measured from.
    markSaved(map) {
        if (map === null || map.tiles === null) {
            return;
        }
        this.transaction_active = false;
        if (!this.initialized) {
            this.init(map);
            return;
        }
        this.current = captureFullSnapshot(map);
        this.saved = copySnapshot(this.current);
        this.saved_revision = this.current_revision;
    }

    canUndo() {
        return this.initialized && this.undo_stack.length !== 0;
    }

    canRedo() {
        return this.initialized && this.redo_stack.length !== 0;
    }

    // ApplyStep (editor_undo.cpp): the cells of the step, the header, the players, every
    // entity of the step and the lists the step holds; the history's own snapshot follows.
    // The light planes are not touched.
    applyStep(map, step, isRedo) {
        if (step.full_before !== undefined) {
            const target = isRedo ? step.full_after : step.full_before;
            restoreFullSnapshot(map, target);
            this.current = copySnapshot(target);
            this.current_revision = isRedo ? step.after_rev : step.before_rev;
            return;
        }
        for (const change of step.tile_changes) {
            const val = isRedo ? change.after : change.before;
            map.tiles[change.index] = val;
            this.current.tiles[change.index] = val;
        }
        for (const change of step.height_changes) {
            const val = isRedo ? change.after : change.before;
            map.heights[change.index] = val;
            this.current.heights[change.index] = val;
        }
        for (const change of step.object_changes) {
            const val = isRedo ? change.after : change.before;
            map.objects[change.index] = val;
            this.current.objects[change.index] = val;
        }

        const hdr = isRedo ? step.after_header : step.before_header;
        if (hdr !== null) {
            restoreHeader(map, hdr);
            this.current.header = hdr;
        }

        const pl = isRedo ? step.after_players : step.before_players;
        if (pl !== null) {
            restorePlayers(map, pl);
            this.current.players = pl;
        }

        if (step.entity_changes.length !== 0) {
            for (const change of step.entity_changes) {
                const target = isRedo ? change.after : change.before;
                restoreEntity(map, change.key, target);
            }
            this.current.entities = applyEntityChangesToSnapshot(this.current.entities, step.entity_changes, isRedo);
        }

        const lg = isRedo ? step.after_logic : step.before_logic;
        if (lg !== null) {
            restoreLogic(map, lg);
            this.current.logic = lg;
        }

        const se = isRedo ? step.after_sacks_effects : step.before_sacks_effects;
        if (se !== null) {
            restoreSacksAndEffects(map, se);
            this.current.sacks_effects = se;
        }

        const gr = isRedo ? step.after_groups : step.before_groups;
        if (gr !== null) {
            restoreGroups(map, gr);
            this.current.groups = gr;
        }

        const sd = isRedo ? step.after_struct_data : step.before_struct_data;
        if (sd !== null) {
            restoreStructData(map, sd);
            this.current.struct_data = sd;
        }

        const ms = isRedo ? step.after_music : step.before_music;
        if (ms !== null) {
            restoreMusic(map, ms);
            this.current.music = ms;
        }

        map.updateOccupancyFlags(1);
        this.current_revision = isRedo ? step.after_rev : step.before_rev;
    }

    // Undo / Redo (editor_undo.cpp): a transaction still open is committed first.
    undo(map) {
        if (!this.initialized || map === null || map.tiles === null) {
            return false;
        }
        if (this.transaction_active) {
            this.commitTransaction(map);
        }
        if (this.undo_stack.length === 0) {
            return false;
        }

        const step = this.undo_stack.pop();
        this.applyStep(map, step, false);
        this.redo_stack.push(step);
        return true;
    }

    redo(map) {
        if (!this.initialized || map === null || map.tiles === null) {
            return false;
        }
        if (this.transaction_active) {
            this.commitTransaction(map);
        }
        if (this.redo_stack.length === 0) {
            return false;
        }

        const step = this.redo_stack.pop();
        this.applyStep(map, step, true);
        this.undo_stack.push(step);
        return true;
    }

    // IsModified (editor_undo.cpp): a revision other than the saved one, and a map that
    // really differs from the saved snapshot.
    isModified() {
        if (!this.initialized) {
            return false;
        }
        if (this.current_revision === this.saved_revision) {
            return false;
        }
        return !fullSnapshotsEqual(this.current, this.saved);
    }

    isInitialized() {
        return this.initialized;
    }

    hasActiveTransaction() {
        return this.transaction_active;
    }

    // The heights of the last commit, for the height drag: every mouse move starts from them.
    getPendingHeights() {
        if (!this.initialized || this.current.heights === null || this.current.heights.length === 0) {
            return null;
        }
        return this.current.heights;
    }
}
