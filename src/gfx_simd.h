#pragma once

#include <cstdint>
#include <emmintrin.h>

namespace gfx_simd {

// RGB565 -> 32-bit RGBA8888 (bytes: R, G, B, 0xFF; GL_RGBA + GL_UNSIGNED_BYTE).
// Bit-exact match for:
//   r8 = (r5 << 3) | (r5 >> 2), g8 = (g6 << 2) | (g6 >> 4), b8 = (b5 << 3) | (b5 >> 2)
//   out = 0xFF000000u | (b8 << 16) | (g8 << 8) | r8
inline void ConvertRgb565ToRgba32Row(const uint16_t* src, uint32_t* dst, int32_t count) {
    const __m128i mask_1f = _mm_set1_epi16(0x001F);
    const __m128i mask_3f = _mm_set1_epi16(0x003F);
    const __m128i alpha_hi = _mm_set1_epi16(static_cast<int16_t>(0xFF00));

    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));

        const __m128i r5 = _mm_srli_epi16(p, 11);
        const __m128i r8 = _mm_or_si128(_mm_slli_epi16(r5, 3), _mm_srli_epi16(r5, 2));

        const __m128i g6 = _mm_and_si128(_mm_srli_epi16(p, 5), mask_3f);
        const __m128i g8 = _mm_or_si128(_mm_slli_epi16(g6, 2), _mm_srli_epi16(g6, 4));

        const __m128i b5 = _mm_and_si128(p, mask_1f);
        const __m128i b8 = _mm_or_si128(_mm_slli_epi16(b5, 3), _mm_srli_epi16(b5, 2));

        const __m128i rg = _mm_or_si128(r8, _mm_slli_epi16(g8, 8));
        const __m128i ba = _mm_or_si128(b8, alpha_hi);

        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_unpacklo_epi16(rg, ba));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i + 4), _mm_unpackhi_epi16(rg, ba));
    }

    for (; i < count; ++i) {
        const uint32_t c = src[i];
        const uint32_t r5 = (c >> 11) & 0x1Fu;
        const uint32_t g6 = (c >> 5) & 0x3Fu;
        const uint32_t b5 = c & 0x1Fu;
        const uint32_t r8 = (r5 << 3) | (r5 >> 2);
        const uint32_t g8 = (g6 << 2) | (g6 >> 4);
        const uint32_t b8 = (b5 << 3) | (b5 >> 2);
        dst[i] = 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
    }
}

// RGB565 -> 32-bit BGRX8888 (bytes: B, G, R, 0x00; BI_RGB 32-bit DIB / DDraw).
// Bit-exact match for:
//   out = (r8 << 16) | (g8 << 8) | b8
inline void ConvertRgb565ToBgrx32Row(const uint16_t* src, uint32_t* dst, int32_t count) {
    const __m128i mask_1f = _mm_set1_epi16(0x001F);
    const __m128i mask_3f = _mm_set1_epi16(0x003F);

    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));

        const __m128i r5 = _mm_srli_epi16(p, 11);
        const __m128i r8 = _mm_or_si128(_mm_slli_epi16(r5, 3), _mm_srli_epi16(r5, 2));

        const __m128i g6 = _mm_and_si128(_mm_srli_epi16(p, 5), mask_3f);
        const __m128i g8 = _mm_or_si128(_mm_slli_epi16(g6, 2), _mm_srli_epi16(g6, 4));

        const __m128i b5 = _mm_and_si128(p, mask_1f);
        const __m128i b8 = _mm_or_si128(_mm_slli_epi16(b5, 3), _mm_srli_epi16(b5, 2));

        const __m128i bg = _mm_or_si128(b8, _mm_slli_epi16(g8, 8));

        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_unpacklo_epi16(bg, r8));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i + 4), _mm_unpackhi_epi16(bg, r8));
    }

    for (; i < count; ++i) {
        const uint32_t c = src[i];
        const uint32_t r5 = (c >> 11) & 0x1Fu;
        const uint32_t g6 = (c >> 5) & 0x3Fu;
        const uint32_t b5 = c & 0x1Fu;
        const uint32_t r8 = (r5 << 3) | (r5 >> 2);
        const uint32_t g8 = (g6 << 2) | (g6 >> 4);
        const uint32_t b8 = (b5 << 3) | (b5 >> 2);
        dst[i] = (r8 << 16) | (g8 << 8) | b8;
    }
}

