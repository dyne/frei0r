/* alphaatop.cpp
 * Copyright (C) 2005 Jean-Sebastien Senecal (js@drone.ws)
 * This file is a Frei0r plugin.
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

#include "../porter_duff.hpp"

class alphaatop : public frei0r::mixer2
{
public:
  alphaatop(unsigned int width, unsigned int height)
  {
  }

  void update(double time,
              uint32_t* out,
              const uint32_t* in1,
              const uint32_t* in2)
  {
#ifdef FREI0R_MIXER_SSE2
    const uint8_t* src1 = reinterpret_cast<const uint8_t*>(in1);
    const uint8_t* src2 = reinterpret_cast<const uint8_t*>(in2);
#endif
    const uint32_t* recip = reciprocal_table<24>();
    const unsigned int n = size;
    unsigned int i = 0;

#ifdef FREI0R_MIXER_SSE2
    const __m128i zero = _mm_setzero_si128();
    const __m128i alpha_mask = _mm_set1_epi32(static_cast<int>(0xFF000000u));

    for (; i + 4 <= n; i += 4)
    {
      const __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src1 + i * 4));
      const __m128i v2 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src2 + i * 4));

      const __m128i s1_lo = _mm_unpacklo_epi8(v1, zero);
      const __m128i s1_hi = _mm_unpackhi_epi8(v1, zero);
      const __m128i s2_lo = _mm_unpacklo_epi8(v2, zero);
      const __m128i s2_hi = _mm_unpackhi_epi8(v2, zero);

      const __m128i a1_lo = _mm_shufflelo_epi16(
          _mm_shufflehi_epi16(s1_lo, _MM_SHUFFLE(3, 3, 3, 3)),
          _MM_SHUFFLE(3, 3, 3, 3));
      const __m128i a1_hi = _mm_shufflelo_epi16(
          _mm_shufflehi_epi16(s1_hi, _MM_SHUFFLE(3, 3, 3, 3)),
          _MM_SHUFFLE(3, 3, 3, 3));

      const __m128i a2_lo = _mm_shufflelo_epi16(
          _mm_shufflehi_epi16(s2_lo, _MM_SHUFFLE(3, 3, 3, 3)),
          _MM_SHUFFLE(3, 3, 3, 3));
      const __m128i a2_hi = _mm_shufflelo_epi16(
          _mm_shufflehi_epi16(s2_hi, _MM_SHUFFLE(3, 3, 3, 3)),
          _MM_SHUFFLE(3, 3, 3, 3));

      /* Mask m1 to 0 when alpha_src2 == 0 so result is 0 without branches */
      const __m128i nz_lo = _mm_cmpeq_epi16(a2_lo, zero);
      const __m128i nz_hi = _mm_cmpeq_epi16(a2_hi, zero);
      const __m128i m1_lo = _mm_andnot_si128(nz_lo, sse2_int_mult_epu16(s1_lo, a1_lo));
      const __m128i m1_hi = _mm_andnot_si128(nz_hi, sse2_int_mult_epu16(s1_hi, a1_hi));

      const __m128i m2_lo = sse2_int_mult_epu16(s2_lo, a2_lo);
      const __m128i m2_hi = sse2_int_mult_epu16(s2_hi, a2_hi);

      const uint32_t wr0 = static_cast<uint32_t>(0xffu ^ src1[(i + 0) * 4 + 3]) * recip[src2[(i + 0) * 4 + 3]];
      const uint32_t wr1 = static_cast<uint32_t>(0xffu ^ src1[(i + 1) * 4 + 3]) * recip[src2[(i + 1) * 4 + 3]];
      const uint32_t wr2 = static_cast<uint32_t>(0xffu ^ src1[(i + 2) * 4 + 3]) * recip[src2[(i + 2) * 4 + 3]];
      const uint32_t wr3 = static_cast<uint32_t>(0xffu ^ src1[(i + 3) * 4 + 3]) * recip[src2[(i + 3) * 4 + 3]];

      const __m128i q0 = sse2_scale_pixel<24>(_mm_unpacklo_epi16(m2_lo, zero), wr0);
      const __m128i q1 = sse2_scale_pixel<24>(_mm_unpackhi_epi16(m2_lo, zero), wr1);
      const __m128i q2 = sse2_scale_pixel<24>(_mm_unpacklo_epi16(m2_hi, zero), wr2);
      const __m128i q3 = sse2_scale_pixel<24>(_mm_unpackhi_epi16(m2_hi, zero), wr3);

      const __m128i sum_lo = _mm_add_epi16(m1_lo, _mm_packs_epi32(q0, q1));
      const __m128i sum_hi = _mm_add_epi16(m1_hi, _mm_packs_epi32(q2, q3));
      const __m128i rgb = _mm_packus_epi16(sum_lo, sum_hi);
      const __m128i res = _mm_or_si128(_mm_andnot_si128(alpha_mask, rgb),
                                       _mm_and_si128(alpha_mask, v2));
      _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), res);
    }
#endif

    for (; i < n; ++i) {
      const auto* src1 = reinterpret_cast<const uint8_t*>(in1 + i);
      const auto* src2 = reinterpret_cast<const uint8_t*>(in2 + i);
      auto* dst = reinterpret_cast<uint8_t*>(out + i);
      const unsigned int a = src1[3], b = src2[3];
      const uint64_t scale = static_cast<uint64_t>(255 - a) * recip[b];
      unsigned int t;
      for (int k = 0; k < 3; ++k) {
        const unsigned int foreground = b ? INT_MULT(src1[k], a, t) : 0;
        const unsigned int background = INT_MULT(src2[k], b, t);
        dst[k] = std::min<uint64_t>(foreground + ((background * scale) >> 24), 255);
      }
      dst[3] = b;
    }
  }

};


static frei0r::construct<alphaatop> plugin("alphaatop",
                                    "the alpha ATOP operation",
                                    "Jean-Sebastien Senecal",
                                    0,2,
                                    F0R_COLOR_MODEL_RGBA8888);
