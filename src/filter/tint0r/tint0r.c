/* tint0r.c
 * Copyright (C) 2009 Maksim Golovkin (m4ks1k@gmail.com),
 *               2025 Cynthia (cynthia2048@proton.me)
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

#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#ifdef __SSE2__
#include <emmintrin.h>
#endif

#include <frei0r.h>
#include <frei0r/math.h>

typedef struct tint0r_instance
{
  unsigned int width;
  unsigned int height;
  f0r_param_color_t blackColor;
  f0r_param_color_t whiteColor;
  double amount; /* the amount value [0, 1] */
} tint0r_instance_t;

static float inv255_lut[256];

int f0r_init()
{
  for (int i = 0; i < 256; ++i)
    inv255_lut[i] = (float)i / 255.0f;
  return 1;
}

void f0r_deinit()
{ /* no initialization required */ }

void f0r_get_plugin_info(f0r_plugin_info_t* info)
{
  info->name = "Tint0r";
  info->author = "Maksim Golovkin & Cynthia";
  info->plugin_type = F0R_PLUGIN_TYPE_FILTER;
  info->color_model = F0R_COLOR_MODEL_BGRA8888;
  info->frei0r_version = FREI0R_MAJOR_VERSION;
  info->major_version = 0;
  info->minor_version = 1;
  info->num_params = 3;
  info->explanation = "Tint a source image with specified colors";
}

void f0r_get_param_info(f0r_param_info_t* info, int param_index)
{
  switch(param_index)
  {
    case 0:
      info->name = "Map black to";
      info->type = F0R_PARAM_COLOR;
      info->explanation = "The color to map source color with null luminance";
      break;
    case 1:
      info->name = "Map white to";
      info->type = F0R_PARAM_COLOR;
      info->explanation = "The color to map source color with full luminance";
      break;
    case 2:
      info->name = "Tint amount";
      info->type = F0R_PARAM_DOUBLE;
      info->explanation = "Amount of color";
      break;
  }
}

f0r_instance_t f0r_construct(unsigned int width, unsigned int height)
{
  tint0r_instance_t* inst = (tint0r_instance_t*)calloc(1, sizeof(*inst));
  inst->width = width; inst->height = height;
  inst->amount = 0.25;
  inst->whiteColor.r = 0.5;
  inst->whiteColor.g = 1.0;
  inst->whiteColor.b = 0.5;
  inst->blackColor.r = 0.0;
  inst->blackColor.g = 0.0;
  inst->blackColor.b = 0.0;
  return (f0r_instance_t)inst;
}

void f0r_destruct(f0r_instance_t instance)
{
  free(instance);
}

void f0r_set_param_value(f0r_instance_t instance,
                         f0r_param_t param, int param_index)
{
  assert(instance);
  tint0r_instance_t* inst = (tint0r_instance_t*)instance;

  switch(param_index)
  {
    case 0:
      /* black color */
      inst->blackColor =  *((f0r_param_color_t *)param);
      break;
    case 1:
      /* white color */
      inst->whiteColor =  *((f0r_param_color_t *)param);
      break;
    case 2:
      /* amount */
      inst->amount = *((double *)param);
      break;
  }
}

void f0r_get_param_value(f0r_instance_t instance,
                         f0r_param_t param, int param_index)
{
  assert(instance);
  tint0r_instance_t* inst = (tint0r_instance_t*)instance;

  switch(param_index)
  {
    case 0:
      *((f0r_param_color_t*)param) = inst->blackColor;
      break;
    case 1:
      *((f0r_param_color_t*)param) = inst->whiteColor;
      break;
    case 2:
      *((double *)param) = inst->amount;
      break;
  }
}

static inline unsigned char map_color(double amount, double comp_amount, float color, float luma, float minColor, float maxColor)
{
  double val = (comp_amount * color) + amount * (luma * (maxColor - minColor) + minColor);
  return (unsigned char)(255*CLAMP(val, 0, 1));
}

