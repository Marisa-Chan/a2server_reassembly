// The entities of the map: the rest of CMapEditorView (src/editor/editor_view.cpp) after the
// terrain, and the game objects of src/editor/editor_objects.cpp that draw themselves.
//
//   view    ComputeTileHeights (41a2e0, the tables the entities read), RegisterEntitiesOnGrid
//           (41ae30), DrawEntities (41af50), EditorView_GetContext
//   object  CGameObject::UpdateScreenCoords (40aae0), RegisterOnGrid (40acd0),
//           DrawHealthBar (40ae20), DrawIdLabel (40afc0)
//   pack    CBackPack::Draw (40b1e0), DrawShadow (40b270)
//   struct  CStructure::Draw (40b570), DrawShadow (40b730), DrawSelection (40b930)
//   bridge  CVerticalWoodenBridge::Draw (40bf20), CHorisontalWoodenBridge::Draw (40c080)
//   unit    CUnit::RegisterOnView (40c710), ComputeUnitSpriteFrame, Draw (40c770),
//           DrawShadow (40cf30), DrawSelection (40d7e0)
import { g } from './globals.js';
import { idiv } from './bytes.js';
import { renderSunAngle } from './daylight.js';
import { makeRgb16, fillRect16, fontColors } from './gfx.js';
import { AirUnit, Backpack, Bridge, Structure, Unit, VerticalBridge } from './model.js';

// The conversion of a double to int32 as the x86 editor does it: truncation, and the
// "integer indefinite" value (INT_MIN) for what does not fit, an infinite tangent included.
function toInt32(value) {
    if (!(value >= -2147483648 && value < 2147483648)) {
        return -2147483648;
    }
    return Math.trunc(value) | 0;
}

// The remainder of a C integer division.
function rem(a, b) {
    if (b === 0) {
        throw new Error('integer division by zero');
    }
    return a - b * Math.trunc(a / b);
}

// EditorView_GetContext (editor_view.cpp): what the game objects see of the view and the map.
function viewContext(view, map) {
    return {
        scroll_x: view.scroll_x,
        scroll_y: view.scroll_y,
        view_tiles_y: view.view_tiles_y,
        view_tiles_x: view.view_tiles_x,
        grid_units: view.grid_units,
        grid_layer3: view.grid_layer3,
        grid_structures: view.grid_structures,
        grid_backpacks: view.grid_backpacks,
        grid_corpses: view.grid_corpses,
        map_width: map.width,
        map_height: map.height,
        map_tiles: map.tiles,
        map_heights: map.heights,
        sun_angle: map.sun_angle,
    };
}

// The virtual GetTileWidth / GetTileHeight by class. A type id outside its registry is an
// error here; the editor reads past the registry array.
export function tileWidth(obj) {
    if (obj instanceof Backpack) {
        return 1;                                   // CBackPack (editor: 4040e0)
    }
    if (obj instanceof Bridge) {
        return obj.bridge_width;                    // CBridge::GetTileWidth (40bda0)
    }
    if (obj instanceof Structure) {
        return structureInfo(obj.type_id).tile_width;   // CStructure (40bc60)
    }
    if (obj instanceof Unit) {
        return unitInfo(obj.type_id).tile_size;         // CUnit (40c750)
    }
    return 0;                                       // CGameObject (40a4b0)
}

export function tileHeight(obj) {
    if (obj instanceof Backpack) {
        return 1;
    }
    if (obj instanceof Bridge) {
        return obj.bridge_height;                   // CBridge::GetTileHeight (40bdb0)
    }
    if (obj instanceof Structure) {
        return structureInfo(obj.type_id).tile_height;  // CStructure (40bc70)
    }
    if (obj instanceof Unit) {
        return unitInfo(obj.type_id).tile_size;
    }
    return 0;
}

export function structureInfo(typeId) {
    const info = g.assets.structures[typeId];
    if (info === undefined || info === null) {
        throw new RangeError('structure type ' + typeId + ' is not in the registry');
    }
    return info;
}

function unitInfo(typeId) {
    const info = g.assets.units[typeId];
    if (info === undefined || info === null) {
        throw new RangeError('unit type ' + typeId + ' is not in the registry');
    }
    return info;
}

function objectInfo(index) {
    const info = g.assets.objects[index];
    if (info === undefined || info === null) {
        throw new RangeError('map object ' + (index + 1) + ' is not in the registry');
    }
    return info;
}

export function playerPalette(obj, graphics) {
    if (obj.player === null) {
        throw new Error('object #' + obj.id + ' has no player');
    }
    const pal = graphics.playerPalettes[obj.player.color_idx];
    if (pal === undefined) {
        throw new RangeError('player colour ' + obj.player.color_idx + ' has no palette');
    }
    return pal;
}

