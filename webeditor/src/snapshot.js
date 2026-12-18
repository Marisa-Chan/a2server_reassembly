// BuildMapSnapshot (src/editor/editor_headless_dump.cpp): the canonical A2MD v1 image of every
// behavioural field of a map. The oracle hashes this; the tests hash the same bytes.
import { ByteWriter, textLength } from './bytes.js';
import { Unit, AirUnit, Bridge, VerticalBridge, HorizontalBridge, Backpack } from './model.js';

const TAG = Object.freeze({
    STRUCTURE: 2,
    BACKPACK: 1,
    VERTICAL_BRIDGE: 3,
    HORIZONTAL_BRIDGE: 4,
    GENERIC_BRIDGE: 7,
    AIR_UNIT: 6,
    UNIT: 5,
});

// The view fields UpdateScreenCoords writes, in the order they are put.
const VIEW_FIELDS = [
    'tile_x', 'tile_y', 'grid_min_x', 'grid_min_y', 'grid_max_x', 'grid_max_y', 'visible', 'screen_x', 'screen_y',
    'center_world_x', 'center_world_y', 'screen_center_x', 'screen_center_y', 'altitude',
];

// A fixed char[] field: its length up to the NUL, then that many bytes.
function putText(writer, text, capacity) {
    const length = Math.min(textLength(text), capacity);
    writer.u32(length);
    writer.bytes(text.subarray(0, length));
}

// count elements of a plane, zero where the editor would read past a short array.
function putPlane(writer, array, count, elementSize) {
    const length = Math.min(count, array.length);
    writer.bytes(new Uint8Array(array.buffer, array.byteOffset, length * elementSize));
    if (length < count) {
        writer.bytes(new Uint8Array((count - length) * elementSize));
    }
}

// Index + 1 of the player in the map's list, 0 for no player.
function playerRef(map, player) {
    if (player === null || player === undefined) {
        return 0;
    }
    for (let i = 0; i < map.players.length; i++) {
        if (map.players[i] === player) {
            return i + 1;
        }
    }
    return 0;
}

// Index of the sack in the map's list, -1 for no sack.
function sackIndex(map, sack) {
    if (sack === null || sack === undefined) {
        return -1;
    }
    for (let i = 0; i < map.sacks.length; i++) {
        if (map.sacks[i] === sack) {
            return i;
        }
    }
    return -1;
}

function putEditorItem(writer, item) {
    if (item === null || item === undefined) {
        writer.u8(0);
        return;
    }
    writer.u8(1);
    writer.u16(item.item_id);
    writer.u16(item.count);
    writer.u8(item.flags_08);
    writer.u8(item.flags_09);
    for (let i = 0; i < 4; i++) {
        writer.u8(0);       // pad_0a, zeroed by both constructors and never written
    }
    writer.u32(item.price);
    writer.u32(item.effect1);
    writer.u32(item.effect2);
}

function putGameObject(writer, map, object, viewStateValid) {
    writer.u16(object.id);
    writer.i32(object.x);
    writer.i32(object.y);
    writer.i32(object.z);
    writer.u32(playerRef(map, object.player));
    writer.i32(object.available_spell_mask);
    writer.i32(object.spells);
    writer.i32(object.active_spell_effect_mask);
    writer.i32(object.type_id);
    // Only units ever get a face; on the others the field is never written.
    writer.i32(object instanceof Unit ? object.face : 0);
    writer.i32(object.draw_x);
    writer.i32(object.draw_y);
    writer.i32(object.walk_cycle_index);

    for (const field of VIEW_FIELDS) {
        writer.i32(viewStateValid ? object[field] : 0);
    }

    writer.i32(object.angle);
    writer.i32(object.anim_frame);
    writer.i32(object.state);
    writer.i32(object.is_blocked);
    writer.i32(object.is_selected);
    writer.i32(object.group_id);
    writer.i32(object.control_group_mask);
    writer.u8(object.action);
    writer.u8(object.action_dir);
    writer.u16(object.action_target);
    writer.i32(object.action_x);
    writer.i32(object.action_y);
    writer.i32(object.action_z);
    writer.i32(object.action_phase);
    writer.i32(object.move_accum_x);
    writer.i32(object.move_accum_y);
    writer.i32(object.action_segments);
    writer.i32(object.action_spell);
    writer.u32(object.word_array.length);
    for (const word of object.word_array) {
        writer.u16(word);
    }
    writer.i32(object.turn_angle);
    writer.u32(object.items.length);
    for (const item of object.items) {
        putEditorItem(writer, item);
    }
    writer.i32(object.sack_idx);
    putText(writer, object.unit_name, 12);
    putText(writer, object.clan_name, 12);
    writer.i16(object.hp);
    writer.i16(object.hp_regen);
    writer.i16(object.max_hp);
    writer.i16(object.scan_range);
    writer.i16(object.speed);
    writer.i16(object.carrying_weight_100g);
    writer.i32(object.dirty);
    writer.u8(object.active_spell);
}

