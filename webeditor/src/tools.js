// The tools of the view: src/editor/editor_view.cpp. The mouse handlers (OnLButtonDown,
// OnMouseMove, OnLButtonUp, OnRButtonDown, OnRButtonUp), the clipboard of the selection
// (SerializeSelection), the commands on the heights and tiles, and the map properties and
// map info dialogs' OK. No DOM: the page hands pixel positions and button flags in and gets
// back whether the map changed.
//
// A handler works on a document (document.js EditorDocument): its map and undo history. It
// returns { changed, message }: changed says the frame is stale, message is the text of the
// message box the editor would have shown.
import { g, HUMAN, MONSTER, isInn, isPointer, isShop, structureSize, unitTileSize } from './globals.js';
import { Backpack, Bridge, Player, SackData, Structure, Unit, toI16 } from './model.js';
import { idiv } from './bytes.js';
import { recalcLighting, copyLightToDyn } from './lighting.js';
import { updateTimeOfDay } from './daylight.js';
import { rand } from './random.js';
import { DialogModel, EditControl, SliderControl } from './controls.js';
import { LocateDialog, MusicDialog, SackPropsDialog, StructEffectDialog, TileEffectDialog, dialogHost } from './entity_dialogs.js';
import { TriggersDialog } from './entity_dialogs_scripts.js';
import { MAP_BORDER, SCROLL_MIN_X, SCROLL_MIN_Y } from './terrain.js';

// Playable-area guards: the 8-tile border is marked impassable on the server, dropped on reload
// for structures/bridges, and flagged by the client's coordinate assert.
export function tileInPlayable(map, tx, ty) {
    return tx >= MAP_BORDER && ty >= MAP_BORDER &&
        tx < map.width - MAP_BORDER && ty < map.height - MAP_BORDER;
}

export function unitFitsPlayable(map, tx, ty, size) {
    return tx >= MAP_BORDER && ty >= MAP_BORDER &&
        tx + size <= map.width - MAP_BORDER && ty + size <= map.height - MAP_BORDER;
}

// Matches MapData::addStructureFromLoad / addBridge (strict `< width - 8` on the far edge).
export function structureFitsPlayable(map, tx, ty, width, height) {
    return tx >= MAP_BORDER && ty >= MAP_BORDER &&
        tx + width < map.width - MAP_BORDER && ty + height < map.height - MAP_BORDER;
}

function clampBridgeSize(map, bridge, bw, bh) {
    const bx = idiv(bridge.x, 256);
    const by = idiv(bridge.y, 256);
    const maxW = Math.max(2, map.width - MAP_BORDER - 1 - bx);
    const maxH = Math.max(2, map.height - MAP_BORDER - 1 - by);
    return [
        Math.max(2, Math.min(bw, maxW)),
        Math.max(2, Math.min(bh, maxH)),
    ];
}

// The tool command ids of editor_state.cpp (g_ActiveTool).
export const TOOL_TILE_VARIANT = 0x8007;
export const TOOL_HEIGHT = 0x8008;
export const TOOL_TERRAIN = 0x8009;
export const TOOL_ROAD = 0x8025;
export const TOOL_OBJECT = 0x8028;
export const TOOL_SELECT = 0x8032;
export const TOOL_STRUCTURE = 0x8043;
export const TOOL_BRIDGE = 0x8049;
export const TOOL_UNIT = 0x804a;
export const TOOL_ITEMS = 0x8052;
export const TOOL_LOGIC = 0x8053;
export const TOOL_MUSIC = 0x8067;
// ID_EDIT_PASTE: the tool the next left click pastes under.
export const TOOL_PASTE = 0xe125;

// The mouse message flags (winuser.h).
export const MK_LBUTTON = 0x0001;
export const MK_RBUTTON = 0x0002;
export const MK_SHIFT = 0x0004;

// TerrainBrushToTileId (editor_view.cpp): the tile the terrain brush paints, by the brush's
// command id (CChildFrame::OnTerrain*, editor_frames.cpp). The names are the editor's.
export function terrainBrushToTileId(brushId) {
    switch (brushId) {
        case 0x8014: return 0x14;      // "Water"
        case 0x8015: return 0x91;      // "Sand"
        case 0x8017: return 0x51;      // "Road"
        case 0x8018: return 0x191;     // "Dirt"
        case 0x8019: return 0x111;     // "Rock"
        case 0x801a: return 0xd1;      // "Swamp"
        case 0x801e: return 0x1d1;     // "Snow"
        case 0x8020: return 0x211;     // "HighRock"
        case 0x8054: return 0x311;     // "Extra"
        default: return 0x11;          // 0x8013 "Grass"
    }
}

// What a change to the header of the map is followed by (CMapEditorView::OnMapProps, editor:
// 41c100): the light is computed again, with the palettes rebuilt when the time of day is
// shown. hooks.reloadPalettes() is ReloadAllPalettes.
function relightAfterHeaderChange(map, hooks) {
    if (g.showTimeOfDay === 0) {
        recalcLighting(map, 0, 0, 0, 0);
    } else {
        updateTimeOfDay(map.time_in_minutes);
        recalcLighting(map, 0, 0, 0, 0);
        if (hooks !== null && hooks !== undefined) {
            hooks.reloadPalettes();
        }
    }
    copyLightToDyn(map);
}

