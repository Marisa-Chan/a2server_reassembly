// The editor's software primitives (src/editor/editor_gfx.cpp) on an RGB565 frame buffer: the
// brightness lookup (InitBrightnessLookup, editor: 405f60), palettes (CGamePalette::SetPalette,
// 402730), the font colour ramps (InitFontColors, 409710), the RLE blitters (BlitRle4 406a10,
// BlitRle8 406c80 and its blend, bright, shadow and mirrored forms), FillRect16 (407ff0) and
// DrawLine16 (408090). MakeRgb16 and the pixel format: 5 bits red, 6 green, 5 blue.
//
// The editor draws through two globals, the selected surface (g_selDrawBitmap: pixels and pitch)
// and the clip rect (g_clipRect). Here both travel in one object:
//     surface = { pixels, pitch, clipLeft, clipTop, clipRight, clipBottom }

export const BRIGHT_STRIDE = 0x10000;   // g_BrightStride; g_isLowMemory is 0 on any machine the page runs on

// The graphics globals that change at run time.
export const gfx = {
    brightLut: null,     // g_BrightLut: 17 rows of BRIGHT_STRIDE
    halfMask: 0,         // g_HalfMask
    // g_DeltaR/G/B (editor: 49f278): what UpdateTimeOfDay adds to every colour while the time of
    // day is shown.
    deltaR: 0,
    deltaG: 0,
    deltaB: 0,
};

// MakeRgb16
export function makeRgb16(r, g, b) {
    return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)) & 0xffff;
}

// InitBrightnessLookup (editor: 405f60). Row idx of the table darkens a pixel to idx sixteenths:
// row 0 leaves it, row 16 is black.
export function initBrightnessLookup() {
    const lut = new Uint16Array(17 * BRIGHT_STRIDE);
    for (let idx = 0; idx <= 16; idx++) {
        const level = 16 - idx;
        const base = idx * BRIGHT_STRIDE;
        for (let r = 0; r <= 31; r++) {
            const scaledR = Math.min(((r * level) >> 4) << 3, 255);
            for (let g = 0; g <= 63; g++) {
                const scaledG = Math.min(((g * level) >> 4) << 2, 255);
                for (let b = 0; b <= 31; b++) {
                    const scaledB = Math.min(((b * level) >> 4) << 3, 255);
                    lut[base + (r << 11) + (g << 5) + b] =
                        ((scaledR >> 3) << 11) | ((scaledG >> 2) << 5) | (scaledB >> 3);
                }
            }
        }
    }
    gfx.brightLut = lut;
    gfx.halfMask = makeRgb16(0x7f, 0x7f, 0x7f);
}

