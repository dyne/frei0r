/*
 * Copyright (C) 2018 Dan Dennedy <dan@dennedy.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include "frei0r.hpp"
#include "frei0r/math.h"
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define PREMULTIPLY_USE_SSE2 1
#endif

namespace {

struct UnpremultiplyTable
{
    uint32_t values[256];

    UnpremultiplyTable()
    {
        values[0] = values[255] = 65536u;
        for (uint32_t a = 1; a < 255; ++a)
            values[a] = (1u << 24) / a + 1u;
    }
};

static const uint32_t* unpremultiply_table()
{
    // C++11 local static initialization permits concurrent construction.
    static const UnpremultiplyTable table;
    return table.values;
}

class Premultiply : public frei0r::filter
{

public:

    Premultiply(unsigned int width, unsigned int height)
        : m_unpremultiply(0), m_unpremult_inv(unpremultiply_table())
    {
        register_param(m_unpremultiply, "unpremultiply", "Whether to unpremultiply instead");
    }

    ~Premultiply()
    {
    }

    virtual void update(double,
                        uint32_t* out,
                        const uint32_t* in)
    {
        const uint8_t *src = reinterpret_cast<const uint8_t*>(in);
        uint8_t *dst = reinterpret_cast<uint8_t*>(out);
        const unsigned int len = width * height;
        unsigned int i = 0;
        if (!m_unpremultiply) {
            // premultiply
#ifdef PREMULTIPLY_USE_SSE2
            const __m128i zero = _mm_setzero_si128();
            const __m128i rgb_mask = _mm_set1_epi32(0x00ffffff);
            const __m128i alpha_mask = _mm_set1_epi32((int)0xff000000u);
            for (; i + 3 < len; i += 4) {
                const __m128i px = _mm_loadu_si128((const __m128i*)(in + i));
                const __m128i lo = _mm_unpacklo_epi8(px, zero);
                const __m128i hi = _mm_unpackhi_epi8(px, zero);
                const __m128i a_lo = _mm_shufflehi_epi16(_mm_shufflelo_epi16(lo, 0xff), 0xff);
                const __m128i a_hi = _mm_shufflehi_epi16(_mm_shufflelo_epi16(hi, 0xff), 0xff);
                const __m128i p_lo = _mm_srli_epi16(_mm_mullo_epi16(lo, a_lo), 8);
                const __m128i p_hi = _mm_srli_epi16(_mm_mullo_epi16(hi, a_hi), 8);
                const __m128i rgb = _mm_packus_epi16(p_lo, p_hi);
                const __m128i result = _mm_or_si128(_mm_and_si128(rgb, rgb_mask),
                                                   _mm_and_si128(px, alpha_mask));
                _mm_storeu_si128((__m128i*)(out + i), result);
            }
            src += 4*i;
            dst += 4*i;
#endif
            // Stored RGBA bytes, including any tail, have the same order on
            // both endian targets. Save alpha before a possible in-place write.
            for (; i < len; ++i) {
                uint8_t a = src[3];
                dst[0] = (src[0] * a) >> 8;
                dst[1] = (src[1] * a) >> 8;
                dst[2] = (src[2] * a) >> 8;
                dst[3] =  a;
                src += 4;
                dst += 4;
            }
        } else {
            // For a=1..254 and c=0..255 this reciprocal gives exactly
            // floor(c*256/a). Entries 0 and 255 preserve the original color.
            for (; i < len; ++i) {
                const uint8_t a = src[3];
                const uint32_t inv = m_unpremult_inv[a];
                for (unsigned int c = 0; c < 3; ++c) {
                    const uint32_t value = (src[c] * inv) >> 16;
                    dst[c] = value > 255u ? 255u : value;
                }
                dst[3] = a;
                src += 4;
                dst += 4;
            }
        }
    }

private:
    bool m_unpremultiply;
    const uint32_t* m_unpremult_inv;

};

static frei0r::construct<Premultiply> plugin("Premultiply or Unpremultiply",
                "Multiply (or divide) each color component by the pixel's alpha value",
                "Dan Dennedy",
                0, 2,
                F0R_COLOR_MODEL_RGBA8888);

}
