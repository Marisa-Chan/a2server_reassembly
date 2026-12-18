// The zoom of the view (the page's own; the editor has none). 1 is the editor's size, one client
// pixel to a CSS pixel; 2 makes everything twice as large and shows a quarter of the map, 0.5
// twice as small and four times of it. The view is told its client area is the box it is shown in
// divided by the zoom, and draws as it always does; the frame is then shown zoomed, so the
// terrain, the objects, the units and everything else scale together.
//
// Not the browser's own zoom: that changes how many device pixels a CSS pixel is, which the
// frame's presenting has always followed (devicePixelRatio).

export const ZOOM_MIN = 0.5;
export const ZOOM_MAX = 4;
export const ZOOM_STEP = 0.25;

// Where the browser keeps the zoom (localStorage), so that the page comes up with it.
export const ZOOM_KEY = 'a2editor.zoom';

// The zoom next to a value, in the steps and within the range; null for what is no number.
export function snapZoom(value) {
    if (typeof value !== 'number' || !Number.isFinite(value)) {
        return null;
    }
    const steps = Math.round(value / ZOOM_STEP);
    return Math.min(ZOOM_MAX, Math.max(ZOOM_MIN, steps * ZOOM_STEP));
}

// The client size (the editor's pixels) of a view shown in a box of the page this wide or tall.
export function zoomedSize(box, zoom) {
    return Math.max(1, Math.floor(box / zoom));
}

// The view's pixel under a point of the page that is `offset` CSS pixels from the canvas's left
// or top edge: a whole pixel, as the editor's handlers expect of theirs.
export function zoomedPixel(offset, zoom) {
    return Math.floor(offset / zoom + 1e-6);
}

// Where the view is put after a zoom at a point of the page (app.js): its left edge, or its top
// one, at `edge` tiles of the map, as far as the map goes. The view never shows the border of
// eight tiles round the playable area, and its far edge stays inside the map: so the edge is
// between `from` (8) and the place where the far edge of the client area, `client` pixels, meets
// the playable area's end (`extent` the map's tiles that way). The editor's scroll is in whole
// tiles: what is not a whole tile is the view's own pixels, `origin`, 0 to 31, which the client
// area is larger by at its left or top (the frame is cut there).
export function placeEdge(edge, from, extent, client) {
    const last = Math.max(from, extent - 8 - client / 32);
    const at = Math.min(Math.max(from, edge), last);
    const scroll = from + Math.floor(at - from + 1e-9);
    let origin = Math.round((at - scroll) * 32);
    if (origin === 32) {
        return { scroll: scroll + 1, origin: 0 };
    }
    return { scroll, origin };
}
