// The terrain half of CMapEditorView (src/editor/editor_view.cpp) on the editor's own software
// primitives (src/editor/editor_gfx.cpp, here in gfx.js), drawing into the RGB565 frame buffer
// the view keeps: OnSize (editor: 41bc50), ComputeTileHeights (41a2e0), DrawTerrain (41a470) and
// the frame setup of OnDraw (41bb00), which then hands over to the entities (entities.js);
// DrawFlatTile (4082a0) and DrawSlopeTile (408410).
import { g } from './globals.js';
import { VARIANTS, PALETTE_ROWS, TILE_BYTES } from './assets.js';
import { idiv } from './bytes.js';
import { makeRgb16, drawLine16 } from './gfx.js';
import { registerEntitiesOnGrid, drawEntities } from './entities.js';

const SLOPE_STRIDE = 128;
const SLOPE_ROWS = 128;

// The 8-tile unplayable border on every side of an .alm map, and the viewport's scroll origin.
// SCROLL_MIN_Y is -4 so row 0 stays visible even at the maximum tile altitude (127 px = ~4 tiles).
export const MAP_BORDER = 8;
export const SCROLL_MIN_X = 0;
export const SCROLL_MIN_Y = -4;

// The palette row a light level selects. The table has PALETTE_ROWS rows; a light outside them
// would read whatever the heap keeps behind the table in the editor (it changes from run to
// run), so here it is held at the nearest row: a negative light is the darkest, a too bright
// one the brightest.
function paletteRow(curL) {
    const row = curL >>> 9;
    if (row >= 0x400000) {
        return PALETTE_ROWS - 1;      // curL was negative
    }
    return row < PALETTE_ROWS ? row : 0;
}

// DrawFlatTile (editor: 4082a0): a 32x32 sub-tile with the light interpolated from the four
// corners, 9 bits of fraction each. tileBase is the sub-tile's offset in its image,
// paletteBase the tileset's first entry in the palette table.
function drawFlatTile(surface, x, y, lTl, lTr, lBl, lBr, image, tileBase, palettes, paletteBase) {
    if (x < surface.clipLeft || x + 32 > surface.clipRight || y >= surface.clipBottom ||
        y + 32 < surface.clipTop) {
        return;
    }

    const dlTop = lTr - lTl;
    const dlBot = lBr - lBl;
    let topL = lTl << 9;
    let botL = lBl << 9;
    let colDst = y * surface.pitch + x;
    const pixels = surface.pixels;

    for (let col = 0; col < 32; col++) {
        let rows = 32;
        const dlY = Math.trunc((botL - topL) / 32);
        if (y + 32 > surface.clipBottom) {
            rows = Math.max(surface.clipBottom - y, 0);
        }

        let src = tileBase + col;
        let curL = (topL + 0x100) >>> 0;
        let curY = y;
        let dst = colDst;

        for (let r = 0; r < rows; r++) {
            if (curY >= surface.clipTop) {
                pixels[dst] = palettes[paletteBase + paletteRow(curL) * 256 + image[src]];
            }
            curL = (curL + dlY) >>> 0;
            src += 32;
            curY++;
            dst += surface.pitch;
        }

        topL += dlTop * 16;
        botL += dlBot * 16;
        colDst++;
    }
}