// Clamp255
function clamp255(v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

// CGamePalette: count rows of 256 RGB565 colours, built from 256 RGBQUAD entries (blue, green,
// red, reserved) by SetPalette.
export class GamePalette {
    constructor() {
        this.count = 0;
        this.colors = null;
    }

    // CGamePalette::Free (editor: 402e00)
    free() {
        this.colors = null;
    }

    // CGamePalette::SetPalette (editor: 402730). use_delta adds g_DeltaR/G/B to the source
    // colours in every mode but 4 and 5. Row k of the table is level count - k; a level scales the
    // colour by lvl / count (mode 2 doubles it: the first row is the colour at twice its
    // brightness, clamped).
    setPalette(rgb, cnt, mode, useDelta) {
        this.count = cnt;
        const colors = new Uint16Array(cnt * 256);
        this.colors = colors;
        const dr = useDelta ? gfx.deltaR : 0;
        const dg = useDelta ? gfx.deltaG : 0;
        const db = useDelta ? gfx.deltaB : 0;

        let dst = 0;
        switch (mode) {
            case 0:
                colors[0] = 0;
                colors.fill(0xffff, 1, 256);
                break;
            case 1:
                for (let i = 0; i < 256; i++) {
                    colors[i] = makeRgb16(clamp255(rgb[i * 4 + 2] + dr), clamp255(rgb[i * 4 + 1] + dg),
                        clamp255(rgb[i * 4] + db));
                }
                break;
            case 2:
                for (let lvl = cnt; lvl > 0; lvl--) {
                    for (let i = 0; i < 256; i++) {
                        colors[dst++] = makeRgb16(
                            clamp255(Math.trunc(((rgb[i * 4 + 2] + dr) * lvl * 2) / cnt)),
                            clamp255(Math.trunc(((rgb[i * 4 + 1] + dg) * lvl * 2) / cnt)),
                            clamp255(Math.trunc(((rgb[i * 4] + db) * lvl * 2) / cnt)));
                    }
                }
                break;
            case 3:
                for (let lvl = cnt; lvl > 0; lvl--) {
                    for (let i = 0; i < 256; i++) {
                        colors[dst++] = makeRgb16(
                            clamp255(Math.trunc(((rgb[i * 4 + 2] + dr) * lvl) / 32)),
                            clamp255(Math.trunc(((rgb[i * 4 + 1] + dg) * lvl) / 32)),
                            clamp255(Math.trunc(((rgb[i * 4] + db) * lvl) / 32)));
                    }
                }
                break;
            case 4:
                for (let lvl = 1; lvl <= 16; lvl++) {
                    for (let i = 0; i < 256; i++) {
                        colors[dst++] = makeRgb16(
                            clamp255(Math.trunc((rgb[i * 4 + 2] * lvl) / 16)),
                            clamp255(Math.trunc((rgb[i * 4 + 1] * lvl) / 16)),
                            clamp255(Math.trunc((rgb[i * 4] * lvl) / 16)));
                    }
                }
                break;
            case 5:
                for (let lvl = cnt; lvl > 0; lvl--) {
                    for (let i = 0; i < 256; i++) {
                        const gray = clamp255(Math.trunc(
                            Math.trunc(((rgb[i * 4 + 2] + rgb[i * 4 + 1] + rgb[i * 4]) * lvl * 2) / 3) / cnt));
                        colors[dst++] = makeRgb16(gray, gray, gray);
                    }
                }
                break;
            default:
                break;
        }
    }
}

// The 13 colour ramps of InitFontColors (editor: 409710): clrsh_<name>[i], i = 0..15.
export const fontColors = {};

export function initFontColors() {
    const ramp = (name, red, green, blue) => {
        const colors = new Uint16Array(16);
        for (let i = 0; i < 16; i++) {
            // The casts to uint8_t truncate the same way as the C division here.
            colors[i] = makeRgb16(red(i) & 0xff, green(i) & 0xff, blue(i) & 0xff);
        }
        fontColors[name] = colors;
    };
    // The divisions are the C integer ones: trunc(a / b) before anything is subtracted.
    const div = (a, b) => Math.trunc(a / b);
    fontColors.Black = new Uint16Array(16).fill(makeRgb16(8, 8, 8));
    ramp('ShockingBlack', (i) => i * 0x11, (i) => i * 0x11, (i) => i * 0x11);
    ramp('TechBlack', (i) => i * 0x0e, (i) => i * 0x0e, (i) => i * 0x0e);
    ramp('DullGold', (i) => div(i * 0xb9, 15), (i) => div(i * 0x9f, 15), (i) => div(i * 0x49, 15));
    ramp('Oxley', (i) => div(i * 0x6b, 15), (i) => div(i * 0x9a, 15), (i) => div(i * 0x78, 15));
    ramp('GoldenFizz', (i) => div(i * 0xff, 15), (i) => div(i * 0xff, 15), (i) => div(i * 0x40, 15));
    ramp('CoralRed', (i) => div(i * 0xff, 15), (i) => div(i * 0x40, 15), (i) => div(i * 0x40, 15));
    ramp('ScreaminGreen', (i) => div(i * 0x40, 15), (i) => div(i * 0xff, 15), (i) => div(i * 0x40, 15));
    ramp('LuxorGold', (i) => div(i * 0xa0, 15), (i) => div(i * 0x78, 15), (i) => div(i * 0x32, 15));
    ramp('Cumin', (i) => div(i * 0x8b, 15), (i) => div(i * 0x41, 15), (i) => div(i * 0x20, 15));
    ramp('CharlieBrown', (i) => div(i * 0x96, 15), (i) => div(i * 0x5a, 15), () => 0);
    ramp('CreteToRed', (i) => 0x8d - div(i * 0x3d, 15), (i) => div(i * 0x7e, 15), (i) => div(i * 0x31, 15));
    ramp('ScreamGreenToRed', (i) => 0xff - div(i * 0xaf, 15), (i) => div(i * 0xfc, 15), (i) => div(i * 0x62, 15));
}

// FillRect16 (editor: 407ff0): [x0, x1) x [y0, y1), clipped.
export function fillRect16(surface, x0, y0, x1, y1, color) {
    if (x0 < surface.clipLeft) {
        x0 = surface.clipLeft;
    }
    if (x1 > surface.clipRight) {
        x1 = surface.clipRight;
    }
    const w = x1 - x0;
    if (w <= 0) {
        return;
    }
    const pixels = surface.pixels;
    let row = y0 * surface.pitch + x0;
    for (let y = y0; y < y1; y++) {
        if (y >= surface.clipTop && y < surface.clipBottom) {
            pixels.fill(color, row, row + w);
        }
        row += surface.pitch;
    }
}

// DrawLine16 (editor: 408090): Bresenham, every plotted point checked against the clip rect.
export function drawLine16(surface, x0, y0, x1, y1, color) {
    const dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    const dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
    const sx = (x0 <= x1) ? 1 : -1;
    const sy = (y0 <= y1) ? 1 : -1;
    const pixels = surface.pixels;
    const pitch = surface.pitch;

    const plot = (x, y) => {
        if (x >= surface.clipLeft && x < surface.clipRight && y >= surface.clipTop && y < surface.clipBottom) {
            pixels[y * pitch + x] = color;
        }
    };

    plot(x0, y0);
    if (dy < dx) {
        let d = dy * 2 - dx;
        const incStraight = dy * 2;
        const incDiag = (dy - dx) * 2;
        while (x0 !== x1) {
            x0 += sx;
            if (d >= 0) {
                y0 += sy;
                d += incDiag;
            } else {
                d += incStraight;
            }
            plot(x0, y0);
        }
    } else {
        let d = dx * 2 - dy;
        const incStraight = dx * 2;
        const incDiag = (dx - dy) * 2;
        while (y0 !== y1) {
            y0 += sy;
            if (d >= 0) {
                x0 += sx;
                d += incDiag;
            } else {
                d += incStraight;
            }
            plot(x0, y0);
        }
    }
}

// DrawRectOutline16 (editor: 408250)
export function drawRectOutline16(surface, x0, y0, x1, y1, color) {
    drawLine16(surface, x0, y0, x1, y0, color);
    drawLine16(surface, x0, y1, x1, y1, color);
    drawLine16(surface, x1, y0, x1, y1, color);
    drawLine16(surface, x0, y0, x0, y1, color);
}

// BlitRle4 (editor: 406a10): the 4-bit glyph blit of the fonts. A literal byte holds two pixels,
// low nibble first; a zero high nibble ends that byte after one pixel. pal is the 16 colour ramp.
export function blitRle4(surface, x, y, w, h, data, pal) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    let curY = y;
    let curX = x;
    let dst = y * pitch + x;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                p += count;
                let adv = count * 2;
                if ((data[p - 1] & 0xf0) === 0) {
                    adv--;
                }
                curX += adv;
                dst += adv;
            } else {
                for (let i = 0; i < count; i++) {
                    const px = data[p++];
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = pal[px & 0x0f];
                    }
                    curX++;
                    dst++;
                    if ((px & 0xf0) === 0) {
                        break;
                    }
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = pal[px >> 4];
                    }
                    curX++;
                    dst++;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            curX += count;
            dst += count;
        }

        if (curX - x >= w) {
            curX = x;
            dst = dst - w + pitch;
            curY++;
            h--;
        }
    }
}

