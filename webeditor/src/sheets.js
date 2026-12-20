// The files the editor loads for its sprites (src/editor/editor_gfx.cpp: CGameBitmap 402e40,
// CSprite256 403570, CSprite16 403480, CBmp64k 403a30, BlitBmp64k 406510 and the font
// CSpriteFont16 408fb0; src/editor/editor_assets.cpp: LoadGraphics 40f770, LoadFonts 40a150,
// ObjectSpriteFile::Load 410120, UnitSpriteFile::Load 4115e0, StructureInfo::Load 411930, the
// palettes of LoadUnitGfx 410290 and ReloadAllPalettes 412100).
//
// The .256 sheets are taken as they are: the frame table is an array of offsets into the file
// and the RLE data is decoded while it is drawn, as in the editor. A sheet is loaded when
// something draws it the first time (GameGraphics), from a SheetStore that holds the bytes.
import { g } from './globals.js';
import { Structure, Unit } from './model.js';
import {
    GamePalette, fontColors, makeRgb16, drawLine16,
    blitRle4, blitRle8, blitRle8FlipX, blitRle8Blend, blitRle8BlendFlipX,
    blitRle8Bright, blitRle8BrightFlipX, blitRle8Shadow, blitRle8ShadowFlipX,
} from './gfx.js';

// FatalLoadError (editor_gfx.cpp): the editor stops with a message box on a file it cannot open.
export class FatalLoadError extends Error {
    constructor(path) {
        super("FATAL ERROR: can't load " + path);
        this.path = path;
    }
}

// A sheet the frame needs that the host has not fetched yet (the page loads asynchronously).
export class SheetNotLoaded extends Error {
    constructor(path) {
        super('sprite sheet not loaded: ' + path);
        this.path = path;
    }
}

// The files the editor loads as it starts and the page before it builds GameGraphics: the
// backpack, the two interface bitmaps, font 3 and the player colours.
export const STARTUP_FILES = [
    'graphics\\backpack\\sprites.256',
    'graphics\\backpack\\spritesb.256',
    'graphics\\interface\\Ball.bmp',
    'graphics\\interface\\MiniMapData.bmp',
    'graphics\\font3\\font3.16',
    'graphics\\font3\\font3.dat',
    'graphics\\units\\humans\\human.pal',
];

// CGameBitmap (editor: 402e40) for a file without a palette: the frame count is the last four
// bytes and the frames start at the first. EditorSpriteFrame = { width, height, datasize, data }.
// A .256 file (paletteFirst) keeps a 1024-byte palette in front of the frames, and the count
// is the trailer without its top bit.
export class SpriteFile {
    constructor(bytes, path, paletteFirst = false) {
        this.path = path;
        this.bytes = bytes;
        this.view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        const trailer = this.view.getUint32(bytes.byteLength - 4, true);
        this.frames_count = paletteFirst ? (trailer & 0x7fffffff) : trailer;
        // The frame table: the offset of every frame header.
        this.offsets = new Uint32Array(this.frames_count);
        let ptr = paletteFirst ? 0x400 : 0;
        for (let i = 0; i < this.frames_count; i++) {
            this.offsets[i] = ptr;
            if (ptr + 12 > bytes.byteLength - 4) {
                throw new Error(path + ': frame ' + i + ' is past the end of the file');
            }
            ptr += 12 + this.view.getUint32(ptr + 8, true);
        }
    }

    // The editor follows frames[frame] into whatever memory an unknown index names; here that
    // is an error, as it would crash most of the time.
    frameOffset(frame) {
        if (!(frame >= 0 && frame < this.frames_count)) {
            throw new RangeError('sprite frame ' + frame + ' is not in ' + this.path + ' (' + this.frames_count + ' frames)');
        }
        return this.offsets[frame];
    }

    // CGameBitmap::GetWidth (editor: 4033f0)
    getWidth(frame) {
        return this.view.getInt32(this.frameOffset(frame), true);
    }

    // CGameBitmap::GetHeight (editor: 403400)
    getHeight(frame) {
        return this.view.getInt32(this.frameOffset(frame) + 4, true);
    }