inline void ConvertRgb565ToBgrx32Rect(const uint16_t* src,
                                      int32_t src_stride_px,
                                      uint8_t* dst,
                                      int32_t dst_pitch_bytes,
                                      int32_t width,
                                      int32_t height) {
    for (int32_t y = 0; y < height; ++y) {
        ConvertRgb565ToBgrx32Row(src, reinterpret_cast<uint32_t*>(dst), width);
        src += src_stride_px;
        dst += dst_pitch_bytes;
    }
}

// RGB565 brightness darkening: replaces 2.2 MB g_brightnessLookup.
// br = 16 - level (range 0..16; br == 16 is identity, br == 0 is black).
// Bit-exact match for CalculateBrightness():
//   r_out = (r5 * br) >> 4, g_out = (g6 * br) >> 4, b_out = (b5 * br) >> 4
inline uint16_t DarkenRgb565Scalar(uint16_t px, uint32_t br) {
    const uint32_t rb = (((px & 0xF81Fu) * br) >> 4) & 0xF81Fu;
    const uint32_t g = (((px & 0x07E0u) * br) >> 4) & 0x07E0u;
    return static_cast<uint16_t>(rb | g);
}

inline __m128i DarkenRgb565Vec(__m128i p, __m128i vbr) {
    const __m128i mask_0f80 = _mm_set1_epi16(0x0F80);
    const __m128i mask_007e = _mm_set1_epi16(0x007E);
    const __m128i mask_f800 = _mm_set1_epi16(static_cast<int16_t>(0xF800));
    const __m128i mask_07e0 = _mm_set1_epi16(0x07E0);
    const __m128i mask_001f = _mm_set1_epi16(0x001F);

    const __m128i p_sr4 = _mm_srli_epi16(p, 4);
    const __m128i r_out = _mm_and_si128(_mm_mullo_epi16(_mm_and_si128(p_sr4, mask_0f80), vbr), mask_f800);
    const __m128i g_out = _mm_and_si128(_mm_mullo_epi16(_mm_and_si128(p_sr4, mask_007e), vbr), mask_07e0);
    const __m128i b_out = _mm_srli_epi16(_mm_mullo_epi16(_mm_and_si128(p, mask_001f), vbr), 4);
    return _mm_or_si128(_mm_or_si128(r_out, g_out), b_out);
}

inline void DarkenRgb565Span(uint16_t* dst, int32_t count, int32_t level) {
    if (level <= 0 || count <= 0) {
        return;
    }
    if (level >= 16) {
        const __m128i zero = _mm_setzero_si128();
        int32_t i = 0;
        for (; i + 8 <= count; i += 8) {
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), zero);
        }
        for (; i < count; ++i) {
            dst[i] = 0;
        }
        return;
    }
    if (level == 8) {
        const __m128i mask = _mm_set1_epi16(0x7BEF);
        int32_t i = 0;
        for (; i + 8 <= count; i += 8) {
            __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
            v = _mm_and_si128(_mm_srli_epi16(v, 1), mask);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), v);
        }
        for (; i < count; ++i) {
            dst[i] = (dst[i] >> 1) & 0x7BEFu;
        }
        return;
    }

    const uint32_t br = static_cast<uint32_t>(16 - level);
    const __m128i vbr = _mm_set1_epi16(static_cast<int16_t>(br));
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), DarkenRgb565Vec(p, vbr));
    }
    for (; i < count; ++i) {
        dst[i] = DarkenRgb565Scalar(dst[i], br);
    }
}

inline void DarkenAddRgb565Span(uint16_t* dst, int32_t count, int32_t level, uint16_t add) {
    if (count <= 0) {
        return;
    }
    const uint32_t br = (level <= 0) ? 16u : (level >= 16 ? 0u : static_cast<uint32_t>(16 - level));
    const __m128i vbr = _mm_set1_epi16(static_cast<int16_t>(br));
    const __m128i vadd = _mm_set1_epi16(static_cast<int16_t>(add));

    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        const __m128i out = _mm_add_epi16(DarkenRgb565Vec(p, vbr), vadd);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), out);
    }
    for (; i < count; ++i) {
        dst[i] = DarkenRgb565Scalar(dst[i], br) + add;
    }
}

