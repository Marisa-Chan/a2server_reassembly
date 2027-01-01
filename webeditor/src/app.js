// The page: the frame and the view window of the editor around the JS core (DESIGN.md).
// Milestone M3: the viewer of M2, and the terrain editing of the editor: its tools and mouse
// handlers, its undo history, the clipboard of a selection, the commands on the whole map, and
// the dialogs of the new map, the light, the map's settings and the players.
// Milestone M4: the entities: structures, bridges, units, backpacks with their items and
// magic, music regions, the spells of structures and tiles; the structure and unit bars in the
// side panel, the entity tools' dialogs (entity_dialogs_dom.js).
import { loadAssets } from './assets.js';
import { EditorDocument } from './document.js';
import { textLength, idiv } from './bytes.js';
import { g } from './globals.js';
import { Unit, Structure, Backpack } from './model.js';
import { MapView, SCROLL_MIN_X, SCROLL_MIN_Y } from './terrain.js';
import { FramePresenter } from './present.js';
import { snapZoom, zoomedSize, zoomedPixel, placeEdge, ZOOM_KEY, ZOOM_MIN, ZOOM_MAX, ZOOM_STEP } from './zoom.js';
import { initBrightnessLookup, initFontColors } from './gfx.js';
import { SheetStore, GameGraphics, SheetNotLoaded, STARTUP_FILES } from './sheets.js';
import { recalcLighting, copyLightToDyn } from './lighting.js';
import { updateTimeOfDay, reloadAllPalettes } from './daylight.js';
import { MiniMap } from './minimap.js';
import { ViewTools, TOOL_TERRAIN, TOOL_OBJECT, TOOL_TILE_VARIANT, TOOL_HEIGHT, TOOL_ROAD, MK_LBUTTON, MK_RBUTTON,
    MK_SHIFT } from './tools.js';
import { EditorBars, TILES_BAR, TOOL_CURSORS, tileThumb } from './bars.js';
import { StructBar, UnitBar, initTemplates } from './entity_bars.js';
import { dialogHost } from './entity_dialogs.js';
import { EntityDialogs } from './entity_dialogs_dom.js';
import { EntityPanels } from './entity_panels.js';
import { objectPreviewPixels, previewPaths } from './previews.js';
import { showMessage, discardChangesDialog, newMapDialog, NEW_MAP_TERRAINS, lightSettingsDialog, mapSettingsDialog,
    resizeMapDialog, playersDialog, showSliderValues } from './dialogs.js';

// The mouse message flags the handlers of the view compare exactly with MK_LBUTTON or
// MK_RBUTTON (winuser.h): Control or the middle button held breaks a drag, as in Windows.
const MK_CONTROL = 0x0008;
const MK_MBUTTON = 0x0010;

// The game's single-byte texts (map and author names, message boxes) are CP1251.
const textDecoder = new TextDecoder('windows-1251');

// A fixed char[] field as one line of text: the bytes before the NUL. Authors often put an
// address of several lines into their field; the line breaks become spaces here.
function fieldText(field) {
    return textDecoder.decode(field.subarray(0, textLength(field)))
        .replace(/[\x00-\x1f\x7f]+/g, ' ').replace(/\s+/g, ' ').trim();
}

// A message box text: the core puts the raw bytes of the names into it, one character each.
function messageText(text) {
    const bytes = new Uint8Array(text.length);
    for (let i = 0; i < text.length; i++) {
        bytes[i] = text.charCodeAt(i) & 0xff;
    }
    return textDecoder.decode(bytes);
}

const element = (id) => document.getElementById(id);
const canvas = element('canvas');
const viewElement = element('view');
const sideElement = element('side');
const infoElement = element('info');
const statusElement = element('status');
const messagesElement = element('messages');
const barX = element('scroll-x');
const barY = element('scroll-y');
const fileInput = element('file');
const fileNameInput = element('file-name');
const minimapCanvas = element('minimap-canvas');
const timeRange = element('time');
const timeLabel = element('time-label');
const timeToggle = element('time-on');
const objectPanel = element('object-panel');
const objectList = element('object-list');
const objectFilter = element('object-filter');
const objectPreview = element('object-preview');
const structPanel = element('struct-panel');
const unitPanel = element('unit-panel');
const zoomSlider = element('zoom-slider');
const zoomField = element('zoom-field');
const zoomReset = element('zoom-reset');

const state = {
    // The document (document.js EditorDocument): the map and its undo history.
    doc: null,
    map: null,
    view: null,
    fileName: '',
    // The view's client area, the editor's pixels, as far as it is shown; the box of the page it
    // is shown in, CSS pixels, and the zoom between them (zoom.js). origin: the pixel of the
    // client area shown at the box's top left corner; the view is told its client area is larger
    // by it (the wheel's zoom keeps the map under the pointer there, placeEdge in zoom.js).
    clientW: 0,
    clientH: 0,
    boxW: 0,
    boxH: 0,
    zoom: 1,
    originX: 0,
    originY: 0,
    lastRenderMs: 0,
    // Whether the sprite files of the open map are there, and the error the editor would have
    // stopped with on it, if any.
    spritesReady: false,
    renderError: null,
};
let assets = null;
let graphics = null;
let bars = null;
let panels = null;
const entityDialogs = new EntityDialogs((text) => showMessage(text));
const store = new SheetStore(null);
const minimap = new MiniMap();
const presenter = new FramePresenter(canvas);
const minimapPresenter = new FramePresenter(minimapCanvas);
const objectPresenter = new FramePresenter(objectPreview);
// CMapEditorView's handlers (tools.js) and the reload of the palettes they ask for.
const tools = new ViewTools();
const hooks = { reloadPalettes: () => reloadAllPalettes(graphics, assets) };
// What the commands of the frame need from the page (tools.js command): SelectMainTool's bars
// and pressed buttons, the players dialog.
const commandHooks = {
    selectMainTool: (toolId, bar) => {
        bars.selectMainTool(toolId);
        updateCursor();
        showBars(bar === null ? [] : [bar], true);
        // A bar that shows paints, as a window made visible does (ShowUnitBarForMap and
        // ShowStructBarForMap paint too): the paint reads the template into it.
        if (state.map !== null && bar === 'unit') {
            tools.showUnitBarFor(state.map);
        }
        if (state.map !== null && bar === 'struct') {
            tools.showStructBarFor(state.map);
        }
        if (panels !== null) {
            panels.sync();
        }
    },
    editPlayers: (doc) => playersDialog(tools, doc),
};

// A file of data/, spelled as the registry spells it (backslashes).
const dataUrl = (name) => 'data/' + name.replace(/\\/g, '/');

// For SheetStore.preload: the bytes of a file, or null when the install does not have it (the
// fire sheets of the burning trees).
async function fetchFile(name) {
    const response = await fetch(dataUrl(name));
    if (!response.ok) {
        return null;
    }
    return new Uint8Array(await response.arrayBuffer());
}

// ---------------------------------------------------------------------------------------------
// Messages, status and the info line
// ---------------------------------------------------------------------------------------------

function showMessages(messages) {
    messagesElement.replaceChildren(...messages.map((text) => {
        const item = document.createElement('li');
        item.textContent = messageText(text);
        return item;
    }));
    messagesElement.hidden = messages.length === 0;
}

// The map's messages, and under them why the editor stops on this map if it does.
function refreshMessages() {
    const messages = state.map === null ? [] : state.map.messages.slice();
    if (state.renderError !== null) {
        messages.push(state.renderError.message);
    }
    showMessages(messages);
}

function showInfo(text) {
    infoElement.textContent = text;
}

// The title of the document's window (CDocument::SetTitle) with the editor's modified mark.
function showMapInfo() {
    const doc = state.doc;
    if (doc === null) {
        showInfo('No map.');
        document.title = 'A2 map editor';
        fileNameInput.value = '';
        return;
    }
    const map = doc.map;
    let units = 0;
    let structures = 0;
    let backpacks = 0;
    for (const object of map.objects_by_id.values()) {
        if (object instanceof Unit) {
            units++;
        } else if (object instanceof Backpack) {
            backpacks++;
        } else if (object instanceof Structure) {
            structures++;
        }
    }
    const modified = doc.isModified();
    const name = fieldText(map.map_name);
    const author = fieldText(map.author);
    showInfo((modified ? '* ' : '') + name + (name === '' ? '' : '  ') + '[' + state.fileName + ']  ' +
        (map.width - 16) + ' x ' + (map.height - 16) + '  v' + (map.version >>> 0) + '  players ' + map.players.length +
        '  units ' + units + '  structures ' + structures + '  backpacks ' + backpacks + '  light ' + map.darkness + '/' +
        map.contrast + '  ' + clockText(((map.time_in_minutes % 1440) + 1440) % 1440) +
        (author === '' ? '' : '  by ' + author) + (modified ? '  (not exported)' : ''));
    document.title = (modified ? '*' : '') + (name === '' ? state.fileName : name) + ' - A2 map editor';
    if (document.activeElement !== fileNameInput) {
        fileNameInput.value = state.fileName;
    }
    // The time of day panel follows the map: undo, redo and the dialogs move its time.
    timeRange.value = String(Math.max(0, Math.min(96, idiv(map.time_in_minutes, 15))));
    timeLabel.textContent = clockText(((map.time_in_minutes % 1440) + 1440) % 1440);
}