    // The RLE data of a frame.
    frameData(frame) {
        const offset = this.frameOffset(frame);
        return this.bytes.subarray(offset + 12, offset + 12 + this.view.getUint32(offset + 8, true));
    }
}

// CSprite256 (editor: 403570). A .256 file starts with a 1024-byte palette (256 RGBQUAD) when
// bit 31 of its trailer is set; the low 31 bits count the frames.
export class Sprite256 extends SpriteFile {
    constructor(bytes, path) {
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        const hasPalette = (view.getUint32(bytes.byteLength - 4, true) & 0x80000000) !== 0;
        super(bytes, path, hasPalette);
        // CSprite256 keeps the palette behind the frame data; without the flag it points at the
        // last 1024 bytes of the file, which is not a palette (nothing reads it then).
        this.palette_data = hasPalette ? bytes.subarray(0, 0x400) : bytes.subarray(bytes.byteLength - 0x400);
        this.palette = new GamePalette();
    }

    // CGameBitmap::ResetPalette (editor: 4033b0)
    resetPalette(count, mode, useDelta) {
        this.palette.free();
        this.palette.setPalette(this.palette_data, count, mode, useDelta);
    }

    // The palette row a draw selects. The editor reads the memory behind the table for a row it
    // does not have (a darkness of 64 or more selects one); the page draws that black.
    paletteRow(palette, palId) {
        if (palette.colors === null) {
            throw new Error(this.path + ' is drawn with a palette that was never built');
        }
        if ((palId + 1) * 256 > palette.colors.length) {
            return new Uint16Array(256);
        }
        return palette.colors.subarray(palId * 256);
    }

    // CSprite256::Draw (editor: 403750): the sheet's own palette.
    draw(surface, x, y, frame, palId, flip) {
        this.blit(surface, x, y, frame, this.paletteRow(this.palette, palId), flip);
    }

    // CSprite256::DrawBlend (editor: 4037c0)
    drawBlend(surface, x, y, frame, palId, flip) {
        const pal = this.paletteRow(this.palette, palId);
        const w = this.getWidth(frame);
        const h = this.getHeight(frame);
        const data = this.frameData(frame);
        if (flip !== 0) {
            blitRle8BlendFlipX(surface, x, y, w, h, data, pal, 0);
        } else {
            blitRle8Blend(surface, x, y, w, h, data, pal, 0);
        }
    }

    // CSprite256::DrawWithPalette (editor: 403830): any palette, palId selecting its row.
    drawWithPalette(surface, x, y, frame, palId, palette, flip) {
        this.blit(surface, x, y, frame, this.paletteRow(palette, palId), flip);
    }

    blit(surface, x, y, frame, pal, flip) {
        const w = this.getWidth(frame);
        const h = this.getHeight(frame);
        const data = this.frameData(frame);
        if (flip !== 0) {
            blitRle8FlipX(surface, x, y, w, h, data, pal, 0);
        } else {
            blitRle8(surface, x, y, w, h, data, pal, 0);
        }
    }

    // CSprite256::DrawWithPaletteBlend (editor: 4038b0)
    drawWithPaletteBlend(surface, x, y, frame, palId, palette, flip) {
        const pal = this.paletteRow(palette, palId);
        const w = this.getWidth(frame);
        const h = this.getHeight(frame);
        const data = this.frameData(frame);
        if (flip !== 0) {
            blitRle8BlendFlipX(surface, x, y, w, h, data, pal, 0);
        } else {
            blitRle8Blend(surface, x, y, w, h, data, pal, 0);
        }
    }

    // CSprite256::DrawBrightened (editor: 403930)
    drawBrightened(surface, x, y, frame, blevel, flip) {
        const w = this.getWidth(frame);
        const h = this.getHeight(frame);
        const data = this.frameData(frame);
        if (flip !== 0) {
            blitRle8BrightFlipX(surface, x, y, w, h, data, blevel);
        } else {
            blitRle8Bright(surface, x, y, w, h, data, blevel);
        }
    }

