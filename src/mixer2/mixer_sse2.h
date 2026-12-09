// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FREI0R_MIXER_SSE2_H
#define FREI0R_MIXER_SSE2_H
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define FREI0R_MIXER_SSE2
#include <emmintrin.h>
#endif
#endif
