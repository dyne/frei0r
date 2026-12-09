/* burn.cpp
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

#define NBYTES 4
#define ALPHA 3

namespace {

struct BurnReciprocals {
  uint32_t values[256];
  BurnReciprocals() {
    for (uint32_t b = 0; b < 256; ++b)
      values[b] = ((1u << 24) + b) / (b + 1);
  }
};

static const BurnReciprocals reciprocals;

} // namespace

class burn : public frei0r::mixer2
{
public:
  burn(unsigned int width, unsigned int height)
  {
  }

  /**
   *
   * Perform an RGB[A] dodge operation between the pixel sources
   * in1 and in2, using the generalised algorithm:
   *
   * D = saturation of 255 or depletion of 0, of ((255 - A) * 256) / (B + 1)
   *
   **/
  void update(double time,
              uint32_t* out,
              const uint32_t* in1,
              const uint32_t* in2)
  {
    const uint8_t* src1 = reinterpret_cast<const uint8_t*>(in1);
    const uint8_t* src2 = reinterpret_cast<const uint8_t*>(in2);
    uint8_t* dst = reinterpret_cast<uint8_t*>(out);
    const size_t total_bytes = static_cast<size_t>(size) * NBYTES;

    for (size_t i = 0; i < total_bytes; i += NBYTES)
      {
        for (unsigned int k = 0; k < ALPHA; ++k) {
          const uint32_t q = ((255u - src1[i+k]) * reciprocals.values[src2[i+k]]) >> 16;
          dst[i+k] = q < 255 ? static_cast<uint8_t>(255 - q) : 0;
        }
        dst[i + ALPHA] = MIN(src1[i + ALPHA], src2[i + ALPHA]);
      }
  }
};


static frei0r::construct<burn> plugin("burn",
                               "Perform an RGB[A] dodge operation between the pixel sources, using the generalised algorithm: D = saturation of 255 or depletion of 0, of ((255 - A) * 256) / (B + 1)",
                               "Jean-Sebastien Senecal",
                               0,2,
                               F0R_COLOR_MODEL_RGBA8888);
                               