function putUnit(writer, unit) {
    writer.u8(unit.body);
    writer.u8(unit.reaction);
    writer.u8(unit.mind);
    writer.u8(unit.spirit);
    writer.i16(unit.mana);
    writer.i16(unit.max_mana);
    writer.i16(unit.mana_regen);
    writer.u8(unit.absorb);
    writer.i16(unit.defence);
    writer.i16(unit.attack);
    writer.u8(unit.damage_min);
    writer.u8(unit.damage_spread);
    writer.u8(unit.special_stat_kind);
    writer.bytes(unit.skill_levels);
    writer.bytes(unit.magic_protect);
    writer.u8(unit.unused_133);
    writer.u8(unit.unused_134);
    writer.i16(unit.unused_135);
    writer.u8(unit.corpse_state);
    for (let i = 0; i < 12; i++) {
        putEditorItem(writer, unit.equipment[i]);
    }
    writer.u32(unit.unit_flags);
    writer.i32(unit.quest_flags);
    writer.i32(unit.server_id);
    writer.u8(unit.custom_sprites !== null ? 1 : 0);
    writer.u8(unit.custom_spritesb !== null ? 1 : 0);
    putText(writer, unit.hero_picture, 16);
    writer.i32(unit.hero_armor_material);
    writer.u16(unit.legacy_server_id);
    writer.i32(unit.view_range);
}

function putObject(writer, map, object, viewStateValid) {
    let tag = TAG.STRUCTURE;
    if (object instanceof Backpack) {
        tag = TAG.BACKPACK;
    } else if (object instanceof VerticalBridge) {
        tag = TAG.VERTICAL_BRIDGE;
    } else if (object instanceof HorizontalBridge) {
        tag = TAG.HORIZONTAL_BRIDGE;
    } else if (object instanceof Bridge) {
        tag = TAG.GENERIC_BRIDGE;
    } else if (object instanceof AirUnit) {
        tag = TAG.AIR_UNIT;
    } else if (object instanceof Unit) {
        tag = TAG.UNIT;
    }
    writer.u8(tag);
    putGameObject(writer, map, object, viewStateValid);

    if (object instanceof Bridge) {
        writer.i32(object.bridge_width);
        writer.i32(object.bridge_height);
    }
    if (object instanceof Unit) {
        putUnit(writer, object);
    }
}

function putLogicItem(writer, item) {
    putText(writer, item.name, 64);
    writer.i32(item.type_id);
    writer.i32(item.id);
    for (let i = 0; i < 10; i++) {
        writer.i32(item.values[i]);
    }
    for (let i = 0; i < 10; i++) {
        writer.i32(item.param_types[i]);
    }
    for (let i = 0; i < 10; i++) {
        putText(writer, item.param_names[i], 64);
    }
    writer.i32(item.run_once);
}