function clockText(minutes) {
    return String(Math.trunc(minutes / 60)).padStart(2, '0') + ':' + String(minutes % 60).padStart(2, '0');
}

// The commands of the frame's menus as their update handlers enable them (OnUpdateEditUndo,
// OnUpdateEditRedo, OnUpdateEditCutCopy, OnUpdateEditPaste), and the tool buttons for the tool
// the view is on now: a tool can end by itself (the select and paste tools do).
function refreshCommands() {
    const doc = state.doc;
    const open = doc !== null;
    element('undo').disabled = !open || !doc.canUndo();
    element('redo').disabled = !open || !doc.canRedo();
    const noSelection = !open || ViewTools.selectionEmpty(state.view);
    element('cut').disabled = noSelection;
    element('copy').disabled = noSelection;
    element('paste').disabled = !open || tools.clipboard === null;
    for (const id of ['file-name', 'select', 'players', 'map-settings', 'resize-map', 'export-full', 'export-simple',
        'raise-all', 'lower-all', 'randomize-tiles', 'randomize-heights']) {
        element(id).disabled = !open;
    }
    showMapInfo();
    if (bars !== null) {
        bars.refresh(state.view);
        updateCursor();
    }
    // The bars' elements as their models hold them (entity_panels.js).
    if (panels !== null) {
        panels.sync();
    }
}

// After anything that may have changed the map: the frame's buttons, the picture, the minimap.
function afterEdit() {
    refreshCommands();
    scheduleMinimap();
    requestRender();
}

// ---------------------------------------------------------------------------------------------
// Document
// ---------------------------------------------------------------------------------------------

function closeDocument() {
    state.doc = null;
    state.map = null;
    state.view = null;
    state.fileName = '';
    state.renderError = null;
    g.mouseDownButton = 0;
    bindBars();
    refreshMessages();
    refreshCommands();
}

// CMapEditorView::OnActivateView (editor: 41fc80): the placement bars work on the active
// view's map; with no document they have none.
function bindBars() {
    const map = state.map;
    for (const bar of [tools.structBar, tools.unitBar]) {
        bar.players_ptr = map !== null ? map.players : null;
        bar.instances_ptr = map !== null ? map.instances : null;
    }
    tools.unitBar.groups_ptr = map !== null ? map.groups : null;
}

function repaintVisibleBars() {
    if (state.map === null) {
        return;
    }
    if (shownBars.has('struct')) {
        tools.showStructBarFor(state.map);
    }
    if (shownBars.has('unit')) {
        tools.showUnitBarFor(state.map);
    }
}

// CMapEditorDoc::OnOpenDocument (editor: 419cf0) behind a file.
async function openBytes(bytes, fileName) {
    let doc = null;
    try {
        doc = EditorDocument.open(bytes);
    } catch (error) {
        closeDocument();
        showInfo('Cannot open ' + fileName);
        showMessages([error.message]);
        return false;
    }
    if (doc.map.tiles === null) {
        closeDocument();
        showInfo('The editor rejects ' + fileName + ':');
        showMessages(doc.map.messages);
        return false;
    }
    await showDocument(doc, fileName);
    return true;
}

async function openFile(file) {
    const bytes = new Uint8Array(await file.arrayBuffer());
    await openBytes(bytes, file.name);
}

// A map that was not exported is about to go: the editor asks whether to save it; the page can
// only ask whether to drop it.
async function confirmDiscard() {
    return state.doc === null || !state.doc.isModified() || (await discardChangesDialog()) === 'discard';
}

// The document in the view: a new view at the home position, the panels, and the sprites.
async function showDocument(doc, fileName) {
    state.doc = doc;
    state.map = doc.map;
    state.view = new MapView();
    state.fileName = fileName;
    state.renderError = null;
    g.mouseDownButton = 0;
    element('hint').hidden = true;
    // The window comes up at the top-left of the whole map, shifted up just enough so row 0 is
    // not clipped by its terrain altitude.
    state.originX = 0;
    state.originY = 0;
    let maxTopHeight = 0;
    for (let mx = 0; mx < doc.map.width; mx++) {
        if (doc.map.heights[mx] > maxTopHeight) {
            maxTopHeight = doc.map.heights[mx];
        }
    }
    state.view.scroll_x = SCROLL_MIN_X;
    state.view.scroll_y = Math.max(SCROLL_MIN_Y, -Math.ceil(maxTopHeight / 32));
    state.view.onSize(384, 384, doc.map);
    if (g.showTimeOfDay !== 0) {
        updateTimeOfDay(doc.map.time_in_minutes);
        recalcLighting(doc.map, 0, 0, 0, 0);
        if (graphics !== null) {
            reloadAllPalettes(graphics, assets);
        }
        copyLightToDyn(doc.map);
    }
    if (g.currentUnitTemplate !== null) {
        g.currentUnitTemplate.player = doc.map.players.length > 0 ? doc.map.players[0] : null;
        g.currentUnitTemplate.sack_idx = -1;
    }
    if (g.currentStructTemplate !== null) {
        g.currentStructTemplate.player = doc.map.players.length > 0 ? doc.map.players[0] : null;
    }
    measure();
    bindBars();
    repaintVisibleBars();
    refreshMessages();
    refreshCommands();
    layoutPanels();
    rebuildMinimap();
    // The terrain draws at once; the entities once their sheets are in (the editor loads each
    // one as it is first drawn, which a fetch cannot do in the middle of a frame).
    state.spritesReady = false;
    requestRender();
    if (graphics !== null) {
        statusElement.textContent = 'Loading the sprites of the map...';
        try {
            await graphics.loadFor(doc.map, fetchFile);
        } catch (error) {
            // A file could not be fetched at all. The frame stays without the entities and
            // the next draw tries the file again.
            state.renderError = error;
            refreshMessages();
            return;
        }
        if (state.doc === doc) {
            state.spritesReady = true;
            statusElement.textContent = '';
            requestRender();
        }
    }
}

// CMapEditorDoc::OnNewDocument (editor: 4199c0): the dialog, then the map.
async function newMap() {
    if (!(await confirmDiscard())) {
        return;
    }
    const answer = await newMapDialog();
    if (answer === null) {
        return;
    }
    const doc = EditorDocument.create(answer.width, answer.height, answer.defaultTile, answer.defaultHeight,
        answer.randomTiles, answer.randomHeights);
    await showDocument(doc, 'untitled.alm');
}

// CMapEditorDoc::OnSaveDocument (editor: 419de0): the full map, or the terrain alone.
function exportBytes(simpleMode) {
    if (state.doc === null) {
        return null;
    }
    const bytes = state.doc.save(simpleMode);
    // The save changes the map in place (tile flags, the level, pruned lists) and is the state
    // the modified flag is measured from.
    refreshMessages();
    afterEdit();
    return bytes;
}

function normalizeFileName(raw) {
    const trimmed = raw.trim();
    if (trimmed === '') {
        return 'map.alm';
    }
    return /\.alm$/i.test(trimmed) ? trimmed : trimmed + '.alm';
}

