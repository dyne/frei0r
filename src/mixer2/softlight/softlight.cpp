/* softlight.cpp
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

#ifndef FREI0R_RESTRICT
#if defined(_MSC_VER)
#define FREI0R_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
#define FREI0R_RESTRICT __restrict__
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#define FREI0R_RESTRICT restrict
#else
#define FREI0R_RESTRICT
#endif
#endif

#define NBYTES 4
#define ALPHA 3

class softlight : public frei0r::mixer2
{
public:
  softlight(unsigned int width, unsigned int height)
  {
  }

  /**
   *
   * Perform an RGB[A] softlight operation between the pixel sources
   * in1 and in2.
   *
   **/
  void update(double time,
              uint32_t* out,
              const uint32_t* in1,
              const uint32_t* in2)
  {
    const uint8_t *FREI0R_RESTRICT src1 = reinterpret_cast<const uint8_t*>(in1);
    const uint8_t *FREI0R_RESTRICT src2 = reinterpret_cast<const uint8_t*>(in2);
    uint8_t *FREI0R_RESTRICT dst = reinterpret_cast<uint8_t*>(out);
    uint32_t i = 0;
    for (; i + 16 <= size; i += 16)
      {
        const uint8_t *FREI0R_RESTRICT s1 = src1 + i * 4;
        const uint8_t *FREI0R_RESTRICT s2 = src2 + i * 4;
        uint8_t *FREI0R_RESTRICT d = dst + i * 4;
        for (int k = 0; k < 64; ++k)
          {
            uint32_t a = s1[k];
            uint32_t b = s2[k];
            uint32_t inv_a = 255u - a;
            uint32_t t0 = a * b + 0x80u;
            uint32_t tmpM = ((t0 >> 8) + t0) >> 8;
            uint32_t t1 = inv_a * (255u - b) + 0x80u;
            uint32_t tmpS = 255u - (((t1 >> 8) + t1) >> 8);
            uint32_t t2 = inv_a * tmpM + 0x80u;
            uint32_t t3 = a * tmpS + 0x80u;
            d[k] = (uint8_t)((((t2 >> 8) + t2) >> 8) + (((t3 >> 8) + t3) >> 8));
          }
        for (int p = 0; p < 16; ++p)
          d[p * 4 + 3] = s1[p * 4 + 3] < s2[p * 4 + 3] ? s1[p * 4 + 3] : s2[p * 4 + 3];
      }
    for (; i < size; ++i)
      {
        const uint8_t *s1 = src1 + i * 4;
        const uint8_t *s2 = src2 + i * 4;
        uint8_t *d = dst + i * 4;
        uint32_t tmpS, tmpM, tmp1, tmp2, tmp3;
        for (uint32_t b = 0; b < ALPHA; b++)
          {
            tmpM = INT_MULT(s1[b], s2[b], tmpM);
            tmpS = 255 - INT_MULT((255 - s1[b]), (255 - s2[b]), tmp1);
            d[b] = INT_MULT((255 - s1[b]), tmpM, tmp2) + INT_MULT(s1[b], tmpS, tmp3);
          }
        d[ALPHA] = MIN(s1[ALPHA], s2[ALPHA]);
      }
  }
  
    
};


static frei0r::construct<softlight> plugin("softlight",
                                    "Perform an RGB[A] softlight operation between the pixel sources.",
                                    "Jean-Sebastien Senecal",
                                    0,2,
                                    F0R_COLOR_MODEL_RGBA8888);