    // CSprite256::DrawShadowed (editor: 403990)
    drawShadowed(surface, x, y, frame, blevel, tilt, flip) {
        const w = this.getWidth(frame);
        const h = this.getHeight(frame);
        const data = this.frameData(frame);
        if (flip !== 0) {
            blitRle8ShadowFlipX(surface, x, y, w, h, data, blevel, tilt);
        } else {
            blitRle8Shadow(surface, x, y, w, h, data, blevel, tilt);
        }
    }
}

// The clip arithmetic BlitBmp64k and BlitBmp64kMasked share: where the source rectangle and the
// clip rect leave the block, or null when nothing is left.
function clipBmp64k(surface, dx, dy, sx0, sy0, w, h, sw, sh) {
    if (sx0 < 0) {
        dx -= sx0;
        w += sx0;
        sx0 = 0;
    }
    if (sy0 < 0) {
        dy -= sy0;
        h += sy0;
        sy0 = 0;
    }
    if (dx < surface.clipLeft) {
        w += dx - surface.clipLeft;
        sx0 += surface.clipLeft - dx;
        dx = surface.clipLeft;
    }
    if (dy < surface.clipTop) {
        h += dy - surface.clipTop;
        sy0 += surface.clipTop - dy;
        dy = surface.clipTop;
    }
    if (dx + w >= surface.clipRight) {
        w = surface.clipRight - dx;
    }
    if (dy + h >= surface.clipBottom) {
        h = surface.clipBottom - dy;
    }
    if (sx0 >= sw || sy0 >= sh) {
        return null;
    }
    if (sx0 + w > sw) {
        w = sw - sx0;
    }
    if (sy0 + h > sh) {
        h = sh - sy0;
    }
    if (w <= 0 || h <= 0) {
        return null;
    }
    return [dx, dy, sx0, sy0, w, h];
}

// CBmp64k (editor: 403a30): a 24-bit BMP whose pixels are read as they lie in the file, bottom
// row first, converted to RGB565.
export class Bmp64k {
    constructor(bytes, path) {
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        this.path = path;
        this.width = view.getInt32(18, true);
        this.height = view.getInt32(22, true);
        this.pixels = new Uint16Array(this.width * this.height);
        let pos = 54;
        for (let i = 0; i < this.pixels.length; i++, pos += 3) {
            this.pixels[i] = makeRgb16(bytes[pos + 2], bytes[pos + 1], bytes[pos]);
        }
    }

    // BlitBmp64k (editor: 406510) through CBmp64k::Draw (403e10): source rows from the bottom,
    // so the image comes out the right way up.
    draw(surface, x, y) {
        const clipped = clipBmp64k(surface, x, y, 0, 0, this.width, this.height, this.width, this.height);
        if (clipped === null) {
            return;
        }
        const [dx, dy, sx0, sy0, w, h] = clipped;
        let dst = dy * surface.pitch + dx;
        let srcRow = (this.height - sy0 - 1) * this.width + sx0;
        for (let row = 0; row < h; row++) {
            surface.pixels.set(this.pixels.subarray(srcRow, srcRow + w), dst);
            dst += surface.pitch;
            srcRow -= this.width;
        }
    }

    // BlitBmp64kMasked (editor: 406610) through CBmp64k::DrawSubRectMasked (403e80): black
    // pixels stay transparent.
    drawSubRectMasked(surface, x, y, l, t, r, b) {
        const clipped = clipBmp64k(surface, x, y, l, t, r - l, b - t, this.width, this.height);
        if (clipped === null) {
            return;
        }
        const [dx, dy, sx0, sy0, w, h] = clipped;
        const pixels = surface.pixels;
        let dstRow = dy * surface.pitch + dx;
        let srcRow = (this.height - sy0 - 1) * this.width + sx0;
        for (let row = 0; row < h; row++) {
            for (let col = 0; col < w; col++) {
                if (this.pixels[srcRow + col] !== 0) {
                    pixels[dstRow + col] = this.pixels[srcRow + col];
                }
            }
            dstRow += surface.pitch;
            srcRow -= this.width;
        }
    }
}

