/* alphaxor.cpp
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

class alphaxor : public frei0r::mixer2
{
public:
  alphaxor(unsigned int width, unsigned int height)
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
    const uint32_t* recip = reciprocal_table<26>();
    const unsigned int n = size;
    unsigned int i = 0;

#ifdef FREI0R_MIXER_SSE2
    const __m128i zero = _mm_setzero_si128();
    const __m128i c255 = _mm_set1_epi16(255);
    const __m128i alpha_mask = _mm_set1_epi32(static_cast<int>(0xFF000000u));

    for (; i + 4 <= n; i += 4)
    {
      const uint8_t* p1 = src1 + i * 4;
      const uint8_t* p2 = src2 + i * 4;

      /* Compute alpha_dst and recip lookups on GPRs in parallel with SSE2 */
      uint32_t t1, t2;
      const uint32_t a1_0 = p1[3],  a2_0 = p2[3];
      const uint32_t a1_1 = p1[7],  a2_1 = p2[7];
      const uint32_t a1_2 = p1[11], a2_2 = p2[11];
      const uint32_t a1_3 = p1[15], a2_3 = p2[15];

      const uint32_t ad0 = (INT_MULT(a1_0, 0xffu ^ a2_0, t1) + INT_MULT(a2_0, 0xffu ^ a1_0, t2)) & 0xFFu;
      const uint32_t ad1 = (INT_MULT(a1_1, 0xffu ^ a2_1, t1) + INT_MULT(a2_1, 0xffu ^ a1_1, t2)) & 0xFFu;
      const uint32_t ad2 = (INT_MULT(a1_2, 0xffu ^ a2_2, t1) + INT_MULT(a2_2, 0xffu ^ a1_2, t2)) & 0xFFu;
      const uint32_t ad3 = (INT_MULT(a1_3, 0xffu ^ a2_3, t1) + INT_MULT(a2_3, 0xffu ^ a1_3, t2)) & 0xFFu;

      const uint32_t r0 = recip[ad0];
      const uint32_t r1 = recip[ad1];
      const uint32_t r2 = recip[ad2];
      const uint32_t r3 = recip[ad3];

      const __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p1));
      const __m128i v2 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p2));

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

      const __m128i w1_lo = _mm_sub_epi16(c255, a2_lo);
      const __m128i w1_hi = _mm_sub_epi16(c255, a2_hi);
      const __m128i w2_lo = _mm_sub_epi16(c255, a1_lo);
      const __m128i w2_hi = _mm_sub_epi16(c255, a1_hi);

      const __m128i m1_lo = sse2_int_mult_epu16(s1_lo, a1_lo);
      const __m128i m1_hi = sse2_int_mult_epu16(s1_hi, a1_hi);
      const __m128i m2_lo = sse2_int_mult_epu16(s2_lo, a2_lo);
      const __m128i m2_hi = sse2_int_mult_epu16(s2_hi, a2_hi);

      const __m128i pw1_lo = _mm_mullo_epi16(m1_lo, w1_lo);
      const __m128i pw1_hi = _mm_mullo_epi16(m1_hi, w1_hi);
      const __m128i pw2_lo = _mm_mullo_epi16(m2_lo, w2_lo);
      const __m128i pw2_hi = _mm_mullo_epi16(m2_hi, w2_hi);

      const __m128i n0 = _mm_add_epi32(_mm_unpacklo_epi16(pw1_lo, zero), _mm_unpacklo_epi16(pw2_lo, zero));
      const __m128i n1 = _mm_add_epi32(_mm_unpackhi_epi16(pw1_lo, zero), _mm_unpackhi_epi16(pw2_lo, zero));
      const __m128i n2 = _mm_add_epi32(_mm_unpacklo_epi16(pw1_hi, zero), _mm_unpacklo_epi16(pw2_hi, zero));
      const __m128i n3 = _mm_add_epi32(_mm_unpackhi_epi16(pw1_hi, zero), _mm_unpackhi_epi16(pw2_hi, zero));

      const __m128i q0 = sse2_scale_pixel<26>(n0, r0);
      const __m128i q1 = sse2_scale_pixel<26>(n1, r1);
      const __m128i q2 = sse2_scale_pixel<26>(n2, r2);
      const __m128i q3 = sse2_scale_pixel<26>(n3, r3);

      const __m128i rgb = _mm_packus_epi16(_mm_packs_epi32(q0, q1), _mm_packs_epi32(q2, q3));
      const __m128i ad_vec = _mm_set_epi32(
          static_cast<int>(ad3 << 24), static_cast<int>(ad2 << 24),
          static_cast<int>(ad1 << 24), static_cast<int>(ad0 << 24));
      const __m128i res = _mm_or_si128(_mm_andnot_si128(alpha_mask, rgb), ad_vec);
      _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), res);
    }
#endif

    for (; i < n; ++i) {
      const auto* src1 = reinterpret_cast<const uint8_t*>(in1 + i);
      const auto* src2 = reinterpret_cast<const uint8_t*>(in2 + i);
      auto* dst = reinterpret_cast<uint8_t*>(out + i);
      const unsigned int a = src1[3], b = src2[3];
      unsigned int t1, t2;
      const uint8_t alpha = INT_MULT(a, 255 - b, t1) + INT_MULT(b, 255 - a, t2);
      const uint64_t scale = recip[alpha];
      for (int k = 0; k < 3; ++k) {
        const unsigned int sum = INT_MULT(src1[k], a, t1) * (255 - b)
                               + INT_MULT(src2[k], b, t2) * (255 - a);
        dst[k] = std::min<uint64_t>((sum * scale) >> 26, 255);
      }
      dst[3] = alpha;
    }
  }
  
};


static frei0r::construct<alphaxor> plugin("alphaxor",
                                   "the alpha XOR operation",
                                   "Jean-Sebastien Senecal",
                                   0,2,
                                   F0R_COLOR_MODEL_RGBA8888);
