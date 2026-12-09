// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FREI0R_PORTER_DUFF_IN_HPP
#define FREI0R_PORTER_DUFF_IN_HPP
#include "porter_duff.hpp"

// IN and OUT differ only in whether input 2's alpha is complemented.
template<class Weight>
inline void porter_duff_in(unsigned int n, uint32_t* out, const uint32_t* in1,
                           const uint32_t* in2, Weight weight)
{
#ifdef FREI0R_MIXER_SSE2
  const uint8_t* src1 = reinterpret_cast<const uint8_t*>(in1);
  const uint8_t* src2 = reinterpret_cast<const uint8_t*>(in2);
#endif
  const uint32_t* recip = reciprocal_table<24>();
  unsigned int i = 0;

#ifdef FREI0R_MIXER_SSE2
  const __m128i zero = _mm_setzero_si128();
  const __m128i alpha_mask = _mm_set1_epi32(static_cast<int>(0xFF000000u));

  for (; i + 4 <= n; i += 4)
  {
    const uint8_t* p1 = src1 + i * 4;
    const uint8_t* p2 = src2 + i * 4;

    /* Compute alpha_dst and w1*recip[alpha_dst] on GPRs in parallel with SSE2 */
    uint32_t t;
    const uint32_t w0 = weight(p2[3]),  w1 = weight(p2[7]),  w2 = weight(p2[11]), w3 = weight(p2[15]);
    const uint32_t ad0 = INT_MULT(p1[3],  w0, t);
    const uint32_t ad1 = INT_MULT(p1[7],  w1, t);
    const uint32_t ad2 = INT_MULT(p1[11], w2, t);
    const uint32_t ad3 = INT_MULT(p1[15], w3, t);

    const uint32_t wr0 = w0 * recip[ad0];
    const uint32_t wr1 = w1 * recip[ad1];
    const uint32_t wr2 = w2 * recip[ad2];
    const uint32_t wr3 = w3 * recip[ad3];

    const __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p1));
    const __m128i s1_lo = _mm_unpacklo_epi8(v1, zero);
    const __m128i s1_hi = _mm_unpackhi_epi8(v1, zero);

    const __m128i a1_lo = _mm_shufflelo_epi16(
        _mm_shufflehi_epi16(s1_lo, _MM_SHUFFLE(3, 3, 3, 3)),
        _MM_SHUFFLE(3, 3, 3, 3));
    const __m128i a1_hi = _mm_shufflelo_epi16(
        _mm_shufflehi_epi16(s1_hi, _MM_SHUFFLE(3, 3, 3, 3)),
        _MM_SHUFFLE(3, 3, 3, 3));

    const __m128i m_lo = sse2_int_mult_epu16(s1_lo, a1_lo);
    const __m128i m_hi = sse2_int_mult_epu16(s1_hi, a1_hi);

    const __m128i r0 = sse2_scale_pixel<24>(_mm_unpacklo_epi16(m_lo, zero), wr0);
    const __m128i r1 = sse2_scale_pixel<24>(_mm_unpackhi_epi16(m_lo, zero), wr1);
    const __m128i r2 = sse2_scale_pixel<24>(_mm_unpacklo_epi16(m_hi, zero), wr2);
    const __m128i r3 = sse2_scale_pixel<24>(_mm_unpackhi_epi16(m_hi, zero), wr3);

    const __m128i rgb = _mm_packus_epi16(_mm_packs_epi32(r0, r1), _mm_packs_epi32(r2, r3));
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
    const unsigned int a = src1[3];
    const unsigned int factor = weight(src2[3]);
    unsigned int t;
    const uint8_t alpha = INT_MULT(a, factor, t);
    const uint64_t scale = static_cast<uint64_t>(factor) * recip[alpha];
    for (int k = 0; k < 3; ++k)
      dst[k] = std::min<uint64_t>((INT_MULT(src1[k], a, t) * scale) >> 24, 255);
    dst[3] = alpha;
  }
}
#endif