// CMapEditorView::OnMapInfo's level (editor: 420fc0): the level of the map's player-one
// units, read off the last character of the monster's name or the best skill of a hero, one
// less if it is above one. A unit with no matching template keeps the level of the unit before.
export function computeMapLevel(map) {
    let computedLevel = 1;
    let visited = 0;
    let key = 1;
    let unitLvl = 1;
    while (visited < map.objects_by_id.size) {
        const object = map.objects_by_id.get(key);
        if (object !== undefined) {
            visited++;
            if (object instanceof Unit && object.player !== null && object.player.diplomacy.length > 0 &&
                object.player.diplomacy[0] === 1) {
                if ((object.unit_flags & 0x10) === 0) {
                    for (const monster of g.assets.monster_templates) {
                        if (monster[2] === object.server_id) {
                            const name = monster[4];
                            const ch = name.length === 0 ? 0 : name.charCodeAt(name.length - 1);
                            unitLvl = (ch < 0x31 || ch > 0x35) ? 1 : ch - 0x30;
                        }
                    }
                } else {
                    for (const human of g.assets.human_templates) {
                        if (human[1] === object.server_id) {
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
                if (unitLvl > computedLevel) {
                    computedLevel = unitLvl;
                }
            }
        }
        key++;
    }
    if (computedLevel > 1) {
        computedLevel--;
    }
    return computedLevel;
}

// The text helpers of text.js, re-exported for the callers that took them from here.
import { fieldString, strcpyText } from './text.js';
export { encodeCp1251, fieldString, strcpyText } from './text.js';

// The players dialog (CPlayersDlg, editor_dialogs_items.cpp) without its window: the fields
// the dialog shows, and what its buttons do to the map's players, in place, inside the undo
// transaction CMapEditorView::OnEditPlayers (editor: 420b10) has open.
export class PlayersDialog {
    constructor(map) {
        this.players = map.players;
        this.active = map.light_dirty - 1;
        this.isHuman = 0;
        this.flagBit1 = 0;
        this.money = 0;
        this.colorIdx = 0;
        this.playerName = '';
        this.show();
    }

    // OnInitDialog and the second half of OnSelChangePlayer: the fields of the active player.
    show() {
        const current = this.players[this.active];
        this.isHuman = current.flags & 1;
        this.flagBit1 = (current.flags >>> 0) >> 1 & 1;
        this.money = current.money;
        this.colorIdx = current.color_idx;
        this.playerName = fieldString(current.name);
    }

    // The first half of OnSelChangePlayer, and OnAddPlayer and OnOK: the fields go back to the
    // player they belong to. OnSelChangePlayer leaves the name of the first player alone.
    storeActive(writeName) {
        const current = this.players[this.active];
        current.flags = this.isHuman | (this.flagBit1 << 1);
        current.money = this.money;
        current.color_idx = this.colorIdx;
        if (writeName) {
            strcpyText(current.name, this.playerName);
        }
    }

    // OnSelChangePlayer (editor: 42d770)
    select(index) {
        this.storeActive(this.active !== 0);
        this.active = index;
        this.show();
    }

    // OnAddPlayer (editor: 42d970): a "New Player N", human, with 5000 money. Sixteen at most.
    addPlayer() {
        this.storeActive(true);
        if (this.players.length >= 16) {
            return false;
        }
        const player = new Player(this.players.length + 1, this.players.length);
        this.players.push(player);
        player.flags = 1;
        player.money = 5000;
        strcpyText(player.name, 'New Player ' + (player.id - 1));
        this.active = this.players.length - 1;
        // The quest flag stays as the player before had left it: OnAddPlayer does not read
        // the new player's.
        this.isHuman = player.flags;
        this.money = player.money;
        this.colorIdx = player.color_idx;
        this.playerName = fieldString(player.name);
        return true;
    }

    // OnDeletePlayer (editor: 42dcc0): the first player stays; the ids are counted again.
    deletePlayer() {
        if (this.active <= 0) {
            return false;
        }
        this.players.splice(this.active, 1);
        this.active -= 1;
        for (let i = 0; i < this.players.length; i++) {
            this.players[i].id = i + 1;
        }
        this.show();
        return true;
    }

    // OnOK (editor: 42dbd0)
    ok() {
        this.storeActive(true);
        for (let i = 0; i < this.players.length; i++) {
            this.players[i].id = i + 1;
        }
    }
}

// The diplomacy dialog (CDiplomacyDlg, IDD_DIPLOMACY) without its window: the relations of one
// player to all sixteen slots, as its radio buttons (0 enemy, 1 neutral, 2 alliance, -1 none
// checked) and vision check boxes hold them.
export class DiplomacyDialog {
    // CPlayersDlg::OnDiplomacy (editor: 42de10): the active player's diplomacy, read for the
    // slots the map has players in; the slots behind them keep "none" and are zeroed by OK.
    constructor(players, activeIndex) {
        const current = players[activeIndex];
        this.playerName = fieldString(current.name);
        this.names = new Array(16).fill('');
        this.relations = new Array(16).fill(-1);
        this.vision = new Array(16).fill(0);
        for (let j = 0; j < 16; j++) {
            if (j < players.length) {
                this.names[j] = fieldString(players[j].name);
                const dip = current.diplomacy[j];
                const rel = dip & 3;
                this.relations[j] = rel === 0 ? 1 : ((rel === 1 || rel !== 2) ? 0 : 2);
                this.vision[j] = (dip & 0x10) >> 4;
            }
        }
    }

    // The IDOK branch of OnDiplomacy: every slot, the ones without a player too.
    store(player) {
        for (let j = 0; j < 16; j++) {
            const r = this.relations[j] & 3;
            const dipBits = r === 0 ? 1 : ((r === 1 || r !== 2) ? 0 : 2);
            player.diplomacy[j] = (this.vision[j] << 4) | dipBits;
        }
    }
}

// The 0x2000 flag of a tile flipped: the right button on the terrain tool.
function flippedTileFlag(map, tx, ty) {
    const tile = map.getTile(tx, ty);
    map.setTile(tx, ty, (tile & 0x2000) === 0 ? tile | 0x2000 : tile & 0xdfff);
}

export class ViewTools {
    constructor() {
        // The clipboard: what SerializeSelection stored. The page has no system clipboard.
        this.clipboard = null;
        // The placement bars of the editor's main frame (entity_bars.js), and what the
        // minimap's rebuild is in the page. None of them in a test unless it makes them.
        this.structBar = null;
        this.unitBar = null;
        this.rebuildMinimap = () => {};
    }

    // The tile a pixel of the client area is on: the first lines of every mouse handler.
    static tileAt(view, point) {
        return {
            tx: Math.trunc(point.x / 32) + view.scroll_x,
            ty: view.hitTestTileY(point.x, point.y) + view.scroll_y,
        };
    }

    // CMapEditorView::OnToolSelectRect (editor: 4213b0): the tool comes on and the selection
    // is cleared; the tool ends with the second click or the right button.
    selectRectTool(view) {
        g.prevActiveTool = g.activeTool;
        g.activeTool = TOOL_SELECT;
        view.sel_x1 = 0;
        view.sel_y1 = 0;
        view.sel_x2 = 0;
        view.sel_y2 = 0;
    }

    // OnUpdateEditCutCopy (editor: 41ff40) enables the commands when IsRectEmpty says the
    // selection has an area: a line of tiles, or one corner alone, has none.
    static selectionEmpty(view) {
        return view.sel_x2 <= view.sel_x1 || view.sel_y2 <= view.sel_y1;
    }

    // CMapEditorView::OnLButtonDown (editor: 41e090)
    lButtonDown(doc, view, point, flags) {
        const map = doc.map;
        doc.beginUndoTransaction();

        g.mouseDownButton = 1;
        const { tx, ty } = ViewTools.tileAt(view, point);
        g.lastTileX = tx;
        g.lastTileY = ty;

        let changed = false;
        switch (g.activeTool) {
            case TOOL_HEIGHT:
                g.mouseDownX = point.x;
                g.mouseDownY = point.y;
                g.maxDragRadius = 0;
                break;
            case TOOL_TERRAIN:
                if ((flags & MK_SHIFT) === 0) {
                    map.setTile(tx, ty, terrainBrushToTileId(g.activeTerrainTile));
                    map.autoTile(tx, ty);
                    changed = true;
                }
                break;
            case TOOL_STRUCTURE:
                // The structure under the pressed tile is what a drag would move, taken by
                // the tile it was caught at.
                g.dragTerrainFirst = 1;
                g.draggedObjKey = map.findObjectAtTile(tx, ty);
                if (g.draggedObjKey !== 0) {
                    const object = map.lookupObject(g.draggedObjKey);
                    if (object !== null) {
                        g.dragOffsetX = tx - idiv(object.x, 256);
                        g.dragOffsetY = ty - idiv(object.y, 256);
                    }
                }
                break;
            case TOOL_BRIDGE:
                // A bridge of 2 x 3, 100 hits, the active player's, type 33 (vertical); the
                // drag that follows sizes it. With Shift nothing is added.
                if ((flags & MK_SHIFT) === 0) {
                    g.mouseDownX = point.x;
                    g.mouseDownY = point.y;
                    g.activeBridge = map.addBridge(tx, ty, 100, map.light_dirty, 2, 3, 33);
                    changed = g.activeBridge !== null;
                }
                g.dragTerrainFirst = 1;
                break;
            case TOOL_OBJECT:
            case TOOL_LOGIC:
                g.dragTerrainFirst = 1;
                break;
            case TOOL_UNIT:
                g.dragTerrainFirst = 1;
                g.draggedObjKey = map.findObjectAtTile(tx, ty);
                break;
            default:
                break;
        }
        return { changed, message: null };
    }

    // CMapEditorView::OnMouseMove (editor: 41c580), without the status bar text, which comes
    // back as status.
    mouseMove(doc, view, point, flags) {
        const map = doc.map;
        g.lastMouseX = point.x;
        g.lastMouseY = point.y;

        const { tx, ty } = ViewTools.tileAt(view, point);
        const hitId = map.findObjectAtTile(tx, ty);
        const status = hitId === 0 ? 'x = ' + tx + ', y = ' + ty : 'x = ' + tx + ', y = ' + ty + ', ID = ' + hitId;

        let changed = false;
        if (g.mouseDownButton !== 0) {
            if ((flags & (MK_LBUTTON | MK_RBUTTON)) === 0) {
                // The button went up where the view did not see it.
                g.mouseDownButton = 0;
                g.dragHeightActive = 0;
                doc.commitUndoTransaction();
            } else if (flags === MK_RBUTTON) {
                if (g.activeTool === TOOL_HEIGHT) {
                    if (tx !== g.lastTileX || ty !== g.lastTileY) {
                        // The height of the pressed tile is carried over to this one.
                        map.setHeight(tx, ty, map.getHeight(g.lastTileX, g.lastTileY));
                        g.brushRadius = 2;
                        map.smoothHeights(tx, ty);
                        if (g.flattenUnderStruct !== 0) {
                            map.flattenStructuresNear(tx, ty);
                        }
                        recalcLighting(map, tx - 2, ty - 6, tx + 2, ty + 6);
                        copyLightToDyn(map);
                        changed = true;
                        g.dragHeightActive = 0;
                    }
                } else if (g.activeTool === TOOL_TERRAIN) {
                    if (g.dragTerrainFirst !== 0 || tx !== g.lastTileX || ty !== g.lastTileY) {
                        flippedTileFlag(map, tx, ty);
                        changed = true;
                        g.dragTerrainFirst = 0;
                        g.lastTileX = tx;
                        g.lastTileY = ty;
                    }
                } else if (g.activeTool === TOOL_BRIDGE && g.dragTerrainFirst !== 0 && g.activeBridge !== null) {
                    // The active bridge is sized from its corner to the tile under the mouse,
                    // kept inside the playable area.
                    const bridge = g.activeBridge;
                    const [bw, bh] = clampBridgeSize(map, bridge, tx - idiv(bridge.x, 256) + 1,
                        ty - idiv(bridge.y, 256) + 1);
                    bridge.setBridgeSize(bw, bh);
                    changed = true;
                }
            } else if (flags === MK_LBUTTON) {
                g.dragHeightActive = 0;
                switch (g.activeTool) {
                    case TOOL_TILE_VARIANT:
                        if (tx !== g.lastTileX || ty !== g.lastTileY) {
                            map.cycleTileVariant(tx, ty);
                            changed = true;
                        }
                        break;
                    case TOOL_HEIGHT: {
                        // Every move starts again from the heights of the last commit.
                        const pending = doc.getPendingHeights();
                        if (pending !== null) {
                            map.heights.set(pending);
                        }
                        const dy = g.mouseDownY - point.y;
                        if (dy !== 0) {
                            // Dragged up: higher. Dragged sideways: a wider brush.
                            const nh = map.getHeight(g.lastTileX, g.lastTileY) + dy;
                            map.setHeight(g.lastTileX, g.lastTileY, nh >= 128 ? 127 : (nh < 0 ? 0 : nh));
                            let rad = Math.trunc(Math.abs(g.mouseDownX - point.x) / 32);
                            if (rad < 1) {
                                rad = 1;
                            }
                            g.brushRadius = rad;
                            if (g.brushRadius > g.maxDragRadius) {
                                g.maxDragRadius = g.brushRadius;
                            }
                            map.smoothHeights(g.lastTileX, g.lastTileY);
                            if (g.flattenUnderStruct !== 0) {
                                map.flattenStructuresNear(g.lastTileX, g.lastTileY);
                            }
                            recalcLighting(map, g.lastTileX - g.maxDragRadius - 1, g.lastTileY - g.maxDragRadius - 4,
                                g.lastTileX + g.maxDragRadius + 1, g.lastTileY + g.maxDragRadius + 4);
                            g.maxDragRadius = g.brushRadius;
                            copyLightToDyn(map);
                            changed = true;
                        } else if (g.maxDragRadius > 0) {
                            recalcLighting(map, g.lastTileX - g.maxDragRadius - 1, g.lastTileY - g.maxDragRadius - 4,
                                g.lastTileX + g.maxDragRadius + 1, g.lastTileY + g.maxDragRadius + 4);
                            g.maxDragRadius = 0;
                            copyLightToDyn(map);
                            changed = true;
                        }
                        break;
                    }
                    case TOOL_TERRAIN:
                        if (tx !== g.lastTileX || ty !== g.lastTileY) {
                            map.setTile(tx, ty, terrainBrushToTileId(g.activeTerrainTile));
                            map.autoTile(tx, ty);
                            changed = true;
                        }
                        break;
                    case TOOL_ROAD:
                        if (tx !== g.lastTileX || ty !== g.lastTileY) {
                            map.applyRoadPattern(tx, ty);
                            changed = true;
                        }
                        break;
                    case TOOL_OBJECT:
                        if (g.dragTerrainFirst !== 0 && (tx !== g.lastTileX || ty !== g.lastTileY)) {
                            map.setObject(tx, ty, g.selectedObjectId);
                            changed = true;
                        }
                        break;
                    case TOOL_STRUCTURE: {
                        // The dragged structure (a bridge too) follows the tile it was
                        // caught by. Its place changes; nothing is removed and added.
                        if (g.draggedObjKey !== 0) {
                            const object = map.lookupObject(g.draggedObjKey);
                            if (object !== null && object instanceof Structure) {
                                const ntx = tx - g.dragOffsetX;
                                const nty = ty - g.dragOffsetY;
                                const [sw, sh] = object instanceof Bridge
                                    ? [object.getTileWidth(), object.getTileHeight()]
                                    : structureSize(object.type_id);
                                if (structureFitsPlayable(map, ntx, nty, sw, sh)) {
                                    const nx = ntx * 256 + 128;
                                    const ny = nty * 256 + 128;
                                    if (object.x !== nx || object.y !== ny) {
                                        g.draggedObjMoved = 1;
                                        object.x = nx;
                                        object.y = ny;
                                        object.draw_x = nx;
                                        object.draw_y = ny;
                                        map.updateOccupancyFlags(1);
                                        changed = true;
                                    }
                                }
                            }
                        }
                        break;
                    }
                    case TOOL_BRIDGE:
                        if (g.dragTerrainFirst !== 0 && g.activeBridge !== null) {
                            // The bridge just placed is sized by how far the mouse went, kept
                            // inside the playable area.
                            const [bw, bh] = clampBridgeSize(map, g.activeBridge,
                                Math.trunc((point.x - g.mouseDownX) / 32) + 1,
                                Math.trunc((point.y - g.mouseDownY) / 32) + 1);
                            g.activeBridge.setBridgeSize(bw, bh);
                            changed = true;
                        }
                        break;
                    case TOOL_UNIT:
                        if (g.draggedObjKey !== 0) {
                            const object = map.lookupObject(g.draggedObjKey);
                            if (object !== null && object instanceof Unit) {
                                if (unitFitsPlayable(map, tx, ty, unitTileSize(object.type_id))) {
                                    const nx = tx * 256 + 128;
                                    const ny = ty * 256 + 128;
                                    if (object.x !== nx || object.y !== ny) {
                                        g.draggedObjMoved = 1;
                                        object.x = nx;
                                        object.y = ny;
                                        object.draw_x = nx;
                                        object.draw_y = ny;
                                        map.updateOccupancyFlags(1);
                                        changed = true;
                                    }
                                }
                            }
                        }
                        break;
                    default:
                        break;
                }
            }
        }
        return { changed, status, message: null, tx, ty };
    }

    // ShowUnitBarForMap / ShowStructBarForMap (editor_view.cpp): the bars get the map's
    // lists, show what they have, and paint, which reads the templates into them again.
    showUnitBarFor(map) {
        if (this.unitBar !== null) {
            this.unitBar.players_ptr = map.players;
            this.unitBar.instances_ptr = map.instances;
            this.unitBar.groups_ptr = map.groups;
            this.unitBar.updateData(false);
            this.unitBar.paint();
        }
    }

    showStructBarFor(map) {
        if (this.structBar !== null) {
            this.structBar.players_ptr = map.players;
            this.structBar.instances_ptr = map.instances;
            this.structBar.updateData(false);
            this.structBar.paint();
        }
    }

    // CMapEditorView::OnRButtonDown (editor: 41cf00). With the bridge tool the bridge under
    // the pressed tile becomes the one a right drag sizes.
    rButtonDown(doc, view, point, flags) {
        const map = doc.map;
        doc.beginUndoTransaction();

        g.mouseDownButton = 1;
        const { tx, ty } = ViewTools.tileAt(view, point);
        g.lastTileX = tx;
        g.lastTileY = ty;
        g.dragTerrainFirst = 1;
        g.mouseDownX = point.x;
        g.mouseDownY = point.y;

        if (g.activeTool === TOOL_BRIDGE) {
            g.activeBridge = null;
            const key = map.findObjectAtTile(tx, ty);
            if (key !== 0) {
                const object = map.lookupObject(key);
                if (object instanceof Bridge) {
                    g.activeBridge = object;
                }
            }
        }
        return { changed: false, message: null };
    }

    // CMapEditorView::OnRButtonUp (editor: 41d0a0): what the right button does with the unit,
    // items and logic tools. A dialog's DoModal is dialogHost.open; where the editor cancels
    // the transaction the document's is cancelled.
    async rButtonUp(doc, view, point, flags) {
        if (g.mouseDownButton === 0) {
            return { changed: false, message: null };
        }
        const map = doc.map;
        g.mouseDownButton = 0;
        g.dragHeightActive = 0;

        const { tx, ty } = ViewTools.tileAt(view, point);
        let changed = false;
        let message = null;

        if (g.activeTool === TOOL_UNIT) {
            // No unit under the tile: the template is the first monster again, with a free id
            // (as InitInstance makes it). A unit: the template becomes a copy of it, and a
            // unit without a server id gets the first matching template's.
            const key = map.findObjectAtTile(tx, ty);
            const monsters = g.assets.monster_templates;
            const humans = g.assets.human_templates;
            if (key === 0) {
                if (g.currentUnitTemplate !== null && monsters.length > 0) {
                    const first = monsters[0];
                    const template = g.currentUnitTemplate;
                    template.angle = 0;
                    template.server_id = first[MONSTER.server_id];
                    template.type_id = first[MONSTER.type_id];
                    template.face = first[MONSTER.face];
                    template.hp = -1;
                    template.max_hp = -1;
                    template.view_range = first[MONSTER.vision];
                    template.player = null;
                    template.group_id = 0;
                    template.sack_idx = -1;
                    template.unit_flags = 0;
                    template.quest_flags = 0;
                    template.id = map.findFreeId() & 0xffff;
                    this.showUnitBarFor(map);
                }
            } else {
                const object = map.lookupObject(key);
                if (object !== null && object instanceof Unit) {
                    g.currentUnitTemplate = object.clone();
                    const template = g.currentUnitTemplate;
                    if (template.server_id === 0) {
                        if (template.type_id < 0x40) {
                            template.unit_flags = (template.unit_flags | 0x10) >>> 0;
                            let idx = 0;
                            for (; idx < humans.length; ++idx) {
                                if (humans[idx][HUMAN.type_id] === template.type_id &&
                                    humans[idx][HUMAN.server_id] >= 100) {
                                    break;
                                }
                            }
                            if (idx < humans.length && humans[idx][HUMAN.type_id] === template.type_id) {
                                template.server_id = humans[idx][HUMAN.server_id];
                            } else if (humans.length > 0) {
                                template.server_id = humans[0][HUMAN.server_id];
                            }
                        } else {
                            template.unit_flags = 0;
                            let idx = 0;
                            for (; idx < monsters.length; ++idx) {
                                if (monsters[idx][MONSTER.type_id] === template.type_id &&
                                    monsters[idx][MONSTER.server_id] >= 100) {
                                    break;
                                }
                            }
                            if (idx < monsters.length && monsters[idx][MONSTER.type_id] === template.type_id) {
                                template.server_id = monsters[idx][MONSTER.server_id];
                            } else if (monsters.length > 0) {
                                template.server_id = monsters[0][MONSTER.server_id];
                            }
                        }
                    }
                    this.showUnitBarFor(map);
                    this.rebuildMinimap();
                    changed = true;
                }
            }
            g.mouseDownButton = 0;
            g.dragTerrainFirst = 0;
        } else if (g.activeTool === TOOL_ITEMS) {
            // The Items Manager on the unit's sack: a new one when the unit has none, which
            // is kept when OK leaves it with an item or money.
            const key = map.findObjectAtTile(tx, ty);
            if (key !== 0) {
                const object = map.lookupObject(key);
                if (object !== null && object instanceof Unit) {
                    if (object.sack_idx === -1) {
                        const sack = new SackData();
                        sack.owner_id = object.id;
                        const accepted = await dialogHost.open('sackprops', new SackPropsDialog(sack, map.effects));
                        if (accepted && (sack.item_ids.length > 0 || sack.money !== 0)) {
                            object.sack_idx = map.sacks.push(sack) - 1;
                        } else {
                            doc.cancelUndoTransaction();
                        }
                    } else {
                        const dialog = new SackPropsDialog(map.sacks[object.sack_idx], map.effects);
                        if (!(await dialogHost.open('sackprops', dialog))) {
                            doc.cancelUndoTransaction();
                        }
                    }
                }
            }
        } else if (g.activeTool === TOOL_LOGIC) {
            // The dialog is CUnitEffectDlg's for a unit, CStructEffectDlg's for a structure,
            // CTileEffectDlg's for an empty tile. The unit's cannot open: its template (283)
            // is in none of the editor's resources, the original's included, so its DoModal
            // fails, which is a cancel.
            const key = map.findObjectAtTile(tx, ty);
            const object = key !== 0 ? map.lookupObject(key) : null;
            let canceled = false;
            if (object !== null) {
                if (object instanceof Unit) {
                    canceled = true;
                }
                if (object instanceof Structure) {
                    const dialog = new StructEffectDialog(map.effects, tx, ty, object.id);
                    if (!(await dialogHost.open('structeffect', dialog))) {
                        canceled = true;
                    }
                }
            } else if (!tileInPlayable(map, tx, ty)) {
                canceled = true;
            } else {
                const dialog = new TileEffectDialog(map.effects, tx, ty, 0);
                if (!(await dialogHost.open('tileeffect', dialog))) {
                    canceled = true;
                }
            }
            if (canceled) {
                doc.cancelUndoTransaction();
            } else {
                changed = true;
            }
        } else if (g.activeTool === TOOL_PASTE) {
            g.activeTool = g.prevActiveTool;
        } else {
            switch (g.activeTool) {
                case TOOL_TERRAIN:
                    if (g.dragTerrainFirst !== 0) {
                        flippedTileFlag(map, tx, ty);
                        changed = true;
                        g.dragTerrainFirst = 0;
                    }
                    break;
                case TOOL_OBJECT:
                    // The object under the pressed tile becomes the brush's object.
                    if (map.getObject(g.lastTileX, g.lastTileY) !== 0) {
                        g.selectedObjectId = map.getObject(g.lastTileX, g.lastTileY);
                    }
                    g.mouseDownButton = 0;
                    g.dragTerrainFirst = 0;
                    break;
                case TOOL_SELECT:
                    if (view.sel_y1 === 0) {
                        g.activeTool = g.prevActiveTool;
                    } else {
                        view.sel_x1 = 0;
                        view.sel_y1 = 0;
                        view.sel_x2 = 0;
                        view.sel_y2 = 0;
                        changed = true;
                    }
                    break;
                case TOOL_STRUCTURE: {
                    // No structure under the tile: the template is the new one again. A
                    // structure: the template takes its place, id, type, player and hits, and
                    // the defaults of its settings become that structure's.
                    const key = map.findObjectAtTile(tx, ty);
                    if (key === 0) {
                        g.currentStructTemplate.init(0xffff, 1, 0, 0, 0, 0, 0, 0, 100);
                        this.showStructBarFor(map);
                    } else {
                        const object = map.lookupObject(key);
                        if (object !== null && object instanceof Structure) {
                            const template = g.currentStructTemplate;
                            template.x = object.x;
                            template.y = object.y;
                            template.id = object.id;
                            template.type_id = object.type_id;
                            template.player = object.player;
                            template.hp = object.hp;
                            if (isInn(object.type_id)) {
                                for (const inn of map.inns) {
                                    if (inn.struct_id === key) {
                                        Object.assign(g.defaultInn, inn);
                                    }
                                }
                            }
                            if (isShop(object.type_id)) {
                                for (const shop of map.shops) {
                                    if (shop.struct_id === key) {
                                        g.defaultShop.struct_id = shop.struct_id;
                                        g.defaultShop.data = shop.data.slice();
                                    }
                                }
                            }
                            if (isPointer(object.type_id)) {
                                for (const pointer of map.pointers) {
                                    if (pointer.struct_id === key) {
                                        Object.assign(g.defaultPointer, pointer);
                                    }
                                }
                            }
                            this.showStructBarFor(map);
                            this.rebuildMinimap();
                            map.updateOccupancyFlags(1);
                            changed = true;
                        }
                    }
                    g.mouseDownButton = 0;
                    g.dragTerrainFirst = 0;
                    break;
                }
                default:
                    break;
            }
        }

        doc.commitUndoTransaction();
        return { changed, message };
    }

    // CMapEditorView::OnLButtonUp (editor: 41e450): with the structure, bridge, unit, items
    // and music tools what the click does; the Logic tool's left button is the Trigger
    // Manager (CTriggersDlg). The structure's hits are the structure bar's typed value when
    // there is a bar (the main frame of the editor; none in a test).
    async lButtonUp(doc, view, point, flags) {
        if (g.mouseDownButton === 0) {
            return { changed: false, message: null };
        }
        const map = doc.map;
        g.mouseDownButton = 0;
        g.dragHeightActive = 0;

        const { tx, ty } = ViewTools.tileAt(view, point);
        const lastTx = g.lastTileX;
        const lastTy = g.lastTileY;
        let changed = false;
        let message = null;

        if (g.activeTool === TOOL_LOGIC) {
            // 0x8053: the Trigger Manager on the tile, with the object under it, if any, for
            // the checks' defaults. Cancel takes the transaction back; OK leaves it to the
            // commit at the end.
            if (g.dragTerrainFirst !== 0) {
                if (!tileInPlayable(map, tx, ty)) {
                    doc.cancelUndoTransaction();
                    g.dragTerrainFirst = 0;
                    return { changed: false, message: null };
                }
                const dialog = new TriggersDialog();
                dialog.map_ptr = map;
                dialog.instances_ptr = map.instances;
                dialog.checks_ptr = map.checks;
                dialog.triggers_ptr = map.triggers;
                dialog.tile_x = tx >>> 0;
                dialog.tile_y = ty;
                const key = map.findObjectAtTile(tx, ty);
                const object = key !== 0 ? map.lookupObject(key) : null;
                if (object !== null) {
                    dialog.group_id = object.group_id;
                    dialog.obj_id = object.id;
                } else {
                    dialog.obj_id = 0;
                    dialog.group_id = 0;
                }
                // DoModal runs OnInitDialog after the members were set.
                dialog.onInitDialog();
                if (!(await dialogHost.open('triggers', dialog))) {
                    doc.cancelUndoTransaction();
                }
                g.dragTerrainFirst = 0;
            }
        } else if (g.activeTool === TOOL_BRIDGE) {
            if ((flags & MK_SHIFT) !== 0) {
                map.removeStructureAt(tx, ty);
                changed = true;
            } else if (g.activeBridge !== null) {
                changed = true;
            }
            g.dragTerrainFirst = 0;
        } else if (g.activeTool === TOOL_UNIT) {
            if (g.dragTerrainFirst !== 0 && g.draggedObjMoved === 0) {
                if ((flags & MK_SHIFT) === 0) {
                    const key = map.findObjectAtTile(lastTx, lastTy);
                    const existing = key !== 0 ? map.lookupObject(key) : null;
                    const template = g.currentUnitTemplate;
                    const unitSize = unitTileSize(template.type_id);
                    const targetTx = existing !== null && existing instanceof Unit ? idiv(existing.x, 256) : lastTx;
                    const targetTy = existing !== null && existing instanceof Unit ? idiv(existing.y, 256) : lastTy;
                    if (!unitFitsPlayable(map, targetTx, targetTy, unitSize)) {
                        doc.cancelUndoTransaction();
                        g.dragTerrainFirst = 0;
                        g.draggedObjMoved = 0;
                        return { changed: false, message: null };
                    }
                    if (existing !== null && existing instanceof Unit) {
                        // A unit is replaced: the template goes in its place, with its id and
                        // its sack, as if loaded; the template is a copy of itself afterwards.
                        template.x = existing.x;
                        template.y = existing.y;
                        template.id = existing.id;
                        template.sack_idx = existing.sack_idx;
                        map.removeUnitAt(lastTx, lastTy);
                        map.addUnitFromLoad(template);
                        g.currentUnitTemplate = template.clone();
                    } else {
                        // An empty tile, or a backpack's: a new unit from the template.
                        template.x = lastTx * 256 + 128;
                        template.y = lastTy * 256 + 128;
                        if ((map.max_group_id >>> 0) < (template.group_id >>> 0)) {
                            map.max_group_id = template.group_id >>> 0;
                        }
                        if (g.randomUnitAngle !== 0) {
                            template.angle = Math.trunc(rand() * 15 / 0x7fff);
                        }
                        template.id = map.findFreeId() & 0xffff;
                        if (template.sack_idx !== -1 && template.sack_idx < map.sacks.length) {
                            // A template with a sack gets a copy of it, and of the magic of
                            // its items.
                            const clonedSack = new SackData(map.sacks[template.sack_idx]);
                            const newSackIdx = map.sacks.push(clonedSack) - 1;
                            template.sack_idx = newSackIdx;
                            for (let ei = 0; ei < clonedSack.effect_indices.length; ei++) {
                                const eff1based = clonedSack.effect_indices[ei];
                                if (eff1based !== 0) {
                                    const clonedEff = map.effects[eff1based - 1].clone();
                                    clonedEff.sack_ptr = clonedSack;
                                    clonedEff.item_idx = ei;
                                    const newEffIdx = map.effects.push(clonedEff) - 1;
                                    clonedSack.effect_indices[ei] = newEffIdx + 1;
                                }
                            }
                            clonedSack.owner_id = template.id;
                        }
                        map.addUnit(template);
                        this.rebuildMinimap();
                    }
                } else {
                    map.removeUnitAt(lastTx, lastTy);
                }
                changed = true;
                g.dragTerrainFirst = 0;
            }
            g.draggedObjMoved = 0;
        } else if (g.activeTool === TOOL_ITEMS) {
            if ((flags & MK_SHIFT) === 0) {
                // An empty tile: the Items Manager on a new backpack, which is placed with a
                // free id when OK leaves it with an item. A backpack's: the manager on its
                // sack.
                const key = map.findObjectAtTile(tx, ty);
                if (key === 0) {
                    if (!tileInPlayable(map, tx, ty)) {
                        doc.cancelUndoTransaction();
                        g.dragTerrainFirst = 0;
                        return { changed: false, message: null };
                    }
                    const sack = new SackData();
                    const accepted = await dialogHost.open('sackprops', new SackPropsDialog(sack, map.effects));
                    if (accepted && sack.item_ids.length > 0) {
                        map.addBackpack(map.findFreeId() & 0xffff, tx, ty, sack);
                        changed = true;
                    } else {
                        doc.cancelUndoTransaction();
                    }
                } else {
                    const object = map.lookupObject(key);
                    if (object !== null && object instanceof Backpack) {
                        const dialog = new SackPropsDialog(map.sacks[object.sack_idx], map.effects);
                        if (!(await dialogHost.open('sackprops', dialog))) {
                            doc.cancelUndoTransaction();
                        }
                    }
                }
                g.dragTerrainFirst = 0;
            } else {
                map.removeBackpackAt(tx, ty);
                changed = true;
                g.dragTerrainFirst = 0;
            }
        } else if (g.activeTool === TOOL_MUSIC) {
            if ((flags & MK_SHIFT) === 0) {
                if (!tileInPlayable(map, lastTx, lastTy)) {
                    doc.cancelUndoTransaction();
                    return { changed: false, message: null };
                }
                // The last region whose corner is the pressed tile is edited, in place; with
                // none, the dialog starts from radius 4 and no melody, and OK adds it.
                let found = map.music.length;
                for (let i = 0; i < map.music.length; i++) {
                    if (map.music[i].data[0] === lastTx && map.music[i].data[1] === lastTy) {
                        found = i;
                    }
                }
                let data;
                if (found === map.music.length) {
                    data = [lastTx, lastTy, 4, -1, -1, -1, -1];
                } else {
                    data = map.music[found].data.slice();
                }
                const dialog = new MusicDialog(data);
                if (await dialogHost.open('music', dialog)) {
                    if (found === map.music.length) {
                        map.music.push({ data: dialog.music_data.slice(0, 7) });
                    } else {
                        map.music[found].data = dialog.music_data.slice(0, 7);
                    }
                }
            } else {
                for (let i = 0; i < map.music.length; i++) {
                    if (map.music[i].data[0] === lastTx && map.music[i].data[1] === lastTy) {
                        map.music.splice(i, 1);
                        i--;
                    }
                }
            }
            changed = true;
        } else if (g.activeTool === TOOL_PASTE) {
            // The 0xE125 branch: the click pastes the clipboard at the pressed tile.
            g.activeTool = g.prevActiveTool;
            if (this.clipboard === null) {
                message = 'Unable to get Clipboard data';
                g.dragTerrainFirst = 0;
            } else {
                this.loadSelection(doc, view);
                this.relightSelection(doc, view);
                g.dragTerrainFirst = 0;
                changed = true;
            }
        } else if (g.activeTool === TOOL_STRUCTURE) {
            if (g.dragTerrainFirst !== 0 && g.draggedObjMoved === 0) {
                // The structure's footprint (and one tile more to the right and down) must be
                // free for a new structure; on a blocked tile the structure there is replaced
                // by the template's, in the template's place unless it is another structure;
                // Shift removes it.
                const template = g.currentStructTemplate;
                const info = g.assets.structures[template.type_id];
                if (info === undefined || info === null) {
                    doc.commitUndoTransaction();
                    return { changed: false, message: null };
                }
                let areaFree = true;
                let blockerId = 0;
                for (let sx = tx; sx <= tx + info.tile_width && areaFree; sx++) {
                    for (let sy = ty; sy <= ty + info.tile_height && areaFree; sy++) {
                        const found = map.findObjectAtTile(sx, sy);
                        if (found !== 0) {
                            areaFree = false;
                            blockerId = found;
                        }
                    }
                }

                if (areaFree) {
                    if (!structureFitsPlayable(map, lastTx, lastTy, info.tile_width, info.tile_height)) {
                        doc.cancelUndoTransaction();
                        g.dragTerrainFirst = 0;
                        g.draggedObjMoved = 0;
                        return { changed: false, message: null };
                    }
                    template.x = lastTx * 256 + 128;
                    template.y = lastTy * 256 + 128;
                    if (this.structBar !== null) {
                        template.hp = toI16(this.structBar.selected_flags_102);
                    }
                    template.id = 0xffff;
                    if (template.player === null && map.light_dirty > 0 && map.light_dirty <= map.players.length) {
                        template.player = map.players[map.light_dirty - 1];
                    }
                    map.addStructureFromTemplate(template);
                    this.rebuildMinimap();
                } else if ((flags & MK_SHIFT) === 0) {
                    const targetTx = template.id === (blockerId & 0xffff) ? idiv(template.x, 256) : lastTx;
                    const targetTy = template.id === (blockerId & 0xffff) ? idiv(template.y, 256) : lastTy;
                    if (!structureFitsPlayable(map, targetTx, targetTy, info.tile_width, info.tile_height)) {
                        doc.cancelUndoTransaction();
                        g.dragTerrainFirst = 0;
                        g.draggedObjMoved = 0;
                        return { changed: false, message: null };
                    }
                    if (template.id !== (blockerId & 0xffff)) {
                        template.x = lastTx * 256 + 128;
                        template.y = lastTy * 256 + 128;
                    }
                    template.id = blockerId & 0xffff;
                    if (this.structBar !== null) {
                        template.hp = toI16(this.structBar.selected_flags_102);
                    }
                    map.removeStructureAt(tx, ty);
                    map.addStructureFromTemplate(template);
                } else {
                    map.removeStructureAt(tx, ty);
                }
                changed = true;
                g.dragTerrainFirst = 0;
            }
            g.draggedObjMoved = 0;
        } else {
            switch (g.activeTool) {
                case TOOL_TILE_VARIANT:
                    map.cycleTileVariant(tx, ty);
                    changed = true;
                    break;
                case TOOL_HEIGHT:
                    map.updateOccupancyFlags(1);
                    changed = true;
                    break;
                case TOOL_TERRAIN:
                    // Shift and the left button: the tile's numbers.
                    if ((flags & MK_SHIFT) !== 0) {
                        message = 'Tile ID = ' + map.getTile(tx, ty).toString(16) + ', Altitude = ' +
                            map.getHeight(tx, ty) + '\nObject ID = ' + map.getObject(tx, ty) + ', Structure/Unit ID = ' +
                            map.findObjectAtTile(tx, ty);
                        g.dragHeightActive = 1;
                    }
                    break;
                case TOOL_ROAD:
                    map.applyRoadPattern(tx, ty);
                    changed = true;
                    break;
                case TOOL_OBJECT:
                    if (g.dragTerrainFirst !== 0) {
                        map.setObject(tx, ty, (flags & MK_SHIFT) !== 0 ? 0 : g.selectedObjectId);
                        changed = true;
                        g.dragTerrainFirst = 0;
                    }
                    break;
                case TOOL_SELECT:
                    // Two clicks: the first sets one corner, the second the other and ends
                    // the tool.
                    if (view.sel_y1 === 0) {
                        view.sel_x1 = lastTx;
                        view.sel_y1 = lastTy;
                    } else {
                        view.sel_x2 = lastTx;
                        view.sel_y2 = lastTy;
                        g.activeTool = g.prevActiveTool;
                        if (view.sel_y2 < view.sel_y1) {
                            [view.sel_y1, view.sel_y2] = [view.sel_y2, view.sel_y1];
                        }
                        if (view.sel_x2 < view.sel_x1) {
                            [view.sel_x1, view.sel_x2] = [view.sel_x2, view.sel_x1];
                        }
                    }
                    changed = true;
                    g.dragTerrainFirst = 0;
                    break;
                default:
                    break;
            }
        }

        doc.commitUndoTransaction();
        return { changed, message };
    }

    // The store half of CMapEditorView::SerializeSelection (editor: 420190): the rectangle
    // as four int32, then the tiles, the heights and the map objects of the rectangle, a
    // column at a time. The copy remembers where it was taken.
    storeSelection(map, view) {
        const count = (view.sel_y2 - view.sel_y1 + 1) * (view.sel_x2 - view.sel_x1 + 1);
        const tiles = new Uint16Array(count);
        const heights = new Int8Array(count);
        const objects = new Uint8Array(count);
        let idx = 0;
        for (let x = view.sel_x1; x <= view.sel_x2; x++) {
            for (let y = view.sel_y1; y <= view.sel_y2; y++) {
                tiles[idx] = map.getTile(x, y);
                heights[idx] = map.getHeight(x, y);
                objects[idx] = map.getObject(x, y);
                idx++;
            }
        }

        const bytes = new Uint8Array(16 + count * 4);
        const data = new DataView(bytes.buffer);
        data.setInt32(0, view.sel_x1, true);
        data.setInt32(4, view.sel_y1, true);
        data.setInt32(8, view.sel_x2, true);
        data.setInt32(12, view.sel_y2, true);
        let pos = 16;
        for (let i = 0; i < count; i++) {
            data.setUint16(pos, tiles[i], true);
            pos += 2;
        }
        for (let i = 0; i < count; i++) {
            bytes[pos++] = heights[i];
        }
        for (let i = 0; i < count; i++) {
            bytes[pos++] = objects[i];
        }

        g.lastTileX = view.sel_x1;
        g.lastTileY = view.sel_y1;
        return bytes;
    }

    // The load half of SerializeSelection: the rectangle comes from the clipboard, the cells
    // go to the pressed tile and onwards by the paste switches. CArchive::Read leaves what a
    // short archive does not reach alone; such cells read as zero here.
    loadSelection(doc, view) {
        const map = doc.map;
        const bytes = this.clipboard;
        const data = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        const readInt32 = (offset) => (offset + 4 <= bytes.length ? data.getInt32(offset, true) : 0);
        view.sel_x1 = readInt32(0);
        view.sel_y1 = readInt32(4);
        view.sel_x2 = readInt32(8);
        view.sel_y2 = readInt32(12);

        const count = (view.sel_y2 - view.sel_y1 + 1) * (view.sel_x2 - view.sel_x1 + 1);
        if (count <= 0) {
            return;
        }
        const tiles = new Uint16Array(count);
        const heights = new Int8Array(count);
        const objects = new Uint8Array(count);
        for (let i = 0; i < count; i++) {
            if (16 + i * 2 + 2 <= bytes.length) {
                tiles[i] = data.getUint16(16 + i * 2, true);
            }
            if (16 + count * 2 + i < bytes.length) {
                heights[i] = bytes[16 + count * 2 + i];
            }
            if (16 + count * 3 + i < bytes.length) {
                objects[i] = bytes[16 + count * 3 + i];
            }
        }

        const w = view.sel_x2 - view.sel_x1;
        const h = view.sel_y2 - view.sel_y1;
        let idx = 0;
        for (let dx = 0; dx <= w; dx++) {
            for (let dy = 0; dy <= h; dy++) {
                const x = g.lastTileX + dx;
                const y = g.lastTileY + dy;
                if (g.pasteTiles !== 0) {
                    map.setTile(x, y, tiles[idx]);
                }
                if (g.pasteHeights !== 0) {
                    map.setHeight(x, y, heights[idx]);
                }
                if (g.pasteObjects !== 0 && (g.pasteEmptyObjects !== 0 || objects[idx] !== 0)) {
                    map.setObject(x, y, objects[idx]);
                }
                idx++;
            }
        }
    }

    // The end of SerializeSelection: the light of the rectangle that was pasted.
    relightSelection(doc, view) {
        const map = doc.map;
        recalcLighting(map, g.lastTileX, g.lastTileY, (view.sel_x2 - view.sel_x1) + 1 + g.lastTileX,
            (view.sel_y2 - view.sel_y1) + 1 + g.lastTileY);
        copyLightToDyn(map);
    }

    // CMapEditorView::OnEditCopy (editor: 420080)
    copy(doc, view) {
        this.clipboard = this.storeSelection(doc.map, view);
    }

    // CMapEditorView::OnEditCut (editor: 41ff90): the copy, then the rectangle is filled with
    // what the map's first tile holds (the map's own default), and relit.
    cut(doc, view) {
        const map = doc.map;
        doc.beginUndoTransaction();
        this.clipboard = this.storeSelection(map, view);
        const defTile = map.getTile(0, 0);
        const defH = map.getHeight(0, 0);
        for (let x = view.sel_x1; x <= view.sel_x2; x++) {
            for (let y = view.sel_y1; y <= view.sel_y2; y++) {
                map.setTile(x, y, defTile);
                map.setHeight(x, y, defH);
                map.setObject(x, y, 0);
            }
        }
        this.relightSelection(doc, view);
        return doc.commitUndoTransaction();
    }

    // CMapEditorView::OnEditPaste (editor: 420170): the next left click on the view pastes.
    paste() {
        g.prevActiveTool = g.activeTool;
        g.activeTool = TOOL_PASTE;
    }

    // CMapEditorView::OnLowerAllHeights (editor: 4205b0)
    lowerAllHeights(doc) {
        const map = doc.map;
        doc.beginUndoTransaction();
        for (let x = 0; x < map.width; x++) {
            for (let y = 0; y < map.height; y++) {
                const h = map.getHeight(x, y);
                map.setHeight(x, y, h < 11 ? 0 : h - 10);
            }
        }
        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
        return doc.commitUndoTransaction();
    }

    // CMapEditorView::OnRaiseAllHeights (editor: 420670)
    raiseAllHeights(doc) {
        const map = doc.map;
        doc.beginUndoTransaction();
        for (let x = 0; x < map.width; x++) {
            for (let y = 0; y < map.height; y++) {
                const h = map.getHeight(x, y);
                map.setHeight(x, y, h < 117 ? h + 10 : 127);
            }
        }
        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
        return doc.commitUndoTransaction();
    }

    // CMapEditorView::OnRandomizeAllTiles (editor: 41fe70): every tile's variant, at random.
    randomizeAllTiles(doc) {
        const map = doc.map;
        doc.beginUndoTransaction();
        const savedRandom = g.randomTiles;
        g.randomTiles = 1;
        for (let x = 0; x < map.width; x++) {
            for (let y = 0; y < map.height; y++) {
                map.cycleTileVariant(x, y);
            }
        }
        g.randomTiles = savedRandom;
        return doc.commitUndoTransaction();
    }

    // CMapEditorView::OnRandomizeHeights (editor: 420e10): every tile inside the border moves
    // by up to five up or six down, and is smoothed with a brush of one.
    randomizeHeights(doc) {
        const map = doc.map;
        doc.beginUndoTransaction();

        const savedRadius = g.brushRadius;
        const savedSmooth = g.smoothBrush;
        g.smoothBrush = 0;
        g.brushRadius = 1;

        for (let x = 8; x < map.width - 8; x++) {
            for (let y = 8; y < map.height - 8; y++) {
                const delta = Math.trunc(rand() / 0xaaa) - 6;
                const nh = map.heights[map.width * y + x] + delta;
                if (nh > 0 && nh < 127) {
                    map.heights[map.width * y + x] = nh;
                    map.smoothHeights(x, y);
                }
            }
        }

        g.smoothBrush = savedSmooth;
        g.brushRadius = savedRadius;
        const committed = doc.commitUndoTransaction();
        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
        return committed;
    }

    // CMapEditorView::OnMapProps (editor: 41c100): the dialog's OK is its four slider
    // positions (CMapPropsDlg::OnOK, editor: 4146a0); a position that did not move changes
    // nothing. Returns whether a step was committed.
    mapProps(doc, sunPos, brightPos, contrastPos, timePos, hooks) {
        const map = doc.map;
        doc.beginUndoTransaction();
        if (sunPos !== Math.trunc(map.sun_angle * (-57.29577951308232))) {
            map.sun_angle = Math.fround(sunPos * (-0.017453292222222222));
        }
        if (brightPos !== 64 - map.darkness) {
            map.darkness = 64 - brightPos;
        }
        if (contrastPos !== map.contrast) {
            map.contrast = contrastPos;
        }
        if (timePos !== idiv(map.time_in_minutes, 15)) {
            map.time_in_minutes = timePos * 15;
        }
        const committed = doc.commitUndoTransaction();
        if (committed) {
            relightAfterHeaderChange(map, hooks);
        }
        return committed;
    }

    // CMapEditorView::OnMapInfo (editor: 420fc0): the dialog's OK writes the name, the author
    // and the number of players, and the computed level whatever the dialog showed for it.
    mapInfo(doc, mapName, author, recPlayers) {
        const map = doc.map;
        const computedLevel = computeMapLevel(map);
        doc.beginUndoTransaction();
        strcpyText(map.map_name, mapName);
        strcpyText(map.author, author);
        map.rec_players = recPlayers;
        map.level = computedLevel;
        return doc.commitUndoTransaction();
    }

    // Add or crop rows/columns on any side of the map as a single undoable step, shifting the
    // view's selection and scroll offset so the existing terrain stays in place.
    resizeMap(doc, view, deltaTop, deltaBottom, deltaLeft, deltaRight, fillTile = null, fillHeight = null) {
        const map = doc.map;
        doc.beginUndoTransaction();
        const resized = map.resize(deltaTop, deltaBottom, deltaLeft, deltaRight, fillTile, fillHeight);
        if (!resized) {
            doc.cancelUndoTransaction();
            return false;
        }
        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
        const committed = doc.commitUndoTransaction();
        if (committed && view !== null && view !== undefined) {
            if (view.sel_x1 !== 0 || view.sel_y1 !== 0 || view.sel_x2 !== 0 || view.sel_y2 !== 0) {
                const x1 = view.sel_x1 + deltaLeft;
                const y1 = view.sel_y1 + deltaTop;
                const x2 = view.sel_x2 + deltaLeft;
                const y2 = view.sel_y2 + deltaTop;
                if (x1 < 0 || y1 < 0 || x2 < 0 || y2 < 0 || x1 >= map.width || x2 >= map.width ||
                    y1 >= map.height || y2 >= map.height) {
                    view.sel_x1 = 0;
                    view.sel_y1 = 0;
                    view.sel_x2 = 0;
                    view.sel_y2 = 0;
                } else {
                    view.sel_x1 = x1;
                    view.sel_y1 = y1;
                    view.sel_x2 = x2;
                    view.sel_y2 = y2;
                }
            }
            view.scroll_x += deltaLeft;
            view.scroll_y += deltaTop;
        }
        return committed;
    }

    // CMapEditorView::OnEditPlayers (editor: 420b10): the dialog edits the players inside the
    // transaction; OK makes the active player the one the tools place for (light_dirty).
    editPlayers(doc, edit) {
        const dialog = this.openPlayersDialog(doc);
        return this.closePlayersDialog(doc, dialog, edit(dialog));
    }

    // The transaction around the players dialog, and the dialog on the map's players.
    openPlayersDialog(doc) {
        doc.beginUndoTransaction();
        return new PlayersDialog(doc.map);
    }

    // What OK does to the document; Cancel throws the players away.
    closePlayersDialog(doc, dialog, accepted) {
        if (accepted) {
            dialog.ok();
            doc.map.light_dirty = dialog.active + 1;
            return doc.commitUndoTransaction();
        }
        doc.cancelUndoTransaction();
        return false;
    }

    // CMapEditorView::RefreshAfterUndoRedo (editor_view.cpp): with the time of day shown the
    // day is set again and the palettes rebuilt, and the light is computed again either way.
    refreshAfterUndoRedo(doc, hooks) {
        const map = doc.map;
        g.dragHeightActive = 0;
        if (g.showTimeOfDay !== 0) {
            updateTimeOfDay(map.time_in_minutes);
            if (hooks !== null && hooks !== undefined) {
                hooks.reloadPalettes();
            }
        }
        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
    }

    // CMapEditorView::OnEditUndo / OnEditRedo (editor: 41fa50)
    undo(doc, hooks) {
        if (doc.undo()) {
            this.refreshAfterUndoRedo(doc, hooks);
            return true;
        }
        return false;
    }

    redo(doc, hooks) {
        if (doc.redo()) {
            this.refreshAfterUndoRedo(doc, hooks);
            return true;
        }
        return false;
    }

    // CMapEditorView::OnDeleteEntity (editor: 421890): the object under the last mouse
    // position goes, a structure with its settings and a unit with its sack.
    deleteEntity(doc, view) {
        const map = doc.map;
        const tx = Math.trunc(g.lastMouseX / 32) + view.scroll_x;
        const ty = view.hitTestTileY(g.lastMouseX, g.lastMouseY) + view.scroll_y;
        const key = map.findObjectAtTile(tx, ty);
        if (key === 0) {
            return false;
        }
        doc.beginUndoTransaction();
        const object = map.objects_by_id.get(key);
        if (object !== undefined && object instanceof Structure) {
            map.removeStructureAt(tx, ty);
        } else {
            map.removeUnitAt(tx, ty);
        }
        doc.commitUndoTransaction();
        return true;
    }

    // CMapEditorView::OnKeyDown (editor_view.cpp), the R key: the unit under the mouse turns
    // by one animation phase, two when the type has idle phases.
    rotateUnit(doc, view, point) {
        const map = doc.map;
        const tx = Math.trunc(point.x / 32) + view.scroll_x;
        const ty = view.hitTestTileY(point.x, point.y) + view.scroll_y;
        const key = map.findObjectAtTile(tx, ty);
        let target = null;
        if (key !== 0) {
            const object = map.objects_by_id.get(key);
            if (object !== undefined && object instanceof Unit) {
                target = object;
            }
        }
        if (target === null) {
            // The sprite under the mouse, from the hit rectangles of the last frame.
            for (let i = view.hit_ids.length - 1; i >= 0; i--) {
                // PtInRect: the left and top edges are in, the right and bottom are not.
                const rect = view.hit_rects[i];
                if (point.x >= rect[0] && point.x < rect[2] && point.y >= rect[1] && point.y < rect[3]) {
                    const object = map.objects_by_id.get(view.hit_ids[i]);
                    if (object !== undefined && object instanceof Unit) {
                        target = object;
                        break;
                    }
                }
            }
        }
        if (target === null) {
            return false;
        }
        doc.beginUndoTransaction();
        const info = g.assets.units[target.type_id];
        const step = info !== undefined && info !== null && info.idle_phases !== 0 ? 2 : 1;
        target.angle = (target.angle + step) & 15;
        doc.commitUndoTransaction();
        return true;
    }

    // CMapEditorView::OnMapProps (editor: 41c100) and CMapPropsDlg (editor_dialogs_util.cpp,
    // editor: 4143b0): the dialog's four sliders; OK changes what moved, and the view then
    // commits and computes the light again.
    async mapPropsCommand(doc, hooks) {
        const map = doc.map;
        doc.beginUndoTransaction();
        const dialog = new MapPropsDialog(map);
        if (!(await dialogHost.open('mapprops', dialog))) {
            doc.cancelUndoTransaction();
            return false;
        }
        const committed = doc.commitUndoTransaction();
        if (committed) {
            relightAfterHeaderChange(map, hooks);
        }
        return committed;
    }

    // CMapEditorView::OnMapInfo (editor: 420fc0): the dialog on the map's name, author and
    // number of players; OK writes them, and the computed level whatever the dialog showed.
    async mapInfoCommand(doc) {
        const map = doc.map;
        const computedLevel = computeMapLevel(map);
        doc.beginUndoTransaction();
        const dialog = new MapInfoDialog();
        dialog.map_name = fieldString(map.map_name);
        dialog.author = fieldString(map.author);
        dialog.level = computedLevel;
        dialog.rec_players = map.rec_players;
        if (!(await dialogHost.open('mapinfo', dialog))) {
            doc.cancelUndoTransaction();
            return false;
        }
        strcpyText(map.map_name, dialog.map_name);
        strcpyText(map.author, dialog.author);
        map.rec_players = dialog.rec_players;
        map.level = computedLevel;
        return doc.commitUndoTransaction();
    }

    // CMapEditorView::OnEditPlayers (editor: 420b10) as a command: the dialog the page shows
    // (hooks.editPlayers), or one dialogHost opens.
    async editPlayersCommand(doc, hooks) {
        if (hooks !== null && hooks !== undefined && hooks.editPlayers !== undefined) {
            return await hooks.editPlayers(doc);
        }
        const dialog = this.openPlayersDialog(doc);
        return this.closePlayersDialog(doc, dialog, await dialogHost.open('players', dialog));
    }

    // CMapEditorView::OnEditGlobalMusic (editor: 4217d0)
    async editGlobalMusic(doc) {
        const map = doc.map;
        doc.beginUndoTransaction();
        const dialog = new MusicDialog(map.global_music.slice(0, 7));
        if (await dialogHost.open('music', dialog)) {
            for (let i = 0; i < 7; i++) {
                map.global_music[i] = dialog.music_data[i];
            }
            return doc.commitUndoTransaction();
        }
        doc.cancelUndoTransaction();
        return false;
    }

    // CMapEditorView::OnFindById (editor: 4215e0): the view scrolls to the object, centred as
    // far as the border of the map lets. Says whether there was such an object.
    async findById(doc, view) {
        const dialog = new LocateDialog();
        if (!(await dialogHost.open('locate', dialog))) {
            return false;
        }
        const map = doc.map;
        const object = map.findObjectById(dialog.target_id);
        if (object === null) {
            return false;
        }
        view.scroll_x = idiv(object.x, 256) - idiv(view.view_tiles_x, 2);
        view.scroll_y = idiv(object.y, 256) - idiv(view.view_tiles_y, 2);
        const maxScrollX = SCROLL_MIN_X + view.scroll_max_x;
        const maxScrollY = SCROLL_MIN_Y + view.scroll_max_y;
        if (view.scroll_x > maxScrollX) {
            view.scroll_x = maxScrollX;
        }
        if (view.scroll_y > maxScrollY) {
            view.scroll_y = maxScrollY;
        }
        if (view.scroll_x < SCROLL_MIN_X) {
            view.scroll_x = SCROLL_MIN_X;
        }
        if (view.scroll_y < SCROLL_MIN_Y) {
            view.scroll_y = SCROLL_MIN_Y;
        }
        return true;
    }

    // CChildFrame::SelectMainTool (editor_frames.cpp, editor: 404cd0): the tool comes on; the
    // bar of the tool is the one that stays (none, the objects', the structures' or the
    // units'), and the terrain bar shows with the terrain tool. The page does the bars and
    // the pressed buttons (hooks.selectMainTool), as the frame does.
    selectMainTool(toolId, bar, showTerrainBar, hooks) {
        const previous = g.activeTool;
        g.activeTool = toolId;
        if (hooks !== null && hooks !== undefined && hooks.selectMainTool !== undefined) {
            hooks.selectMainTool(toolId, bar, showTerrainBar, previous);
        }
    }

    // The commands of CMapEditorView's message map, of CChildFrame's (editor_view.cpp,
    // editor_frames.cpp) and the time of day of CMainFrame's, by command id, as a menu item, a
    // key or a toolbar button sends them. The answer says what the page has to bring in step
    // with the editor's interface:
    //   changed   the map, the view or a flag the frame depends on changed
    //   pressed   [toolbar button, pressed] of the TB_PRESSBUTTON the command sends
    //   checked   [menu item, checked] of the CheckMenuItem the command sends
    //   bar       the placement bar the tool shows ('object', 'struct', 'unit'), with the
    //             tool; terrainBar says whether the terrain bar shows with it
    //   showBar   the bar a toggle command shows beside whatever shows ('object', 'struct',
    //             'unit': OnToggleObjectBar, OnToggleStructBar, OnToggleUnitBar)
    // hooks carry what only the page has (the players dialog, the minimap, the frame).
    async command(doc, view, id, hooks) {
        const map = doc.map;
        hooks = hooks === undefined ? {} : hooks;
        const result = { handled: true, changed: false, pressed: null, checked: null, bar: null, terrainBar: false,
            showBar: null };

        // The main tools (CChildFrame::OnTool*, editor_frames.cpp) through SelectMainTool
        // (editor: 404cd0): each accelerator alias normalizes to its canonical tool id.
        const tools = {
            0x8009: [0x8009, null, true], 0x800a: [0x8009, null, true],
            0x8007: [0x8007, null, false], 0x800b: [0x8007, null, false],
            0x8008: [0x8008, null, false], 0x800c: [0x8008, null, false],
            0x8025: [0x8025, null, false], 0x8024: [0x8025, null, false],
            0x8028: [0x8028, 'object', false], 0x8027: [0x8028, 'object', false],
            0x8043: [0x8043, 'struct', false], 0x8044: [0x8043, 'struct', false],
            0x8049: [0x8049, null, false], 0x806a: [0x8049, null, false],
            0x804a: [0x804a, 'unit', false], 0x804e: [0x804a, 'unit', false],
            0x8053: [0x8053, null, false], 0x8069: [0x8053, null, false],
            0x8052: [0x8052, null, false], 0x8068: [0x8052, null, false],
            0x8067: [0x8067, null, false], 0x8065: [0x8067, null, false],
        };
        if (tools[id] !== undefined) {
            const [canonical, bar, terrainBar] = tools[id];
            result.pressed = [g.activeTool, false];
            this.selectMainTool(canonical, bar, terrainBar, hooks);
            result.pressed = [canonical, true];
            result.bar = bar;
            result.terrainBar = terrainBar;
            return result;
        }
        // The terrain brushes (CChildFrame::OnTerrain*, SelectTerrainBrush).
        const brushes = [0x8013, 0x8014, 0x8015, 0x8019, 0x8018, 0x801a, 0x8017, 0x801e, 0x8020, 0x8054];
        if (brushes.includes(id)) {
            result.pressed = [g.activeTerrainTile, false];
            g.activeTerrainTile = id;
            result.pressed = [id, true];
            return result;
        }

        switch (id) {
            // OnMapProps (editor: 41c100)
            case 0x8010: case 0x800d:
                result.changed = await this.mapPropsCommand(doc, hooks);
                break;
            // OnToggleGrid (editor: 41f9a0)
            case 0x801b: case 0x801d:
                view.show_grid = view.show_grid === 0 ? 1 : 0;
                result.changed = true;
                result.pressed = [0x801d, view.show_grid !== 0];
                break;
            // OnToggleRandomTiles (editor: 41fbe0)
            case 0x8023: case 0x8022:
                g.randomTiles = g.randomTiles === 0 ? 1 : 0;
                result.pressed = [0x8022, g.randomTiles !== 0];
                break;
            // OnToggleObjectBar (editor: 41fdb0)
            case 0x8029:
                result.showBar = 'object';
                if (hooks.showObjectBar !== undefined) {
                    hooks.showObjectBar();
                }
                break;
            // OnToggleStructBar / OnToggleUnitBar (editor: 41fe00, 420f40)
            case 0x8045:
                this.showStructBarFor(map);
                result.showBar = 'struct';
                break;
            case 0x804f:
                this.showUnitBarFor(map);
                result.showBar = 'unit';
                break;
            // OnRandomizeAllTiles (editor: 41fe70)
            case 0x802b:
                this.randomizeAllTiles(doc);
                result.changed = true;
                break;
            // OnLowerAllHeights (editor: 4205b0) / OnRaiseAllHeights (editor: 420670)
            case 0x8034: case 0x8036:
                this.lowerAllHeights(doc);
                result.changed = true;
                break;
            case 0x8033: case 0x8035:
                this.raiseAllHeights(doc);
                result.changed = true;
                break;
            // OnToggleSmoothBrush (editor: 420730)
            case 0x8037:
                g.smoothBrush = g.smoothBrush === 0 ? 1 : 0;
                result.checked = [0x8037, g.smoothBrush === 0];
                break;
            // OnToggleMiniMap (editor: 420790)
            case 0x802c:
                g.showMiniMap = g.showMiniMap === 0 ? 1 : 0;
                result.changed = true;
                result.checked = [0x802c, g.showMiniMap !== 0];
                if (hooks.toggleMiniMap !== undefined) {
                    hooks.toggleMiniMap();
                }
                break;
            // SetMiniMapZoom (editor_view.cpp): 0x803d 1:1, 0x8040 1:2, 0x803f 2:1
            case 0x803d: case 0x8040: case 0x803f: {
                const zoom = id === 0x803d ? 0 : (id === 0x8040 ? -1 : 1);
                if (g.minimapZoom !== zoom) {
                    g.minimapZoom = zoom;
                    if (hooks.resizeMinimap !== undefined) {
                        hooks.resizeMinimap();
                    }
                }
                result.checked = [id, true];
                break;
            }
            // OnEditPlayers (editor: 420b10)
            case 0x8042:
                result.changed = await this.editPlayersCommand(doc, hooks);
                if (this.unitBar !== null) {
                    this.unitBar.players_ptr = map.players;
                    this.unitBar.instances_ptr = map.instances;
                    this.unitBar.groups_ptr = map.groups;
                    this.unitBar.paint();
                }
                if (this.structBar !== null) {
                    this.structBar.players_ptr = map.players;
                    this.structBar.instances_ptr = map.instances;
                    this.structBar.paint();
                }
                break;
            // OnToggleFlattenStruct (editor: 420db0)
            case 0x8047:
                g.flattenUnderStruct = g.flattenUnderStruct === 0 ? 1 : 0;
                result.checked = [0x8047, g.flattenUnderStruct === 0];
                break;
            // OnRandomizeHeights (editor: 420e10)
            case 0x8051:
                this.randomizeHeights(doc);
                result.changed = true;
                break;
            // OnMapInfo (editor: 420fc0)
            case 0x8057:
                result.changed = await this.mapInfoCommand(doc);
                break;
            // OnToolSelectRect (editor: 4213b0)
            case 0x8032: case 0x802e:
                this.selectRectTool(view);
                result.changed = true;
                break;
            // OnTogglePasteTiles / Heights / Objects / Empty (editor: 4213e0..421500)
            case 0x805b:
                g.pasteTiles = g.pasteTiles === 0 ? 1 : 0;
                result.checked = [0x805b, g.pasteTiles === 0];
                break;
            case 0x805c:
                g.pasteHeights = g.pasteHeights === 0 ? 1 : 0;
                result.checked = [0x805c, g.pasteHeights === 0];
                break;
            case 0x805d:
                g.pasteObjects = g.pasteObjects === 0 ? 1 : 0;
                result.checked = [0x805d, g.pasteObjects === 0];
                break;
            case 0x805e:
                g.pasteEmptyObjects = g.pasteEmptyObjects === 0 ? 1 : 0;
                result.checked = [0x805e, g.pasteEmptyObjects !== 0];
                break;
            // OnToggleIdLabels (editor: 421560)
            case 0x8060:
                g.showIdLabels = g.showIdLabels === 0 ? 1 : 0;
                result.changed = true;
                result.checked = [0x8060, g.showIdLabels === 0];
                break;
            // OnFindById (editor: 4215e0)
            case 0x8062:
                result.found = await this.findById(doc, view);
                result.changed = result.found;
                break;
            // OnToggleOccupancy (editor: 421750)
            case 0x8063:
                g.showOccupancy = g.showOccupancy === 0 ? 1 : 0;
                result.changed = true;
                result.checked = [0x8063, g.showOccupancy === 0];
                break;
            // OnEditGlobalMusic (editor: 4217d0)
            case 0x8066:
                result.changed = await this.editGlobalMusic(doc);
                break;
            // OnDeleteEntity (editor: 421890)
            case 0x806b:
                result.changed = this.deleteEntity(doc, view);
                break;
            // OnEditUndo / OnEditRedo (editor: 41fa50)
            case 0xe100: case 0x8055:
                result.changed = this.undo(doc, hooks);
                break;
            case 0xe101:
                result.changed = this.redo(doc, hooks);
                break;
            // OnEditCut / OnEditCopy / OnEditPaste (editor: 41ff90, 420080, 420170)
            case 0xe122:
                result.changed = this.cut(doc, view);
                break;
            case 0xe123:
                this.copy(doc, view);
                break;
            case 0xe125:
                this.paste();
                break;
            // CMainFrame::OnToggleTimeOfDay (editor: 417ee0): the flag only; the palettes
            // keep their tint until something else loads them again.
            case 0x8061:
                g.showTimeOfDay = g.showTimeOfDay === 0 ? 1 : 0;
                result.checked = [0x8061, g.showTimeOfDay === 0];
                break;
            default:
                result.handled = false;
                break;
        }
        return result;
    }
}

// CMapPropsDlg (IDD 137, editor_dialogs_util.cpp, editor: 4143b0) without its window: the
// four sliders of the light, the time of day, the brightness and the contrast.
export const MP = {
    SUN_SLIDER: 0x03F2,
    BRIGHTNESS_SLIDER: 0x03F0,
    CONTRAST_SLIDER: 0x03F1,
    TIME_SLIDER: 0x043A,
};

export class MapPropsDialog extends DialogModel {
    constructor(map) {
        super({
            [MP.SUN_SLIDER]: new SliderControl(-45, 45),
            [MP.BRIGHTNESS_SLIDER]: new SliderControl(0, 64),
            [MP.CONTRAST_SLIDER]: new SliderControl(0, 64),
            [MP.TIME_SLIDER]: new SliderControl(0, 96),
        });
        this.ddx = [];
        this.map_ptr = map;
        this.init_sun_pos = 0;
        this.init_bright_pos = 0;
        this.init_contrast_pos = 0;
        this.init_time_pos = 0;
        // OnHScroll (editor: 414750) has the view drawn again with the map as it is now;
        // the page does that (its own hook).
        this.onScroll = () => {};
        for (const id of [MP.SUN_SLIDER, MP.BRIGHTNESS_SLIDER, MP.CONTRAST_SLIDER, MP.TIME_SLIDER]) {
            this.handlers[id] = { scroll: () => this.onScroll() };
        }

        // OnInitDialog (editor: 414580)
        this.init_sun_pos = Math.trunc(map.sun_angle * (-57.29577951308232));
        this.controls[MP.SUN_SLIDER].setPos(this.init_sun_pos);
        this.init_bright_pos = 64 - map.darkness;
        this.controls[MP.BRIGHTNESS_SLIDER].setPos(this.init_bright_pos);
        this.init_contrast_pos = map.contrast;
        this.controls[MP.CONTRAST_SLIDER].setPos(this.init_contrast_pos);
        this.init_time_pos = idiv(map.time_in_minutes, 15);
        this.controls[MP.TIME_SLIDER].setPos(this.init_time_pos);
    }

    // OnOK (editor: 4146a0): a slider that did not move changes nothing.
    ok() {
        const map = this.map_ptr;
        const sunPos = this.controls[MP.SUN_SLIDER].pos;
        const brightPos = this.controls[MP.BRIGHTNESS_SLIDER].pos;
        const contrastPos = this.controls[MP.CONTRAST_SLIDER].pos;
        const timePos = this.controls[MP.TIME_SLIDER].pos;
        if (sunPos !== this.init_sun_pos) {
            map.sun_angle = Math.fround(sunPos * (-0.017453292222222222));
        }
        if (brightPos !== this.init_bright_pos) {
            map.darkness = 64 - brightPos;
        }
        if (contrastPos !== this.init_contrast_pos) {
            map.contrast = contrastPos;
        }
        if (timePos !== this.init_time_pos) {
            map.time_in_minutes = timePos * 15;
        }
        return true;
    }
}

// CMapInfoDlg (IDD_GLOBAL_MAP_SETTINGS, editor_dialogs_util.cpp, editor: 40f180) without its
// window: the name, the author, the level and the number of players.
export const MI = {
    NAME_EDIT: 0x0457,
    AUTHOR_EDIT: 0x0458,
    LEVEL_EDIT: 0x045A,
    REC_PLAYERS_EDIT: 0x0459,
};

export class MapInfoDialog extends DialogModel {
    constructor() {
        super({
            [MI.NAME_EDIT]: new EditControl(),
            [MI.AUTHOR_EDIT]: new EditControl(),
            [MI.LEVEL_EDIT]: new EditControl(),
            [MI.REC_PLAYERS_EDIT]: new EditControl(),
        });
        // DDV_MaxChars keeps the texts shorter than the map's fields.
        this.ddx = [
            [MI.AUTHOR_EDIT, 'string', 'author', 510],
            [MI.NAME_EDIT, 'string', 'map_name', 60],
            [MI.LEVEL_EDIT, 'int32', 'level'],
            [MI.REC_PLAYERS_EDIT, 'int32', 'rec_players'],
        ];
        this.author = '';
        this.map_name = '';
        this.level = 0;
        this.rec_players = 0;
    }

    // CDialog::OnOK: the fields are read, and the dialog closes.
    ok() {
        return this.updateData(true);
    }
}
