// The two .alm writers: MapDataBase::SaveMapSimple (editor: 428070) and SaveMap (editor: 4283c0).
// Both work on the map in place exactly as the editor does: the border strip of the tile plane
// is copied from the last tile, the 0x4000 flags are cleared, and the full save prunes.
import { ByteWriter, idiv } from './bytes.js';
import { fieldString } from './text.js';
import { Unit, Structure, Bridge, Backpack } from './model.js';
import { g, isInn, isPointer, isShop } from './globals.js';

// The editor dereferences the player of an object without a check; a missing player is a crash
// there and an exception here.
function playerOf(object) {
    if (object.player === null || object.player === undefined) {
        throw new Error('crash: object ' + object.id + ' has no player');
    }
    return object.player;
}

// fwrite(plane, count, element_size, f) for a plane that may be shorter than count, where the
// editor would read past its end.
function writePlane(writer, array, count, elementSize) {
    if (array.length >= count) {
        writer.bytes(new Uint8Array(array.buffer, array.byteOffset, count * elementSize));
        return;
    }
    writer.bytes(new Uint8Array(array.buffer, array.byteOffset, array.length * elementSize));
    writer.bytes(new Uint8Array((count - array.length) * elementSize));
}

// The file header, the border strip of the tile plane, the strip of the 0x4000 flag, and block
// 0 up to and including use_tiles.
function writeFileHead(writer, map, blockCount, count) {
    writer.bytes(new Uint8Array([0x4d, 0x37, 0x52, 0]));   // "M7R\0"
    writer.u32(0x14);
    writer.u32((count * 4 + 0x48) >>> 0);
    writer.u32(blockCount);
    writer.u32(0x640);

    const borderCount = Math.imul(map.width, 8) >>> 0;
    for (let i = 0; i < borderCount; i++) {
        map.tiles[i] = map.tiles[count - 1];
    }

    map.updateOccupancyFlags(0);

    // The map's version is the block version of every block.
    writer.u32(map.version);
    writer.u32(0x14);
    writer.u32(0x284);
    writer.u32(0);
    writer.u32(0);

    writer.i32(map.width);
    writer.i32(map.height);
    writer.f32(map.sun_angle);
    writer.i32(map.time_in_minutes);
    writer.i32(map.darkness);
    writer.i32(map.contrast);

    for (let i = 0; i < count; i++) {
        map.tiles[i] &= 0x23ff;
        map.use_tiles = (map.use_tiles | (1 << ((map.tiles[i] & 0x3c0) >> 6))) >>> 0;
    }
    if (map.use_tiles > 0xff) {
        map.use_tiles |= 0xf00;
    }
    if (map.use_tiles > 0x1fff) {
        map.messages.push('Incorrect UseTiles DETECTED, 0x1fff Writed.!');
        map.use_tiles = 0x1fff;
    }
    writer.u32(map.use_tiles);
}

function writeBlockHeader(writer, map, dataSize, blockType) {
    writer.u32(map.version);
    writer.u32(0x14);
    writer.u32(dataSize >>> 0);
    writer.u32(blockType);
    writer.u32(0);
}

// Blocks 1, 2 and 3: the tiles, the heights and the objects.
function writePlanes(writer, map, count) {
    writeBlockHeader(writer, map, count * 2, 1);
    writePlane(writer, map.tiles, count, 2);
    writeBlockHeader(writer, map, count, 2);
    writePlane(writer, map.heights, count, 1);
    writeBlockHeader(writer, map, count, 3);
    writePlane(writer, map.objects, count, 1);
}

// What the key walks of the saver see: the objects under keys 1 and up, by key.
function objectsByKey(map) {
    const objects = [];
    for (const key of map.sortedKeys()) {
        if (key >= 1) {
            objects.push(map.objects_by_id.get(key));
        }
    }
    return objects;
}

// The last character of a template name, as the byte the editor sees.
function lastCharacter(name) {
    return name.length === 0 ? 0 : name.charCodeAt(name.length - 1);
}