// CGameObject::UpdateScreenCoords (editor: 40aae0): the tiles the object covers in the view,
// whether it is in the view at all, its screen position and the height of the ground under its
// centre.
function updateScreenCoords(obj, ctx) {
    obj.tile_x = obj.draw_x >> 8;
    obj.tile_y = obj.draw_y >> 8;
    obj.grid_min_x = ((obj.draw_x - 0x80) >> 8) - ctx.scroll_x;
    obj.grid_min_y = ((obj.draw_y - 0x80) >> 8) - ctx.scroll_y;

    const tw = tileWidth(obj);
    obj.grid_max_x = ((tw * 0x100 - 0x81 + obj.draw_x) >> 8) - ctx.scroll_x;
    const th = tileHeight(obj);
    obj.grid_max_y = ((th * 0x100 - 0x81 + obj.draw_y) >> 8) - ctx.scroll_y;
    obj.visible = 1;

    if (obj.grid_min_x < 0) {
        obj.grid_min_x = 0;
    }
    if (obj.grid_min_x >= ctx.view_tiles_x) {
        obj.visible = 0;
    }
    if (obj.grid_max_x < 0) {
        obj.visible = 0;
    }
    if (obj.grid_max_x >= ctx.view_tiles_x) {
        obj.grid_max_x = ctx.view_tiles_x - 1;
    }
    if (obj.grid_min_y < 0) {
        obj.grid_min_y = 0;
    }
    if (obj.grid_min_y >= ctx.view_tiles_y + 4) {
        obj.visible = 0;
    }
    if (obj.grid_max_y < 0) {
        obj.visible = 0;
    }
    if (obj.grid_max_y >= ctx.view_tiles_y + 4) {
        obj.grid_max_y = ctx.view_tiles_y + 3;
    }

    obj.screen_x = (obj.draw_x >> 3) - ctx.scroll_x * 32;
    obj.screen_y = (obj.draw_y >> 3) - ctx.scroll_y * 32;

    obj.center_world_x = tileWidth(obj) * 0x80 - 0x80 + obj.draw_x;
    obj.center_world_y = tileHeight(obj) * 0x80 - 0x80 + obj.draw_y;

    const cxPx = obj.center_world_x >> 3;
    const cyPx = obj.center_world_y >> 3;
    const fx = cxPx & 0x1f;
    const fy = cyPx & 0x1f;
    obj.screen_center_x = cxPx - ctx.scroll_x * 32;
    obj.screen_center_y = cyPx - ctx.scroll_y * 32;

    const cx = obj.center_world_x >> 8;
    const cy = obj.center_world_y >> 8;
    if (cx < 0 || cx >= ctx.map_width || cy < 0 || cy >= ctx.map_height) {
        // The object's centre is outside the height plane; the editor reads behind it.
        throw new RangeError('object #' + obj.id + ' is not on the map');
    }
    const cx1 = cx + 1 < ctx.map_width ? cx + 1 : ctx.map_width - 1;
    const cy1 = cy + 1 < ctx.map_height ? cy + 1 : ctx.map_height - 1;
    const h00 = ctx.map_heights[cy * ctx.map_width + cx];
    const h10 = ctx.map_heights[cy * ctx.map_width + cx1];
    const h01 = ctx.map_heights[cy1 * ctx.map_width + cx];
    const h11 = ctx.map_heights[cy1 * ctx.map_width + cx1];

    const top = idiv((h10 - h00) * fx, 32) + h00;
    const bot = idiv((h11 - h01) * fx, 32) + h01;
    obj.altitude = idiv((bot - top) * fy, 32) + top;
}

