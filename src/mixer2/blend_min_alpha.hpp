// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FREI0R_BLEND_MIN_ALPHA_HPP
#define FREI0R_BLEND_MIN_ALPHA_HPP

#include <algorithm>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define FREI0R_BLEND_SSE2
#endif

// Evaluate a full 16-byte block before writing it. Both inputs may alias
// the output, including the alpha lanes whose blend rule differs from RGB.
template<class Blend>
inline void blend_min_alpha(uint32_t* out, const uint32_t* in1,
                            const uint32_t* in2, unsigned int pixels, Blend blend)
{
  const auto* a = reinterpret_cast<const uint8_t*>(in1);
  const auto* b = reinterpret_cast<const uint8_t*>(in2);
  auto* dst = reinterpret_cast<uint8_t*>(out);
#ifdef FREI0R_BLEND_SSE2
  const __m128i alpha_mask = _mm_set1_epi32(-16777216);
  while (pixels >= 4) {
    uint8_t block[16];
    for (unsigned int k = 0; k < 16; ++k)
      block[k] = blend(a[k], b[k]);
    __m128i left, right, rgb;
    std::memcpy(&left, a, sizeof(left));
    std::memcpy(&right, b, sizeof(right));
    std::memcpy(&rgb, block, sizeof(rgb));
    const __m128i alpha = _mm_and_si128(alpha_mask, _mm_min_epu8(left, right));
    const __m128i result = _mm_or_si128(_mm_andnot_si128(alpha_mask, rgb), alpha);
    std::memcpy(dst, &result, sizeof(result));
    a += 16;
    b += 16;
    dst += 16;
    pixels -= 4;
  }
#endif
  while (pixels--) {
    for (unsigned int k = 0; k < 3; ++k)
      dst[k] = blend(a[k], b[k]);
    dst[3] = std::min(a[3], b[3]);
    a += 4;
    b += 4;
    dst += 4;
  }
}

#endif