// Fog-of-war halving: *p = (*p >> 1) & mask (mask = g_ColorAddMask = 0x7BEF).
inline void HalveRgb565Span(uint16_t* dst, int32_t count, uint16_t mask) {
    const __m128i vmask = _mm_set1_epi16(static_cast<int16_t>(mask));
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        v = _mm_and_si128(_mm_srli_epi16(v, 1), vmask);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), v);
    }
    for (; i < count; ++i) {
        dst[i] = (dst[i] >> 1) & mask;
    }
}

// Contiguous 16-bit blits / fills.
inline void Blit16MaskedSpan(uint16_t* dst, const uint16_t* src, int32_t count) {
    const __m128i zero = _mm_setzero_si128();
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        const __m128i d = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        const __m128i is_zero = _mm_cmpeq_epi16(s, zero);
        // Where s == 0, keep d; where s != 0, is_zero == 0 so s | 0 == s.
        const __m128i out = _mm_or_si128(s, _mm_and_si128(is_zero, d));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), out);
    }
    for (; i < count; ++i) {
        if (src[i] != 0) {
            dst[i] = src[i];
        }
    }
}

inline void Add16Span(uint16_t* dst, const uint16_t* src, int32_t count) {
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        const __m128i d = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_add_epi16(d, s));
    }
    for (; i < count; ++i) {
        dst[i] += src[i];
    }
}

inline void Add16ConstSpan(uint16_t* dst, int32_t count, uint16_t clr) {
    const __m128i vclr = _mm_set1_epi16(static_cast<int16_t>(clr));
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const __m128i d = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_add_epi16(d, vclr));
    }
    for (; i < count; ++i) {
        dst[i] += clr;
    }
}

inline void Fill16Span(uint16_t* dst, int32_t count, uint16_t clr) {
    const __m128i vclr = _mm_set1_epi16(static_cast<int16_t>(clr));
    int32_t i = 0;
    for (; i + 8 <= count; i += 8) {
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), vclr);
    }
    for (; i < count; ++i) {
        dst[i] = clr;
    }
}

// Vertical 32-bit bilinear row blend for DirectDrawPresenter::PresentScaled.
// wy in 1..255, inv_wy = 256 - wy. Bit-exact per-channel (c0*inv + c1*w) >> 8.
inline void BlendRowBilinear32(const uint32_t* row0,
                               const uint32_t* row1,
                               uint32_t* dst,
                               int32_t count,
                               uint32_t wy) {
    const uint32_t inv_wy = 256u - wy;
    const __m128i zero = _mm_setzero_si128();
    const __m128i v_wy = _mm_set1_epi16(static_cast<int16_t>(wy));
    const __m128i v_inv = _mm_set1_epi16(static_cast<int16_t>(inv_wy));

    int32_t i = 0;
    for (; i + 4 <= count; i += 4) {
        const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row0 + i));
        const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row1 + i));

        const __m128i a_lo = _mm_unpacklo_epi8(a, zero);
        const __m128i b_lo = _mm_unpacklo_epi8(b, zero);
        const __m128i a_hi = _mm_unpackhi_epi8(a, zero);
        const __m128i b_hi = _mm_unpackhi_epi8(b, zero);

        const __m128i out_lo = _mm_srli_epi16(
            _mm_add_epi16(_mm_mullo_epi16(a_lo, v_inv), _mm_mullo_epi16(b_lo, v_wy)), 8);
        const __m128i out_hi = _mm_srli_epi16(
            _mm_add_epi16(_mm_mullo_epi16(a_hi, v_inv), _mm_mullo_epi16(b_hi, v_wy)), 8);

        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_packus_epi16(out_lo, out_hi));
    }

    for (; i < count; ++i) {
        const uint32_t r0 = row0[i];
        const uint32_t r1 = row1[i];
        const uint32_t rb = (((r0 & 0x00FF00FFu) * inv_wy + (r1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
        const uint32_t g = (((r0 & 0x0000FF00u) * inv_wy + (r1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
        dst[i] = rb | g;
    }
}

} // namespace gfx_simd