export const ALIGN_RIGHT = 0x01;
export const ALIGN_HCENTER = 0x02;
export const ALIGN_BOTTOM = 0x04;
export const ALIGN_VCENTER = 0x08;

// CSpriteFont16 (editor: 408fb0): a .16 glyph sheet of 4-bit RLE frames, an int32 width table
// and the space between characters. A character's index is its code less 0x20; index 0 (the
// space) advances by half the glyph height instead of drawing.
export class SpriteFont16 {
    constructor(spriteBytes, widthsBytes, spacePx, path) {
        this.bitmap = new SpriteFile(spriteBytes, path);
        const copy = new Uint8Array(widthsBytes.byteLength & ~3);
        copy.set(widthsBytes.subarray(0, copy.byteLength));
        this.char_widths = new Int32Array(copy.buffer);
        this.space = spacePx;
    }

    // DecodeFontChar (editor_gfx.cpp): g_CharsetMode is 0, so the code passes unchanged.
    static charIndex(code) {
        return (code - 0x20) & 0xff;
    }

    charWidth(index) {
        const width = this.char_widths[index];
        if (width === undefined) {
            // The editor reads the memory behind the table.
            throw new RangeError('font character index ' + index + ' is past its width table');
        }
        return width;
    }

    // CGameFont::GetStrWidth (editor: 408eb0). The text is read as a C string: the character
    // after the last is the terminator.
    getStrWidth(text) {
        const len = text.length;
        let width = 0;
        for (let i = 0; i < len; i++) {
            const ch = text.charCodeAt(i);
            if (ch === 0x7e) {
                if (text.charCodeAt(i + 1) === 0x7e) {
                    i++;
                    width += this.charWidth(0x5e) + this.space;
                }
            } else {
                const index = SpriteFont16.charIndex(ch);
                width += this.charWidth(index) + this.space;
                if (index === 0) {
                    width += Math.trunc(this.bitmap.getHeight(0) / 2);
                }
            }
        }
        return width;
    }

    // CSpriteFont16::DrawTxt (editor: 4091e0). '~' underlines the next character; '~~' is a
    // tilde, drawn as the glyph at index 0x5e.
    drawTxt(surface, x, y, text, align, colors) {
        if ((align & ALIGN_RIGHT) !== 0) {
            x -= this.getStrWidth(text);
        }
        if ((align & ALIGN_HCENTER) !== 0) {
            x -= Math.trunc(this.getStrWidth(text) / 2);
        }
        if ((align & ALIGN_BOTTOM) !== 0) {
            y -= this.bitmap.getWidth(0);
        }
        if ((align & ALIGN_VCENTER) !== 0) {
            y -= Math.trunc(this.bitmap.getWidth(0) / 2);
        }

        const len = text.length;
        for (let i = 0; i < len; i++) {
            const ch1 = SpriteFont16.charIndex(text.charCodeAt(i));
            const ch2 = SpriteFont16.charIndex(i + 1 < len ? text.charCodeAt(i + 1) : 0);
            if (ch1 === 0x5e && ch2 !== 0x5e) {
                const h = this.bitmap.getHeight(0);
                drawLine16(surface, x, y + h, x + this.charWidth(ch2), y + h, colors[15]);
            } else {
                if (ch1 === 0) {
                    x += Math.trunc(this.bitmap.getHeight(0) / 2);
                } else {
                    // CSprite16::DrawRle4 (editor: 403500)
                    blitRle4(surface, x, y, this.bitmap.getWidth(ch1), this.bitmap.getHeight(ch1),
                        this.bitmap.frameData(ch1), colors);
                }
                x += this.charWidth(ch1) + this.space;
                if (ch1 === 0x5e && ch2 === 0x5e) {
                    i++;
                }
            }
        }
    }

