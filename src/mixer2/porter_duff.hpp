// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FREI0R_PORTER_DUFF_HPP
#define FREI0R_PORTER_DUFF_HPP

#include <algorithm>
#include <stdint.h>
#include "frei0r/math.h"
#include "mixer_sse2.h"

namespace {
template<unsigned int Bits>
const uint32_t* reciprocal_table()
{
  struct Table {
    uint32_t values[256];
    Table() {
      values[0] = 0;
      for (uint32_t d = 1; d < 256; ++d)
        values[d] = ((1u << Bits) + d - 1) / d;
    }
  };
  static const Table table;
  return table.values;
}

#ifdef FREI0R_MIXER_SSE2
inline __m128i sse2_int_mult_epu16(__m128i a, __m128i b)
{
  const __m128i t = _mm_add_epi16(_mm_mullo_epi16(a, b), _mm_set1_epi16(128));
  return _mm_srli_epi16(_mm_add_epi16(t, _mm_srli_epi16(t, 8)), 8);
}

template<int Bits>
inline __m128i sse2_scale_pixel(__m128i channels, uint32_t factor)
{
  const __m128i scale = _mm_set1_epi32(static_cast<int>(factor));
  const __m128i rb = _mm_srli_epi64(_mm_mul_epu32(channels, scale), Bits);
  const __m128i ga = _mm_srli_epi64(_mm_mul_epu32(_mm_srli_epi64(channels, 32), scale), Bits);
  return _mm_or_si128(rb, _mm_slli_epi64(ga, 32));
}
#endif
}
#endif
