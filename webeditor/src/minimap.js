// The minimap (src/editor/editor_minimap.cpp): CMiniMapWnd::RebuildMiniMap (editor: 42b9d0) and
// Redraw (42c2c0), and the scroll a click on it causes (OnLButtonUp 42c550, OnMouseMove 42c6c0).
//
// The picture is one pixel per tile at zoom 0: every tile's colour is read from a 52x14 bitmap
// (13 tilesets by 4 variants wide, one row per sub-tile), structures and units are stamped in
// their player's colour, and the light map shades the result. The bitmap is built upside down
// and Redraw draws it through BlitBmp64k, which copies the rows bottom to top.
//
// The headless oracle draws no minimap, so this file has no frame to be compared with; it is a
// port of the C++ and says so where it stands in for a read behind an array.
import { objectsInMapOrder, structureInfo, playerPalette } from './entities.js';
import { g } from './globals.js';
import { makeRgb16, drawRectOutline16 } from './gfx.js';
import { Bmp64k } from './sheets.js';
import { Structure, Unit } from './model.js';

export class MiniMap {
    // CMiniMapWnd::CMiniMapWnd (editor: 42b680): zoom 0 is one pixel per tile, -1 half size,
    // 1 and 2 doubled and quadrupled.
    constructor() {
        this.zoom = 0;
        this.bitmap = null;
    }

    // CMiniMapWnd::RebuildMiniMap (editor: 42b9d0)
    rebuild(map, graphics) {
        const visW = map.width - 16;
        const visH = map.height - 16;
        const tmp = new Uint16Array(visW * visH);
        const data = graphics.miniMapData;
        const dataW = data.width;
        const dataH = data.height;

        for (let ty = 8; ty < map.height - 8; ty++) {
            for (let tx = 8; tx < map.width - 8; tx++) {
                const tile = map.tiles[ty * map.width + tx];
                const sy = dataH - (tile & 0xf) - 1;
                const sx = (tile & 0x1fff) >> 4;
                // A tile the bitmap has no pixel for reads behind it in the editor; black here.
                tmp[(ty - 8) * visW + (tx - 8)] = (sy >= 0 && sy < dataH && sx >= 0 && sx < dataW) ?
                    data.pixels[sy * dataW + sx] : 0;
            }
        }

        for (const obj of objectsInMapOrder(map.objects_by_id)) {
            const ox = (obj.x >> 8) - 8;
            const oy = (obj.y >> 8) - 8;

            if (obj instanceof Structure) {
                const info = structureInfo(obj.type_id);
                const color = playerPalette(obj, graphics).colors[0x8a4];
                for (let sx = ox; sx < ox + info.tile_width; sx++) {
                    if (sx >= visW) {
                        break;
                    }
                    for (let sy = oy; sy < oy + info.tile_height; sy++) {
                        if (sy >= visH) {
                            break;
                        }
                        // The editor writes without a lower bound; an object in the border
                        // lands behind the bitmap there.
                        if (sx >= 0 && sy >= 0) {
                            tmp[sy * visW + sx] = color;
                        }
                    }
                }
            }
            if (obj instanceof Unit) {
                if (ox < visW && oy < visH && ox >= 0 && oy >= 0) {
                    tmp[oy * visW + ox] = playerPalette(obj, graphics).colors[0x8a4];
                }
            }
        }

        let outW;
        let outH;
        const zoom = this.zoom & 31;
        if (this.zoom < 0) {
            outW = visW >> 1;
            outH = visH >> 1;
        } else {
            outW = visW << zoom;
            outH = visH << zoom;
        }

        const out = new Uint16Array(outW * outH);
        if (this.zoom < 0) {
            // Half size: the mean of four pixels, from the bottom row up.
            const quarter = makeRgb16(0x3f, 0x3f, 0x3f);
            for (let y = 0; y < outH; y++) {
                const row0 = (outH * 2 - 2 - 2 * y) * (outW * 2);
                const row1 = row0 + outW * 2;
                for (let x = 0; x < outW; x++) {
                    out[y * outW + x] = (((tmp[row1 + 2 * x + 1] >> 2) & quarter) + ((tmp[row0 + 2 * x + 1] >> 2) & quarter) +
                        ((tmp[row0 + 2 * x] >> 2) & quarter) + ((tmp[row1 + 2 * x] >> 2) & quarter)) & 0xffff;
                }
            }
        } else {
            for (let y = 0; y < outH; y++) {
                const srcY = visH - 1 - (y >> zoom);
                for (let x = 0; x < outW; x++) {
                    out[y * outW + x] = tmp[srcY * visW + (x >> zoom)];
                }
            }
        }

        // The light map shades every tile: a pixel keeps shade / 32 of its colour, shade being
        // 64 less the mean light of the tile's corners.
        const step = this.zoom < 0 ? 2 : 1;
        const shift = this.zoom < 0 ? 0 : this.zoom;
        const scale = 1 << (shift & 31);
        const lightmap = map.dyn_light_map;
        const mw = map.width;
        const shadeBase = g.showTimeOfDay !== 0 ? 0x60 : 0x40;
        let outX = 0;
        for (let tx = 8; tx < map.width - 8; tx += step, outX += scale) {
            let outY = 0;
            for (let ty = 8; ty < map.height - 8; ty += step, outY += scale) {
                const idx = ty * mw + tx;
                const avgLight = (lightmap[idx] + lightmap[idx + 1] + lightmap[idx + mw] + lightmap[idx + mw + 1]) >> 2;
                const shade = (shadeBase - avgLight) & 0xffff;
                const pixIdx = (outH - outY - 1) * outW + outX;
                const px = out[pixIdx];

                let r = ((((px >> 11) & 31) * shade) >> 5) << 3;
                if (r > 0xff) {
                    r = 0xff;
                }
                let gr = ((((px >> 5) & 63) * shade) >> 5) << 2;
                if (gr > 0xff) {
                    gr = 0xff;
                }
                let b = (((px & 31) * shade) >> 5) << 3;
                if (b > 0xff) {
                    b = 0xff;
                }
                const shaded = makeRgb16(r, gr, b);

                for (let dx = 0; dx < scale; dx++) {
                    for (let dy = 0; dy < scale; dy++) {
                        out[pixIdx + dx - dy * outW] = shaded;
                    }
                }
            }
        }
        this.bitmap = { width: outW, height: outH, pixels: out };
    }

