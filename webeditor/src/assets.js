// The preprocessed data of the page, as tools/build_assets.py writes it into data/:
// assets.json (registries and templates), terrain.bin (the tile bitmaps as the editor keeps
// them in memory), terrain.pal (96 brightness rows per tileset, RGB565) and slope.bin.
// The host supplies readFile(name) -> Promise<Uint8Array>.
import { g } from './globals.js';

export const TILESET_COUNT = 13;    // LoadTerrainTiles(0x1FFF), editor_app.cpp
export const VARIANTS = 4;
export const PALETTE_ROWS = 96;
export const TILE_BYTES = 1024;     // one 32x32 sub-tile

// Two sub-tiles of zero behind every image. A sub-tile index a bitmap has no pixels for
// reads its palette first (the 1024 bytes the editor keeps behind the pixels) and then
// whatever follows its memory, which changes from one editor run to the next; the zero
// padding is the page's stand-in for that.
const TRAILING_TILES = 2;

export async function loadAssets(readFile) {
    g.assets = JSON.parse(new TextDecoder('utf-8').decode(await readFile('assets.json')));

    const terrain = await readFile('terrain.bin');
    const view = new DataView(terrain.buffer, terrain.byteOffset, terrain.byteLength);
    const imageCount = view.getUint32(0, true);
    const images = new Array(TILESET_COUNT * VARIANTS).fill(null);
    let pos = 4;
    for (let i = 0; i < imageCount; i++) {
        const tileset = view.getUint32(pos, true);
        const variant = view.getUint32(pos + 4, true);
        const width = view.getUint32(pos + 8, true);
        const height = view.getUint32(pos + 12, true);
        pos += 16;
        // CBmp256 memory: the pixel rows as the BMP stores them (bottom row first), then the
        // zero-padded 1024-byte palette.
        const length = width * height + 0x400;
        const image = new Uint8Array(length + TRAILING_TILES * TILE_BYTES);
        image.set(terrain.subarray(pos, pos + length));
        images[tileset * VARIANTS + variant] = image;
        pos += length;
    }

    // One palette of TILESET_COUNT * PALETTE_ROWS * 256 entries, tileset after tileset.
    // (new Uint16Array(bytes) would widen every byte into a word; the bytes are reinterpreted.)
    const paletteFile = await readFile('terrain.pal');
    const paletteCopy = new Uint8Array(paletteFile.byteLength & ~1);
    paletteCopy.set(paletteFile.subarray(0, paletteCopy.byteLength));
    const palettes = new Uint16Array(paletteCopy.buffer);
    const slope = new Uint8Array(await readFile('slope.bin'));
    // The RGB palettes the terrain rows are built from (the 1024 bytes behind each image's
    // pixels), for building them again when the time of day changes.
    const sources = [];
    for (let tileset = 0; tileset < TILESET_COUNT; tileset++) {
        const image = images[tileset * VARIANTS];
        sources.push(image.subarray(image.length - TILE_BYTES * (TRAILING_TILES + 1), image.length - TILE_BYTES * TRAILING_TILES));
    }
    return { images, palettes, slope, paletteBytes: sources };
}