// The command stream of the 8-bit RLE sprites. A command byte is an operation in its top two
// bits and a count in the low six: 0x00 = count literal pixel indices follow, 0x40 = skip count
// lines, anything else = skip count pixels. After every command the position wraps to the next
// line when it has passed the right edge. dst is the pixel's index in the frame buffer; it may
// point outside it for pixels the clip rect excludes, which are never written.
//
// BlitRle8 (editor: 406c80): the sprite's own palette, palBase selecting the row.
export function blitRle8(surface, x, y, w, h, data, pal, palBase) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    let curY = y;
    let curX = x;
    let dst = y * pitch + x;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                p += count;
                dst += count;
                curX += count;
            } else {
                for (let i = 0; i < count; i++) {
                    const idx = data[p++];
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = pal[palBase + idx];
                    }
                    dst++;
                    curX++;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst += count;
            curX += count;
        }

        if (curX - x >= w) {
            curX = x;
            dst = dst - w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8FlipX (editor: 407600): the same sprite drawn right to left.
export function blitRle8FlipX(surface, x, y, w, h, data, pal, palBase) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    let curY = y;
    let curX = x + w - 1;
    let dst = y * pitch + curX;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                p += count;
                dst -= count;
                curX -= count;
            } else {
                for (let i = 0; i < count; i++) {
                    const idx = data[p++];
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = pal[palBase + idx];
                    }
                    dst--;
                    curX--;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst -= count;
            curX -= count;
        }

        if (curX < x) {
            curX = x + w - 1;
            dst = dst + w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8Blend (editor: 406ec0): the sprite's colour and the background each halved.
export function blitRle8Blend(surface, x, y, w, h, data, pal, palBase) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    const halfMask = gfx.halfMask;
    let curY = y;
    let curX = x;
    let dst = y * pitch + x;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                p += count;
                dst += count;
                curX += count;
            } else {
                for (let i = 0; i < count; i++) {
                    const idx = data[p++];
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = (((pal[palBase + idx] >> 1) & halfMask) + ((pixels[dst] >> 1) & halfMask)) & 0xffff;
                    }
                    dst++;
                    curX++;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst += count;
            curX += count;
        }

        if (curX - x >= w) {
            curX = x;
            dst = dst - w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8BlendFlipX (editor: 407860)
export function blitRle8BlendFlipX(surface, x, y, w, h, data, pal, palBase) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    const halfMask = gfx.halfMask;
    let curY = y;
    let curX = x + w - 1;
    let dst = y * pitch + curX;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                p += count;
                dst -= count;
                curX -= count;
            } else {
                for (let i = 0; i < count; i++) {
                    const idx = data[p++];
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = (((pal[palBase + idx] >> 1) & halfMask) + ((pixels[dst] >> 1) & halfMask)) & 0xffff;
                    }
                    dst--;
                    curX--;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst -= count;
            curX -= count;
        }

        if (curX < x) {
            curX = x + w - 1;
            dst = dst + w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8Bright (editor: 4070f0): the sprite's shape darkens the background to blevel
// sixteenths through the brightness lookup; the sprite's own colours are not read.
export function blitRle8Bright(surface, x, y, w, h, data, blevel) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    const lut = gfx.brightLut;
    const lutBase = blevel * BRIGHT_STRIDE;
    let curY = y;
    let curX = x;
    let dst = y * pitch + x;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            p += count;
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                dst += count;
                curX += count;
            } else {
                for (let i = 0; i < count; i++) {
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = lut[lutBase + pixels[dst]];
                    }
                    dst++;
                    curX++;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst += count;
            curX += count;
        }

        if (curX - x >= w) {
            curX = x;
            dst = dst - w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8BrightFlipX (editor: 407ab0)
export function blitRle8BrightFlipX(surface, x, y, w, h, data, blevel) {
    if (x + w <= surface.clipLeft || x >= surface.clipRight || y + h <= surface.clipTop || y >= surface.clipBottom) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    const lut = gfx.brightLut;
    const lutBase = blevel * BRIGHT_STRIDE;
    let curY = y;
    let curX = x + w - 1;
    let dst = y * pitch + curX;
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            p += count;
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                dst -= count;
                curX -= count;
            } else {
                for (let i = 0; i < count; i++) {
                    if (curX >= surface.clipLeft && curX < surface.clipRight) {
                        pixels[dst] = lut[lutBase + pixels[dst]];
                    }
                    dst--;
                    curX--;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            h -= count;
            dst += count * pitch;
        } else {
            dst -= count;
            curX -= count;
        }

        if (curX < x) {
            curX = x + w - 1;
            dst = dst + w + pitch;
            curY++;
            h--;
        }
    }
}