// DrawSlopeTile (editor: 408410): the tile's top and bottom edges walk along g_SlopeTable,
// the span between them is textured by stepping 2 Mi / span per row. The table has 128 rows;
// a face of more than 127 height units is past it, where the editor reads heap-dependent
// bytes. NaN there fails both walk conditions, so the edge stays put and the face is square.
function slopeByte(slope, dy, index) {
    return dy < SLOPE_ROWS ? slope[dy * SLOPE_STRIDE + index] : NaN;
}
function drawSlopeTile(surface, x0, x1, yTl, yTr, yBl, yBr, lTl, lTr, lBl, lBr, image, tileBase, palettes,
    paletteBase, slope) {
    if (x0 < surface.clipLeft || x1 > surface.clipRight) {
        return;
    }
    if (yTl >= surface.clipBottom && yTr >= surface.clipBottom) {
        return;
    }
    if (yBl < surface.clipTop && yBr < surface.clipTop) {
        return;
    }

    const topDy = (yTr >= yTl) ? (yTr - yTl) : (yTl - yTr);
    const botDy = (yBr >= yBl) ? (yBr - yBl) : (yBl - yBr);

    const dlTop = lTr - lTl;
    const dlBot = lBr - lBl;
    let topL = lTl << 9;
    let botL = lBl << 9;

    let topIdx = (yTl < yTr) ? 0 : (topDy - 1);
    let botIdx = (yBl < yBr) ? (botDy - 1) : 0;
    let topDone = false;
    let botDone = false;
    const pixels = surface.pixels;
    const pitch = surface.pitch;

    for (let col = 0; col < 32; col++) {
        if (!topDone) {
            if (yTl < yTr) {
                while (topIdx < topDy && slopeByte(slope, topDy, topIdx) <= col) {
                    yTl++;
                    topIdx++;
                }
            } else {
                while (topIdx >= 0 && (32 - slopeByte(slope, topDy, topIdx)) <= col) {
                    yTl--;
                    topIdx--;
                }
            }
            if (topIdx < 0 || topIdx === topDy) {
                topDone = true;
            }
        }

        if (!botDone) {
            if (yBl < yBr) {
                while (botIdx >= 0 && (32 - slopeByte(slope, botDy, botIdx)) <= col) {
                    yBl++;
                    botIdx--;
                }
            } else {
                while (botIdx < botDy && slopeByte(slope, botDy, botIdx) <= col) {
                    yBl--;
                    botIdx++;
                }
            }
            if (botIdx < 0 || botIdx === botDy) {
                botDone = true;
            }
        }

        const spanH = yBl - yTl;
        if (spanH > 0) {
            const texStep = Math.trunc(0x200000 / spanH);
            const dlY = Math.trunc((botL - topL) / spanH);
            let drawH = spanH;
            if (yBl > surface.clipBottom) {
                drawH = surface.clipBottom - yTl;
            }
            if (drawH < 0) {
                drawH = 0;
            }

            let texAcc = 0;
            let curL = (topL + 0x100) >>> 0;
            let curY = yTl;
            let dst = yTl * pitch + x0 + col;
            const srcCol = tileBase + col;

            for (let r = 0; r < drawH; r++) {
                if (curY >= surface.clipTop) {
                    const texRow = (texAcc >>> 11) & 0x1fffe0;
                    pixels[dst] = palettes[paletteBase + paletteRow(curL) * 256 + image[srcCol + texRow]];
                }
                curL = (curL + dlY) >>> 0;
                texAcc = (texAcc + texStep) >>> 0;
                curY++;
                dst += pitch;
            }
        }

        topL += dlTop * 16;
        botL += dlBot * 16;
    }
}

// The view. Fields in the order the constructor (editor: 419fa0) sets them.
export class MapView {
    constructor() {
        this.sel_x1 = 0;
        this.sel_y1 = 0;
        this.view_tiles_x = 1;
        this.view_tiles_y = 1;
        this.sel_x2 = 0;
        this.sel_y2 = 0;
        this.show_grid = 1;
        this.scroll_x = SCROLL_MIN_X;
        this.scroll_y = SCROLL_MIN_Y;
        this.show_selection = 1;
        // The scroll ranges OnSize hands to the scroll bars, 0 where the bar is hidden.
        this.scroll_max_x = 0;
        this.scroll_max_y = 0;
        this.map_height = 0;
        this.screen_y_grid = null;
        this.tile_min_y = null;
        this.tile_max_y = null;
        this.tile_heights = null;
        this.grid_units = null;
        this.grid_layer3 = null;
        this.grid_structures = null;
        this.grid_backpacks = null;
        this.grid_corpses = null;
        this.hit_rects = [];
        this.hit_ids = [];
        this.frame = null;
        this.frame_w = 0;
        this.frame_h = 0;
    }