    // CGameFont::DrawTextWithShadow (editor: 408f60): the same text one offset further down and
    // right, in the shadow colours (CSpriteFont16::GetShadowColors, 4093a0: clrsh_Black).
    drawTextWithShadow(surface, x, y, text, align, colors, shadowDxy) {
        this.drawTxt(surface, x + shadowDxy, y + shadowDxy, text, align, fontColors.Black);
        this.drawTxt(surface, x, y, text, align, colors);
    }
}

// What the editor's file system is to the renderer. Paths are spelled as the registry spells
// them (backslashes, relative to the data directory). readSync supplies the bytes of a path or
// null when it does not exist (a test reads the data directory); the page passes nothing and
// fills the store with preload before anything draws.
export class SheetStore {
    constructor(readSync = null) {
        this.readSync = readSync;
        this.cache = new Map();
        // The files the install lacks (the fire sheets of the burning trees). The editor stops
        // on the first draw that needs one; the store remembers them, so it stops the same way
        // on every later draw.
        this.missing = new Set();
    }

    // The file open of ResArchiveFile: FatalLoadError for a file that is not there. Without a
    // sync reader a file that was not fetched yet is SheetNotLoaded.
    bytes(path) {
        let bytes = this.cache.get(path);
        if (bytes === undefined) {
            if (this.missing.has(path)) {
                throw new FatalLoadError(path);
            }
            if (this.readSync === null) {
                throw new SheetNotLoaded(path);
            }
            bytes = this.readSync(path);
            if (bytes === null) {
                this.missing.add(path);
                throw new FatalLoadError(path);
            }
            this.cache.set(path, bytes);
        }
        return bytes;
    }

    // Like bytes(), but returns null for a missing file instead of throwing FatalLoadError.
    tryBytes(path) {
        let bytes = this.cache.get(path);
        if (bytes === undefined) {
            if (this.missing.has(path)) {
                return null;
            }
            if (this.readSync === null) {
                throw new SheetNotLoaded(path);
            }
            bytes = this.readSync(path);
            if (bytes === null) {
                this.missing.add(path);
                return null;
            }
            this.cache.set(path, bytes);
        }
        return bytes;
    }

    // The page's way in: fetchFile(path) -> Promise<Uint8Array | null>.
    async preload(paths, fetchFile) {
        const wanted = [...new Set(paths)].filter((path) => !this.cache.has(path) && !this.missing.has(path));
        const results = await Promise.all(wanted.map(async (path) => [path, await fetchFile(path)]));
        for (const [path, bytes] of results) {
            if (bytes !== null) {
                this.cache.set(path, bytes);
            } else {
                this.missing.add(path);
            }
        }
    }
}

// The sprite files the editor keeps in its globals: g_BackpackSprites, g_BallBmp,
// g_MiniMapDataBmp, the fonts, g_PlayerPalettes with g_HumanPalData, and the lazily loaded
// g_ObjectSpriteFiles, g_UnitSpriteFiles and g_StructureInfos[i]->sprites.
export class GameGraphics {
    constructor(store) {
        this.store = store;
        const registry = g.assets;
        this.registry = registry;
        this.objectSheets = new Array(registry.object_files.length).fill(null);
        this.unitSheets = new Array(registry.unit_files.length).fill(null);
        this.structureSheets = new Array(registry.structures.length).fill(null);
        // UnitInfo::palettes, built at the first draw, and UnitInfo::raw_palettes.
        this.unitPalettes = new Array(registry.units.length).fill(null);
        this.unitRawPalettes = new Array(registry.units.length).fill(null);

        // LoadGraphics (editor: 40f770)
        this.backpackSprites = new Sprite256(store.bytes('graphics\\backpack\\sprites.256'),
            'graphics\\backpack\\sprites.256');
        this.backpackSpritesB = new Sprite256(store.bytes('graphics\\backpack\\spritesb.256'),
            'graphics\\backpack\\spritesb.256');
        this.backpackSprites.resetPalette(16, 2, 1);
        this.ballBmp = new Bmp64k(store.bytes('graphics\\interface\\Ball.bmp'), 'graphics\\interface\\Ball.bmp');
        this.miniMapData = new Bmp64k(store.bytes('graphics\\interface\\MiniMapData.bmp'),
            'graphics\\interface\\MiniMapData.bmp');
        // LoadFonts (editor: 40a150): font3 is the one the ID labels use.
        this.font3 = new SpriteFont16(store.bytes('graphics\\font3\\font3.16'), store.bytes('graphics\\font3\\font3.dat'),
            2, 'graphics\\font3\\font3.16');

        // g_HumanPalData and g_PlayerPalettes (LoadUnitGfx, editor: 410290): sixteen player
        // colours, then a gray one built from the first.
        this.humanPalData = store.bytes('graphics\\units\\humans\\human.pal');
        this.playerPalettes = [];
        for (let i = 0; i < 16; i++) {
            this.playerPalettes.push(this.buildPlayerPalette(i));
            if (i === 15) {
                const gray = new GamePalette();
                gray.setPalette(this.humanPalData.subarray(0, 0x400), 16, 5, 0);
                this.playerPalettes.push(gray);
            }
        }
    }

