// The pictures the editor's bars show next to their lists (editor_bars.cpp): what
// CGameBitmap::CreateCBitmap (editor: 403150) puts in its bitmap, as RGB565 pixels for a
// FramePresenter. No DOM. The sheet a picture needs must be loaded (GameGraphics): the page
// fetches previewPaths() first, as it does for a map's own sheets.
import { g } from './globals.js';

// CGameBitmap::CreateCBitmap: width x height of 0x0C0C, the frames of a cols x rows block
// from start_frame, a row of 32 pixel steps, centred by the first frame's size. pal is a row
// of the sheet's own palette (16 or less) or a palette the frames are drawn with, row 8 of it.
export function createBitmapPixels(sheet, width, height, startFrame, cols, rows, pal) {
    const pixels = new Uint16Array(width * height).fill(0x0c0c);
    const surface = { pixels, pitch: width, clipLeft: 0, clipTop: 0, clipRight: width, clipBottom: height };
    const x0 = Math.trunc(width / 2) - Math.trunc(sheet.getWidth(0) * cols / 2);
    const y0 = Math.trunc(height / 2) - Math.trunc(sheet.getHeight(0) * rows / 2);
    if (typeof pal === 'number') {
        let x = x0;
        for (let c = 0; c < cols; c++) {
            let y = y0;
            let frame = startFrame + c;
            for (let r = 0; r < rows; r++) {
                sheet.draw(surface, x, y, frame, pal, 0);
                frame += cols;
                y += 32;
            }
            x += 32;
        }
    } else {
        sheet.drawWithPalette(surface, x0, y0, startFrame, 8, pal, 0);
    }
    return pixels;
}

// The structure bar's picture (CStructBar::OnSelChangeStruct, editor: 433090, and OnPaint):
// 230 x 224 with the structure's tiles, tile_width x full_height frames from the first, in
// palette row 8. Null for a type the registry has not.
export function structurePreviewPixels(graphics, typeId) {
    const info = g.assets.structures[typeId];
    if (info === undefined || info === null) {
        return null;
    }
    return createBitmapPixels(graphics.structureSheet(typeId).sprites, 0xe6, 0xe0, 0, info.tile_width, info.full_height, 8);
}

// MakeUnitPreviewBitmap (editor_bars.cpp): 180 x 180 with the second frame, in the type's
// first palette, or the second player colour's when the type has no palette of its own.
export function unitPreviewPixels(graphics, typeId) {
    const info = g.assets.units[typeId];
    if (info === undefined || info === null) {
        return null;
    }
    const sheet = graphics.unitSheet(info.file_idx).sprites;
    const palette = info.palette_count !== 0 ? graphics.unitPalette(typeId, 0) : graphics.playerPalettes[1];
    return createBitmapPixels(sheet, 0xb4, 0xb4, 1, 1, 1, palette);
}

// The object bar's picture (CObjectBar, editor_bars.cpp): 128 x 128 with the object's sprite
// in palette row 8.
export function objectPreviewPixels(graphics, objectId) {
    const info = g.assets.objects[objectId];
    if (info === undefined || info === null) {
        return null;
    }
    const sheet = graphics.objectSheet(info.file_idx);
    if (sheet === null || sheet.sprites === null) {
        return null;
    }
    return createBitmapPixels(sheet.sprites, 0x80, 0x80, info.sprite_idx, 1, 1, 8);
}

// The files one of the three pictures reads, spelled as the registry spells them.
export function previewPaths(kind, id) {
    const addSheet = (base, paths) => {
        paths.push(base + '.256', base + 'b.256');
    };
    const paths = [];
    if (kind === 'structure') {
        const info = g.assets.structures[id];
        if (info !== undefined && info !== null) {
            addSheet(info.base_path, paths);
        }
    } else if (kind === 'unit') {
        const info = g.assets.units[id];
        if (info !== undefined && info !== null) {
            addSheet(g.assets.unit_files[info.file_idx], paths);
            if (info.palette_count !== 0) {
                const folder = g.assets.unit_files[info.file_idx].replace(/\\[^\\]*$/, '');
                paths.push(folder + '\\palette.pal');
            }
        }
    } else {
        const info = g.assets.objects[id];
        if (info !== undefined && info !== null) {
            addSheet(g.assets.object_files[info.file_idx], paths);
        }
    }
    return paths;
}