    // CMapEditorView::OnSize (editor: 41bc50), expanded to cover the whole map including the
    // 8-tile border on all four sides (and 4 tiles of top headroom for elevated tiles at y = 0).
    onSize(cx, cy, map) {
        let tilesX = Math.trunc(cx / 32);
        if (cx % 32 !== 0) {
            tilesX++;
        }
        if (tilesX === 0) {
            tilesX = 1;
        }

        let tilesY = Math.trunc(cy / 32);
        if (cy % 32 !== 0) {
            tilesY++;
        }
        if (tilesY === 0) {
            tilesY = 1;
        }

        if (map === null) {
            return;
        }
        this.map_height = map.height;

        const fullTilesX = Math.max(1, Math.trunc(cx / 32));
        const fullTilesY = Math.max(1, Math.trunc(cy / 32));
        const totalW = map.width - SCROLL_MIN_X;
        const totalH = map.height - SCROLL_MIN_Y;

        let visW = totalW;
        let visH = totalH;

        if (fullTilesX < totalW) {
            this.scroll_max_x = totalW - fullTilesX;
            const maxScrollX = SCROLL_MIN_X + this.scroll_max_x;
            if (this.scroll_x < SCROLL_MIN_X) {
                this.scroll_x = SCROLL_MIN_X;
            } else if (this.scroll_x > maxScrollX) {
                this.scroll_x = maxScrollX;
            }
            visW = tilesX;
        } else {
            this.scroll_x = SCROLL_MIN_X;
            this.scroll_max_x = 0;
        }

        if (fullTilesY < totalH) {
            this.scroll_max_y = totalH - fullTilesY;
            const maxScrollY = SCROLL_MIN_Y + this.scroll_max_y;
            if (this.scroll_y < SCROLL_MIN_Y) {
                this.scroll_y = SCROLL_MIN_Y;
            } else if (this.scroll_y > maxScrollY) {
                this.scroll_y = maxScrollY;
            }
            visH = tilesY;
        } else {
            this.scroll_y = SCROLL_MIN_Y;
            this.scroll_max_y = 0;
        }

        this.view_tiles_y = visH;
        this.view_tiles_x = visW;
        this.screen_y_grid = new Int32Array((visH + 5) * (visW + 1));
        // The tables and grids of the entities: a cell per tile of the view and the four rows
        // below it, tile_heights one ring wider still.
        const cellCount = (visH + 4) * visW;
        this.tile_min_y = new Int32Array(cellCount);
        this.tile_max_y = new Int32Array(cellCount);
        this.tile_heights = new Int32Array((visH + 6) * (visW + 2));
        this.grid_units = new Array(cellCount).fill(null);
        this.grid_layer3 = new Array(cellCount).fill(null);
        this.grid_structures = new Array(cellCount).fill(null);
        this.grid_backpacks = new Array(cellCount).fill(null);
        this.grid_corpses = new Array(cellCount).fill(null);
    }

    // CMapEditorView::ComputeTileHeights (editor: 41a2e0): the screen y of every tile corner,
    // then the top and bottom of every tile and the mean ground height of each tile and its
    // neighbours.
    computeTileHeights(map) {
        const mw = map.width;
        const mh = map.height;
        const heights = map.heights;
        const grid = this.screen_y_grid;
        const rowWidth = this.view_tiles_x + 1;

        for (let ty = 0; ty <= this.view_tiles_y + 4; ty++) {
            const my = Math.max(0, Math.min(mh - 1, ty + this.scroll_y));
            const rowBase = my * mw;
            for (let tx = 0; tx <= this.view_tiles_x; tx++) {
                const mx = Math.max(0, Math.min(mw - 1, this.scroll_x + tx));
                grid[rowWidth * ty + tx] = ty * 32 - heights[rowBase + mx];
            }
        }

        for (let ty = 0; ty < this.view_tiles_y + 4; ty++) {
            for (let tx = 0; tx < this.view_tiles_x; tx++) {
                const vIdx = rowWidth * ty + tx;
                const cellIdx = this.view_tiles_x * ty + tx;
                const tl = grid[vIdx];
                const tr = grid[vIdx + 1];
                this.tile_min_y[cellIdx] = tl < tr ? tl : tr;
                const bl = grid[vIdx + this.view_tiles_x + 1];
                const br = grid[vIdx + this.view_tiles_x + 2];
                this.tile_max_y[cellIdx] = bl > br ? bl : br;
            }
        }

        const stride = this.view_tiles_x + 2;
        for (let ty = 0; ty < this.view_tiles_y + 6; ty++) {
            const my0 = Math.max(0, Math.min(mh - 1, ty - 1 + this.scroll_y));
            const my1 = Math.max(0, Math.min(mh - 1, ty + this.scroll_y));
            const row0 = my0 * mw;
            const row1 = my1 * mw;
            for (let tx = 0; tx < stride; tx++) {
                const mx0 = Math.max(0, Math.min(mw - 1, this.scroll_x - 1 + tx));
                const mx1 = Math.max(0, Math.min(mw - 1, this.scroll_x + tx));
                const sum = heights[row0 + mx0] + heights[row0 + mx1] + heights[row1 + mx0] + heights[row1 + mx1];
                this.tile_heights[stride * ty + tx] = idiv(sum, 4);
            }
        }
    }