    buildPlayerPalette(index) {
        const pal = new GamePalette();
        pal.setPalette(this.humanPalData.subarray(index * 0x400, (index + 1) * 0x400), 16, 2, 1);
        return pal;
    }

    // The files a map's frame needs that are not there at start: the object, structure and unit
    // sheets it draws with, and its units' palettes. The page fetches them before it draws a
    // map it just opened, where the editor would load each one as it is first drawn.
    neededPaths(map) {
        const registry = this.registry;
        const paths = new Set();
        const addSheet = (base) => {
            if (base !== undefined && base !== null) {
                paths.add(base + '.256');
                paths.add(base + 'b.256');
            }
        };
        for (let i = 0; i < map.objects.length; i++) {
            const value = map.objects[i];
            const info = value !== 0 ? registry.objects[value - 1] : null;
            if (info !== null && info !== undefined) {
                addSheet(registry.object_files[info.file_idx]);
            }
        }
        for (const obj of map.objects_by_id.values()) {
            if (obj instanceof Structure) {
                const info = registry.structures[obj.type_id];
                if (info !== undefined && info !== null) {
                    addSheet(info.base_path);
                }
            } else if (obj instanceof Unit) {
                const info = registry.units[obj.type_id];
                if (info === undefined || info === null) {
                    continue;
                }
                addSheet(registry.unit_files[info.file_idx]);
                for (let p = 0; p < info.palette_count; p++) {
                    paths.add(this.unitPalettePath(obj.type_id, p));
                }
                // A corpse shows the type it dies into.
                const dying = registry.units[info.dying];
                if (dying !== undefined && dying !== null) {
                    addSheet(registry.unit_files[dying.file_idx]);
                }
            }
        }
        return [...paths];
    }

    loadFor(map, fetchFile) {
        return this.store.preload(this.neededPaths(map), fetchFile);
    }

    loadSheet(base, withPalette) {
        const sprites = new Sprite256(this.store.bytes(base + '.256'), base + '.256');
        const spritesb = new Sprite256(this.store.bytes(base + 'b.256'), base + 'b.256');
        if (withPalette) {
            sprites.resetPalette(16, 2, 1);
        }
        return { sprites, spritesb, base_path: base };
    }

    tryLoadSheet(base, withPalette) {
        const mainBytes = this.store.tryBytes(base + '.256');
        const blendBytes = this.store.tryBytes(base + 'b.256');
        if (mainBytes === null || blendBytes === null) {
            return { sprites: null, spritesb: null, base_path: base };
        }
        const sprites = new Sprite256(mainBytes, base + '.256');
        const spritesb = new Sprite256(blendBytes, base + 'b.256');
        if (withPalette) {
            sprites.resetPalette(16, 2, 1);
        }
        return { sprites, spritesb, base_path: base };
    }

    // ObjectSpriteFile::Load (editor: 410120): sprites, the spritesb overlay and the palette.
    // Missing object sheets (such as the 7 unshipped burning-tree fire sprites) are skipped.
    objectSheet(fileIdx) {
        let sheet = this.objectSheets[fileIdx];
        if (sheet === null) {
            const base = this.registry.object_files[fileIdx];
            if (base === undefined || base === null) {
                sheet = { sprites: null, spritesb: null, base_path: '' };
            } else {
                sheet = this.tryLoadSheet(base, true);
            }
            this.objectSheets[fileIdx] = sheet;
        }
        return sheet;
    }