    // The scale of the picture to the map, as OnLButtonUp and Redraw compute it.
    scale() {
        let mul = 1;
        let div = 1;
        if (this.zoom === -1) {
            div = 2;
        } else if (this.zoom === 1) {
            mul = 2;
        } else if (this.zoom === 2) {
            mul = 4;
        }
        return [mul, div];
    }

    // CMiniMapWnd::Redraw (editor: 42c2c0): the picture, then the white outline of what the
    // view shows. The buffer is at least 256 pixels each way. Returns the RGB565 frame.
    redraw(view, clientW, clientH) {
        const bufW = Math.max(clientW, 256);
        const bufH = Math.max(clientH, 256);
        const frame = new Uint16Array(bufW * bufH);
        const surface = { pixels: frame, pitch: bufW, clipLeft: 0, clipTop: 0, clipRight: bufW, clipBottom: bufH };
        if (this.bitmap !== null) {
            Bmp64k.prototype.draw.call(this.bitmap, surface, 0, 0);
        }
        if (view !== null) {
            const [mul, div] = this.scale();
            drawRectOutline16(surface, Math.trunc((view.scroll_x - 8) * mul / div), Math.trunc((view.scroll_y - 8) * mul / div),
                Math.trunc((view.scroll_x + view.view_tiles_x - 9) * mul / div),
                Math.trunc((view.scroll_y + view.view_tiles_y - 9) * mul / div), makeRgb16(0xff, 0xff, 0xff));
        }
        return frame;
    }

    // The scroll position a click at (x, y) of the picture centres the view on (OnLButtonUp,
    // editor: 42c550): the scroll offsets, not yet clamped by the view.
    scrollFor(view, map, x, y) {
        const [mul, div] = this.scale();
        let sx = Math.trunc(x * div / mul) - Math.trunc(Math.trunc(view.view_tiles_x * div / mul) / 2) * mul;
        let sy = Math.trunc(y * div / mul) - Math.trunc(Math.trunc(view.view_tiles_y * div / mul) / 2) * mul;
        if (sx < 0) {
            sx = 0;
        }
        if (sy < 0) {
            sy = 0;
        }
        if (sx + view.view_tiles_x > map.width - 16) {
            sx = map.width - view.view_tiles_x - 16;
        }
        if (sy + view.view_tiles_y > map.height - 16) {
            sy = map.height - view.view_tiles_y - 16;
        }
        return [sx + 8, sy + 8];
    }
}
