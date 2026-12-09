/* addition.cpp
 * Copyright (C) 2006 Jean-Sebastien Senecal (js@drone.ws)
 * This file is a Frei0r plugin.
 * The code is a modified version of code from the Gimp.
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

#include "../mixer_sse2.h"

#if defined(__wasm_simd128__)
#include <wasm_simd128.h>
#endif

#define NBYTES 4
#define ALPHA 3

namespace {

class addition : public frei0r::mixer2
{
public:
  addition(unsigned int width, unsigned int height)
  {
  }

  /**
   *
   * Perform an RGB[A] addition operation of the pixel sources in1
   * and in2.
   *
   **/
  void update(double time,
              uint32_t* out,
              const uint32_t* in1,
              const uint32_t* in2)
  {
    const uint8_t* A = reinterpret_cast<const uint8_t*>(in1);
    const uint8_t* B = reinterpret_cast<const uint8_t*>(in2);
    uint8_t* D = reinterpret_cast<uint8_t*>(out);
    const size_t total_bytes = static_cast<size_t>(size) * NBYTES;
    size_t i = 0;

#if defined(__wasm_simd128__)
    const v128_t alpha_mask = wasm_i32x4_splat(static_cast<int>(0xFF000000u));
    for (; i + 16 <= total_bytes; i += 16)
      {
        const v128_t va = wasm_v128_load(A + i);
        const v128_t vb = wasm_v128_load(B + i);
        const v128_t rgb = wasm_u8x16_add_sat(va, vb);
        const v128_t a = wasm_u8x16_min(va, vb);
        wasm_v128_store(D + i, wasm_v128_bitselect(a, rgb, alpha_mask));
      }
#elif defined(FREI0R_MIXER_SSE2)
    const __m128i alpha_mask = _mm_set1_epi32(static_cast<int>(0xFF000000u));
    for (; i + 16 <= total_bytes; i += 16)
      {
        const __m128i va = _mm_loadu_si128(reinterpret_cast<const __m128i*>(A + i));
        const __m128i vb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(B + i));
        const __m128i rgb = _mm_adds_epu8(va, vb);
        const __m128i a = _mm_min_epu8(va, vb);
        const __m128i res = _mm_or_si128(_mm_andnot_si128(alpha_mask, rgb),
                                         _mm_and_si128(alpha_mask, a));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(D + i), res);
      }
#endif

    for (; i < total_bytes; i += NBYTES)
      {
        for (uint32_t b = 0; b < ALPHA; b++)
          {
            const uint32_t sum = static_cast<uint32_t>(A[i + b]) + B[i + b];
            D[i + b] = static_cast<uint8_t>(sum > 255u ? 255u : sum);
          }
        D[i + ALPHA] = MIN(A[i + ALPHA], B[i + ALPHA]);
      }
  }
};

static frei0r::construct<addition> plugin("addition",
                                  "Perform an RGB[A] addition operation of the pixel sources.",
                                  "Jean-Sebastien Senecal",
                                  0,2,
                                  F0R_COLOR_MODEL_RGBA8888);

}