static void tint_pixels(const uint32_t* inframe, uint32_t* outframe, size_t len,
                        double amount, f0r_param_color_t blackColor, f0r_param_color_t whiteColor)
{
  double comp_amount = 1.0 - amount;
  size_t i = 0;

#ifdef __SSE2__
  const __m128 vW_b = _mm_set1_ps(0.114f);
  const __m128 vW_g = _mm_set1_ps(0.587f);
  const __m128 vW_r = _mm_set1_ps(0.299f);
  const __m128 vMinBf = _mm_set1_ps(blackColor.b);
  const __m128 vMinGf = _mm_set1_ps(blackColor.g);
  const __m128 vMinRf = _mm_set1_ps(blackColor.r);
  const __m128 vDiffBf = _mm_set1_ps(whiteColor.b - blackColor.b);
  const __m128 vDiffGf = _mm_set1_ps(whiteColor.g - blackColor.g);
  const __m128 vDiffRf = _mm_set1_ps(whiteColor.r - blackColor.r);
  const __m128d vAmt = _mm_set1_pd(amount);
  const __m128d vComp = _mm_set1_pd(comp_amount);
  const __m128d vZero = _mm_setzero_pd();
  const __m128d vOne = _mm_set1_pd(1.0);
  const __m128d v255 = _mm_set1_pd(255.0);
  const __m128i vAlphaMask = _mm_set1_epi32((int)0xFF000000u);

  for (; i + 3 < len; i += 4)
  {
    const unsigned char *s = (const unsigned char *)(inframe + i);
    __m128 fb = _mm_setr_ps(inv255_lut[s[0]], inv255_lut[s[4]], inv255_lut[s[8]],  inv255_lut[s[12]]);
    __m128 fg = _mm_setr_ps(inv255_lut[s[1]], inv255_lut[s[5]], inv255_lut[s[9]],  inv255_lut[s[13]]);
    __m128 fr = _mm_setr_ps(inv255_lut[s[2]], inv255_lut[s[6]], inv255_lut[s[10]], inv255_lut[s[14]]);
    __m128 fl = _mm_add_ps(_mm_add_ps(_mm_mul_ps(fb, vW_b), _mm_mul_ps(fg, vW_g)), _mm_mul_ps(fr, vW_r));

    /* Exact float precision for luma * (maxColor - minColor) + minColor */
    __m128 tb = _mm_add_ps(_mm_mul_ps(fl, vDiffBf), vMinBf);
    __m128 tg = _mm_add_ps(_mm_mul_ps(fl, vDiffGf), vMinGf);
    __m128 tr = _mm_add_ps(_mm_mul_ps(fl, vDiffRf), vMinRf);

    /* Low 2 pixels (0, 1) in exact double precision */
    __m128d b01 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(fb)), _mm_mul_pd(vAmt, _mm_cvtps_pd(tb)));
    __m128d g01 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(fg)), _mm_mul_pd(vAmt, _mm_cvtps_pd(tg)));
    __m128d r01 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(fr)), _mm_mul_pd(vAmt, _mm_cvtps_pd(tr)));
    __m128i ib01 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(b01, vZero), vOne)));
    __m128i ig01 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(g01, vZero), vOne)));
    __m128i ir01 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(r01, vZero), vOne)));

    /* High 2 pixels (2, 3) in exact double precision */
    __m128d b23 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(_mm_movehl_ps(fb, fb))), _mm_mul_pd(vAmt, _mm_cvtps_pd(_mm_movehl_ps(tb, tb))));
    __m128d g23 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(_mm_movehl_ps(fg, fg))), _mm_mul_pd(vAmt, _mm_cvtps_pd(_mm_movehl_ps(tg, tg))));
    __m128d r23 = _mm_add_pd(_mm_mul_pd(vComp, _mm_cvtps_pd(_mm_movehl_ps(fr, fr))), _mm_mul_pd(vAmt, _mm_cvtps_pd(_mm_movehl_ps(tr, tr))));
    __m128i ib23 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(b23, vZero), vOne)));
    __m128i ig23 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(g23, vZero), vOne)));
    __m128i ir23 = _mm_cvttpd_epi32(_mm_mul_pd(v255, _mm_min_pd(_mm_max_pd(r23, vZero), vOne)));

    /* Combine 4 pixels into packed BGRA32 */
    __m128i vb = _mm_unpacklo_epi64(ib01, ib23);
    __m128i vg = _mm_slli_epi32(_mm_unpacklo_epi64(ig01, ig23), 8);
    __m128i vr = _mm_slli_epi32(_mm_unpacklo_epi64(ir01, ir23), 16);
    __m128i va = _mm_and_si128(_mm_loadu_si128((const __m128i *)(inframe + i)), vAlphaMask);
    _mm_storeu_si128((__m128i *)(outframe + i), _mm_or_si128(_mm_or_si128(vb, vg), _mm_or_si128(vr, va)));
  }
#endif

  const unsigned char* src = (const unsigned char*)(inframe + i);
  unsigned char* dst = (unsigned char*)(outframe + i);

  for (; i < len; ++i)
  {
    float b = inv255_lut[src[0]];
    float g = inv255_lut[src[1]];
    float r = inv255_lut[src[2]];

    float luma = (b * 0.114f + g * 0.587f + r * 0.299f);

    dst[0] = map_color(amount, comp_amount, b, luma, blackColor.b, whiteColor.b);
    dst[1] = map_color(amount, comp_amount, g, luma, blackColor.g, whiteColor.g);
    dst[2] = map_color(amount, comp_amount, r, luma, blackColor.r, whiteColor.r);
    dst[3] = src[3]; // Copy alpha

    src += 4;
    dst += 4;
  }
}

void f0r_update(f0r_instance_t instance, double time,
                const uint32_t* inframe, uint32_t* outframe)
{
  assert(instance);
  tint0r_instance_t* inst = (tint0r_instance_t*)instance;
  size_t len = inst->width * inst->height;

  tint_pixels(inframe, outframe, len, inst->amount, inst->blackColor, inst->whiteColor);
}

