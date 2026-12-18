// The .alm loader: MapDataBase::MapDataBase(const char*) (editor: 422dd0) followed by the light
// planes of MapData::MapData(const char*) (editor: 42a2c0).
//
// The loader reads the file as a stream: every block's reads follow the previous block's reads,
// and the block headers' data sizes are not used to skip (only the unknown-block branch seeks).
// A file that ends early therefore leaves the later reads hitting the end of the file, where
// CFile::Read leaves the target alone: the reader here keeps the old field values the same way.
import { ByteReader, idiv } from './bytes.js';
import {
    MapData, Player, Unit, Backpack, SackData, EffectData, newGroupData, newInnData, newPointerData, newShopData,
    newLogicItem, newTriggerEntry,
} from './model.js';

const PLANE_CELL_LIMIT = 0x10000000;   // the 32-bit editor cannot allocate more than this either
const RECORD_LIMIT = 0x1000000;        // nor keep more records than this of one kind

function checkPlaneSize(cells) {
    if (cells < 0 || cells > PLANE_CELL_LIMIT) {
        throw new RangeError('cannot allocate a ' + cells + ' cell plane');
    }
}

// A record count from the file: a count the editor could not possibly have stored ran it out of
// memory, which is an exception here rather than an endless loop.
function checkRecordCount(count) {
    if (count > RECORD_LIMIT) {
        throw new RangeError('cannot load ' + count + ' records');
    }
    return count;
}

// "M7R\0", what strcmp(hdr.magic, "M7R") accepts.
function isMapMagic(magic) {
    return magic[0] === 0x4d && magic[1] === 0x37 && magic[2] === 0x52 && magic[3] === 0;
}

// n int32 fields that the editor reads as one record.
function readInts(file, count) {
    const raw = new Uint8Array(count * 4);
    file.readInto(raw, count * 4);
    const view = new DataView(raw.buffer);
    const out = new Array(count);
    for (let i = 0; i < count; i++) {
        out[i] = view.getInt32(i * 4, true);
    }
    return out;
}

// GroupData, InnData and PointerData: int32 fields in declaration order.
function readIntRecord(file, record) {
    const keys = Object.keys(record);
    const values = readInts(file, keys.length);
    for (let i = 0; i < keys.length; i++) {
        record[keys[i]] = values[i];
    }
    return record;
}

// ShopData: struct_id and twenty int32 lines.
function readShopData(file) {
    const shop = newShopData();
    const values = readInts(file, 21);
    shop.struct_id = values[0] >>> 0;
    for (let i = 0; i < 20; i++) {
        shop.data[i] = values[i + 1];
    }
    return shop;
}

// A LogicItem record: name, type_id, id, run_once, ten values, ten param types, ten name lines.
function readLogicItem(file) {
    const item = newLogicItem();
    file.readInto(item.name, 0x40);
    item.type_id = file.i32();
    item.id = file.i32();
    item.run_once = file.i32();
    const values = readInts(file, 20);
    for (let i = 0; i < 10; i++) {
        item.values[i] = values[i];
        item.param_types[i] = values[10 + i];
    }
    const names = file.buffer(0x280);
    for (let i = 0; i < 10; i++) {
        item.param_names[i].set(names.subarray(i * 64, i * 64 + 64));
    }
    return item;
}

// TriggerEntry: name[128] and fourteen int32 fields.
function readTriggerEntry(file) {
    const trigger = newTriggerEntry();
    file.readInto(trigger.name, 128);
    trigger.ints = readInts(file, 14);
    return trigger;
}