function exportMap(simpleMode) {
    const bytes = exportBytes(simpleMode);
    if (bytes === null) {
        return;
    }
    const stem = state.fileName.trim().replace(/\.alm$/i, '') || 'map';
    const link = document.createElement('a');
    link.href = URL.createObjectURL(new Blob([bytes], { type: 'application/octet-stream' }));
    link.download = stem + (simpleMode ? '-terrain' : '') + '.alm';
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

// ---------------------------------------------------------------------------------------------
// View
// ---------------------------------------------------------------------------------------------

// CMapView::OnSize (editor: 41bc50) for the client area the page gives the view: the box it is
// shown in, divided by the zoom.
function measure() {
    if (state.map === null) {
        return;
    }
    state.boxW = Math.floor(viewElement.clientWidth);
    state.boxH = Math.floor(viewElement.clientHeight);
    state.clientW = zoomedSize(state.boxW, state.zoom);
    state.clientH = zoomedSize(state.boxH, state.zoom);
    // The view's client area is larger by what is cut at its top left (the origin).
    state.view.onSize(state.clientW + state.originX, state.clientH + state.originY, state.map);
    // The canvas takes the client area at once, zoomed; the frame's presenting sizes it in device
    // pixels.
    canvas.style.width = state.clientW * state.zoom + 'px';
    canvas.style.height = state.clientH * state.zoom + 'px';
}

function render() {
    if (state.map === null) {
        return;
    }
    // The view may have changed size since it was measured; the observer below is told of it
    // with the next frame, which a view that gets none never sees.
    if (zoomedSize(Math.floor(viewElement.clientWidth), state.zoom) !== state.clientW ||
        zoomedSize(Math.floor(viewElement.clientHeight), state.zoom) !== state.clientH) {
        measure();
    }
    const started = performance.now();
    drawView();
    state.lastRenderMs = performance.now() - started;
    layoutScrollbars();
    renderMinimap();
}

// CMapEditorView::OnDraw (editor: 41bb00) for the frame, and what happens when the editor
// would stop on the map: the frame is then the terrain alone and the reason is shown.
function drawView() {
    const map = state.map;
    // The terrain alone until the sprite files of the map are in.
    const spritesReady = state.spritesReady && graphics !== null;
    // What the view draws: the client area and what is cut at its top left (the origin).
    const viewW = state.clientW + state.originX;
    const viewH = state.clientH + state.originY;
    let frame;
    try {
        frame = state.view.render(map, assets, viewW, viewH, spritesReady ? graphics : null, !spritesReady);
    } catch (error) {
        if (!spritesReady || !(error instanceof Error)) {
            throw error;
        }
        if (error instanceof SheetNotLoaded) {
            // A file the map draws that was not fetched yet (a fire sheet, say).
            store.preload([error.path], fetchFile).then(requestRender, (reason) => {
                state.renderError = reason;
                refreshMessages();
            });
            return;
        }
        state.spritesReady = false;
        state.renderError = error;
        refreshMessages();
        frame = state.view.render(map, assets, viewW, viewH, null, true);
    }
    const origin = state.originX === 0 && state.originY === 0 ? null : { x: state.originX, y: state.originY };
    presenter.present(frame, state.view.frame_w, state.clientW, state.clientH, (window.devicePixelRatio || 1) * state.zoom,
        state.zoom, origin);
}

// One redraw for any number of requests. requestAnimationFrame paces it to the display; the
// timer is for a page that is shown but gets no frames (an embedded or fully covered view).
let renderQueued = false;
function requestRender() {
    if (renderQueued) {
        return;
    }
    renderQueued = true;
    const run = () => {
        if (!renderQueued) {
            return;
        }
        renderQueued = false;
        render();
    };
    requestAnimationFrame(run);
    setTimeout(run, 50);
}

// CMapEditorView::OnHScroll (editor: 41c220) and OnVScroll (editor: 41c340): what a scroll bar
// notification does, for the axis 'x' or 'y'. position is the bar position of the thumb.
function scrollAxis(axis, code, position = 0) {
    const view = state.view;
    if (view === null) {
        return;
    }
    const isX = axis === 'x';
    const minScroll = isX ? SCROLL_MIN_X : SCROLL_MIN_Y;
    if (isX ? state.originX !== 0 : state.originY !== 0) {
        if (isX) {
            state.originX = 0;
        } else {
            state.originY = 0;
        }
        measure();
        if (code === 'lineup' && (isX ? view.scroll_x : view.scroll_y) === minScroll) {
            requestRender();
            return;
        }
    }
    const current = (isX ? view.scroll_x : view.scroll_y) - minScroll;
    const maxPos = isX ? view.scroll_max_x : view.scroll_max_y;
    const tiles = isX ? view.view_tiles_x : view.view_tiles_y;

    let next = current;
    if (code === 'lineup') {
        if (current >= 1) {
            next = current - 1;
        }
    } else if (code === 'linedown') {
        if (current < maxPos) {
            next = current + 1;
        }
    } else if (code === 'pageup') {
        next = current > tiles - 2 ? current + 2 - tiles : 0;
    } else if (code === 'pagedown') {
        next = current < (maxPos - tiles) + 2 ? current + tiles - 2 : maxPos;
    } else if (code === 'thumb') {
        next = position;
    }
    if (isX) {
        view.scroll_x = next + minScroll;
    } else {
        view.scroll_y = next + minScroll;
    }
    requestRender();
}

// The scroll bars: a thumb as long as the view's share of the map, where the bar position says.
// The tracks are the box of the page minus the 12px corner cutout (style.css).
function layoutScrollbars() {
    // The bars stand for what the box shows: the tiles of its client area (the view may be
    // larger by the origin).
    layoutBar(barX, state.view.scroll_max_x, Math.ceil(state.clientW / 32), state.view.scroll_x - SCROLL_MIN_X,
        Math.max(1, state.boxW - 12));
    layoutBar(barY, state.view.scroll_max_y, Math.ceil(state.clientH / 32), state.view.scroll_y - SCROLL_MIN_Y,
        Math.max(1, state.boxH - 12));
}

function layoutBar(bar, maxPos, tiles, position, trackLength) {
    if (maxPos <= 0) {
        bar.hidden = true;
        return;
    }
    bar.hidden = false;
    const thumbSize = Math.max(24, Math.round(trackLength * tiles / (maxPos + tiles)));
    const thumbPosition = Math.round((trackLength - thumbSize) * position / maxPos);
    const along = bar === barX ? 'left' : 'top';
    const size = bar === barX ? 'width' : 'height';
    const thumb = bar.firstElementChild;
    thumb.style[size] = thumbSize + 'px';
    thumb.style[along] = thumbPosition + 'px';
    bar.dataset.track = trackLength;
    bar.dataset.thumb = thumbSize;
    bar.dataset.thumbPos = thumbPosition;
    bar.dataset.max = maxPos;
}

// A drag on a thumb: the bar follows the pointer, the view follows the bar.
function trackThumb(bar, axis, event) {
    const thumb = bar.firstElementChild;
    const thumbSize = Number(bar.dataset.thumb);
    const trackLength = Number(bar.dataset.track);
    const maxPos = Number(bar.dataset.max);
    const along = bar === barX ? 'left' : 'top';
    const pointer = bar === barX ? event.clientX : event.clientY;
    const grabOffset = pointer - thumb.getBoundingClientRect()[along];
    const origin = bar.getBoundingClientRect()[along];

    const move = (moveEvent) => {
        const at = (bar === barX ? moveEvent.clientX : moveEvent.clientY) - origin - grabOffset;
        const position = Math.round(Math.max(0, Math.min(trackLength - thumbSize, at)) * maxPos /
            Math.max(1, trackLength - thumbSize));
        scrollAxis(axis, 'thumb', position);
    };
    const up = () => {
        bar.removeEventListener('pointermove', move);
        bar.removeEventListener('pointerup', up);
    };
    bar.setPointerCapture(event.pointerId);
    bar.addEventListener('pointermove', move);
    bar.addEventListener('pointerup', up);
}

// ---------------------------------------------------------------------------------------------
// Minimap
// ---------------------------------------------------------------------------------------------

const MINIMAP_PANEL = 256;      // the picture's largest size on the page, in CSS pixels

// The picture is built again when the map changed (CMiniMapWnd::RebuildMiniMap, editor:
// 42b9d0). A drag changes the map with every move: the picture waits for a pause.
let minimapTimer = 0;
function scheduleMinimap() {
    if (minimapTimer !== 0) {
        return;
    }
    minimapTimer = setTimeout(() => {
        minimapTimer = 0;
        rebuildMinimap();
        requestRender();
    }, 120);
}

function rebuildMinimap() {
    if (state.map === null || graphics === null) {
        return;
    }
    try {
        minimap.rebuild(state.map, graphics);
    } catch (error) {
        state.renderError = error;
        refreshMessages();
        return;
    }
    // The canvas shows the picture at its own size, or smaller once it outgrows the panel.
    const shrink = Math.min(1, MINIMAP_PANEL / Math.max(minimap.bitmap.width, minimap.bitmap.height));
    minimapCanvas.style.width = Math.round(minimap.bitmap.width * shrink) + 'px';
    minimapCanvas.style.height = Math.round(minimap.bitmap.height * shrink) + 'px';
    minimapCanvas.dataset.shrink = String(shrink);
}

// CMiniMapWnd::Redraw (editor: 42c2c0): the picture with the outline of what the view shows.
function renderMinimap() {
    if (state.map === null || minimap.bitmap === null) {
        return;
    }
    const frame = minimap.redraw(state.view, minimap.bitmap.width, minimap.bitmap.height);
    minimapPresenter.present(frame, Math.max(minimap.bitmap.width, 256), minimap.bitmap.width, minimap.bitmap.height,
        (window.devicePixelRatio || 1) * Number(minimapCanvas.dataset.shrink));
}

// A click or a drag on the picture scrolls the view (OnLButtonUp, editor: 42c550, and
// OnMouseMove, 42c6c0): it centres the view on the point.
function minimapPoint(event) {
    const rect = minimapCanvas.getBoundingClientRect();
    const shrink = Number(minimapCanvas.dataset.shrink);
    return { x: Math.max(0, Math.min(minimap.bitmap.width - 1, Math.floor((event.clientX - rect.left) / shrink))),
        y: Math.max(0, Math.min(minimap.bitmap.height - 1, Math.floor((event.clientY - rect.top) / shrink))) };
}

function scrollToMinimapPoint(event) {
    if (state.originX !== 0 || state.originY !== 0) {
        state.originX = 0;
        state.originY = 0;
        measure();
    }
    const [sx, sy] = minimap.scrollFor(state.view, state.map, minimapPoint(event).x, minimapPoint(event).y);
    state.view.scroll_x = sx;
    state.view.scroll_y = sy;
    requestRender();
}

let minimapDrag = false;
minimapCanvas.addEventListener('pointerdown', (event) => {
    if (state.map === null || minimap.bitmap === null || event.button !== 0) {
        return;
    }
    minimapDrag = true;
    minimapCanvas.setPointerCapture(event.pointerId);
    scrollToMinimapPoint(event);
});
minimapCanvas.addEventListener('pointermove', (event) => {
    if (minimapDrag) {
        scrollToMinimapPoint(event);
    }
});
const endMinimapDrag = () => {
    minimapDrag = false;
};
minimapCanvas.addEventListener('pointerup', endMinimapDrag);
minimapCanvas.addEventListener('pointercancel', endMinimapDrag);

function setMinimapZoom(zoom, button) {
    minimap.zoom = zoom;
    for (const other of document.querySelectorAll('#minimap-zooms button')) {
        other.setAttribute('aria-pressed', String(other === button));
    }
    rebuildMinimap();
    requestRender();
}

for (const button of document.querySelectorAll('#minimap-zooms button')) {
    button.addEventListener('click', () => {
        setMinimapZoom(Number(button.dataset.zoom), button);
    });
}

// ---------------------------------------------------------------------------------------------
// Time of day
// ---------------------------------------------------------------------------------------------

// The time slider of the light settings dialog, as CMapEditorView::OnMapProps applies it
// (editor: 41c100): an undo step around the time, and the light figured again (with every
// palette rebuilt when the time of day is shown). The dialog's other three sliders stay where
// the map is.
function setTimeOfDay(quarterHours) {
    const doc = state.doc;
    if (doc === null) {
        return;
    }
    timeRange.value = String(quarterHours);
    const map = doc.map;
    tools.mapProps(doc, Math.trunc(map.sun_angle * (-57.29577951308232)), 64 - map.darkness, map.contrast,
        quarterHours, hooks);
    afterEdit();
}

// The "show time of day" switch (CMainFrame::OnToggleTimeOfDay, editor: 417ee0, and what
// CMapEditorView::OnActivate then applies). The editor only flips its flag there and keeps the
// last tint until something else reloads its palettes; the page goes back to the fixed day at
// once when the switch is turned off.
function toggleTimeOfDay(on) {
    g.showTimeOfDay = on ? 1 : 0;
    timeToggle.checked = on;
    timeRange.disabled = !on;
    if (state.map === null) {
        return;
    }
    updateTimeOfDay(on ? state.map.time_in_minutes : 720);
    recalcLighting(state.map, 0, 0, 0, 0);
    if (graphics !== null) {
        reloadAllPalettes(graphics, assets);
    }
    copyLightToDyn(state.map);
    rebuildMinimap();
    requestRender();
}

// ---------------------------------------------------------------------------------------------
// Tools, toolbars and switches
// ---------------------------------------------------------------------------------------------

// CMapEditorView::OnMouseMove's cursor (editor: 41c580), for the tool the view is on.
function updateCursor() {
    const resource = TOOL_CURSORS.get(g.activeTool);
    canvas.style.cursor = resource === undefined ? 'default' : 'url(data/editor/cur_' + resource + '.cur), crosshair';
}

// CChildFrame::SelectMainTool (editor_frames.cpp): of the placement bars (the object bar,
// the structure bar, the unit bar) the tool's is the one that shows. The view's toggle
// commands (OnToggleObjectBar, OnToggleStructBar, OnToggleUnitBar) show one more.
let shownBars = new Set();

function showBars(names, alone = true) {
    if (alone) {
        shownBars = new Set(names);
    } else {
        for (const name of names) {
            shownBars.add(name);
        }
    }
    layoutPanels();
}

function layoutPanels() {
    const open = state.doc !== null;
    objectPanel.hidden = !open || !shownBars.has('object');
    structPanel.hidden = !open || !shownBars.has('struct');
    unitPanel.hidden = !open || !shownBars.has('unit');
    if (!objectPanel.hidden) {
        refreshObjectPanel();
    }
    if (panels !== null) {
        panels.sync();
    }
}

// The object bar for the object the brush holds now: the selection of the list and the picture.
// The object last shown, to see a pick with the right button (OnRButtonUp's object tool).
let shownObject = -1;

function refreshObjectPanel() {
    shownObject = g.selectedObjectId;
    fillObjectList();
    showObjectPreview();
}

// A command of the frame, by its id (tools.js command): what its answer says is brought in
// step, as the frame's own handlers would have made it so.
async function runCommand(id) {
    const result = await tools.command(state.doc, state.view, id, commandHooks);
    if (result.showBar !== null) {
        showBars([result.showBar], false);
    }
    if (result.changed) {
        afterEdit();
    } else {
        refreshCommands();
        requestRender();
    }
    return result;
}

// CChildFrame::OnTool* for a tool: the command where there is a document; the pressed button
// alone where there is none.
function selectTool(toolId) {
    if (state.doc === null) {
        bars.selectMainTool(toolId);
        updateCursor();
        return Promise.resolve();
    }
    return runCommand(toolId);
}

function selectBrush(brushId) {
    bars.selectTerrainBrush(brushId);
}

// The switches of the Settings menu and of the tools bar (OnToggleGrid, OnToggleRandomTiles,
// OnToggleSmoothBrush, OnToggleFlattenStruct, OnToggleIdLabels, OnToggleOccupancy).
function toggleSetting(field) {
    g[field] = g[field] !== 0 ? 0 : 1;
    settingChanged();
}

function settingChanged() {
    refreshCommands();
    requestRender();
}

function setGrid(value) {
    state.view.show_grid = value;
    settingChanged();
}

function toggleGrid() {
    if (state.view !== null) {
        setGrid(state.view.show_grid === 0 ? 1 : 0);
    }
}

// The four checked items of the Edit menu (OnTogglePasteTiles, ...).
function togglePasteSwitch(field) {
    g[field] = g[field] !== 0 ? 0 : 1;
    bars.refresh(state.view);
}

// ---------------------------------------------------------------------------------------------
// The object bar
// ---------------------------------------------------------------------------------------------

// CObjectBar (editor_bars.cpp): the list holds every object the registry marks for the map
// editor, by its description; the selection is g_SelectedObjectId, one past the object's id.
let objectEntries = [];

function buildObjectList() {
    objectEntries = g.assets.objects.filter((info) => info.in_map_editor !== 0);
    // The list box sorts its strings (LBS_SORT), without regard to case.
    objectEntries.sort((a, b) => a.desc_text.localeCompare(b.desc_text, undefined, { sensitivity: 'base' }));
}

function fillObjectList() {
    const filter = objectFilter.value.trim().toLowerCase();
    const shown = objectEntries.filter((info) => filter === '' || info.desc_text.toLowerCase().includes(filter));
    objectList.replaceChildren(...shown.map((info) => new Option(info.desc_text, String(info.id))));
    if (shown.some((info) => info.id === g.selectedObjectId - 1)) {
        objectList.value = String(g.selectedObjectId - 1);
    }
}

// CObjectBar::OnSelChangeObject (editor: 42d180)
function pickObject(id) {
    g.selectedObjectId = (id + 1) & 0xff;
    showObjectPreview();
}

// The object's sprite as the bar's picture shows it (CObjectBar, editor_bars.cpp): the
// bitmap of previews.js objectPreviewPixels, a 128 x 128 one with the sprite in palette row 8.
let previewRequest = 0;
async function showObjectPreview() {
    const request = ++previewRequest;
    const paint = (pixels) => {
        objectPresenter.present(pixels, 128, 128, 128, window.devicePixelRatio || 1);
    };
    paint(new Uint16Array(128 * 128).fill(0x0c0c));
    const objectId = g.selectedObjectId - 1;
    const info = g.assets.objects[objectId];
    if (info === undefined || !objectEntries.includes(info) || graphics === null) {
        return;
    }
    try {
        await store.preload(previewPaths('object', objectId), fetchFile);
        if (request !== previewRequest) {
            return;
        }
        const pixels = objectPreviewPixels(graphics, objectId);
        if (pixels !== null) {
            paint(pixels);
        }
    } catch (error) {
        // The editor would stop on the file: the reason is shown with the map's messages.
        state.renderError = error instanceof Error ? error : new Error(String(error));
        refreshMessages();
    }
}

objectList.addEventListener('change', () => {
    if (objectList.value !== '') {
        pickObject(Number(objectList.value));
    }
});
objectFilter.addEventListener('input', fillObjectList);

// ---------------------------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------------------------

// CMapEditorView::OnEditUndo / OnEditRedo (editor: 41fa50)
function undo() {
    if (state.doc === null) {
        return;
    }
    const prevW = state.map.width;
    const prevH = state.map.height;
    if (tools.undo(state.doc, hooks)) {
        if (state.map.width !== prevW || state.map.height !== prevH) {
            onMapDimensionsChanged();
        }
        repaintVisibleBars();
        afterEdit();
    }
}

function redo() {
    if (state.doc === null) {
        return;
    }
    const prevW = state.map.width;
    const prevH = state.map.height;
    if (tools.redo(state.doc, hooks)) {
        if (state.map.width !== prevW || state.map.height !== prevH) {
            onMapDimensionsChanged();
        }
        repaintVisibleBars();
        afterEdit();
    }
}

function onMapDimensionsChanged() {
    state.originX = 0;
    state.originY = 0;
    if (state.view.sel_x1 >= state.map.width || state.view.sel_x2 >= state.map.width ||
        state.view.sel_y1 >= state.map.height || state.view.sel_y2 >= state.map.height) {
        state.view.sel_x1 = 0;
        state.view.sel_y1 = 0;
        state.view.sel_x2 = 0;
        state.view.sel_y2 = 0;
    }
    measure();
    rebuildMinimap();
}

// OnEditCut, OnEditCopy, OnEditPaste, OnToolSelectRect
function cut() {
    if (state.doc !== null && !ViewTools.selectionEmpty(state.view) && tools.cut(state.doc, state.view)) {
        afterEdit();
    }
}

function copy() {
    if (state.doc !== null && !ViewTools.selectionEmpty(state.view)) {
        tools.copy(state.doc, state.view);
        refreshCommands();
    }
}

function paste() {
    if (state.doc !== null) {
        tools.paste();
        refreshCommands();
    }
}

function selectArea() {
    if (state.doc !== null) {
        tools.selectRectTool(state.view);
        refreshCommands();
        requestRender();
    }
}

// OnDeleteEntity (editor: 421890) and OnKeyDown's R (editor_view.cpp): both work on the tile
// under the mouse, so they need the pointer on the view.
function deleteEntity() {
    if (state.doc !== null && pointerInside && tools.deleteEntity(state.doc, state.view)) {
        afterEdit();
    }
}

function rotateUnit() {
    if (state.doc !== null && pointerInside &&
        tools.rotateUnit(state.doc, state.view, { x: g.lastMouseX, y: g.lastMouseY })) {
        afterEdit();
    }
}

// OnLowerAllHeights, OnRaiseAllHeights, OnRandomizeAllTiles, OnRandomizeHeights
function raiseAll() {
    if (state.doc !== null && tools.raiseAllHeights(state.doc)) {
        afterEdit();
    }
}

function lowerAll() {
    if (state.doc !== null && tools.lowerAllHeights(state.doc)) {
        afterEdit();
    }
}

function randomizeTiles() {
    if (state.doc !== null && tools.randomizeAllTiles(state.doc)) {
        afterEdit();
    }
}

function randomizeHeights() {
    if (state.doc !== null && tools.randomizeHeights(state.doc)) {
        afterEdit();
    }
}

// CMapEditorView::OnMapProps (editor: 41c100)
async function mapProps() {
    if (state.doc === null) {
        return;
    }
    const answer = await lightSettingsDialog(state.doc.map);
    if (answer !== null && tools.mapProps(state.doc, answer.sunPos, answer.brightPos, answer.contrastPos,
        answer.timePos, hooks)) {
        afterEdit();
    }
}

// CMapEditorView::OnMapInfo (editor: 420fc0)
async function mapSettings() {
    if (state.doc === null) {
        return;
    }
    const answer = await mapSettingsDialog(state.doc.map);
    if (answer !== null) {
        try {
            if (tools.mapInfo(state.doc, answer.mapName, answer.author, answer.recPlayers)) {
                afterEdit();
            }
        } catch (error) {
            // A name the field cannot hold: the editor's edit controls never let one through.
            await showMessage(error.message);
        }
    }
}

// Add or crop rows/columns on any side of the map.
async function resizeMap() {
    if (state.doc === null) {
        return;
    }
    const answer = await resizeMapDialog(state.doc.map);
    if (answer === null) {
        return;
    }
    try {
        if (tools.resizeMap(state.doc, state.view, answer.deltaTop, answer.deltaBottom, answer.deltaLeft,
            answer.deltaRight, answer.fillTile, answer.fillHeight)) {
            onMapDimensionsChanged();
            afterEdit();
        }
    } catch (error) {
        await showMessage(error.message);
    }
}

// CMapEditorView::OnEditPlayers (editor: 420b10)
async function editPlayers() {
    if (state.doc !== null) {
        await runCommand(0x8042);
    }
}

// CMapEditorView::OnFindById (editor: 4215e0), Shift+L: the Locate dialog, then the view
// scrolls to the object.
async function findById() {
    if (state.doc !== null) {
        if (state.originX !== 0 || state.originY !== 0) {
            state.originX = 0;
            state.originY = 0;
            measure();
        }
        await runCommand(0x8062);
    }
}

// CMapEditorView::OnEditGlobalMusic (editor: 4217d0), Ctrl+M: the map's music.
async function globalMusic() {
    if (state.doc !== null) {
        await runCommand(0x8066);
    }
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

// The pointer's pixel in the client area, as CPoint: a whole pixel. The page's layout (a header
// 80.6 pixels tall) and the pointer's own position (a fraction at 125 percent scaling) are not
// whole numbers, and the editor's handlers rely on theirs being so: a drag of 10 pixels that
// arrives as 9.999999999999943 raises the tile by 73 and not by 74. A zoomed view takes the
// offset in its own pixels.
function clientPoint(event) {
    const rect = canvas.getBoundingClientRect();
    return {
        x: state.originX + zoomedPixel(event.clientX - rect.left, state.zoom),
        y: state.originY + zoomedPixel(event.clientY - rect.top, state.zoom),
    };
}

// The first pane of the status bar as OnMouseMove writes it (editor: 41c580), then the tile's
// numbers, which are the page's own.
function showStatus(moved) {
    const map = state.map;
    const tx = moved.tx;
    const ty = moved.ty;
    let text = moved.status.trim();
    if (tx >= 0 && ty >= 0 && tx < map.width && ty < map.height) {
        const index = ty * map.width + tx;
        text += '   tile 0x' + map.tiles[index].toString(16) + '   height ' + map.heights[index] + '   light ' +
            map.dyn_light_map[index] + '   object ' + map.objects[index];
    }
    statusElement.textContent = text;
}

// The mouse of the view: Windows sends a message for a button that goes down or up and one for
// every move, with the buttons that are down in the message's flags. The page's pointer events
// carry the same in event.buttons; a button that changed between two events gets its message,
// then the move. A handler that opens a dialog comes back when it closed, as one that ran
// DoModal: the move waits for it.
let mouseButtons = 0;
let pointerInside = false;

// The flags of a mouse message: the buttons that are down after it (a press message has its
// own button in them), Control, Shift and the middle button.
function mouseFlags(event, buttons) {
    let flags = buttons;
    if (event.shiftKey) {
        flags |= MK_SHIFT;
    }
    if (event.ctrlKey) {
        flags |= MK_CONTROL;
    }
    if ((event.buttons & 4) !== 0) {
        flags |= MK_MBUTTON;
    }
    return flags;
}

async function dispatchMouse(event) {
    const doc = state.doc;
    const view = state.view;
    const point = clientPoint(event);
    pointerInside = true;
    const before = mouseButtons;
    const now = event.type === 'pointercancel' ? 0 : (event.buttons & (MK_LBUTTON | MK_RBUTTON));
    // Taken before the handlers run: a dialog of theirs keeps the pointer from the view.
    mouseButtons = now;
    if (doc !== null) {
        const flags = mouseFlags(event, now);
        const answers = [];
        for (const [mask, down, up] of [[MK_LBUTTON, 'lButtonDown', 'lButtonUp'],
            [MK_RBUTTON, 'rButtonDown', 'rButtonUp']]) {
            if ((before & mask) !== 0 && (now & mask) === 0) {
                answers.push(tools[up](doc, view, point, flags));
            } else if ((before & mask) === 0 && (now & mask) !== 0) {
                answers.push(tools[down](doc, view, point, flags));
            }
        }
        let changed = false;
        let message = null;
        for (const answer of await Promise.all(answers)) {
            changed = changed || answer.changed;
            message = answer.message ?? message;
        }
        if (state.doc !== doc) {
            return;
        }
        const moved = tools.mouseMove(doc, view, point, flags);
        changed = changed || moved.changed;
        showStatus(moved);
        finishDispatch(changed, message);
    } else {
        refreshCommands();
    }
}

function finishDispatch(changed, message) {
    if (changed) {
        afterEdit();
    } else {
        refreshCommands();
    }
    if (g.activeTool === TOOL_OBJECT && g.selectedObjectId !== shownObject) {
        refreshObjectPanel();
    }
    if (message !== null) {
        showMessage(messageText(message));
    }
}

// The pointer went away with a button still down (the page lost it): the view sees it go up.
async function releaseMouse() {
    const doc = state.doc;
    const buttons = mouseButtons;
    mouseButtons = 0;
    if (doc === null || buttons === 0) {
        return;
    }
    const point = { x: g.lastMouseX, y: g.lastMouseY };
    const answers = [];
    if ((buttons & MK_RBUTTON) !== 0) {
        answers.push(tools.rButtonUp(doc, state.view, point, buttons & ~MK_RBUTTON));
    }
    if ((buttons & MK_LBUTTON) !== 0) {
        answers.push(tools.lButtonUp(doc, state.view, point, buttons & ~MK_LBUTTON));
    }
    const settled = await Promise.all(answers);
    if (state.doc === doc) {
        finishDispatch(settled.some((answer) => answer.changed), null);
    }
}

// The page's own: the middle button drags the view, by whole tiles from steps of a tile's size
// on the page (32 pixels at the zoom of 1).
let pan = null;
function panBy(event) {
    const step = 32 * state.zoom;
    let dx = event.clientX - pan.x;
    let dy = event.clientY - pan.y;
    while (dx >= step) {
        scrollAxis('x', 'lineup');
        dx -= step;
    }
    while (dx <= -step) {
        scrollAxis('x', 'linedown');
        dx += step;
    }
    while (dy >= step) {
        scrollAxis('y', 'lineup');
        dy -= step;
    }
    while (dy <= -step) {
        scrollAxis('y', 'linedown');
        dy += step;
    }
    pan = { x: event.clientX - dx, y: event.clientY - dy };
}

// A right-click on the canvas may open a modal <dialog> on pointerdown or pointerup before
// Windows dispatches the matching contextmenu event, redirecting contextmenu onto the dialog.
// Suppress that single contextmenu without blocking right-click inside dialogs afterwards.
let suppressContextMenu = false;
let suppressContextMenuTimer = 0;

function armContextMenuSuppression() {
    suppressContextMenu = true;
    if (suppressContextMenuTimer !== 0) {
        clearTimeout(suppressContextMenuTimer);
        suppressContextMenuTimer = 0;
    }
}

function releaseContextMenuSuppression() {
    if (!suppressContextMenu) {
        return;
    }
    if (suppressContextMenuTimer !== 0) {
        clearTimeout(suppressContextMenuTimer);
    }
    suppressContextMenuTimer = setTimeout(() => {
        suppressContextMenu = false;
        suppressContextMenuTimer = 0;
    }, 400);
}

window.addEventListener('contextmenu', (event) => {
    if (suppressContextMenu) {
        event.preventDefault();
        suppressContextMenu = false;
        if (suppressContextMenuTimer !== 0) {
            clearTimeout(suppressContextMenuTimer);
            suppressContextMenuTimer = 0;
        }
    }
}, true);

canvas.addEventListener('pointerdown', (event) => {
    // Blur any focused side-panel control before preventing default so edit fields commit on
    // blur (e.g. UnitBar HP/MaxHP) and keyboard shortcuts return to the map view.
    if (document.activeElement instanceof HTMLElement && document.activeElement !== document.body &&
        document.activeElement !== canvas) {
        document.activeElement.blur();
    }
    // The middle button's own action on the page is the browser's autoscroll.
    event.preventDefault();
    if (event.button === 2) {
        armContextMenuSuppression();
    }
    try {
        canvas.setPointerCapture(event.pointerId);
    } catch (error) {
        // A pointer the browser does not know (a synthetic event of a test).
    }
    if (event.button === 1) {
        pan = { x: event.clientX, y: event.clientY };
        canvas.classList.add('panning');
    }
    dispatchMouse(event);
});
canvas.addEventListener('pointermove', (event) => {
    if (pan !== null) {
        panBy(event);
    }
    dispatchMouse(event);
});
const endPointer = (event) => {
    pan = null;
    canvas.classList.remove('panning');
    if (event.type !== 'lostpointercapture') {
        dispatchMouse(event);
    }
    if (event.button === 2) {
        releaseContextMenuSuppression();
    }
};
canvas.addEventListener('pointerup', endPointer);
canvas.addEventListener('pointercancel', endPointer);
canvas.addEventListener('lostpointercapture', () => {
    pan = null;
    canvas.classList.remove('panning');
    releaseContextMenuSuppression();
    releaseMouse();
});
canvas.addEventListener('pointerleave', () => {
    pointerInside = false;
    statusElement.textContent = '';
});
canvas.addEventListener('contextmenu', (event) => {
    event.preventDefault();
});

// The wheel scrolls lines, three per notch, like the system setting; Shift turns it sideways.
// Ctrl makes it the zoom (wheelZoom), wherever the pointer is on the view, map or no map.
canvas.addEventListener('wheel', (event) => {
    if (event.ctrlKey) {
        event.preventDefault();
        wheelZoom(event);
        return;
    }
    if (state.map === null) {
        return;
    }
    event.preventDefault();
    const unit = event.deltaMode === 1 ? 1 : (event.deltaMode === 2 ? state.view.view_tiles_y : 100 / 3);
    const vertical = Math.trunc(event.deltaY / unit);
    const horizontal = event.shiftKey ? vertical : Math.trunc(event.deltaX / unit);
    for (let i = 0; i < Math.abs(horizontal); i++) {
        scrollAxis('x', horizontal > 0 ? 'linedown' : 'lineup');
    }
    if (!event.shiftKey) {
        for (let i = 0; i < Math.abs(vertical); i++) {
            scrollAxis('y', vertical > 0 ? 'linedown' : 'lineup');
        }
    }
}, { passive: false });

// The keys: the editor's accelerator table (rom2me.rc), checked against the message maps, and
// Ctrl+Shift+G for the map settings, which the menu promises without an accelerator. Left out
// are the keys the browser keeps for itself (Ctrl+N, Ctrl+Shift+T, Ctrl+1 to 3) and those it was
// asked to keep (Ctrl+R, Ctrl+Shift+R, Ctrl+L, Ctrl+E): Alt+N stands in for Ctrl+N. event.code
// is the key's place on the keyboard, so Shift+1 is not '!'.
window.addEventListener('keydown', (event) => {
    const target = event.target;
    if (target instanceof HTMLInputElement || target instanceof HTMLSelectElement ||
        target instanceof HTMLTextAreaElement || target.isContentEditable ||
        document.querySelector('dialog[open]') !== null) {
        return;
    }
    const code = event.code;
    const ctrl = event.ctrlKey;
    const shift = event.shiftKey;
    const alt = event.altKey;
    if (state.doc === null) {
        if (assets !== null) {
            if (alt && !ctrl && !shift && code === 'KeyN') {
                event.preventDefault();
                newMap();
            } else if (ctrl && !alt && !shift && code === 'KeyO') {
                event.preventDefault();
                openWithPrompt();
            } else if (ctrl && shift && !alt && code === 'KeyM') {
                event.preventDefault();
                togglePanel();
            }
        }
        return;
    }
    let used = true;

    if (ctrl && !alt) {
        if (!shift) {
            switch (code) {
                case 'KeyZ': undo(); break;
                case 'KeyY': redo(); break;
                case 'KeyX': cut(); break;
                case 'KeyC':
                case 'Insert': copy(); break;
                case 'KeyV': paste(); break;
                case 'KeyB': selectArea(); break;
                case 'KeyO': openWithPrompt(); break;
                case 'KeyS': exportMap(false); break;
                case 'KeyG': toggleGrid(); break;
                case 'KeyM': globalMusic(); break;
                default: used = false;
            }
        } else {
            switch (code) {
                case 'KeyZ': redo(); break;
                case 'KeyA': toggleSetting('smoothBrush'); break;
                case 'KeyL': toggleSetting('flattenUnderStruct'); break;
                case 'KeyI': toggleSetting('showIdLabels'); break;
                case 'KeyV': toggleSetting('showOccupancy'); break;
                case 'KeyG': mapSettings(); break;
                case 'KeyM': togglePanel(); break;
                default: used = false;
            }
        }
    } else if (alt) {
        if (code === 'Backspace' && !ctrl) {
            undo();
        } else if (code === 'KeyN' && !ctrl) {
            // The page's own, for the editor's Ctrl+N: the browser keeps that for a new window.
            newMap();
        } else {
            used = false;
        }
    } else if (shift && !ctrl) {
        switch (code) {
            case 'KeyR': selectTool(TOOL_TILE_VARIANT); break;
            case 'KeyA': selectTool(TOOL_HEIGHT); break;
            case 'KeyT': selectTool(TOOL_ROAD); break;
            case 'KeyO': selectTool(TOOL_OBJECT); break;
            case 'KeyP': editPlayers(); break;
            // The tools' second commands, those of the accelerator table.
            case 'KeyS': selectTool(0x8044); break;
            case 'KeyB': selectTool(0x806a); break;
            case 'KeyU': selectTool(0x804e); break;
            case 'KeyI': selectTool(0x8068); break;
            case 'KeyG': selectTool(0x8069); break;
            case 'KeyM': selectTool(0x8065); break;
            case 'KeyL': findById(); break;
            case 'Delete': cut(); break;
            case 'Insert': paste(); break;
            default: {
                const digit = /^Digit([0-9])$/.exec(code);
                if (digit !== null) {
                    // The brushes in the order of their shortcuts: 1 to 9, then 0.
                    selectBrush(TILES_BAR[digit[1] === '0' ? 9 : Number(digit[1]) - 1].id);
                } else {
                    used = false;
                }
            }
        }
    } else {
        switch (code) {
            case 'Space': selectTool(TOOL_TERRAIN); break;
            case 'PageUp': raiseAll(); break;
            case 'PageDown': lowerAll(); break;
            case 'Delete': deleteEntity(); break;
            case 'KeyR': rotateUnit(); break;
            case 'KeyG': toggleGrid(); break;
            // The page's own: the editor's view does not scroll from the keyboard.
            case 'ArrowLeft': scrollAxis('x', 'lineup'); break;
            case 'ArrowRight': scrollAxis('x', 'linedown'); break;
            case 'ArrowUp': scrollAxis('y', 'lineup'); break;
            case 'ArrowDown': scrollAxis('y', 'linedown'); break;
            case 'Home': scrollAxis('x', 'pageup'); scrollAxis('y', 'pageup'); break;
            case 'End': scrollAxis('x', 'pagedown'); scrollAxis('y', 'pagedown'); break;
            default: used = false;
        }
    }
    if (used) {
        event.preventDefault();
    }
});

// The map goes away with the page: the browser asks, as the editor's frame does.
window.addEventListener('beforeunload', (event) => {
    if (state.doc !== null && state.doc.isModified()) {
        event.preventDefault();
        event.returnValue = '';
    }
});

// A button that was clicked keeps the focus, and Space or Enter would click it again: the
// keys belong to the view.
for (const toolbar of [element('toolbar'), element('tools')]) {
    toolbar.addEventListener('click', (event) => {
        if (event.target instanceof HTMLButtonElement) {
            event.target.blur();
        }
    });
}

function togglePanel() {
    sideElement.hidden = !sideElement.hidden;
    element('panel-toggle').setAttribute('aria-pressed', String(!sideElement.hidden));
    // The view is wider without the side panel.
    measure();
    requestRender();
}

// A map the user picks replaces the one open: its changes may be lost, so it is asked first.
async function openWithPrompt() {
    if (await confirmDiscard()) {
        fileInput.click();
    }
}

async function onFilePicked() {
    if (fileInput.files.length > 0) {
        await openFile(fileInput.files[0]);
    }
    fileInput.value = '';
}

element('undo').addEventListener('click', undo);
element('redo').addEventListener('click', redo);
element('cut').addEventListener('click', cut);
element('copy').addEventListener('click', copy);
element('paste').addEventListener('click', paste);
element('select').addEventListener('click', selectArea);
element('players').addEventListener('click', editPlayers);
element('map-settings').addEventListener('click', mapSettings);
element('resize-map').addEventListener('click', resizeMap);
element('raise-all').addEventListener('click', raiseAll);
element('lower-all').addEventListener('click', lowerAll);
element('randomize-tiles').addEventListener('click', randomizeTiles);
element('randomize-heights').addEventListener('click', randomizeHeights);
element('panel-toggle').addEventListener('click', togglePanel);
element('new').addEventListener('click', newMap);
element('open').addEventListener('click', openWithPrompt);
fileInput.addEventListener('change', onFilePicked);
let fileNameBeforeEdit = '';
fileNameInput.addEventListener('focus', () => {
    fileNameBeforeEdit = state.fileName;
});
fileNameInput.addEventListener('input', () => {
    state.fileName = fileNameInput.value.trim();
    showMapInfo();
});
fileNameInput.addEventListener('change', () => {
    state.fileName = normalizeFileName(fileNameInput.value);
    fileNameInput.value = state.fileName;
    showMapInfo();
});
fileNameInput.addEventListener('keydown', (event) => {
    if (event.key === 'Enter') {
        event.preventDefault();
        fileNameInput.blur();
    } else if (event.key === 'Escape') {
        event.preventDefault();
        state.fileName = fileNameBeforeEdit;
        fileNameInput.value = state.fileName;
        showMapInfo();
        fileNameInput.blur();
    }
});
element('export-full').addEventListener('click', () => exportMap(false));
element('export-simple').addEventListener('click', () => exportMap(true));

timeRange.addEventListener('input', () => setTimeOfDay(Number(timeRange.value)));
timeToggle.addEventListener('change', () => toggleTimeOfDay(timeToggle.checked));

for (const [bar, axis] of [[barX, 'x'], [barY, 'y']]) {
    bar.addEventListener('pointerdown', (event) => {
        if (event.target === bar.firstElementChild) {
            trackThumb(bar, axis, event);
            return;
        }
        // The track: a page towards the click.
        const rect = bar.getBoundingClientRect();
        const trackStart = bar === barX ? rect.left : rect.top;
        const at = (bar === barX ? event.clientX : event.clientY) - trackStart;
        const thumbPos = Number(bar.dataset.thumbPos);
        scrollAxis(axis, at < thumbPos ? 'pageup' : 'pagedown');
    });
}

// A map dropped on the page opens it, after the same question when the open one has changes.
for (const type of ['dragover', 'drop']) {
    window.addEventListener(type, (event) => {
        event.preventDefault();
        if (type === 'drop' && event.dataTransfer.files.length > 0) {
            const file = event.dataTransfer.files[0];
            confirmDiscard().then((yes) => {
                if (yes) {
                    openFile(file);
                }
            });
        }
    });
}

new ResizeObserver(() => {
    if (state.map !== null) {
        measure();
        requestRender();
    }
}).observe(viewElement);

// ---------------------------------------------------------------------------------------------
// Zoom (the page's own: zoom.js)
// ---------------------------------------------------------------------------------------------

// The slider and the field say the zoom of the view, in the steps and the range of zoom.js.
for (const control of [zoomSlider, zoomField]) {
    control.min = String(ZOOM_MIN);
    control.max = String(ZOOM_MAX);
    control.step = String(ZOOM_STEP);
}

function showZoom() {
    zoomSlider.value = String(state.zoom);
    zoomField.value = String(state.zoom);
}

// The zoom of the view: it is measured and drawn again for the new size of its client area.
// remember keeps the zoom in the browser, so that a page on a screen of high density comes up
// with the one it was given; a test does not keep it. A value that is no zoom leaves it as it is.
// under, a point of the box (CSS pixels from its top left): the map under it stays under it, to
// a pixel (the wheel's zoom); without it the middle of the view stays over its tile, in whole
// tiles (the slider's).
function setZoom(value, remember = true, under = null) {
    const zoom = snapZoom(value);
    if (zoom === null) {
        showZoom();
        return;
    }
    const view = state.view;
    const map = state.map;
    // What stays where, in tiles of the map (not whole ones).
    const stayX = map === null ? 0 : view.scroll_x + (state.originX + (under === null ? state.clientW / 2 : under.x / state.zoom)) / 32;
    const stayY = map === null ? 0 : view.scroll_y + (state.originY + (under === null ? state.clientH / 2 : under.y / state.zoom)) / 32;
    state.zoom = zoom;
    showZoom();
    if (remember) {
        try {
            localStorage.setItem(ZOOM_KEY, String(zoom));
        } catch (error) {
            // Kept for this page only.
        }
    }
    if (map !== null) {
        if (under === null) {
            // The middle of the view stays over the same tile, as far as whole tiles go: what was
            // looked at is looked at still.
            state.originX = 0;
            state.originY = 0;
            measure();
            view.scroll_x = Math.max(SCROLL_MIN_X,
                Math.min(SCROLL_MIN_X + view.scroll_max_x, Math.round(stayX - state.clientW / 64)));
            view.scroll_y = Math.max(SCROLL_MIN_Y,
                Math.min(SCROLL_MIN_Y + view.scroll_max_y, Math.round(stayY - state.clientH / 64)));
        } else {
            // The map under the point stays under it: whole tiles of scroll, the rest in the
            // view's own pixels (placeEdge). As far as the map goes: at its edge the view stops.
            const clientW = zoomedSize(state.boxW, zoom);
            const clientH = zoomedSize(state.boxH, zoom);
            const left = placeEdge(stayX - under.x / zoom / 32, SCROLL_MIN_X, map.width, clientW);
            const top = placeEdge(stayY - under.y / zoom / 32, SCROLL_MIN_Y, map.height, clientH);
            state.originX = left.origin;
            state.originY = top.origin;
            view.scroll_x = left.scroll;
            view.scroll_y = top.scroll;
            measure();
        }
        // Drawn at once, not with the next frame: the tools take the tile under the pointer from
        // the tables the drawing computes, and a click follows a notch of the wheel within a frame.
        render();
    }
}

// Ctrl and the wheel: the zoom, a step for a notch, around the pointer. (The browser's own zoom
// of the page is what it would do: the event's default is prevented.) A touch pad's pinch comes
// the same way, in many small deltas: they add up to a notch. What is over the range's end is
// dropped, so that coming back is a step for a notch too.
let wheelMilli = 0;
function wheelZoom(event) {
    const unit = event.deltaMode === 1 ? 3 : (event.deltaMode === 2 ? 1 : 100);
    const milli = Math.round(event.deltaY / unit * 1000);
    let steps;
    if (Math.abs(milli) >= 500) {
        // A wheel's notch: whole (some browsers say 120 where others say 100).
        steps = Math.trunc(milli / 1000);
        wheelMilli = 0;
    } else {
        wheelMilli += milli;
        steps = Math.trunc(wheelMilli / 1000);
        wheelMilli -= steps * 1000;
    }
    if (steps === 0) {
        return;
    }
    const zoom = snapZoom(state.zoom - steps * ZOOM_STEP);
    if (zoom === state.zoom) {
        wheelMilli = 0;
        return;
    }
    const rect = canvas.getBoundingClientRect();
    setZoom(zoom, true, { x: event.clientX - rect.left, y: event.clientY - rect.top });
}

// The zoom the browser kept, 1 when it kept none or something that is not one.
function readZoom() {
    try {
        const saved = Number(localStorage.getItem(ZOOM_KEY));
        return saved === 0 ? 1 : (snapZoom(saved) ?? 1);
    } catch (error) {
        return 1;
    }
}

state.zoom = readZoom();
showZoom();
zoomSlider.addEventListener('input', () => setZoom(Number(zoomSlider.value)));
// An empty field is no number: the zoom stays.
zoomField.addEventListener('change', () => setZoom(zoomField.value.trim() === '' ? NaN : Number(zoomField.value)));
zoomReset.addEventListener('click', () => setZoom(1));

// ---------------------------------------------------------------------------------------------
// The cards of the side panel (the page's own)
// ---------------------------------------------------------------------------------------------

const CARDS_KEY = 'a2editor.cards';

// The cards the browser found folded, by the id of the card.
function readFoldedCards() {
    try {
        const folded = JSON.parse(localStorage.getItem(CARDS_KEY));
        return folded !== null && typeof folded === 'object' && !Array.isArray(folded) ? folded : {};
    } catch (error) {
        return {};
    }
}

let foldedCards = readFoldedCards();

// Every card of the side panel gets, in its title, a button that folds it: the card is its title
// alone then. The title folds it too, except where the click is on one of the card's own buttons
// there (the minimap's sizes). What is under the title is the card's body. The browser keeps
// which cards are folded. After the panels were filled, so that their contents are in the bodies.
function setupCards() {
    for (const card of sideElement.querySelectorAll('.panel')) {
        const title = card.querySelector('.panel-title');
        // The name is the text at the head of the title.
        const name = document.createElement('span');
        name.className = 'panel-name';
        while (title.firstChild !== null && title.firstChild.nodeType === Node.TEXT_NODE) {
            name.appendChild(title.firstChild);
        }
        const body = document.createElement('div');
        body.className = 'panel-body';
        body.id = card.id + '-body';
        while (title.nextSibling !== null) {
            body.appendChild(title.nextSibling);
        }
        const fold = document.createElement('button');
        fold.type = 'button';
        fold.className = 'fold';
        fold.setAttribute('aria-controls', body.id);
        title.prepend(fold, name);
        card.appendChild(body);
        const set = (folded) => {
            card.classList.toggle('folded', folded);
            fold.textContent = folded ? '\u25b6' : '\u25bc';
            fold.setAttribute('aria-expanded', String(!folded));
            fold.setAttribute('aria-label', (folded ? 'Unfold ' : 'Fold ') + name.textContent.trim());
            fold.title = folded ? 'Unfold' : 'Fold';
        };
        set(foldedCards[card.id] === true);
        title.addEventListener('click', (event) => {
            const control = event.target.closest('button');
            if (control !== null && control !== fold) {
                return;
            }
            const folded = !card.classList.contains('folded');
            set(folded);
            foldedCards[card.id] = folded;
            try {
                localStorage.setItem(CARDS_KEY, JSON.stringify(foldedCards));
            } catch (error) {
                // Kept for this page only.
            }
            // As after a click on a toolbar's button: the keys belong to the view.
            fold.blur();
        });
    }
}

// ---------------------------------------------------------------------------------------------
// Start
// ---------------------------------------------------------------------------------------------

async function start() {
    try {
        assets = await loadAssets(async (name) => {
            const response = await fetch('data/' + name);
            if (!response.ok) {
                throw new Error(name + ': HTTP ' + response.status);
            }
            return new Uint8Array(await response.arrayBuffer());
        });
        // What the editor sets up as it starts: the brightness lookup, the font colours and
        // the graphics its globals hold (InitBrightnessLookup, InitFontColors, LoadGraphics,
        // LoadFonts, LoadUnitGfx's palettes).
        initBrightnessLookup();
        initFontColors();
        await store.preload(STARTUP_FILES, fetchFile);
        graphics = new GameGraphics(store);
    } catch (error) {
        showInfo('Cannot load data/: ' + error.message + ' (serve the folder over HTTP, see README.md)');
        return;
    }
    try {
        startFrame();
    } catch (error) {
        // The frame could not be made: the page says why instead of staying half a page.
        showInfo('The editor could not start: ' + (error instanceof Error ? error.stack || error.message : String(error)));
        return;
    }
    // A map opened before the start finished now draws its entities.
    requestRender();
}

// What the editor makes as its frame is created: the toolbars, the bars and their panels.
function startFrame() {
    // The frame: the toolbars with the tool the editor starts with (the Draw tool, grass).
    bars = new EditorBars({
        tool: selectTool,
        brush: selectBrush,
        light: mapProps,
        toggle: (field) => {
            if (field === 'grid') {
                toggleGrid();
            } else {
                toggleSetting(field);
            }
        },
        pasteSwitch: togglePasteSwitch,
    }, (picture, brushId) => new FramePresenter(picture).present(tileThumb(assets, brushId), 32, 32, 32, 1));
    bars.refresh(null);
    updateCursor();
    // What the editor sets up as it starts: the placement templates (editor_app.cpp,
    // InitInstance) and the frame's bars with their lists (entity_bars.js).
    initTemplates();
    tools.structBar = new StructBar();
    tools.structBar.onInitDialog();
    tools.unitBar = new UnitBar();
    tools.unitBar.onInitDialog();
    // What the bars do where they call into their window: the active view's document, a modal
    // dialog (entity_dialogs_dom.js).
    tools.unitBar.activeDocument = () => state.doc;
    tools.unitBar.openDialog = (tag, dialog) => entityDialogs.open(tag, dialog);
    tools.structBar.openDialog = (tag, dialog) => entityDialogs.open(tag, dialog);
    dialogHost.open = (tag, dialog) => entityDialogs.open(tag, dialog);
    // A unit or a structure placed rebuilds the minimap at once (g_MiniMapWnd.RebuildMiniMap).
    tools.rebuildMinimap = () => {
        rebuildMinimap();
        requestRender();
    };
    panels = new EntityPanels({ struct: structPanel, unit: unitPanel }, { struct: tools.structBar, unit: tools.unitBar }, {
        store,
        graphics,
        fetchFile,
        failed: (error) => {
            state.renderError = error;
            refreshMessages();
        },
        changed: () => afterEdit(),
    });
    setupCards();
    layoutPanels();
    // The new map dialog's list of terrains; a list position is an option's value, as the
    // dialog's code reads the selection.
    element('new-terrain').replaceChildren(...NEW_MAP_TERRAINS.map(([name], index) => new Option(name, String(index))));
    element('resize-terrain').replaceChildren(
        new Option('Copy edge', 'edge'),
        ...NEW_MAP_TERRAINS.map(([name], index) => new Option(name, String(index))),
    );
    showSliderValues();
    buildObjectList();
    element('toolbar').disabled = false;
    element('tools').disabled = false;
    showInfo('No map. Open one, or make a new one.');
}

// For driving the page from a test: open bytes, export bytes, read the state, send the mouse.
window.a2editor = {
    openBytes,
    exportBytes,
    state,
    render,
    scrollAxis,
    setTimeOfDay,
    toggleTimeOfDay,
    selectTool,
    selectBrush,
    // A command of the frame by its id, as its buttons, keys and menus send it.
    command: (id) => runCommand(id),
    get zoom() {
        return state.zoom;
    },
    // The page's zoom of the view (zoom.js), as the slider gives it; not kept in the browser.
    setZoom(value) {
        setZoom(value, false);
    },
    // A new map without the dialog, as the dialog's OK would have it made.
    createMap(width, height, defaultTile, defaultHeight, randomTiles, randomHeights) {
        return showDocument(EditorDocument.create(width, height, defaultTile, defaultHeight, randomTiles, randomHeights),
            'untitled.alm');
    },
    // For tests/page_replay.js: the page's own way of doing what the replay's steps name. The
    // map the replay starts from is made with createMap(64, 64, 0x91, 64, false, false).
    replayRunners() {
        return {
            at(tx, ty) {
                render();
                const view = state.view;
                const px = (tx - view.scroll_x) * 32 + 16;
                // The view may be larger than what the box shows (its origin): the point is in
                // what is shown.
                for (let py = 0; py < state.clientH + state.originY; py++) {
                    if (py + 8 >= state.originY && view.hitTestTileY(px, py) + view.scroll_y === ty) {
                        return { x: px, y: py + 8 };
                    }
                }
                throw new Error('no point for ' + tx + ',' + ty);
            },
            fire: (kind, point, buttons, mods) => this.mouse(kind, point.x, point.y, buttons, mods),
            tool: selectTool,
            brush: selectBrush,
            object: (id) => {
                g.selectedObjectId = id + 1;
            },
            undo,
            redo,
            copy,
            paste,
            select: selectArea,
            raiseAll,
            lowerAll,
            setTime: setTimeOfDay,
            exportBytes: () => exportBytes(false),
        };
    },
    get tools() {
        return tools;
    },
    get g() {
        return g;
    },
    get entityDialogs() {
        return entityDialogs;
    },
    get panels() {
        return panels;
    },
    get bars() {
        return bars;
    },
    get graphics() {
        return graphics;
    },
    get minimap() {
        return minimap;
    },
    // A pointer message of the view: kind is pointerdown, pointermove, pointerup or
    // pointercancel; x and y are in the view's own pixels (the client area's); buttons is
    // event.buttons.
    mouse(kind, x, y, buttons, modifiers = {}) {
        const rect = canvas.getBoundingClientRect();
        canvas.dispatchEvent(new PointerEvent(kind, {
            clientX: rect.left + (x - state.originX) * state.zoom,
            clientY: rect.top + (y - state.originY) * state.zoom,
            buttons,
            button: kind === 'pointerdown' || kind === 'pointerup' ? [1, 4, 2].indexOf(buttons & 7) : -1,
            shiftKey: modifiers.shift === true,
            ctrlKey: modifiers.ctrl === true,
            pointerId: 7,
            bubbles: true,
            cancelable: true,
        }));
    },
};

start();
