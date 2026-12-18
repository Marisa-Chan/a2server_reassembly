// The document sequences of CMapEditorDoc (src/editor/editor_doc.cpp): what happens to a map
// when it is created, opened and saved, and EditorDocument, a map with its undo history.
import { MapData } from './model.js';
import { loadMapData } from './alm_loader.js';
import { saveMap, saveMapSimple } from './alm_saver.js';
import { recalcLighting, copyLightToDyn } from './lighting.js';
import { EditorUndoHistory } from './undo.js';
import { g } from './globals.js';
import { rand } from './random.js';

// CMapEditorDoc::OnOpenDocument (editor: 419cf0). The map comes back even when the editor
// rejected the file (map.tiles is null then): its messages say why.
export function openDocument(bytes) {
    const map = loadMapData(bytes);
    if (map.tiles === null) {
        return map;
    }
    recalcLighting(map, 0, 0, 0, 0);
    copyLightToDyn(map);
    return map;
}

// CMapEditorDoc::OnNewDocument (editor: 4199c0), the part the New Map dialog's result feeds.
// width and height are the playable size; the sixteen tile border is added here.
export function newDocument(width, height, defaultTile, defaultHeight) {
    const map = MapData.create(width + 16, height + 16, defaultTile & 0xffff, defaultHeight);
    recalcLighting(map, 0, 0, 0, 0);
    copyLightToDyn(map);
    return map;
}

// CMapEditorDoc::OnSaveDocument (editor: 419de0). g_SaveSimpleMode picks the writer.
export function saveDocument(map, simpleMode) {
    const bytes = simpleMode ? saveMapSimple(map) : saveMap(map);
    map.updateOccupancyFlags(1);
    return bytes;
}

// CMapEditorDoc with a map: the undo transactions every tool handler works in (editor_doc.cpp).
export class EditorDocument {
    constructor(map) {
        this.map = map;
        this.history = new EditorUndoHistory();
        this.history.init(map);
    }

    // CMapEditorDoc::OnOpenDocument (editor: 419cf0)
    static open(bytes) {
        const map = openDocument(bytes);
        return new EditorDocument(map);
    }

    // CMapEditorDoc::OnNewDocument (editor: 4199c0), the part the New Map dialog's result
    // feeds; the optional random tiles and heights of the dialog are OnNewDocument's own.
    static create(width, height, defaultTile, defaultHeight, randomTiles, randomHeights) {
        const map = newDocument(width, height, defaultTile, defaultHeight);
        if (randomHeights) {
            for (let x = 0; x < map.width; x++) {
                for (let y = 0; y < map.height; y++) {
                    const idx = map.height * y + x;
                    if (map.heights[idx] < 121 && map.heights[idx] > 6) {
                        map.heights[idx] = map.heights[idx] + (Math.trunc(rand() / 0xaaa) - 6);
                    }
                }
            }
        }

        const savedRandom = g.randomTiles;
        if (randomTiles) {
            g.randomTiles = 1;
            for (let x = 0; x < map.width; x++) {
                for (let y = 0; y < map.height; y++) {
                    map.cycleTileVariant(x, y);
                }
            }
        }
        g.randomTiles = savedRandom;

        recalcLighting(map, 0, 0, 0, 0);
        copyLightToDyn(map);
        return new EditorDocument(map);
    }

    beginUndoTransaction() {
        this.history.beginTransaction(this.map);
    }

    commitUndoTransaction() {
        return this.history.commitTransaction(this.map);
    }

    cancelUndoTransaction() {
        this.history.cancelTransaction(this.map);
    }

    canUndo() {
        return this.history.canUndo();
    }

    canRedo() {
        return this.history.canRedo();
    }

    undo() {
        return this.history.undo(this.map);
    }

    redo() {
        return this.history.redo(this.map);
    }

    isModified() {
        return this.history.isModified();
    }

    getPendingHeights() {
        return this.history.getPendingHeights();
    }

    // CMapEditorDoc::OnSaveDocument (editor: 419de0): a transaction still open is committed,
    // the writer runs, the occupancy flags are set again and the saved map is the state the
    // modified flag is measured from. g_SaveSimpleMode picks the writer.
    save(simpleMode) {
        if (this.history.hasActiveTransaction()) {
            this.commitUndoTransaction();
        }
        const bytes = simpleMode ? saveMapSimple(this.map) : saveMap(this.map);
        this.map.updateOccupancyFlags(1);
        this.history.markSaved(this.map);
        return bytes;
    }
}