// BlitRle8Shadow (editor: 407310): like BlitRle8Bright, but the sprite shears: every line moves
// tilt / 65536 pixels sideways (its shadow lying on the ground). The shear starts at the
// sprite's bottom line, shift_x being the offset of the last line, so the sprite leans away from
// there line by line.
export function blitRle8Shadow(surface, x, y, w, h, data, blevel, tilt) {
    const lut = gfx.brightLut;
    const lutBase = blevel * BRIGHT_STRIDE;
    let shiftX = Math.trunc((h * tilt) / 65536);
    const absShift = shiftX < 0 ? -shiftX : shiftX;

    if (x - absShift >= surface.clipRight || x + absShift + w <= surface.clipLeft ||
        y >= surface.clipBottom || y + h <= surface.clipTop) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    let curY = y;
    let curX = x;
    let frac = 0;
    let dst = y * pitch + (x + shiftX);
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            p += count;
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                dst += count;
                curX += count;
            } else {
                for (let i = 0; i < count; i++) {
                    const sx = curX + shiftX;
                    if (sx >= surface.clipLeft && sx < surface.clipRight) {
                        pixels[dst] = lut[lutBase + pixels[dst]];
                    }
                    dst++;
                    curX++;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            const sum = frac + count * tilt;
            const delta = sum >> 16;
            frac = sum - (delta << 16);
            shiftX -= delta;
            dst = dst + count * pitch - delta;
            h -= count;
        } else {
            dst += count;
            curX += count;
        }

        if (curX - x >= w) {
            const sum = frac + tilt;
            const delta = sum >> 16;
            frac = sum - (delta << 16);
            shiftX -= delta;
            curX = x;
            dst = dst - w + pitch - delta;
            curY++;
            h--;
        }
    }
}

