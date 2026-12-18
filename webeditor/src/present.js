// The frame on the page: what PresentRgb565ToDC (editor_gfx.cpp) does for the view window,
// through the g_Rgb565To32 table InitDirectDrawPixelFormat (editor: 406300) builds: each
// 565 pixel widened to 32 bits by repeating its high bits, row by row. The editor hands the
// 32 bits to a DIB, whose bytes are B, G, R, A; ImageData takes R, G, B, A, so the word here
// is 0xAABBGGRR and not the editor's 0xAARRGGBB.
//
// The canvas is sized by its device pixels (the element's style is set here): at a pixel ratio
// that is not a whole number, a style size in round CSS pixels would leave the browser
// resampling the picture, and anything that moves the element by a fraction of a pixel (a line
// of text appearing under it) would make details of it jump by a pixel.
const RGB565_TO_RGBA = new Uint32Array(0x10000);
for (let color = 0; color < 0x10000; color++) {
    const r5 = (color >> 11) & 0x1f;
    const g6 = (color >> 5) & 0x3f;
    const b5 = color & 0x1f;
    RGB565_TO_RGBA[color] = (0xff000000 | (((b5 << 3) | (b5 >> 2)) << 16) | (((g6 << 2) | (g6 >> 4)) << 8) |
        ((r5 << 3) | (r5 >> 2))) >>> 0;
}

export class FramePresenter {
    constructor(canvas) {
        this.canvas = canvas;
        this.context = canvas.getContext('2d');
        this.buffer = document.createElement('canvas');
        this.bufferContext = this.buffer.getContext('2d');
        this.image = null;
        this.pixels = null;
    }

    // frame: the RGB565 pixels the view drew, frameWidth per row (the client area plus the
    // 32 pixel margin); the first clientW of each row are shown, from the pixel (x, y) of the
    // frame when source is given (a view larger than what is shown: app.js, its origin).
    // scale maps a frame pixel to device pixels, so the picture stays sharp on a high density
    // screen. zoom is how many CSS pixels a frame pixel takes: the page's zoom of the view
    // (zoom.js); 1 is the editor's size.
    present(frame, frameWidth, clientW, clientH, scale, zoom = 1, source = null) {
        if (this.image === null || this.image.width !== clientW || this.image.height !== clientH) {
            this.buffer.width = clientW;
            this.buffer.height = clientH;
            this.image = this.bufferContext.createImageData(clientW, clientH);
            this.pixels = new Uint32Array(this.image.data.buffer);
        }

        const pixels = this.pixels;
        const fromX = source === null ? 0 : source.x;
        const fromY = source === null ? 0 : source.y;
        for (let row = 0; row < clientH; row++) {
            let src = (row + fromY) * frameWidth + fromX;
            const end = src + clientW;
            let dst = row * clientW;
            while (src < end) {
                pixels[dst] = RGB565_TO_RGBA[frame[src]];
                src++;
                dst++;
            }
        }
        this.bufferContext.putImageData(this.image, 0, 0);

        const deviceW = Math.round(clientW * scale);
        const deviceH = Math.round(clientH * scale);
        if (this.canvas.width !== deviceW || this.canvas.height !== deviceH) {
            this.canvas.width = deviceW;
            this.canvas.height = deviceH;
        }
        // The element takes as many CSS pixels as it has device pixels: the browser resamples nothing.
        const styleW = deviceW * zoom / scale + 'px';
        const styleH = deviceH * zoom / scale + 'px';
        if (this.canvas.style.width !== styleW || this.canvas.style.height !== styleH) {
            this.canvas.style.width = styleW;
            this.canvas.style.height = styleH;
        }
        // Magnified, the picture keeps its pixels sharp. Made smaller than the editor's size and
        // resampled for it (a device pixel ratio that makes up for it does not), it is smoothed:
        // taken pixel by pixel, one half would drop every other row and column, outlines with them.
        const smooth = zoom !== 1 && scale < 1;
        this.context.imageSmoothingEnabled = smooth;
        if (smooth) {
            this.context.imageSmoothingQuality = 'high';
        }
        this.context.drawImage(this.buffer, 0, 0, deviceW, deviceH);
    }
}
