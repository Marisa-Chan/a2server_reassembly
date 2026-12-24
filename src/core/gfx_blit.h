#pragma once

#include <algorithm>
#include <cstdlib>
#include <cstdint>

namespace gfx_blit {

struct Surface {
    void* pixels = nullptr;
    int32_t pitch = 0;
};

struct Clip {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
};

// Clips a rectangular blit from (sx0, sy0, w, h) in a (sw, sh) source to (dx, dy)
// against `clip`. Returns false if the resulting rectangle is empty.
inline bool ClipRect(int32_t& dx,
                     int32_t& dy,
                     int32_t& sx0,
                     int32_t& sy0,
                     int32_t& w,
                     int32_t& h,
                     const Clip& clip,
                     int32_t sw,
                     int32_t sh,
                     bool clamp_src) {
    if (clamp_src) {
        if (sw <= 0 || sh <= 0) {
            return false;
        }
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
    }

    if (dx < clip.left) {
        w -= clip.left - dx;
        sx0 += clip.left - dx;
        dx = clip.left;
    }
    if (dy < clip.top) {
        h -= clip.top - dy;
        sy0 += clip.top - dy;
        dy = clip.top;
    }
    if (dx + w >= clip.right) {
        w = clip.right - dx;
    }
    if (dy + h >= clip.bottom) {
        h = clip.bottom - dy;
    }

    if (clamp_src) {
        if (sx0 >= sw || sy0 >= sh) {
            return false;
        }
        if (sx0 + w > sw) {
            w = sw - sx0;
        }
        if (sy0 + h > sh) {
            h = sh - sy0;
        }
    }

    return w > 0 && h > 0;
}

// Generic RLE8 pixel blitter supporting normal & FlipX with both clipped and fast unclipped paths.
// `draw_pixel(uint16_t* dst, uint8_t idx)` is invoked per visible pixel.
template <bool kFlipX, typename PixelFn>
inline void BlitRle8Pixels(const Surface& surf,
                           const Clip& clip,
                           int32_t x,
                           int32_t y,
                           int32_t w,
                           int32_t h,
                           const uint8_t* src,
                           PixelFn&& draw_pixel) {
    if (x + w <= clip.left || x >= clip.right || y + h <= clip.top || y >= clip.bottom) {
        return;
    }

    constexpr int32_t kStep = kFlipX ? -1 : 1;
    const int32_t start_x = kFlipX ? (x + w - 1) : x;
    const int32_t row_step_bytes = (kFlipX ? (w * 2) : (-w * 2)) + surf.pitch;
    uint16_t* dst = reinterpret_cast<uint16_t*>(
        static_cast<uint8_t*>(surf.pixels) + start_x * 2 + y * surf.pitch);

    const bool clipped =
        (x < clip.left || x + w > clip.right || y < clip.top || y + h > clip.bottom);

    if (clipped) {
        int32_t yy = y;
        int32_t xx = start_x;
        while (h > 0) {
            while (kFlipX ? (xx >= x) : (xx - x < w)) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    if (yy < clip.top || yy >= clip.bottom) {
                        src += count;
                        dst += count * kStep;
                        xx += count * kStep;
                    } else {
                        while (count > 0) {
                            if (xx >= clip.left && xx < clip.right) {
                                draw_pixel(dst, *src);
                            }
                            ++src;
                            dst += kStep;
                            xx += kStep;
                            --count;
                        }
                    }
                } else if (op == 0x40u) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count * kStep;
                }
            }
            xx = start_x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            ++yy;
            --h;
        }
    } else {
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    xx += count;
                    while (count > 0) {
                        draw_pixel(dst, *src);
                        ++src;
                        dst += kStep;
                        --count;
                    }
                } else if (op == 0x40u) {
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count;
                }
            }
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            --h;
        }
    }
}