// CGameObject::RegisterOnGrid (editor: 40acd0): layer 1 (structures) covers the whole footprint
// and overwrites what an earlier object left in a cell; the other layers take one cell.
function registerOnGrid(obj, ctx, layer) {
    if (obj.visible === 0) {
        return;
    }
    let grid = null;
    switch (layer) {
        case 0:
            grid = ctx.grid_backpacks;
            break;
        case 1:
            for (let gx = obj.grid_min_x; gx <= obj.grid_max_x; gx++) {
                for (let gy = obj.grid_min_y; gy <= obj.grid_max_y; gy++) {
                    ctx.grid_structures[gy * ctx.view_tiles_x + gx] = obj;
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

    const gx = ((tileWidth(obj) * 0x80 - 0x80 + obj.draw_x) >> 8) - ctx.scroll_x;
    const gy = ((tileHeight(obj) * 0x80 - 0x80 + obj.draw_y) >> 8) - ctx.scroll_y;
    if (gx >= 0 && gy >= 0 && gx < ctx.view_tiles_x && gy < ctx.view_tiles_y + 4) {
        grid[gy * ctx.view_tiles_x + gx] = obj;
    }
}

// RegisterOnView by class. CUnit::RegisterOnView (editor: 40c710) puts a unit on the unit layer,
// or on the corpse layer once it is a corpse (corpse_state 2) or flagged 0x80. CStructure
// (40b4c0) and CBackPack (40b350) take layers 1 and 0.
function registerOnView(obj, ctx) {
    if (obj instanceof Unit) {
        if (obj.corpse_state < 2 && (obj.unit_flags & 0x80) === 0) {
            registerOnGrid(obj, ctx, 2);
        } else {
            registerOnGrid(obj, ctx, 4);
        }
        obj.dirty = 0;
        return;
    }
    if (obj instanceof Structure) {
        registerOnGrid(obj, ctx, 1);
        return;
    }
    if (obj instanceof Backpack) {
        registerOnGrid(obj, ctx, 0);
    }
}

// The iteration order of MapData::objects_by_id, a CMap<uint16_t, uint16_t, CGameObject*,
// CGameObject*> of MFC 14 (afxtempl.h): a hash table of 17 buckets, bucket = HashKey(key) % 17
// with HashKey(key) = 16807 * key for a 16-bit key, and every new association pushed at the
// head of its bucket, so a bucket reads newest first. The order matters where entities overlap:
// the one registered last owns the cell. map.objects_by_id is a JS Map and iterates in
// insertion order (a key set again keeps its place, as operator[] does).
export function objectsInMapOrder(objects) {
    const buckets = [[], [], [], [], [], [], [], [], [], [], [], [], [], [], [], [], []];
    for (const key of objects.keys()) {
        buckets[(16807 * key) % 17].push(key);
    }
    const order = [];
    for (const bucket of buckets) {
        for (let i = bucket.length - 1; i >= 0; i--) {
            order.push(objects.get(bucket[i]));
        }
    }
    return order;
}

// CMapEditorView::RegisterEntitiesOnGrid (editor: 41ae30)
export function registerEntitiesOnGrid(view, map) {
    const ctx = viewContext(view, map);
    ctx.grid_units.fill(null);
    ctx.grid_layer3.fill(null);
    ctx.grid_structures.fill(null);
    ctx.grid_backpacks.fill(null);
    ctx.grid_corpses.fill(null);

    for (const obj of objectsInMapOrder(map.objects_by_id)) {
        obj.view = view;
        updateScreenCoords(obj, ctx);
        registerOnView(obj, ctx);
    }
}

// CGameObject::DrawHealthBar (editor: 40ae20)
function drawHealthBar(surface, x1, x2, y, filledW, cHi, cMid, cLo) {
    const bx0 = x1 + 4;
    const bx1 = x2 - 4;
    fillRect16(surface, bx0, y - 2, bx1, y + 2, makeRgb16(0x40, 0x40, 0x40));
    fillRect16(surface, bx0, y - 1, bx1, y, makeRgb16(0x80, 0x80, 0x80));
    fillRect16(surface, bx0, y, bx1, y + 1, makeRgb16(0x60, 0x60, 0x60));

    const fx1 = bx0 + filledW;
    fillRect16(surface, bx0, y - 2, fx1, y + 2, cLo);
    fillRect16(surface, bx0, y - 1, fx1, y, cHi);
    fillRect16(surface, bx0, y, fx1, y + 1, cMid);
}

// The health bar colours by the share of health left: red under a quarter, yellow under half,
// green above.
function healthColors(hp, maxHp) {
    if (hp < idiv(maxHp, 4)) {
        return [makeRgb16(0xff, 0, 0), makeRgb16(0xc0, 0, 0), makeRgb16(0x80, 0, 0)];
    }
    if (hp < idiv(maxHp, 2)) {
        return [makeRgb16(0xff, 0xff, 0), makeRgb16(0xc0, 0xc0, 0), makeRgb16(0x80, 0x80, 0)];
    }
    return [makeRgb16(0, 0xff, 0), makeRgb16(0, 0xc0, 0), makeRgb16(0, 0x80, 0)];
}

// CGameObject::DrawIdLabel (editor: 40afc0): the id above a structure, the id and the group
// above a unit, in font 3 with a shadow.
function drawIdLabel(surface, obj, graphics) {
    let px;
    let py;
    let text;
    if (obj instanceof Structure) {
        const info = structureInfo(obj.type_id);
        px = obj.screen_center_x - info.tile_width * 16;
        py = obj.screen_center_y - info.tile_height * 16 - obj.altitude;
        // sprintf("%d", (uint32_t) id): the id is unsigned.
        text = String(obj.id >>> 0);
    } else {
        const info = unitInfo(obj.type_id);
        px = (info.selection_x1 - info.center_x) + obj.screen_center_x;
        py = (info.selection_y1 - info.center_y) - obj.altitude - obj.z + obj.screen_center_y;
        text = String(obj.id >>> 0) + '   ' + String(obj.group_id | 0);
    }
    graphics.font3.drawTextWithShadow(surface, px, py + 8, text, 0, fontColors.ShockingBlack, 1);
}

// ---------------------------------------------------------------------------
// CBackPack
// ---------------------------------------------------------------------------

// CBackPack::Draw (editor: 40b1e0)
function drawBackpack(surface, pack, light, graphics) {
    const sprites = graphics.backpackSprites;
    const w = sprites.getWidth(0);
    const h = sprites.getHeight(0);
    const px = pack.screen_center_x - idiv(w, 2);
    const py = pack.screen_center_y - pack.altitude - idiv(h, 2) - 4;
    sprites.draw(surface, px, py, pack.type_id, light, 0);
    if (g.drawOverlay !== 0) {
        graphics.backpackSpritesB.drawWithPaletteBlend(surface, px, py, pack.type_id, light, sprites.palette, 0);
    }
}

// CBackPack::DrawShadow (editor: 40b270)
function drawBackpackShadow(surface, pack, ctx, graphics) {
    const ang = g.showTimeOfDay !== 0 ? renderSunAngle() : ctx.sun_angle * (2.0 / 3.0);
    const tilt = toInt32(Math.tan(ang) * 65536.0);
    const sprites = graphics.backpackSprites;
    const shift = toInt32(idiv(sprites.getHeight(0), 2) * Math.tan(ang));
    const w = sprites.getWidth(0);
    const h = sprites.getHeight(0);
    const px = pack.screen_center_x - idiv(w, 2) - shift;
    const py = pack.screen_center_y - pack.altitude - idiv(h, 2) - 4;

    sprites.drawShadowed(surface, px, py, pack.type_id, g.shadowLevel, tilt, 0);
    graphics.backpackSpritesB.drawShadowed(surface, px, py, pack.type_id, g.shadowLevelB, tilt, 0);
}

// ---------------------------------------------------------------------------
// CStructure and the bridges
// ---------------------------------------------------------------------------

// The sprite rows a structure draws for one footprint cell (CStructure::Draw, editor: 40b570):
// the column is the cell's distance from the structure's left edge; the cell of the first
// footprint row draws every row of that column down to its own, any other cell only its own.
function structureColumn(info, obj, ctx, tx, ty) {
    const col = (ctx.scroll_x - obj.tile_x) + tx;
    const localY = (ctx.scroll_y - obj.tile_y) + ty;
    const rowEnd = (info.full_height - info.tile_height) + localY;
    return { col, rowEnd, rowStart: localY === 0 ? 0 : rowEnd };
}

// The animation phase of a structure: the frame of its animation table, unless the animation is
// off (g_AnimateStructures, which the editor sets from its timer).
function structurePhase(info, obj) {
    let phase = 0;
    if (info.anim_length !== 0) {
        const frame = info.anim_frames[obj.anim_frame];
        phase = frame === undefined ? 0 : frame | 0;
    }
    if (g.animateStructures === 0) {
        phase = 0;
    }
    return phase;
}

// The sprite frame of one cell. A destroyed structure (hp below 1) shows its last frames;
// DrawShadow leaves out the indestructible test. An animated phase picks the frames of the
// cells its mask marks.
function structureFrame(info, sheet, obj, cell, phase, indestructibleTest) {
    let frame = cell;
    const destroyed = indestructibleTest ? (obj.hp < 1 && info.indestructible === 0) : obj.hp < 1;
    if (destroyed) {
        frame = sheet.sprites.frames_count - info.full_height * info.tile_width + cell;
    } else if (phase !== 0) {
        const baseFrame = (phase - 1) * info.anim_mask_count + info.tile_width * info.full_height;
        if (info.anim_mask[cell] !== '-') {
            frame = baseFrame;
            for (let k = 0; k < cell; k++) {
                if (info.anim_mask[k] !== '-') {
                    frame++;
                }
            }
        }
    }
    return frame;
}

// CStructure::Draw (editor: 40b570)
function drawStructure(surface, obj, ctx, tx, ty, light, graphics) {
    const info = structureInfo(obj.type_id);
    const { col, rowEnd, rowStart } = structureColumn(info, obj, ctx, tx, ty);

    let px = tx << 5;
    let py = ty * 32 - obj.altitude - obj.z;
    const phase = structurePhase(info, obj);
    const sheet = graphics.structureSheet(obj.type_id);

    for (let row = rowEnd; row >= rowStart; row--) {
        const cell = info.tile_width * row + col;
        const frame = structureFrame(info, sheet, obj, cell, phase, true);
        sheet.sprites.draw(surface, px, py, frame, light, 0);
        if (g.drawOverlay !== 0) {
            sheet.spritesb.drawWithPaletteBlend(surface, px, py, frame, light, sheet.sprites.palette, 0);
        }
        py -= 32;
    }
}

// CStructure::DrawShadow (editor: 40b730): every sprite cell darkens the ground, sheared by the
// sun and shifted with its height above the shadow line.
function drawStructureShadow(surface, obj, ctx, tx, ty, graphics) {
    const ang = g.showTimeOfDay !== 0 ? renderSunAngle() : ctx.sun_angle * (2.0 / 3.0);
    const tilt = toInt32(Math.tan(ang) * 65536.0);

    const info = structureInfo(obj.type_id);
    const { col, rowEnd, rowStart } = structureColumn(info, obj, ctx, tx, ty);
    let py = ty * 32 - obj.altitude - obj.z;
    const phase = structurePhase(info, obj);
    const sheet = graphics.structureSheet(obj.type_id);

    for (let row = rowEnd; row >= rowStart; row--) {
        const cell = info.tile_width * row + col;
        const frame = structureFrame(info, sheet, obj, cell, phase, false);

        const yOff = (info.full_height - row) * 32.0 - info.shadow_y;
        const shift = toInt32(Math.tan(ang) * yOff);
        const px = tx * 32 + shift;
        sheet.sprites.drawShadowed(surface, px, py, frame, g.shadowLevel, tilt, 0);
        if (g.drawOverlay !== 0) {
            sheet.spritesb.drawShadowed(surface, px, py, frame, g.shadowLevelB, tilt, 0);
        }
        py -= 32;
    }
}

// CStructure::DrawSelection (editor: 40b930): handles and a health bar at the top left cell
// of the footprint.
function drawStructureSelection(surface, obj, ctx, tx, ty, graphics) {
    if (tx !== obj.grid_min_x || ty !== obj.grid_min_y) {
        return;
    }
    const info = structureInfo(obj.type_id);
    if (info.indestructible !== 0) {
        return;
    }
    const baseX = (obj.tile_x - ctx.scroll_x) * 32;
    const x1 = info.selection_x1 + baseX;
    const x2 = info.selection_x2 + baseX;
    const y = ((info.tile_height - ctx.scroll_y - info.full_height + obj.tile_y) * 32) - obj.altitude +
        info.selection_y1;

    graphics.ballBmp.drawSubRectMasked(surface, x1, y - 2, 0, 0, 4, 4);
    graphics.ballBmp.drawSubRectMasked(surface, x2 - 4, y - 2, 0, 0, 4, 4);

    const [cHi, cMid, cLo] = healthColors(obj.hp, obj.max_hp);
    let barW = idiv((x2 - x1 - 8) * obj.hp, obj.max_hp);
    if (barW === 0 && obj.hp !== 0) {
        barW = 1;
    }
    drawHealthBar(surface, x1, x2, y, barW, cHi, cMid, cLo);
}

// CVerticalWoodenBridge::Draw (editor: 40bf20): a 3x3 nine-slice of 32-pixel frames over the
// bridge's footprint.
function drawVerticalBridge(surface, obj, ctx, tx, ty, light, graphics) {
    const col = (ctx.scroll_x - obj.tile_x) + tx;
    const row = (ctx.scroll_y - obj.tile_y) + ty;

    let frame;
    if (col === 0 && row === 0) {
        frame = 0;
    } else {
        const lastCol = obj.bridge_width - 1;
        if (col === lastCol && row === 0) {
            frame = 2;
        } else if (row === 0) {
            frame = 1;
        } else if (col === 0 && row === obj.bridge_height - 1) {
            frame = 6;
        } else if (col === lastCol && row === obj.bridge_height - 1) {
            frame = 8;
        } else if (row === obj.bridge_height - 1) {
            frame = 7;
        } else if (col === 0) {
            frame = 3;
        } else {
            frame = col === lastCol ? 5 : 4;
        }
    }

    const px = tx << 5;
    const py = ty * 32 - obj.altitude - obj.z;
    const sheet = graphics.structureSheet(obj.type_id);
    sheet.sprites.draw(surface, px, py, frame, light, 0);
    if (g.drawOverlay !== 0) {
        sheet.spritesb.drawWithPaletteBlend(surface, px, py, frame, light, sheet.sprites.palette, 0);
    }
}

// CHorisontalWoodenBridge::Draw (editor: 40c080): the top and bottom edges alternate two
// frames by column.
function drawHorizontalBridge(surface, obj, ctx, tx, ty, light, graphics) {
    const col = (ctx.scroll_x - obj.tile_x) + tx;
    const row = (ctx.scroll_y - obj.tile_y) + ty;

    let frame;
    if (col === 0 && row === 0) {
        frame = 0;
    } else {
        const lastCol = obj.bridge_width - 1;
        if (col === lastCol && row === 0) {
            frame = 3;
        } else if (row === 0) {
            frame = (col & 1) + 1;
        } else if (col === 0 && row === obj.bridge_height - 1) {
            frame = 7;
        } else if (col === lastCol && row === obj.bridge_height - 1) {
            frame = 13;
        } else if (row === obj.bridge_height - 1) {
            frame = ((col & 1) | 2) << 2;
        } else if (col === 0) {
            frame = 4;
        } else {
            frame = col === lastCol ? 6 : 5;
        }
    }

    const px = tx << 5;
    const py = ty * 32 - obj.altitude - obj.z;
    const sheet = graphics.structureSheet(obj.type_id);
    sheet.sprites.draw(surface, px, py, frame, light, 0);
    if (g.drawOverlay !== 0) {
        sheet.spritesb.drawWithPaletteBlend(surface, px, py, frame, light, sheet.sprites.palette, 0);
    }
}

// ---------------------------------------------------------------------------
// CUnit
// ---------------------------------------------------------------------------

// ComputeUnitSpriteFrame (editor_objects.cpp; shared by CUnit::Draw 40c770 and CUnit::DrawShadow
// 40cf30): the sheet, the frame and the mirror flag for the unit's state and angle. Angles come
// in 16 steps; sheets with Flip store five of the eight directions and mirror the rest.
function computeUnitSpriteFrame(unit) {
    const out = { type_id: unit.type_id, file_idx: 0, frame: 0, flip: 0 };
    let info = unitInfo(out.type_id);
    out.file_idx = info.file_idx;

    const moveBegin = info.move_begin_phases;
    const moveTotal = info.move_phases + moveBegin;
    const rawDir = unit.angle - 8;
    const hasFlip = info.flip;
    let dir8 = (rawDir >> 1) & 7;
    let dir8f = dir8;
    if (hasFlip !== 0 && dir8 > 4) {
        out.flip = 1;
        dir8f = 8 - dir8;
    }

    switch (unit.state) {
        case 0: {
            const idlePhases = info.idle_phases;
            if (idlePhases === 0) {
                const corpse = unit.corpse_state;
                if (corpse === 1) {
                    // Dying.
                    out.type_id = info.dying;
                    const dinfo = unitInfo(out.type_id);
                    out.file_idx = dinfo.file_idx;
                    const dmove = dinfo.move_begin_phases + dinfo.move_phases;
                    if (dinfo.flip !== 0) {
                        if (dir8 > 4) {
                            out.flip = 1;
                            dir8 = 8 - dir8;
                        }
                        out.frame = dinfo.dying_phases * (dir8 + 1) + 8 + (dinfo.attack_phases + dmove) * 5;
                    } else {
                        out.frame = dinfo.dying_phases * (dir8 + 1) + 15 + (dinfo.attack_phases + dmove) * 8;
                    }
                } else if (corpse < 2 || unitInfo(info.dying).bone_phases === 0) {
                    // Standing, facing one of sixteen directions.
                    let dir16 = rawDir & 0xf;
                    if (hasFlip !== 0 && dir16 > 8) {
                        out.flip = 1;
                        dir16 = 16 - dir16;
                    }
                    out.frame = dir16;
                } else {
                    // Bones.
                    out.type_id = info.dying;
                    const dinfo = unitInfo(out.type_id);
                    out.file_idx = dinfo.file_idx;
                    const dmove = dinfo.move_begin_phases + dinfo.move_phases;
                    if (dinfo.flip !== 0) {
                        if (dir8 > 4) {
                            out.flip = 1;
                            dir8 = 8 - dir8;
                        }
                        out.frame = (dinfo.dying_phases + dinfo.attack_phases + dmove) * 5 +
                            dinfo.bone_phases * dir8 + 7 + corpse;
                    } else {
                        out.frame = dinfo.bone_phases * dir8 + (dinfo.dying_phases + dinfo.attack_phases + dmove) * 8 +
                            14 + corpse;
                    }
                }
            } else {
                // Idle animation.
                const totalPhases = info.dying_phases + info.attack_phases + moveTotal;
                const af = info.idle_anim_frames[unit.anim_frame] | 0;
                if (hasFlip !== 0) {
                    if (dir8f > 4) {
                        out.flip = 1;
                        dir8f = 8 - dir8f;
                    }
                    out.frame = totalPhases * 5 + 9 + af + idlePhases * dir8f;
                } else {
                    out.frame = af + idlePhases * dir8f + 16 + totalPhases * 8;
                }
            }
            break;
        }
        case 1: {
            // Walking.
            const af = info.move_anim_frames[rem(unit.anim_frame, info.move_anim_length)] | 0;
            if (hasFlip === 0) {
                out.frame = af + dir8f * moveTotal + 16 + moveBegin;
            } else {
                out.frame = af + dir8f * moveTotal + 9 + moveBegin;
            }
            break;
        }
        case 3:
        case 7:
        case 8: {
            // Attacking.
            const af = info.attack_anim_frames[unit.anim_frame] | 0;
            if (hasFlip === 0) {
                out.frame = af + info.attack_phases * dir8f + 16 + moveTotal * 8;
            } else {
                out.frame = af + info.attack_phases * dir8f + 9 + moveTotal * 5;
            }
            break;
        }
        case 5: {
            let dir16 = rawDir & 0xf;
            if (hasFlip !== 0 && dir16 > 8) {
                out.flip = 1;
                dir16 = 16 - dir16;
            }
            out.frame = dir16;
            break;
        }
        case 6: {
            // Dying.
            out.type_id = info.dying;
            const dinfo = unitInfo(out.type_id);
            out.file_idx = dinfo.file_idx;
            const dmove = dinfo.move_begin_phases + dinfo.move_phases;
            if (dinfo.flip !== 0) {
                if (dir8 > 4) {
                    out.flip = 1;
                    dir8 = 8 - dir8;
                }
                out.frame = (dinfo.attack_phases + dmove) * 5 + dinfo.dying_phases * dir8 + 9 +
                    idiv(unit.anim_frame, 2);
            } else {
                out.frame = dinfo.dying_phases * dir8 + 16 + (dinfo.attack_phases + dmove) * 8 +
                    idiv(unit.anim_frame, 2);
            }
            break;
        }
        default:
            out.frame = 0;
            break;
    }
    return out;
}

// The palette CUnit::Draw (editor: 40c770) draws with: the owner's player colour for a type
// without a palette of its own, else the type's one palette, or the one its face selects.
function unitDrawPalette(unit, sprite, graphics) {
    const palCount = unitInfo(unit.type_id).palette_count;
    if (palCount === 0) {
        return playerPalette(unit, graphics);
    }
    return graphics.unitPalette(sprite.type_id, palCount === 1 ? 0 : unit.face - 1);
}

// The sprite sheet of the unit, loaded on first use as UnitSpriteFile::Load (editor: 4115e0).
function unitSheet(sprite, graphics) {
    if (sprite.file_idx < 0 || sprite.file_idx >= graphics.unitSheets.length) {
        throw new RangeError('unit sheet ' + sprite.file_idx + ' is not in the registry');
    }
    return graphics.unitSheet(sprite.file_idx);
}

// CUnit::Draw (editor: 40c770)
function drawUnit(surface, unit, light, graphics) {
    const sprite = computeUnitSpriteFrame(unit);
    const pal = unitDrawPalette(unit, sprite, graphics);
    const uinfo = unitInfo(sprite.type_id);
    if ((unit.unit_flags & 1) === 0) {
        const sheet = unitSheet(sprite, graphics);
        const w = sheet.sprites.getWidth(sprite.frame);
        const h = sheet.sprites.getHeight(sprite.frame);
        const dx = unit.screen_center_x - (idiv(w, 2) + (uinfo.center_x - idiv(uinfo.width, 2)));
        const dy = unit.screen_center_y - unit.altitude - unit.z - (idiv(h, 2) + (uinfo.center_y - idiv(uinfo.height, 2)));
        sheet.sprites.drawWithPalette(surface, dx, dy, sprite.frame, light, pal, sprite.flip);

        const wb = sheet.spritesb.getWidth(sprite.frame);
        const hb = sheet.spritesb.getHeight(sprite.frame);
        const dxb = unit.screen_center_x - (idiv(wb, 2) + (uinfo.center_x - idiv(uinfo.width, 2)));
        const dyb = unit.screen_center_y - unit.altitude - unit.z - (idiv(hb, 2) + (uinfo.center_y - idiv(uinfo.height, 2)));
        // Unit type 0x45 shows its overlay whatever the overlay flag says.
        if (g.drawOverlay !== 0 || unit.type_id === 0x45) {
            sheet.spritesb.drawWithPaletteBlend(surface, dxb, dyb, sprite.frame, light, pal, sprite.flip);
        }
    } else {
        // Custom sprites: the editor never loads any (custom_sprites stays null), so a unit
        // flagged for them stops it when it is drawn.
        throw new Error('unit #' + unit.id + ' uses custom sprites, which the editor has none of');
    }
}

// CUnit::DrawShadow (editor: 40cf30). A ground unit casts a sheared shadow; a flying unit's
// shadow lies flat under it (drawn brightened, offset by the shear).
function drawUnitShadow(surface, unit, ctx, graphics) {
    const ang = g.showTimeOfDay !== 0 ? renderSunAngle() : ctx.sun_angle * (2.0 / 3.0);
    const tilt = toInt32(Math.tan(ang) * 65536.0);

    const sprite = computeUnitSpriteFrame(unit);
    const uinfo = unitInfo(sprite.type_id);
    if ((unit.unit_flags & 1) !== 0) {
        throw new Error('unit #' + unit.id + ' uses custom sprites, which the editor has none of');
    }
    const sheet = unitSheet(sprite, graphics);
    const h0 = sheet.sprites.getHeight(sprite.frame);
    const hOff = idiv(h0, 2) + idiv(uinfo.height, 2) - uinfo.center_y;
    const shift = toInt32(hOff * Math.tan(ang));
    const isAir = unit instanceof AirUnit;

    const w = sheet.sprites.getWidth(sprite.frame);
    const h = sheet.sprites.getHeight(sprite.frame);
    const dx = unit.screen_center_x - (idiv(w, 2) + (uinfo.center_x - idiv(uinfo.width, 2))) - shift;
    const dy = unit.screen_center_y - (idiv(h, 2) + (uinfo.center_y - idiv(uinfo.height, 2))) - unit.altitude;
    if (isAir) {
        sheet.sprites.drawBrightened(surface, dx + shift + idiv(tilt, 2000), dy, sprite.frame, g.shadowLevel, sprite.flip);
    } else {
        sheet.sprites.drawShadowed(surface, dx, dy, sprite.frame, g.shadowLevel, tilt, sprite.flip);
    }

    const wb = sheet.spritesb.getWidth(sprite.frame);
    const hb = sheet.spritesb.getHeight(sprite.frame);
    const dxb = unit.screen_center_x - (idiv(wb, 2) + (uinfo.center_x - idiv(uinfo.width, 2))) - shift;
    const dyb = unit.screen_center_y - (idiv(hb, 2) + (uinfo.center_y - idiv(uinfo.height, 2))) - unit.altitude;
    if (g.drawOverlay !== 0) {
        if (isAir) {
            sheet.spritesb.drawBrightened(surface, dxb + shift + idiv(tilt, 2000), dyb, sprite.frame, g.shadowLevelB,
                sprite.flip);
        } else {
            sheet.spritesb.drawShadowed(surface, dxb, dyb, sprite.frame, g.shadowLevelB, tilt, sprite.flip);
        }
    }
}

// CUnit::DrawSelection (editor: 40d7e0)
function drawUnitSelection(surface, unit, graphics) {
    const info = unitInfo(unit.type_id);
    const x1 = (info.selection_x1 - info.center_x) + unit.screen_center_x;
    const x2 = (info.selection_x2 - info.center_x) + unit.screen_center_x;
    let y = (info.selection_y1 - info.center_y) - unit.altitude - unit.z + unit.screen_center_y;

    graphics.ballBmp.drawSubRectMasked(surface, x1, y - 2, 0, 0, 4, 4);
    graphics.ballBmp.drawSubRectMasked(surface, x2 - 4, y - 2, 0, 0, 4, 4);

    const [cHi, cMid, cLo] = healthColors(unit.hp, unit.max_hp);
    const span = x2 - x1 - 8;
    let barW = idiv(span * unit.hp, unit.max_hp);
    if (barW === 0 && unit.hp !== 0) {
        barW = 1;
    }
    drawHealthBar(surface, x1, x2, y, barW, cHi, cMid, cLo);

    if (unit.max_mana > 0) {
        y += 4;
        const mHi = makeRgb16(0, 0, 0xff);
        const mMid = makeRgb16(0, 0, 0xc0);
        const mLo = makeRgb16(0, 0, 0x80);
        let manaW = idiv(span * unit.mana, unit.max_mana);
        if (manaW === 0) {
            manaW = 1;
        }
        graphics.ballBmp.drawSubRectMasked(surface, x1, y - 2, 0, 0, 4, 4);
        graphics.ballBmp.drawSubRectMasked(surface, x2 - 4, y - 2, 0, 0, 4, 4);
        drawHealthBar(surface, x1, x2, y, manaW, mHi, mMid, mLo);
    }
}

// ---------------------------------------------------------------------------
// DrawEntities
// ---------------------------------------------------------------------------

// CMapEditorView::DrawEntities (editor: 41af50). Three passes: the shadows of the structures
// (back rows first, right to left), then every cell back to front with its corpse, backpack,
// structure, unit, air unit and the map object (a tree, a bush) on top of them, then the
// selection boxes and the ID labels.
export function drawEntities(view, map, graphics, surface) {
    const objects = map.objects;
    const mw = map.width;
    const viewTilesX = view.view_tiles_x;
    const viewTilesY = view.view_tiles_y;
    const gridStructures = view.grid_structures;
    const gridUnits = view.grid_units;
    const gridLayer3 = view.grid_layer3;
    const gridBackpacks = view.grid_backpacks;
    const gridCorpses = view.grid_corpses;
    const tileHeights = view.tile_heights;
    const inView = (tx, ty) => ty >= 0 && ty < viewTilesY + 4 && tx >= 0 && tx < viewTilesX;
    view.hit_rects = [];
    view.hit_ids = [];
    // EditorView_GetContext, once for every object of the frame.
    const ctx = viewContext(view, map);

    // Pass 1: structure shadows.
    for (let ty = -1; ty < viewTilesY + 5; ty++) {
        for (let tx = viewTilesX; tx >= -1; tx--) {
            if (inView(tx, ty)) {
                const st = gridStructures[viewTilesX * ty + tx];
                // A bridge casts no shadow (40c070).
                if (st !== null && !(st instanceof Bridge)) {
                    drawStructureShadow(surface, st, ctx, tx, ty, graphics);
                }
            }
        }
    }

    // Pass 2: corpses, backpacks, structures, units, and map objects.
    const lightLevel = g.showTimeOfDay !== 0 ? (g.ambientLight >> 2) : ((map.darkness & 0xff) >> 2);
    for (let ty = -1; ty < viewTilesY + 5; ty++) {
        const my = view.scroll_y + ty;
        for (let tx = viewTilesX; tx >= -1; tx--) {
            const px = tx * 32;
            const py = ty * 32;
            const mx = view.scroll_x + tx;

            if (inView(tx, ty)) {
                const cell = viewTilesX * ty + tx;
                const corpse = gridCorpses[cell];
                const pack = gridBackpacks[cell];
                const unit = gridUnits[cell];
                const air = gridLayer3[cell];
                const st = gridStructures[cell];

                if (corpse !== null) {
                    drawCorpseShadow(surface, corpse, ctx, graphics);
                    drawCorpse(surface, corpse, lightLevel, graphics);
                }
                if (pack !== null) {
                    drawBackpackShadow(surface, pack, ctx, graphics);
                    drawBackpack(surface, pack, lightLevel, graphics);
                }
                if (st !== null) {
                    drawStructureKind(surface, st, ctx, tx, ty, lightLevel, graphics);
                }
                if (unit !== null) {
                    addHitRect(view, unit, graphics);
                    drawUnitShadow(surface, unit, ctx, graphics);
                    drawUnit(surface, unit, lightLevel, graphics);
                }
                if (air !== null) {
                    addHitRect(view, air, graphics);
                    drawUnitShadow(surface, air, ctx, graphics);
                    drawUnit(surface, air, lightLevel, graphics);
                }
            }

            if (mx >= 0 && mx < mw && my >= 0 && my < map.height) {
                const objVal = objects[my * mw + mx];
                if (objVal !== 0) {
                    drawMapObject(surface, map, objVal, px, py, tileHeights[(viewTilesX + 2) * (ty + 1) + tx + 1],
                        lightLevel, graphics);
                }
            }
        }
    }

    // Pass 3: selection boxes and ID labels.
    for (let ty = 0; ty < viewTilesY + 4; ty++) {
        for (let tx = viewTilesX - 1; tx >= 0; tx--) {
            const cell = viewTilesX * ty + tx;
            const st = gridStructures[cell];
            const unit = gridUnits[cell];
            const air = gridLayer3[cell];

            if (st !== null) {
                if (st.is_selected !== 0) {
                    drawStructureSelection(surface, st, ctx, tx, ty, graphics);
                }
                if (g.showIdLabels !== 0) {
                    drawIdLabel(surface, st, graphics);
                }
            }
            if (unit !== null) {
                if (unit.is_selected !== 0) {
                    drawUnitSelection(surface, unit, graphics);
                }
                if (g.showIdLabels !== 0) {
                    drawIdLabel(surface, unit, graphics);
                }
            }
            if (air !== null) {
                if (air.is_selected !== 0) {
                    drawUnitSelection(surface, air, graphics);
                }
                if (g.showIdLabels !== 0) {
                    drawIdLabel(surface, air, graphics);
                }
            }
        }
    }
}

// A corpse is whatever lies on the corpse layer: a unit (CUnit::Draw / DrawShadow) or a
// backpack (CBackPack has corpse_state 0, so it never lands there, but the layer is generic).
function drawCorpse(surface, obj, light, graphics) {
    if (obj instanceof Unit) {
        drawUnit(surface, obj, light, graphics);
    } else if (obj instanceof Backpack) {
        drawBackpack(surface, obj, light, graphics);
    }
}

function drawCorpseShadow(surface, obj, ctx, graphics) {
    if (obj instanceof Unit) {
        drawUnitShadow(surface, obj, ctx, graphics);
    } else if (obj instanceof Backpack) {
        drawBackpackShadow(surface, obj, ctx, graphics);
    }
}

// The grid holds structures and bridges; the bridges draw their own nine-slice and cast no
// shadow (40c070).
function drawStructureKind(surface, obj, ctx, tx, ty, light, graphics) {
    if (obj instanceof Bridge) {
        if (obj instanceof VerticalBridge) {
            drawVerticalBridge(surface, obj, ctx, tx, ty, light, graphics);
        } else {
            drawHorizontalBridge(surface, obj, ctx, tx, ty, light, graphics);
        }
        return;
    }
    drawStructure(surface, obj, ctx, tx, ty, light, graphics);
}

// The selection rectangle of a unit, kept for hit testing (DrawEntities, editor: 41af50).
function addHitRect(view, unit, graphics) {
    const info = unitInfo(unit.type_id);
    view.hit_rects.push([info.selection_x1 + unit.screen_center_x - info.center_x,
        info.selection_y1 + unit.screen_center_y - info.center_y - unit.altitude - unit.z,
        info.selection_x2 + unit.screen_center_x - info.center_x,
        info.selection_y2 + unit.screen_center_y - info.center_y - unit.altitude - unit.z]);
    view.hit_ids.push(unit.id);
}

// The map object of a tile (DrawEntities, editor: 41af50, the objects plane): its shadow, the
// shadow of its overlay, the sprite, then the overlay brightened and blended.
function drawMapObject(surface, map, objVal, px, py, baseH, lightLevel, graphics) {
    const oinfo = g.assets.objects[objVal - 1];
    if (oinfo === undefined || oinfo === null) {
        return;
    }
    const fileIdx = oinfo.file_idx;
    if (fileIdx < 0 || fileIdx >= g.assets.object_files.length) {
        return;
    }
    const sheet = graphics.objectSheet(fileIdx);
    const sprites = sheet.sprites;
    const spritesb = sheet.spritesb;
    if (sprites === null || spritesb === null) {
        return;
    }

    const useTod = g.showTimeOfDay !== 0;
    const sunRad = useTod ? renderSunAngle() : map.sun_angle * 0.017453292519943295;
    const sunTan = Math.tan(sunRad);
    const shadowSkew = toInt32(sunTan * (useTod ? 65536.0 : 256.0));

    const frame = oinfo.sprite_idx;
    const animLen = oinfo.anim_length;

    const shH = sprites.getHeight(frame);
    const shOffX = toInt32((idiv(shH, 2) + (idiv(oinfo.height, 2) - oinfo.center_y)) * sunTan);

    const w0 = sprites.getWidth(0);
    const h0 = sprites.getHeight(0);
    const shX = px - (idiv(w0, 2) + (oinfo.center_x - idiv(oinfo.width, 2))) - shOffX + 16;
    const shY = py + (idiv(oinfo.height, 2) - oinfo.center_y - idiv(h0, 2)) - baseH + 16;

    const objShadow = useTod ? g.shadowLevel : 4;
    const objShadowB = useTod ? g.shadowLevelB : 2;
    sprites.drawShadowed(surface, shX, shY, animLen !== 0 ? 0 : frame, objShadow, shadowSkew, 0);

    if (g.drawOverlay !== 0) {
        const wb0 = spritesb.getWidth(0);
        const hb0 = spritesb.getHeight(0);
        const shXb = px - (idiv(wb0, 2) + (oinfo.center_x - idiv(oinfo.width, 2))) - shOffX + 16;
        const shYb = py + (idiv(oinfo.height, 2) - oinfo.center_y - idiv(hb0, 2)) - baseH + 16;
        spritesb.drawShadowed(surface, shXb, shYb, animLen !== 0 ? 0 : frame, objShadowB, shadowSkew, 0);
    }

    const wf = sprites.getWidth(frame);
    const hf = sprites.getHeight(frame);
    const dx = px - (idiv(wf, 2) + (oinfo.center_x - idiv(oinfo.width, 2))) + 16;
    const dy = py + (idiv(oinfo.height, 2) - oinfo.center_y - idiv(hf, 2)) - baseH + 16;
    sprites.drawWithPalette(surface, dx, dy, frame, lightLevel, sprites.palette, 0);

    if (g.drawOverlay !== 0) {
        const wbf = spritesb.getWidth(frame);
        const hbf = spritesb.getHeight(frame);
        const dxb = px - (idiv(wbf, 2) + (oinfo.center_x - idiv(oinfo.width, 2))) + 16;
        const dyb = py + (idiv(oinfo.height, 2) - oinfo.center_y - idiv(hbf, 2)) - baseH + 16;
        if (useTod) {
            spritesb.drawWithPaletteBlend(surface, dxb, dyb, frame, lightLevel, sprites.palette, 0);
        } else {
            spritesb.drawBrightened(surface, dxb, dyb, frame, 8, 0);
            const blendLvl = lightLevel > 8 ? lightLevel : 8;
            spritesb.drawWithPaletteBlend(surface, dxb, dyb, frame, blendLvl, sprites.palette, 0);
        }
    }
}