    // CMapEditorView::DrawTerrain (editor: 41a470). Tiles are drawn back rows first, right to
    // left, so a slope's face covers the tile behind it.
    drawTerrain(map, assets, surface) {
        const dynLight = map.dyn_light_map;
        const tiles = map.tiles;
        const mw = map.width;
        const mh = map.height;
        const rowWidth = this.view_tiles_x + 1;
        const grid = this.screen_y_grid;
        const palettes = assets.palettes;
        const slope = assets.slope;
        const borderCol = makeRgb16(200, 0, 0);
        const impassableCol = makeRgb16(255, 140, 0);
        // recalcLighting leaves the outer 1-tile ring at 0; clamp to the lit interior when
        // sampling so the map's outer edge does not render washed out or read past the plane.
        const lightMinX = mw > 2 ? 1 : 0;
        const lightMaxX = mw > 2 ? mw - 2 : mw - 1;
        const lightMinY = mh > 2 ? 1 : 0;
        const lightMaxY = mh > 2 ? mh - 2 : mh - 1;
        const hasPlayableArea = mw > MAP_BORDER * 2 && mh > MAP_BORDER * 2;

        for (let ty = 0; ty < this.view_tiles_y + 4; ty++) {
            const my = ty + this.scroll_y;
            if (my < 0 || my >= mh) {
                continue;
            }
            const ly0 = Math.max(lightMinY, Math.min(lightMaxY, my));
            const ly1 = Math.max(lightMinY, Math.min(lightMaxY, my + 1));
            for (let tx = this.view_tiles_x - 1; tx >= 0; tx--) {
                const mx = tx + this.scroll_x;
                if (mx < 0 || mx >= mw) {
                    continue;
                }
                const yTl = grid[rowWidth * ty + tx];
                const yTr = grid[rowWidth * ty + tx + 1];
                const yBl = grid[rowWidth * (ty + 1) + tx];
                const yBr = grid[rowWidth * (ty + 1) + tx + 1];

                const mapIdx = my * mw + mx;
                const tile = tiles[mapIdx];
                const highlightPass = ((tile & 0x2000) !== 0) && (this.show_selection !== 0);
                const highlightOcc = ((tile & 0x4000) !== 0) && (g.showOccupancy !== 0);

                let tileset = (tile & 0x1fff) >> 6;
                if (tileset > 7 && tileset < 12) {
                    tileset = (tileset & 3) + 8;
                }
                const image = assets.images[tileset * VARIANTS + ((tile & 0x1fff) >> 4 & 3)];
                const tileBase = (tile & 0xf) * TILE_BYTES;
                const paletteBase = tileset * PALETTE_ROWS * 256;

                const x0 = tx * 32;
                const x1 = (tx + 1) * 32;
                const isFlat = (yTl === yTr) && (yBl === yBr) && (yTl + 32 === yBl);

                if (highlightPass) {
                    // A selected tile is drawn at a fixed light, whatever the map says.
                    const lit = g.showTimeOfDay !== 0
                        ? Math.min(95, g.ambientLight + 32 + (highlightOcc ? 0x20 : 0x18))
                        : (map.darkness + (highlightOcc ? 0x20 : 0x18));
                    if (isFlat) {
                        drawFlatTile(surface, x0, yTl, lit, lit, lit, lit, image, tileBase, palettes, paletteBase);
                    } else {
                        drawSlopeTile(surface, x0, x1, yTl, yTr, yBl, yBr, lit, lit, lit, lit, image, tileBase,
                            palettes, paletteBase, slope);
                    }
                } else {
                    const useTod = g.showTimeOfDay !== 0;
                    const baseLit = useTod ? (highlightOcc ? 0x10 : 0) : (map.darkness + (highlightOcc ? 0x10 : 0));
                    const lx0 = Math.max(lightMinX, Math.min(lightMaxX, mx));
                    const lx1 = Math.max(lightMinX, Math.min(lightMaxX, mx + 1));
                    let lTl = dynLight[ly0 * mw + lx0] + baseLit;
                    let lTr = dynLight[ly0 * mw + lx1] + baseLit;
                    let lBl = dynLight[ly1 * mw + lx0] + baseLit;
                    let lBr = dynLight[ly1 * mw + lx1] + baseLit;
                    if (useTod) {
                        lTl = Math.min(95, lTl);
                        lTr = Math.min(95, lTr);
                        lBl = Math.min(95, lBl);
                        lBr = Math.min(95, lBr);
                    }
                    if (isFlat) {
                        drawFlatTile(surface, x0, yTl, lTl, lTr, lBl, lBr, image, tileBase, palettes, paletteBase);
                    } else {
                        drawSlopeTile(surface, x0, x1, yTl, yTr, yBl, yBr, lTl, lTr, lBl, lBr, image, tileBase,
                            palettes, paletteBase, slope);
                    }
                }

                if (this.show_grid !== 0) {
                    const gridCol = makeRgb16(120, 0, 0);
                    drawLine16(surface, x0, yTl, x1, yTr, gridCol);
                    drawLine16(surface, x0, yTl, x0, yBl, gridCol);
                }

                // Mark the 8-tile unplayable border around the map with red crosses, impassable
                // tiles inside the playable area with orange crosses, and outline the playable
                // boundary so it stays visible even when the grid is off.
                const isBorder = mx < MAP_BORDER || mx >= mw - MAP_BORDER || my < MAP_BORDER || my >= mh - MAP_BORDER;
                if (isBorder || highlightPass) {
                    const d1 = (yBr - yTl) >> 3;
                    const d2 = (yBl - yTr) >> 3;
                    const crossCol = isBorder ? borderCol : impassableCol;
                    drawLine16(surface, x0 + 4, yTl + d1, x1 - 5, yBr - 1 - d1, crossCol);
                    drawLine16(surface, x0 + 4, yBl - 1 - d2, x1 - 5, yTr + d2, crossCol);
                }
                if (hasPlayableArea) {
                    if ((mx === MAP_BORDER || mx === mw - MAP_BORDER) && my >= MAP_BORDER && my < mh - MAP_BORDER) {
                        drawLine16(surface, x0, yTl, x0, yBl, borderCol);
                    }
                    if ((my === MAP_BORDER || my === mh - MAP_BORDER) && mx >= MAP_BORDER && mx < mw - MAP_BORDER) {
                        drawLine16(surface, x0, yTl, x1 - 1, yTr, borderCol);
                    }
                }

                // The corners of the selection, in white.
                if (mx === this.sel_x1 && my === this.sel_y1) {
                    const white = makeRgb16(255, 255, 255);
                    drawLine16(surface, x0, yTl, x1, yTr, white);
                    drawLine16(surface, x0, yTl, x0, yBl, white);
                }
                if (mx === this.sel_x2 && my === this.sel_y2) {
                    const white = makeRgb16(255, 255, 255);
                    drawLine16(surface, x0, yBl - 1, x1, yBr - 1, white);
                    drawLine16(surface, x1, yTr, x1, yBr, white);
                }

                // Effect markers: a cross on the tile the effect's x and y name.
                for (let i = 0; i < map.effects.length; i++) {
                    const eff = map.effects[i];
                    if (eff.x === mx && eff.y === my) {
                        let col = 0;
                        let drawX = true;
                        if (eff.type <= 3) {
                            col = makeRgb16(200, 0, 200);
                        } else if (eff.type === 4) {
                            col = makeRgb16(0, 0, 200);
                        } else if (eff.type === 8) {
                            col = makeRgb16(0, 200, 200);
                        } else {
                            drawX = false;
                        }
                        if (drawX) {
                            drawLine16(surface, x0, yTl, x1, yBl, col);
                            drawLine16(surface, x0, yBr, x1, yTr, col);
                        }
                    }
                }

                // Music region markers on the region's first tile.
                for (let i = 0; i < map.music.length; i++) {
                    const music = map.music[i];
                    if (music.data[0] === mx && music.data[1] === my) {
                        const col = makeRgb16(0, 100, 200);
                        drawLine16(surface, x0, yTl, x1, yBl, col);
                        drawLine16(surface, x0, yBr, x1, yTr, col);
                    }
                }
            }
        }
    }

