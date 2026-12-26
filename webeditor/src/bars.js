// The toolbars of the editor's frame (src/editor/editor_frames.cpp, editor_bars.cpp and the
// resources of rom2me.rc): the tools bar with CChildFrame::SelectMainTool and
// SelectTerrainBrush, the tiles bar, the object bar (CObjectBar), and the switches of the
// Settings and Edit menus. DOM only: the page is told what was picked, the map is not touched
// here beyond what the handlers of the editor's frame write into g.
import { g } from './globals.js';
import { terrainBrushToTileId } from './tools.js';

// IDR_TOOLS_BAR: the buttons in the order of rom2me.rc's toolbar and of toolbar_132.png
// (16 x 16 each), with the string table's texts. The tooltip names the key where the page has
// one: Ctrl+R and Ctrl+L are left to the browser (reloading the page, the address bar).
export const TOOLS_BAR = [
    { id: 0x8009, text: 'Draw tiles', key: 'Space' },
    { id: 0x8007, text: 'Flip tile to alternative', key: 'Shift+R' },
    { id: 0x8025, text: 'Change to special tiles', key: 'Shift+T' },
    { id: 0x8008, text: 'Change Altitude', key: 'Shift+A' },
    { id: 0x8028, text: 'Place objects', key: 'Shift+O' },
    { id: 0x8043, text: 'Place structures', key: 'Shift+S' },
    { id: 0x8049, text: 'Place Bridges', key: 'Shift+B' },
    { id: 0x804a, text: 'Place Units', key: 'Shift+U' },
    { id: 0x8052, text: 'Place Items', key: 'Shift+I' },
    { id: 0x8053, text: 'Define Logic: the right button sets a structure\'s or a tile\'s spell', key: 'Shift+G' },
    { id: 0x8067, text: 'Define music', key: 'Shift+M' },
    null,
    { id: 0x801d, text: 'Grid on/off', key: 'Ctrl+G', toggle: 'grid' },
    { id: 0x8022, text: 'Randomization on/off: randomize tiles than draw', toggle: 'randomTiles' },
    null,
    { id: 0x8010, text: 'Change light/contrast', command: 'light' },
];

// IDR_TILES_BAR: the ten terrain brushes in the order of toolbar_147.png, the string table's
// names, and the tile each one paints (TerrainBrushToTileId). The editor's own 32 pixel icons
// are 16 colour thumbnails; the page draws the tile itself.
export const TILES_BAR = [
    { id: 0x8013, text: 'Grass (1)', key: 'Shift+1' },
    { id: 0x8014, text: 'Land (2)', key: 'Shift+2' },
    { id: 0x801a, text: 'Savanna (3)', key: 'Shift+3' },
    { id: 0x8015, text: 'Sand (4)', key: 'Shift+4' },
    { id: 0x8017, text: 'Platenau (5)', key: 'Shift+5' },
    { id: 0x8019, text: 'Rocks (6)', key: 'Shift+6' },
    { id: 0x8018, text: 'Flowers (7)', key: 'Shift+7' },
    { id: 0x801e, text: 'High rock (8)', key: 'Shift+8' },
    { id: 0x8020, text: 'Water (9)', key: 'Shift+9' },
    { id: 0x8054, text: 'Road (0)', key: 'Shift+0' },
];

// Every tool has two commands in the accelerator table, the toolbar button's and the key's
// (CChildFrame::OnToolTerrain is 0x8009, Space sends 0x800A): the button of the first is
// pressed for the second too.
export const TOOL_ALIASES = new Map([
    [0x800a, 0x8009], [0x800b, 0x8007], [0x800c, 0x8008], [0x8024, 0x8025], [0x8027, 0x8028], [0x8044, 0x8043],
    [0x806a, 0x8049], [0x804e, 0x804a], [0x8069, 0x8053], [0x8068, 0x8052], [0x8065, 0x8067],
]);

// The cursor CMapEditorView::OnMouseMove sets for the tool, by the resource id editor_app.cpp
// loads it from (cur_<id>.cur in data/editor).
export const TOOL_CURSORS = new Map([
    [0x8007, 173], [0x8008, 183], [0x8009, 136], [0x8025, 184], [0x8028, 185], [0x8032, 225], [0x8043, 221],
    [0x8049, 222], [0x804a, 223], [0x8052, 293], [0x8053, 224], [0x8067, 294], [0xe125, 220],
]);

// The checked items of the Settings menu, as fields of g. The grid and randomization are the
// tools bar's buttons too; the overlay switch is the page's own, and "Show Time of the day" is
// the time of day panel's check box. No key is named where the browser has it: Ctrl+R.
export const SETTINGS = [
    { field: 'drawOverlay', text: 'Overlay', key: '' },
    { field: 'showIdLabels', text: 'Show Group/Unit ID', key: 'Ctrl+Shift+I' },
    { field: 'showOccupancy', text: 'Show view ranges', key: 'Ctrl+Shift+V' },
    { field: 'smoothBrush', text: 'Altitude smoothing', key: 'Ctrl+Shift+A' },
    { field: 'flattenUnderStruct', text: 'Structure leveling', key: 'Ctrl+Shift+L' },
    { field: 'randomTiles', text: 'Randomize Tiles', key: '' },
];

// The four checked items of the Edit menu (OnTogglePasteTiles, ...PasteHeights, ...PasteObjects,
// ...PasteEmpty).
export const PASTE_SWITCHES = [
    { field: 'pasteTiles', text: 'Copy Tiles', key: '' },
    { field: 'pasteHeights', text: 'Copy Altitudes', key: '' },
    { field: 'pasteObjects', text: 'Copy Objects', key: '' },
    { field: 'pasteEmptyObjects', text: 'Add Objects to Old', key: '' },
];

