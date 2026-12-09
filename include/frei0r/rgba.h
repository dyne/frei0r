#ifndef FREI0R_RGBA_H
#define FREI0R_RGBA_H

#include <stdint.h>
#include <string.h>

/* RGBA8888 is a sequence of bytes, irrespective of native word order. */
static inline uint32_t frei0r_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    const uint8_t bytes[4] = {r, g, b, a};
    uint32_t word;
    memcpy(&word, bytes, sizeof(word));
    return word;
}

/* Canonical integer representation for kernels that extract lanes by shift. */
static inline uint32_t frei0r_rgba_bits(uint32_t word)
{
    const uint8_t *p = (const uint8_t *)&word;
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#endif