    // UnitSpriteFile::Load (editor: 4115e0): no palette of the sheet's own, every unit type
    // brings the one it is drawn with.
    unitSheet(fileIdx) {
        let sheet = this.unitSheets[fileIdx];
        if (sheet === null) {
            sheet = this.loadSheet(this.registry.unit_files[fileIdx], false);
            this.unitSheets[fileIdx] = sheet;
        }
        return sheet;
    }

    // StructureInfo::Load (editor: 411930)
    structureSheet(typeId) {
        let sheet = this.structureSheets[typeId];
        if (sheet === null) {
            const info = this.registry.structures[typeId];
            if (info === undefined || info === null) {
                throw new RangeError('structure type ' + typeId + ' is not in the registry');
            }
            sheet = this.loadSheet(info.base_path, true);
            this.structureSheets[typeId] = sheet;
        }
        return sheet;
    }

    // The palette read of LoadUnitGfx (editor: 410290): 0x400 bytes at 0x36 of palette.pal, or
    // paletteN+1.pal for the Nth palette, in the sheet's folder.
    unitPalettePath(typeId, p) {
        const info = this.registry.units[typeId];
        const folder = this.registry.unit_files[info.file_idx].replace(/\\[^\\]*$/, '');
        return folder + '\\' + (p === 0 ? 'palette.pal' : 'palette' + (p + 1) + '.pal');
    }

    unitRawPalette(typeId, p) {
        const info = this.registry.units[typeId];
        if (info === undefined || info === null) {
            throw new RangeError('unit type ' + typeId + ' is not in the registry');
        }
        let raws = this.unitRawPalettes[typeId];
        if (raws === null) {
            raws = new Array(info.palette_count).fill(null);
            this.unitRawPalettes[typeId] = raws;
        }
        let raw = raws[p];
        if (raw === null) {
            raw = this.store.bytes(this.unitPalettePath(typeId, p)).subarray(0x36, 0x436);
            raws[p] = raw;
        }
        return raw;
    }

    // UnitInfo::palettes[p] as CUnit::Draw (editor: 40c770) uses it: built from the raw palette
    // the first time it is drawn with. The editor follows a garbage pointer for an index the
    // type has no palette for; here that is an error.
    unitPalette(typeId, p) {
        const info = this.registry.units[typeId];
        if (info === undefined || info === null || !(p >= 0 && p < info.palette_count)) {
            throw new RangeError('unit type ' + typeId + ' has no palette ' + p);
        }
        let palettes = this.unitPalettes[typeId];
        if (palettes === null) {
            palettes = new Array(info.palette_count).fill(null);
            this.unitPalettes[typeId] = palettes;
        }
        let pal = palettes[p];
        if (pal === null) {
            pal = new GamePalette();
            pal.setPalette(this.unitRawPalette(typeId, p), 16, 2, 1);
            palettes[p] = pal;
        }
        return pal;
    }

    // ReloadAllPalettes (editor: 412100), after UpdateTimeOfDay changed g_DeltaR/G/B. The unit
    // palettes are only dropped; the next draw builds them again. The terrain palettes are the
    // page's own (assets.js).
    reloadAllPalettes() {
        this.unitPalettes.fill(null);
        for (let i = 0; i < 16; i++) {
            this.playerPalettes[i] = this.buildPlayerPalette(i);
        }
        const reload = (sheets) => {
            for (const sheet of sheets) {
                if (sheet !== null && sheet.sprites !== null) {
                    sheet.sprites.palette.free();
                    sheet.sprites.resetPalette(16, 2, 1);
                }
            }
        };
        reload(this.objectSheets);
        reload(this.structureSheets);
        this.backpackSprites.palette.free();
        this.backpackSprites.resetPalette(16, 2, 1);
    }
}