// Generic RLE8 destination-span blitter (shadow/brightness masks that skip pixel payload bytes
// and operate on contiguous left-to-right spans of `dst`).
// `draw_span(uint16_t* dst_left, int32_t count)` operates on `count` contiguous pixels starting at `dst_left`.
template <bool kFlipX, typename SpanFn>
inline void BlitRle8Span(const Surface& surf,
                         const Clip& clip,
                         int32_t x,
                         int32_t y,
                         int32_t w,
                         int32_t h,
                         const uint8_t* src,
                         SpanFn&& draw_span) {
    if (x + w <= clip.left || x >= clip.right || y + h <= clip.top || y >= clip.bottom) {
        return;
    }

    constexpr int32_t kStep = kFlipX ? -1 : 1;
    const int32_t start_x = kFlipX ? (x + w - 1) : x;
    const int32_t row_step_bytes = (kFlipX ? (w * 2) : (-w * 2)) + surf.pitch;
    uint16_t* dst = reinterpret_cast<uint16_t*>(
        static_cast<uint8_t*>(surf.pixels) + start_x * 2 + y * surf.pitch);

    const bool clipped =
        (x < clip.left || x + w > clip.right || y < clip.top || y + h > clip.bottom);

    if (clipped) {
        int32_t yy = y;
        int32_t xx = start_x;
        while (h > 0) {
            while (kFlipX ? (xx >= x) : (xx - x < w)) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                const int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    src += count;
                    if (yy >= clip.top && yy < clip.bottom) {
                        const int32_t span_l = kFlipX ? (xx - count + 1) : xx;
                        const int32_t span_r = span_l + count;
                        const int32_t c0 = (std::max)(span_l, clip.left);
                        const int32_t c1 = (std::min)(span_r, clip.right);
                        if (c0 < c1) {
                            uint16_t* left_ptr = kFlipX ? (dst - count + 1) : dst;
                            draw_span(left_ptr + (c0 - span_l), c1 - c0);
                        }
                    }
                    dst += count * kStep;
                    xx += count * kStep;
                } else if (op == 0x40u) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count * kStep;
                }
            }
            xx = start_x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            ++yy;
            --h;
        }
    } else {
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                const int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    xx += count;
                    src += count;
                    uint16_t* left_ptr = kFlipX ? (dst - count + 1) : dst;
                    draw_span(left_ptr, count);
                    dst += count * kStep;
                } else if (op == 0x40u) {
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count;
                }
            }
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            --h;
        }
    }
}

// Generic RLE8 sheared shadow blitter (tilt in 16.16 fixed point per scanline).
template <bool kFlipX, typename SpanFn>
inline void BlitRle8TiltSpan(const Surface& surf,
                             const Clip& clip,
                             int32_t x,
                             int32_t y,
                             int32_t w,
                             int32_t h,
                             const uint8_t* src,
                             int32_t tilt,
                             SpanFn&& draw_span) {
    int32_t off = (tilt * h) / 65536;
    const int32_t aoff = std::abs(off);
    if (x + w + aoff <= clip.left || x - aoff >= clip.right ||
        y + h <= clip.top || y >= clip.bottom) {
        return;
    }

    constexpr int32_t kStep = kFlipX ? -1 : 1;
    const int32_t start_x = kFlipX ? (x + w - 1) : x;
    const int32_t row_base_bytes = (kFlipX ? (w * 2) : (-w * 2)) + surf.pitch;
    uint16_t* dst = reinterpret_cast<uint16_t*>(
        static_cast<uint8_t*>(surf.pixels) + (off + start_x) * 2 + y * surf.pitch);
    int32_t frac = 0;

    const bool clipped =
        (x - aoff < clip.left || x + w + aoff > clip.right || y < clip.top || y + h > clip.bottom);

    if (clipped) {
        int32_t yy = y;
        int32_t xx = start_x;
        while (h > 0) {
            while (kFlipX ? (xx >= x) : (xx - x < w)) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                const int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    src += count;
                    if (yy >= clip.top && yy < clip.bottom) {
                        const int32_t span_l = kFlipX ? (xx + off - count + 1) : (xx + off);
                        const int32_t span_r = span_l + count;
                        const int32_t c0 = (std::max)(span_l, clip.left);
                        const int32_t c1 = (std::min)(span_r, clip.right);
                        if (c0 < c1) {
                            uint16_t* left_ptr = kFlipX ? (dst - count + 1) : dst;
                            draw_span(left_ptr + (c0 - span_l), c1 - c0);
                        }
                    }
                    dst += count * kStep;
                    xx += count * kStep;
                } else if (op == 0x40u) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }
                    int32_t sum = frac + count * tilt;
                    int32_t delta = sum >> 16;
                    frac = sum - (delta << 16);
                    off -= delta;
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch - delta * 2);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count * kStep;
                }
            }
            int32_t sum = frac + tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            off -= delta;
            xx = start_x;
            dst = reinterpret_cast<uint16_t*>(
                reinterpret_cast<uint8_t*>(dst) + row_base_bytes - delta * 2);
            ++yy;
            --h;
        }
    } else {
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                const int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    xx += count;
                    src += count;
                    uint16_t* left_ptr = kFlipX ? (dst - count + 1) : dst;
                    draw_span(left_ptr, count);
                    dst += count * kStep;
                } else if (op == 0x40u) {
                    if (h <= count) {
                        return;
                    }
                    int32_t sum = frac + count * tilt;
                    int32_t delta = sum >> 16;
                    frac = sum - (delta << 16);
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch - delta * 2);
                    h -= count;
                } else {
                    dst += count * kStep;
                    xx += count;
                }
            }
            int32_t sum = frac + tilt;
            int32_t delta = sum >> 16;
            frac = sum - (delta << 16);
            dst = reinterpret_cast<uint16_t*>(
                reinterpret_cast<uint8_t*>(dst) + row_base_bytes - delta * 2);
            --h;
        }
    }
}