    // CMapEditorView::HitTestTileY (editor: 41c480): the row of the view a pixel is on, by
    // the screen edges of the tile's top and bottom in its column (a tile on a slope is taller
    // than 32 pixels). Outside every tile it is the plain 32 pixel row, kept inside the view.
    hitTestTileY(px, py) {
        const maxRows = this.view_tiles_y + 4;
        const col = px >> 5;
        const subX = px & 0x1f;
        const rowW = this.view_tiles_x + 1;

        if (col < 0 || col >= this.view_tiles_x || this.view_tiles_y <= 0) {
            return Math.max(0, Math.min(py >> 5, Math.max(this.view_tiles_y - 1, 0)));
        }

        for (let row = 0; row < maxRows; row++) {
            const my = row + this.scroll_y;
            if (my < 0 || (this.map_height > 0 && my >= this.map_height)) {
                continue;
            }
            const cell = row * this.view_tiles_x + col;
            if (this.tile_min_y[cell] <= py && py <= this.tile_max_y[cell]) {
                const v0 = row * rowW + col;
                const v1 = (row + 1) * rowW + col;
                const topY = Math.trunc((this.screen_y_grid[v0 + 1] - this.screen_y_grid[v0]) * subX / 32) +
                    this.screen_y_grid[v0];
                const botY = Math.trunc((this.screen_y_grid[v1 + 1] - this.screen_y_grid[v1]) * subX / 32) +
                    this.screen_y_grid[v1];
                if (topY <= py && py <= botY) {
                    return row;
                }
            }
        }
        return Math.max(0, Math.min(py >> 5, Math.max(this.view_tiles_y - 1, 0)));
    }