// BlitRle8ShadowFlipX (editor: 407cf0)
export function blitRle8ShadowFlipX(surface, x, y, w, h, data, blevel, tilt) {
    const lut = gfx.brightLut;
    const lutBase = blevel * BRIGHT_STRIDE;
    let shiftX = Math.trunc((h * tilt) / 65536);
    const absShift = shiftX < 0 ? -shiftX : shiftX;

    if (x - absShift >= surface.clipRight || x + absShift + w <= surface.clipLeft ||
        y >= surface.clipBottom || y + h <= surface.clipTop) {
        return;
    }
    const pixels = surface.pixels;
    const pitch = surface.pitch;
    let curY = y;
    let curX = x + w - 1;
    let frac = 0;
    let dst = y * pitch + (curX + shiftX);
    let p = 0;

    while (h > 0) {
        if (p >= data.length) {
            return;
        }
        const cmd = data[p++];
        const op = cmd & 0xc0;
        const count = cmd & 0x3f;

        if (op === 0x00) {
            p += count;
            if (curY < surface.clipTop || curY >= surface.clipBottom) {
                dst -= count;
                curX -= count;
            } else {
                for (let i = 0; i < count; i++) {
                    const sx = curX + shiftX;
                    if (sx >= surface.clipLeft && sx < surface.clipRight) {
                        pixels[dst] = lut[lutBase + pixels[dst]];
                    }
                    dst--;
                    curX--;
                }
            }
        } else if (op === 0x40) {
            curY += count;
            if (h <= count) {
                return;
            }
            const sum = frac + count * tilt;
            const delta = sum >> 16;
            frac = sum - (delta << 16);
            shiftX -= delta;
            dst = dst + count * pitch - delta;
            h -= count;
        } else {
            dst -= count;
            curX -= count;
        }

        if (curX < x) {
            const sum = frac + tilt;
            const delta = sum >> 16;
            frac = sum - (delta << 16);
            shiftX -= delta;
            curX = x + w - 1;
            dst = dst + w + pitch - delta;
            curY++;
            h--;
        }
    }
}