// MapDataBase::SaveMapSimple (editor: 428070): header and the three planes, nothing else.
export function saveMapSimple(map) {
    const writer = new ByteWriter();
    const count = Math.imul(map.width, map.height) >>> 0;
    writeFileHead(writer, map, 4, count);

    for (let i = 0; i < 6; i++) {
        writer.i32(0);
    }
    writer.bytes(map.map_name);
    writer.i32(map.rec_players);
    writer.i32(map.level);
    writer.i32(map.map_flags);
    writer.i32(map.id0_unk2);
    writer.bytes(map.author);

    writePlanes(writer, map, count);
    return writer.toUint8Array();
}

// MapDataBase::SaveMap (editor: 4283c0)
export function saveMap(map) {
    const writer = new ByteWriter();
    const count = Math.imul(map.width, map.height) >>> 0;
    const hasObjects = map.objects_by_id.size !== 0;
    writeFileHead(writer, map, hasObjects ? 13 : 11, count);

    const numPlayers = map.players.length;
    writer.i32(numPlayers);

    let numStructures = 0;
    let numUnits = 0;
    const seenGroups = [];
    const seenGroupPlayers = [];
    map.level = 1;

    const objects = objectsByKey(map);
    let unitLvl = 1;
    for (const obj of objects) {
        if (obj instanceof Structure) {
            numStructures++;
        }
        if (obj instanceof Unit) {
            // A group must belong to one player: the first unit of a group sets the owner.
            let foundGroup = false;
            for (let gi = 0; gi < seenGroups.length; gi++) {
                if (seenGroups[gi] === obj.group_id) {
                    if (seenGroupPlayers[gi] !== obj.player) {
                        map.messages.push('WARNING!\nUnit ID=' + obj.id + ' in group #' + obj.group_id +
                            ' have incorrect player\n("' + fieldString(playerOf(obj).name) + '" instead of "' +
                            fieldString(seenGroupPlayers[gi].name) + '")');
                    }
                    foundGroup = true;
                    break;
                }
            }
            if (!foundGroup) {
                seenGroups.push(obj.group_id);
                seenGroupPlayers.push(obj.player);
            }

            numUnits++;
            // The level of the map is the level of its player-one units, taken from their
            // templates: the last character of a monster's name, the best skill of a human's.
            if (playerOf(obj).diplomacy[0] === 1) {
                if ((obj.unit_flags & 0x10) === 0) {
                    for (const monster of g.assets.monster_templates) {
                        if (monster[2] === obj.server_id) {
                            const ch = lastCharacter(monster[4]);
                            unitLvl = (ch < 0x31 || ch > 0x35) ? 1 : ch - 0x30;
                        }
                    }
                } else {
                    for (const human of g.assets.human_templates) {
                        if (human[1] === obj.server_id) {
                            const skills = human[5];
                            let maxSkill = skills[0];
                            for (let s = 1; s < 5; s++) {
                                if (skills[s] > maxSkill) {
                                    maxSkill = skills[s];
                                }
                            }
                            unitLvl = idiv(maxSkill, 20);
                        }
                    }
                }
                if (unitLvl > map.level) {
                    map.level = unitLvl;
                }
            }
        }
    }

    writer.i32(numStructures);
    writer.i32(numUnits);
    writer.i32(map.triggers.length + map.checks.length + map.instances.length);
    writer.i32(map.sacks.length);

    // Groups no unit mentions are dropped. The editor does not step back over the element that
    // took the removed one's place, so of two unused groups in a row the second survives.
    for (let i = 0; i < map.groups.length; i++) {
        let inUse = false;
        for (let gi = 0; gi < seenGroups.length; gi++) {
            if (seenGroups[gi] === map.groups[i].group_id) {
                inUse = true;
                break;
            }
        }
        if (!inUse) {
            map.groups.splice(i, 1);
        }
    }
    const numGroups = map.groups.length;

    // Settings of buildings that are gone or are no longer that kind of building are dropped.
    pruneSettings(map, map.inns, isInn);
    const numInns = map.inns.length;
    pruneSettings(map, map.shops, isShop);
    const numShops = map.shops.length;
    pruneSettings(map, map.pointers, isPointer);
    const numPointers = map.pointers.length;

    writer.i32(numGroups);
    writer.i32(numInns);
    writer.i32(numShops);
    writer.i32(numPointers);
    writer.i32(map.music.length);

    writer.bytes(map.map_name);
    writer.i32(map.rec_players);
    if (map.level > 1) {
        map.level--;
    }
    writer.i32(map.level);
    writer.i32(map.map_flags);
    writer.i32(map.id0_unk2);
    writer.bytes(map.author);

    writePlanes(writer, map, count);

    // Block 5: players
    writeBlockHeader(writer, map, numPlayers * 0x4c, 5);
    for (let i = 0; i < numPlayers; i++) {
        const player = map.players[i];
        writer.i32(player.color_idx);
        writer.i32(player.flags);
        writer.i32(player.money);
        writer.bytes(player.name);
        for (let j = 0; j < 16; j++) {
            writer.u16(player.diplomacy[j]);
        }
    }

    // Block 11: inns, shops, pointers
    writeBlockHeader(writer, map, (numShops * 7 + numPointers + numInns) * 0x0c, 11);
    for (const inn of map.inns) {
        writer.u32(inn.struct_id);
        writer.i32(inn.flags);
        writer.i32(inn.delivery_item_id);
    }
    for (const shop of map.shops) {
        writer.u32(shop.struct_id);
        for (let k = 0; k < 20; k++) {
            writer.i32(shop.data[k]);
        }
    }
    for (const pointer of map.pointers) {
        writer.u32(pointer.struct_id);
        writer.i32(pointer.flags);
        writer.i32(pointer.instance_id);
    }

    // Block 4: structures and bridges, by key; a bridge carries its tile size.
    if (hasObjects) {
        const structures = objects.filter((obj) => obj instanceof Structure);
        let dataSize = 0;
        for (const obj of structures) {
            dataSize += (obj instanceof Bridge) ? 0x1c : 0x14;
        }
        writeBlockHeader(writer, map, dataSize, 4);
        for (const obj of structures) {
            const isBridge = obj instanceof Bridge;
            writer.i32(obj.x);
            writer.i32(obj.y);
            if (isBridge) {
                obj.type_id |= 0x1000000;
            }
            writer.i32(obj.type_id);
            writer.i16(obj.hp);
            writer.i32(playerOf(obj).id);
            writer.u16(obj.id);
            if (isBridge) {
                obj.type_id &= 0xffffff;
                writer.i32(obj.getTileWidth());
                writer.i32(obj.getTileHeight());
            }
        }
    }

    // Block 9: effects. An effect that is not at the origin, on an item or a spell is dropped
    // and the sack references after it are renumbered, but again without stepping back: of two
    // dead effects in a row the second is kept.
    let dataSize = 4;
    for (let i = 0; i < map.effects.length; i++) {
        const eff = map.effects[i];
        if (eff.x === 0 || eff.sack_ptr !== null || eff.spell_id !== 0) {
            dataSize += 0x1a + eff.sub_items.length * 6;
        } else {
            map.effects.splice(i, 1);
            renumberEffects(map, i);
        }
    }
    writeBlockHeader(writer, map, dataSize, 9);
    writer.i32(map.effects.length);
    for (const eff of map.effects) {
        writer.u32(eff.item_idx);
        writer.i32(eff.x);
        writer.i32(eff.y);
        writer.u16(eff.type);
        writer.u32(eff.target_id);
        writer.u16(eff.spell_id);
        writer.u16(eff.spell_strength);
        writer.i32(eff.sub_items.length);
        for (const sub of eff.sub_items) {
            writer.bytes(sub);
        }
    }

    // Block 8: sacks. An owner that is gone is replaced by object #1; a backpack writes 0.
    dataSize = 0;
    for (const sack of map.sacks) {
        dataSize += (sack.item_ids.length * 5 + 10) * 2;
    }
    writeBlockHeader(writer, map, dataSize, 8);
    for (let i = 0; i < map.sacks.length; i++) {
        const sack = map.sacks[i];
        let owner = map.findObjectById(sack.owner_id);
        if (owner === null) {
            map.messages.push('Incorrect Item Owner #' + (sack.owner_id | 0) + ' detected, use #1 instead.');
            owner = map.findObjectById(1);
            if (owner !== null) {
                owner.sack_idx = i;
            }
            sack.owner_id = 1;
        }
        writer.i32(sack.item_ids.length);
        writer.u32(owner instanceof Backpack ? 0 : sack.owner_id);
        writer.i32(owner.x);
        writer.i32(owner.y);
        writer.i32(sack.money);
        for (let j = 0; j < sack.item_ids.length; j++) {
            writer.u32(sack.item_ids[j]);
            writer.u16(sack.item_flags[j]);
            writer.u32(sack.effect_indices[j]);
        }
    }

    // Block 6: units, by key. The sack link is written one-based.
    if (hasObjects) {
        writeBlockHeader(writer, map, numUnits * 0x30, 6);
        for (const u of objects) {
            if (!(u instanceof Unit)) {
                continue;
            }
            writer.i32(u.x);
            writer.i32(u.y);
            writer.u16(u.type_id);
            writer.u16(u.face);
            writer.u32(u.unit_flags);
            writer.i32(u.quest_flags);
            writer.i32(u.server_id);
            writer.i32(playerOf(u).id);
            writer.i32(u.sack_idx + 1);
            writer.i32(u.angle);
            writer.i16(u.hp);
            writer.i16(u.max_hp);
            // Four bytes at &id: the id, then the low word of x.
            writer.u32(((u.id & 0xffff) | ((u.x & 0xffff) << 16)) >>> 0);
            writer.i32(u.group_id);
        }
    }

    // Block 7: instances, checks, triggers
    writeBlockHeader(writer, map, map.triggers.length * 0xb8 + 12 + (map.instances.length + map.checks.length) * 0x31c, 7);
    writer.i32(map.instances.length);
    for (const item of map.instances) {
        writeLogicItem(writer, item);
    }
    writer.i32(map.checks.length);
    for (const item of map.checks) {
        writeLogicItem(writer, item);
    }
    writer.i32(map.triggers.length);
    for (const trigger of map.triggers) {
        writer.bytes(trigger.name);
        for (let k = 0; k < 14; k++) {
            writer.i32(trigger.ints[k]);
        }
    }

    // Block 10: groups
    writeBlockHeader(writer, map, numGroups * 16, 10);
    for (const group of map.groups) {
        writer.i32(group.group_id);
        writer.i32(group.repop_time);
        writer.i32(group.flags);
        writer.i32(group.instance_id);
    }

    // Block 12: the global music line and the music regions
    writeBlockHeader(writer, map, (map.music.length + 1) * 28, 12);
    for (let k = 0; k < 7; k++) {
        writer.i32(map.global_music[k]);
    }
    for (const entry of map.music) {
        for (let k = 0; k < 7; k++) {
            writer.i32(entry.data[k]);
        }
    }

    return writer.toUint8Array();
}

// The RemoveAt(i); --i loops over the inns, shops and pointers.
function pruneSettings(map, list, matches) {
    for (let i = 0; i < list.length; i++) {
        const obj = map.objects_by_id.get(list[i].struct_id & 0xffff);
        if (obj === undefined || !matches(obj.type_id)) {
            list.splice(i, 1);
            i--;
        }
    }
}

// After an effect left the list at from, every effect from there on has a new index.
function renumberEffects(map, from) {
    for (let j = from; j < map.effects.length; j++) {
        const e2 = map.effects[j];
        if (e2.sack_ptr !== null) {
            e2.sack_ptr.effect_indices[e2.item_idx] = j + 1;
        }
    }
}

// A LogicItem record: name, type_id, id, run_once, ten values, ten param types, ten name lines.
function writeLogicItem(writer, item) {
    writer.bytes(item.name);
    writer.i32(item.type_id);
    writer.i32(item.id);
    writer.i32(item.run_once);
    for (let i = 0; i < 10; i++) {
        writer.i32(item.values[i]);
    }
    for (let i = 0; i < 10; i++) {
        writer.i32(item.param_types[i]);
    }
    for (let i = 0; i < 10; i++) {
        writer.bytes(item.param_names[i]);
    }
}