    // The frame setup of CMapEditorView::OnDraw (editor: 41bb00) and its passes. The buffer is
    // the client area plus a 32 pixel right margin; the margin lets the rightmost partial tile
    // draw whole. graphics is the game's sprite files (sheets.js GameGraphics); without them a
    // map without objects still draws. terrainOnly draws the terrain of any map: what the page
    // shows while the sprite files load, and where the editor stops on a map.
    // Returns the frame, client_w + 32 pixels per row.
    render(map, assets, clientW, clientH, graphics = null, terrainOnly = false) {
        if (clientW <= 0 || clientH <= 0) {
            return null;
        }
        const bufW = clientW + 32;
        const bufH = clientH;
        if (this.frame_w !== bufW || this.frame_h !== bufH) {
            this.frame_w = bufW;
            this.frame_h = bufH;
            this.frame = new Uint16Array(bufW * bufH);
        } else {
            this.frame.fill(0);
        }

        const surface = {
            pixels: this.frame,
            pitch: bufW,
            clipLeft: 0,
            clipTop: 0,
            clipRight: bufW,
            clipBottom: bufH,
        };

        this.computeTileHeights(map);
        this.drawTerrain(map, assets, surface);
        if (!terrainOnly) {
            if (graphics !== null) {
                registerEntitiesOnGrid(this, map);
                drawEntities(this, map, graphics, surface);
            } else if (map.objects_by_id.size !== 0 || anyMapObject(map)) {
                throw new Error('the map has objects: the frame needs the game graphics');
            }
        }
        return this.frame;
    }
}

function anyMapObject(map) {
    for (let i = 0; i < map.objects.length; i++) {
        if (map.objects[i] !== 0) {
            return true;
        }
    }
    return false;
}