// The file constructor proper.
function readMapFile(map, file) {
    let hasHeader = 0;
    let numPlayers = 0;
    let numStructures = 0;
    let numUnits = 0;
    let numTriggersHdr = 0;
    let numSacks = 0;
    let numGroups = 0;
    let numInns = 0;
    let numShops = 0;
    let numPointers = 0;
    let numMusic = 0;
    let heightsSize = 0;

    const magic = file.buffer(4);
    const headerSize = file.u32();
    const bodySize = file.u32();
    const blockCount = file.u32();
    const fileVersion = file.u32();
    if (!isMapMagic(magic)) {
        map.messages.push('Incorrect map - not a map file');
        return;
    }
    if (blockCount < 3) {
        map.messages.push('Incorrect map - block counter incorrect');
        return;
    }
    if (fileVersion > 0x640) {
        map.messages.push('Incorrect map - newest Map Editor REQUARED');
        return;
    }

    for (let b = 0; b < blockCount; b++) {
        let blockVer = 0;
        let dataSize = 0;
        let blockType = 0;
        if (fileVersion === 0x3e8) {
            dataSize = file.u32();
            file.u32();       // extra
            blockVer = file.u32();
            blockType = file.u32();
            dataSize = file.u32();
        } else {
            blockVer = file.u32();
            file.u32();       // header_size
            dataSize = file.u32();
            blockType = file.u32();
            file.u32();       // extra
        }

        switch (blockType) {
            case 0: {
                hasHeader = 1;
                map.width = file.i32(map.width);
                map.height = file.i32(map.height);
                map.sun_angle = file.f32(map.sun_angle);
                map.time_in_minutes = file.i32(map.time_in_minutes);
                map.darkness = file.i32(map.darkness);
                map.contrast = file.i32(map.contrast);
                map.use_tiles = file.u32(map.use_tiles);
                numPlayers = file.i32(numPlayers);
                numStructures = file.i32(numStructures);
                numUnits = file.i32(numUnits);
                numTriggersHdr = file.i32(numTriggersHdr);
                numSacks = file.i32(numSacks);
                if (fileVersion >= 0x47e) {
                    numGroups = file.i32(numGroups);
                }
                if (fileVersion >= 0x4ce) {
                    numInns = file.i32(numInns);
                    numShops = file.i32(numShops);
                    numPointers = file.i32(numPointers);
                }
                if (fileVersion >= 0x514) {
                    numMusic = file.i32(numMusic);
                }
                file.readInto(map.map_name, 0x40);
                map.rec_players = file.i32(map.rec_players);
                map.level = file.i32(map.level);
                if (fileVersion >= 0x488) {
                    map.map_flags = file.i32(map.map_flags);
                    map.id0_unk2 = file.i32(map.id0_unk2);
                }
                file.readInto(map.author, 0x200);
                checkRecordCount(Math.max(numPlayers, numStructures, numUnits, numSacks, numGroups, numInns,
                    numShops, numPointers, numMusic));
                break;
            }
            case 1: {
                map.version = blockVer | 0;
                const cells = Math.imul(map.width, map.height);
                checkPlaneSize(cells);
                map.tiles = new Uint16Array(cells);
                file.readInto(map.tiles, Math.imul(cells, 2));
                break;
            }
            case 2: {
                heightsSize = dataSize | 0;
                checkPlaneSize(heightsSize);
                map.heights = new Int8Array(heightsSize);
                file.readInto(map.heights, heightsSize);
                break;
            }
            case 3: {
                checkPlaneSize(heightsSize);
                map.objects = new Uint8Array(heightsSize);
                file.readInto(map.objects, heightsSize);
                break;
            }
            case 4: {
                for (let i = 0; i < numStructures; i++) {
                    const sx = file.i32();
                    const sy = file.i32();
                    let stype = file.i32();
                    const shp = file.i16();
                    const splayer = file.i32();
                    const sid = file.i16();
                    if (stype === 0x21 || (stype & 0x1000000) !== 0) {
                        stype = 0x21;
                        const bsize0 = file.i32();
                        const bsize1 = file.i32();
                        map.addBridge(idiv(sx - 128, 256), idiv(sy - 128, 256), shp, splayer, bsize0, bsize1, stype);
                    } else {
                        map.addStructureFromLoad(idiv(sx - 128, 256), idiv(sy - 128, 256), stype, shp, splayer,
                            sid & 0xffff);
                    }
                }
                break;
            }
            case 5: {
                for (let i = 0; i < numPlayers; i++) {
                    const player = new Player();
                    player.color_idx = file.i32(player.color_idx);
                    player.flags = file.i32(player.flags);
                    player.money = file.i32(player.money);
                    file.readInto(player.name, 0x20);
                    player.id = i + 1;
                    for (let j = 0; j < 16; j++) {
                        player.diplomacy[j] = file.u16(player.diplomacy[j]);
                    }
                    map.players.push(player);
                }
                if (map.players.length > 0) {
                    map.self_player = map.players[0];
                }
                break;
            }
            case 6: {
                // One unit record serves the whole block: what a short file does not overwrite
                // stays from the previous unit.
                const u = new Unit();
                for (let i = 0; i < numUnits; i++) {
                    u.x = file.i32(u.x);
                    u.y = file.i32(u.y);
                    u.type_id = file.i16();
                    u.face = file.i16();
                    u.unit_flags = file.u32(u.unit_flags);
                    if (fileVersion >= 0x47e) {
                        u.quest_flags = file.i32(u.quest_flags);
                    } else {
                        u.quest_flags = 0;
                    }
                    if (fileVersion >= 0x3db) {
                        u.server_id = file.i32(u.server_id);
                    } else {
                        u.server_id = 0;
                    }
                    const pid = file.i32();
                    let found = 0;
                    while (found < map.players.length) {
                        if (map.players[found].id === pid) {
                            break;
                        }
                        found++;
                    }
                    if (found < map.players.length) {
                        u.player = map.players[found];
                    } else {
                        u.player = map.self_player;
                    }
                    // The file's sack link is read and thrown away.
                    file.i32();
                    u.sack_idx = -1;
                    u.angle = file.i32(u.angle);
                    u.hp = file.i16(u.hp);
                    u.max_hp = file.i16(u.max_hp);
                    if (fileVersion < 0x44c) {
                        u.mana = file.i16(u.mana);
                        u.max_mana = file.i16(u.max_mana);
                        if (fileVersion >= 0x3b7) {
                            u.hp_regen = file.i16(u.hp_regen);
                            u.mana_regen = file.i16(u.mana_regen);
                        }
                        u.body = file.u8(u.body);
                        u.reaction = file.u8(u.reaction);
                        u.mind = file.u8(u.mind);
                        u.spirit = file.u8(u.spirit);
                        u.attack = file.u8(u.attack);
                        u.defence = file.u8(u.defence);
                        if (fileVersion >= 0x3d9) {
                            u.absorb = file.u8(u.absorb);
                        }
                        u.damage_min = file.u8(u.damage_min);
                        u.damage_spread = file.u8(u.damage_spread);
                        u.special_stat_kind = file.u8(u.special_stat_kind);
                        file.readInto(u.skill_levels, 5);
                        file.readInto(u.magic_protect, 5);
                    }
                    if (fileVersion >= 0x456) {
                        // Four bytes at &id: the id, then the low word of x.
                        const idAndX = file.i32(((u.x & 0xffff) << 16) | (u.id & 0xffff));
                        u.id = idAndX & 0xffff;
                        u.x = ((u.x & 0xffff0000) | (idAndX >>> 16)) | 0;
                    } else {
                        u.id = file.u16(u.id);
                    }
                    u.group_id = file.i32(u.group_id);
                    if ((u.group_id >>> 0) > map.max_group_id) {
                        map.max_group_id = u.group_id >>> 0;
                    }
                    if (u.sack_idx !== -1 && u.sack_idx < numSacks) {
                        map.sacks[u.sack_idx].owner_id = u.id;
                    } else {
                        u.sack_idx = -1;
                    }
                    map.addUnitFromLoad(u);
                }
                break;
            }
            case 7: {
                let count = checkRecordCount(file.i32());
                for (let i = 0; i < count; i++) {
                    map.checks.push(readLogicItem(file));
                }
                count = checkRecordCount(file.i32());
                for (let i = 0; i < count; i++) {
                    map.instances.push(readLogicItem(file));
                }
                count = checkRecordCount(file.i32());
                for (let i = 0; i < count; i++) {
                    map.triggers.push(readTriggerEntry(file));
                }
                break;
            }
            case 8: {
                for (let i = 0; i < numSacks; i++) {
                    const sack = new SackData();
                    const itemCount = checkRecordCount(file.i32());
                    sack.owner_id = file.u32(sack.owner_id);
                    sack.x = file.i32(sack.x);
                    sack.y = file.i32(sack.y);
                    if (fileVersion >= 0x3dd) {
                        sack.money = file.i32(sack.money);
                    } else {
                        sack.money = 0;
                    }
                    for (let j = 0; j < itemCount; j++) {
                        const itemId = file.u32();
                        const itemFlag = file.u16();
                        let effIdx = file.i32();
                        sack.item_ids.push(itemId);
                        sack.item_flags.push(itemFlag);
                        if (effIdx !== 0 && effIdx <= map.effects.length) {
                            map.effects[effIdx - 1].item_idx = j >>> 0;
                            map.effects[effIdx - 1].sack_ptr = sack;
                        } else {
                            effIdx = 0;
                        }
                        sack.effect_indices.push(effIdx >>> 0);
                    }
                    map.sacks.push(sack);
                }
                break;
            }
            case 9: {
                const effCount = checkRecordCount(file.i32());
                for (let i = 0; i < effCount; i++) {
                    const eff = new EffectData();
                    if (fileVersion >= 0x3de) {
                        eff.item_idx = file.u32(eff.item_idx);
                    }
                    eff.x = file.i32(eff.x);
                    eff.y = file.i32(eff.y);
                    // type (WORD) and target_id are read as six bytes.
                    eff.type = file.u16(eff.type);
                    eff.target_id = file.u32(eff.target_id);
                    // spell_id and spell_strength as four.
                    eff.spell_id = file.u16(eff.spell_id);
                    eff.spell_strength = file.u16(eff.spell_strength);
                    const subCount = checkRecordCount(file.i32());
                    for (let j = 0; j < subCount; j++) {
                        eff.sub_items.push(file.buffer(6));
                    }
                    if (eff.x !== 0 && eff.y !== 0 && eff.type === 4) {
                        const objId = map.findObjectAtTile(eff.x, eff.y);
                        if (objId !== 0) {
                            const obj = map.objects_by_id.get(objId & 0xffff);
                            if (obj !== undefined) {
                                eff.target_id = obj.id;
                            }
                        }
                    }
                    map.effects.push(eff);
                }
                break;
            }
            case 10: {
                for (let i = 0; i < numGroups; i++) {
                    map.groups.push(readIntRecord(file, newGroupData()));
                }
                break;
            }
            case 11: {
                for (let i = 0; i < numInns; i++) {
                    const inn = readIntRecord(file, newInnData());
                    inn.struct_id >>>= 0;
                    map.inns.push(inn);
                }
                for (let i = 0; i < numShops; i++) {
                    map.shops.push(readShopData(file));
                }
                for (let i = 0; i < numPointers; i++) {
                    const pointer = readIntRecord(file, newPointerData());
                    pointer.struct_id >>>= 0;
                    map.pointers.push(pointer);
                }
                break;
            }
            case 12: {
                map.global_music = readInts(file, 7);
                for (let i = 0; i < numMusic; i++) {
                    map.music.push({ data: readInts(file, 7) });
                }
                break;
            }
            default: {
                file.seek(dataSize | 0);
                break;
            }
        }
    }

    if (map.tiles === null) {
        map.messages.push('ERROR: Tiles Map NOT FOUND!');
        return;
    }
    if (map.heights === null) {
        map.messages.push('ERROR: Altitude Map NOT FOUND!');
        return;
    }

    if (map.objects === null) {
        map.objects = new Uint8Array(heightsSize);
    }

    if (map.self_player === null) {
        const player = new Player(1, 1);
        map.self_player = player;
        player.money = 5000;
        player.flags = 0;
        map.players.push(player);
    }

    if (hasHeader === 0) {
        map.map_name[0] = 0;
        map.author[0] = 0;
        map.level = 1;
        map.rec_players = 1;
    }

    if (numSacks > 0) {
        for (let i = 0; i < map.sacks.length; i++) {
            const ownerId = map.sacks[i].owner_id;
            if (ownerId === 0) {
                // A sack nobody owns becomes a backpack on the map; its key need not be its id.
                const backpack = new Backpack();
                const backpackId = map.findFreeId();
                backpack.init(backpackId, 3, map.sacks[i].x, map.sacks[i].y, 0, 0, 0, 0, 0);
                backpack.player = map.ensureSelfPlayer();
                backpack.sack_idx = i;
                map.sacks[i].owner_id = backpackId;

                map.objects_by_id.set(map.firstFreeKey(), backpack);
            } else {
                const owner = map.findObjectById(ownerId);
                if (owner !== null) {
                    owner.sack_idx = i;
                }
            }
        }
    }

    map.updateOccupancyFlags(1);
}

// The file constructor and the MapData wrapper around it. The result carries the loader's
// message box texts in map.messages; map.tiles is null when the editor rejected the file.
export function loadMapData(bytes) {
    const map = new MapData();
    const file = new ByteReader(bytes);
    readMapFile(map, file);
    map.truncated = file.ended;
    const cells = Math.imul(map.width, map.height);
    checkPlaneSize(cells);
    map.light_map = new Uint8Array(cells);
    map.dyn_light_map = new Uint8Array(cells);
    map.light_dirty = 1;
    return map;
}