// Generic RLE16 (CA16 alpha-sprite) blitter supporting normal & FlipX.
template <bool kFlipX, typename PixelFn>
inline void BlitRle16(const Surface& surf,
                      const Clip& clip,
                      int32_t x,
                      int32_t y,
                      int32_t w,
                      int32_t h,
                      const uint16_t* src,
                      PixelFn&& draw_pixel) {
    if (x + w <= clip.left || x >= clip.right || y + h <= clip.top || y >= clip.bottom) {
        return;
    }

    constexpr int32_t kStep = kFlipX ? -1 : 1;
    const int32_t start_x = kFlipX ? (x + w - 1) : x;
    const int32_t row_step_bytes = (kFlipX ? (w * 2) : (-w * 2)) + surf.pitch;
    uint16_t* dst = reinterpret_cast<uint16_t*>(
        static_cast<uint8_t*>(surf.pixels) + start_x * 2 + y * surf.pitch);

    const bool clipped =
        (x < clip.left || x + w > clip.right || y < clip.top || y + h > clip.bottom);

    if (clipped) {
        int32_t yy = y;
        int32_t xx = start_x;
        while (h > 0) {
            while (kFlipX ? (xx >= x) : (xx - x < w)) {
                const uint16_t cmd = *src++;
                const int32_t count = cmd & 0x3FFFu;
                if ((cmd & 0x4000u) != 0) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else if ((cmd & 0x8000u) != 0) {
                    dst += count * kStep;
                    xx += count * kStep;
                } else {
                    if (yy < clip.top || yy >= clip.bottom) {
                        src += count;
                        dst += count * kStep;
                        xx += count * kStep;
                    } else {
                        for (int32_t i = 0; i < count; ++i) {
                            const uint16_t px = *src++;
                            if (xx >= clip.left && xx < clip.right) {
                                draw_pixel(dst, px);
                            }
                            dst += kStep;
                            xx += kStep;
                        }
                    }
                }
            }
            xx = start_x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            ++yy;
            --h;
        }
    } else {
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const uint16_t cmd = *src++;
                const int32_t count = cmd & 0x3FFFu;
                if ((cmd & 0x4000u) != 0) {
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else if ((cmd & 0x8000u) != 0) {
                    dst += count * kStep;
                    xx += count;
                } else {
                    xx += count;
                    for (int32_t i = 0; i < count; ++i) {
                        draw_pixel(dst, *src++);
                        dst += kStep;
                    }
                }
            }
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            --h;
        }
    }
}

// Generic RLE4 (16-color sprite/font) blitter.
inline void BlitRle4(const Surface& surf,
                     const Clip& clip,
                     int32_t x,
                     int32_t y,
                     int32_t w,
                     int32_t h,
                     const uint8_t* src,
                     const uint16_t* pal) {
    if (x + w <= clip.left || x >= clip.right || y + h <= clip.top || y >= clip.bottom) {
        return;
    }

    const int32_t row_step_bytes = -w * 2 + surf.pitch;
    uint16_t* dst = reinterpret_cast<uint16_t*>(
        static_cast<uint8_t*>(surf.pixels) + x * 2 + y * surf.pitch);

    const bool clipped =
        (x < clip.left || x + w > clip.right || y < clip.top || y + h > clip.bottom);

    if (clipped) {
        int32_t yy = y;
        int32_t xx = x;
        while (h > 0) {
            while (xx - x < w) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    if (yy < clip.top || yy >= clip.bottom) {
                        src += count;
                        int32_t adv = count * 2;
                        if (count > 0 && (src[-1] & 0xF0u) == 0) {
                            --adv;
                        }
                        dst += adv;
                        xx += adv;
                    } else {
                        while (count > 0) {
                            uint8_t bb = *src++;
                            if (xx >= clip.left && xx < clip.right) {
                                *dst = pal[bb & 0x0Fu];
                            }
                            ++dst;
                            ++xx;
                            bb >>= 4;
                            if (bb == 0) {
                                break;
                            }
                            if (xx >= clip.left && xx < clip.right) {
                                *dst = pal[bb];
                            }
                            ++dst;
                            ++xx;
                            --count;
                        }
                    }
                } else if (op == 0x40u) {
                    yy += count;
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            xx = x;
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            ++yy;
            --h;
        }
    } else {
        while (h > 0) {
            int32_t xx = 0;
            while (xx < w) {
                const uint8_t cmd = *src++;
                const uint8_t op = cmd & 0xC0u;
                int32_t count = cmd & 0x3Fu;
                if (op == 0x00u) {
                    while (count > 0) {
                        uint8_t bb = *src++;
                        *dst++ = pal[bb & 0x0Fu];
                        ++xx;
                        bb >>= 4;
                        if (bb == 0) {
                            break;
                        }
                        *dst++ = pal[bb];
                        ++xx;
                        --count;
                    }
                } else if (op == 0x40u) {
                    if (h <= count) {
                        return;
                    }
                    dst = reinterpret_cast<uint16_t*>(
                        reinterpret_cast<uint8_t*>(dst) + count * surf.pitch);
                    h -= count;
                } else {
                    dst += count;
                    xx += count;
                }
            }
            dst = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(dst) + row_step_bytes);
            --h;
        }
    }
}

} // namespace gfx_blit