// The tile of a brush as the page's tiles bar shows it: 32 x 32 RGB565, the tile's first pixels
// in the brightest palette row.
export function tileThumb(assets, brushId) {
    const tile = terrainBrushToTileId(brushId);
    let tileset = (tile & 0x1fff) >> 6;
    if (tileset > 7 && tileset < 12) {
        tileset = (tileset & 3) + 8;
    }
    const image = assets.images[tileset * 4 + ((tile & 0x1fff) >> 4 & 3)];
    const base = (tile & 0xf) * 1024;
    const paletteBase = tileset * 96 * 256;
    const pixels = new Uint16Array(32 * 32);
    for (let y = 0; y < 32; y++) {
        for (let x = 0; x < 32; x++) {
            pixels[y * 32 + x] = assets.palettes[paletteBase + image[base + (31 - y) * 32 + x]];
        }
    }
    return pixels;
}

export class EditorBars {
    // handlers: tool(id), brush(id), light(), toggle(field), pasteSwitch(field). The grid is
    // not a field of g but of the view: handlers.toggle('grid') reads and flips it there.
    constructor(handlers, thumbPainter) {
        this.handlers = handlers;
        this.toolButtons = new Map();
        this.brushButtons = new Map();
        this.settingBoxes = new Map();
        this.pasteBoxes = new Map();

        const tools = document.getElementById('tools');
        // The bitmap holds the buttons only: a separator takes no column.
        let index = 0;
        for (const entry of TOOLS_BAR) {
            if (entry === null) {
                tools.appendChild(document.createElement('span')).className = 'sep';
                continue;
            }
            const button = document.createElement('button');
            button.className = 'icon';
            button.dataset.index = String(index);
            // The bitmap's 16 pixel buttons are shown 32 pixels wide on the page.
            button.style.backgroundPosition = (-32 * index) + 'px 0';
            button.title = entry.text + (entry.key !== undefined ? ' (' + entry.key + ')' : '');
            button.setAttribute('aria-label', entry.text);
            if (entry.toggle !== undefined) {
                button.addEventListener('click', () => handlers.toggle(entry.toggle));
            } else if (entry.command !== undefined) {
                button.addEventListener('click', () => handlers.light());
            } else {
                button.setAttribute('aria-pressed', 'false');
                button.addEventListener('click', () => handlers.tool(entry.id));
            }
            tools.appendChild(button);
            if (entry.toggle === undefined && entry.command === undefined) {
                this.toolButtons.set(entry.id, button);
            } else if (entry.toggle === 'grid') {
                this.gridButton = button;
            } else if (entry.toggle === 'randomTiles') {
                this.randomButton = button;
            }
            index++;
        }

        const tiles = document.getElementById('tiles-bar');
        for (const entry of TILES_BAR) {
            const button = document.createElement('button');
            button.className = 'tile';
            button.title = entry.text + ' (' + entry.key + ')';
            button.setAttribute('aria-label', entry.text);
            button.setAttribute('aria-pressed', 'false');
            button.addEventListener('click', () => handlers.brush(entry.id));
            const picture = document.createElement('canvas');
            picture.width = 32;
            picture.height = 32;
            thumbPainter(picture, entry.id);
            button.appendChild(picture);
            tiles.appendChild(button);
            this.brushButtons.set(entry.id, button);
        }
        this.tilesBar = document.getElementById('tiles-bar');

        for (const entry of SETTINGS) {
            this.settingBoxes.set(entry.field, addCheck(document.getElementById('settings'), entry, () => {
                handlers.toggle(entry.field);
            }));
        }
        for (const entry of PASTE_SWITCHES) {
            this.pasteBoxes.set(entry.field, addCheck(document.getElementById('paste-switches'), entry, () => {
                handlers.pasteSwitch(entry.field);
            }));
        }
    }

    // CChildFrame::SelectMainTool (editor_frames.cpp): the tool's button is pressed, the tiles
    // bar is shown for the Draw tool only.
    selectMainTool(toolId) {
        g.activeTool = TOOL_ALIASES.get(toolId) ?? toolId;
        this.refresh();
    }

    // CChildFrame::SelectTerrainBrush
    selectTerrainBrush(brushId) {
        g.activeTerrainTile = brushId;
        this.refresh();
    }

    // What the frame shows for the state it is in. Called after anything may have changed it
    // (a tool that ended by itself, a switch).
    refresh(view) {
        const tool = TOOL_ALIASES.get(g.activeTool) ?? g.activeTool;
        for (const [id, button] of this.toolButtons) {
            button.setAttribute('aria-pressed', String(id === tool));
        }
        for (const [id, button] of this.brushButtons) {
            button.setAttribute('aria-pressed', String(id === g.activeTerrainTile));
        }
        this.tilesBar.hidden = tool !== 0x8009;
        for (const [field, box] of this.settingBoxes) {
            box.checked = g[field] !== 0;
        }
        if (view !== undefined && view !== null) {
            this.gridButton.setAttribute('aria-pressed', String(view.show_grid !== 0));
        }
        this.randomButton.setAttribute('aria-pressed', String(g.randomTiles !== 0));
        for (const [field, box] of this.pasteBoxes) {
            box.checked = g[field] !== 0;
        }
    }
}

// A checked menu item as a check box with its text and shortcut.
function addCheck(parent, entry, onChange) {
    const label = document.createElement('label');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.addEventListener('change', onChange);
    label.appendChild(box);
    label.appendChild(document.createTextNode(entry.text));
    if (entry.key !== undefined && entry.key !== '') {
        const key = document.createElement('kbd');
        key.textContent = entry.key;
        label.appendChild(key);
    }
    parent.appendChild(label);
    return box;
}