// view_state_valid: whether UpdateScreenCoords has run since the last view or map change; the
// fourteen fields it fills are written as zeros otherwise.
export function buildMapSnapshot(map, viewStateValid) {
    const writer = new ByteWriter(1 << 16);
    writer.bytes(new Uint8Array([0x41, 0x32, 0x4d, 0x44]));   // "A2MD"
    writer.u32(1);
    writer.u32(viewStateValid ? 1 : 0);
    if (map === null) {
        return writer.toUint8Array();
    }

    writer.u32(map.version);
    writer.i32(map.width);
    writer.i32(map.height);
    writer.f32(map.sun_angle);
    writer.i32(map.time_in_minutes);
    writer.i32(map.darkness);
    writer.i32(map.contrast);
    writer.u32(map.use_tiles);
    putText(writer, map.map_name, 64);
    writer.i32(map.rec_players);
    writer.i32(map.level);
    writer.i32(map.map_flags);
    writer.i32(map.id0_unk2);
    putText(writer, map.author, 512);
    writer.u32(map.next_id);
    writer.u32(map.max_group_id);
    writer.i32(map.light_dirty);
    writer.u32(playerRef(map, map.self_player));

    const count = Math.imul(map.width, map.height);
    const hasPlanes = map.tiles !== null && map.heights !== null && map.objects !== null &&
        map.light_map !== null && map.dyn_light_map !== null && count > 0;
    writer.u8(hasPlanes ? 1 : 0);
    if (hasPlanes) {
        putPlane(writer, map.tiles, count, 2);
        putPlane(writer, map.heights, count, 1);
        putPlane(writer, map.objects, count, 1);
        putPlane(writer, map.light_map, count, 1);
        putPlane(writer, map.dyn_light_map, count, 1);
    }

    writer.u32(map.players.length);
    for (const player of map.players) {
        writer.i32(player.id);
        writer.i32(player.color_idx);
        writer.i32(player.money);
        putText(writer, player.name, 32);
        writer.i32(player.flags);
        // Only the first sixteen entries exist on disk.
        writer.u32(16);
        for (let d = 0; d < 16; d++) {
            writer.u16(d < player.diplomacy.length ? player.diplomacy[d] : 0);
        }
    }

    writer.u32(map.objects_by_id.size);
    for (const key of map.sortedKeys()) {
        putObject(writer, map, map.objects_by_id.get(key), viewStateValid);
    }

    writer.u32(map.sacks.length);
    for (const sack of map.sacks) {
        writer.u32(sack.item_ids.length);
        for (const itemId of sack.item_ids) {
            writer.u32(itemId);
        }
        for (const effectIndex of sack.effect_indices) {
            writer.u32(effectIndex);
        }
        for (const itemFlag of sack.item_flags) {
            writer.u16(itemFlag);
        }
        writer.u32(sack.owner_id);
        writer.i32(sack.x);
        writer.i32(sack.y);
        writer.i32(sack.money);
    }

    writer.u32(map.effects.length);
    for (const effect of map.effects) {
        writer.u32(effect.item_idx);
        writer.i32(sackIndex(map, effect.sack_ptr));
        writer.i32(effect.x);
        writer.i32(effect.y);
        writer.u16(effect.type);
        writer.u32(effect.target_id);
        writer.u16(effect.spell_id);
        writer.u16(effect.spell_strength);
        writer.u32(effect.sub_items.length);
        for (const sub of effect.sub_items) {
            writer.bytes(sub);
        }
    }

    writer.u32(map.groups.length);
    for (const group of map.groups) {
        writer.i32(group.group_id);
        writer.i32(group.repop_time);
        writer.i32(group.flags);
        writer.i32(group.instance_id);
    }

    writer.u32(map.inns.length);
    for (const inn of map.inns) {
        writer.u32(inn.struct_id);
        writer.i32(inn.flags);
        writer.i32(inn.delivery_item_id);
    }

    writer.u32(map.shops.length);
    for (const shop of map.shops) {
        writer.u32(shop.struct_id);
        for (let k = 0; k < 20; k++) {
            writer.i32(shop.data[k]);
        }
    }

    writer.u32(map.pointers.length);
    for (const pointer of map.pointers) {
        writer.u32(pointer.struct_id);
        writer.i32(pointer.flags);
        writer.i32(pointer.instance_id);
    }

    for (let i = 0; i < 7; i++) {
        writer.i32(map.global_music[i]);
    }
    writer.u32(map.music.length);
    for (const entry of map.music) {
        for (let k = 0; k < 7; k++) {
            writer.i32(entry.data[k]);
        }
    }

    writer.u32(map.checks.length);
    for (const item of map.checks) {
        putLogicItem(writer, item);
    }
    writer.u32(map.instances.length);
    for (const item of map.instances) {
        putLogicItem(writer, item);
    }

    writer.u32(map.triggers.length);
    for (const trigger of map.triggers) {
        writer.bytes(trigger.name);
        for (let k = 0; k < 14; k++) {
            writer.i32(trigger.ints[k]);
        }
    }

    return writer.toUint8Array();
}
