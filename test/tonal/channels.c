/* Typed parameter and cache-refresh contracts for Levels and Tint0r.
 * Graph overlays have differential baseline captures; their historical alias
 * result is captured separately rather than assumed equivalent. */
#include <frei0r.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef union {
  double number;
  f0r_param_color_t color;
} parameter;

static unsigned int checks, failures;

static void compare(const char *mode, unsigned int phase, const void *expected,
                    const void *actual, size_t bytes)
{
  const unsigned char *a = expected, *b = actual;
  size_t offset;
  ++checks;
  for (offset = 0; offset < bytes; ++offset) {
    if (a[offset] != b[offset]) {
      if (failures++ < 10)
        fprintf(stderr, "%s phase=%u %s byte=%zu expected=%u actual=%u\n",
                TONAL_PLUGIN, phase, mode, offset, a[offset], b[offset]);
      return;
    }
  }
}

static unsigned char clamp(double value)
{
  return (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
}

static void reference(const parameter *p, const unsigned char *src,
                      unsigned char *dst, unsigned int pixels, int levels)
{
  unsigned int i, channel;
  for (i = 0; i < pixels; ++i, src += 4, dst += 4) {
    if (levels) {
      int selected = (int)floor(p[0].number*10);
      double scale = p[2].number != p[1].number ? p[2].number-p[1].number : 1;
      double exponent = p[3].number != 0 ? 1/(p[3].number*4) : 1;
      for (channel = 0; channel < 3; ++channel) {
        double v = src[channel]/255.0-p[1].number;
        if (v < 0) v = 0;
        dst[channel] = selected == (int)channel || selected >= 3 ?
          clamp(lrintf((pow(v/scale, exponent)*(p[5].number-p[4].number)+p[4].number)*255)) : src[channel];
      }
    } else {
      float b = src[0]/255.0f, g = src[1]/255.0f, r = src[2]/255.0f;
      float luma = b*0.114f+g*0.587f+r*0.299f;
      float low[3] = { p[0].color.b, p[0].color.g, p[0].color.r };
      float high[3] = { p[1].color.b, p[1].color.g, p[1].color.r };
      float input[3] = { b, g, r };
      for (channel = 0; channel < 3; ++channel) {
        double value = (1-p[2].number)*input[channel]+
          p[2].number*(luma*(high[channel]-low[channel])+low[channel]);
        dst[channel] = clamp(255*(value < 0 ? 0 : value > 1 ? 1 : value));
      }
    }
    dst[3] = src[3];
  }
}

static int exercise(unsigned int width, unsigned int height, FILE *dump)
{
  parameter defaults[8], values[8];
  f0r_plugin_info_t info;
  unsigned int phase, i, pixels = width*height;
  int index, status = 0, levels = !strcmp(TONAL_PLUGIN, "levels");
  size_t bytes = (size_t)pixels*4;
  uint32_t *input = malloc(bytes), *out = malloc(bytes), *alias = malloc(bytes);
  uint32_t *other = malloc(bytes), *expected = malloc(bytes);
  f0r_instance_t instance = f0r_construct(width, height);
  if (!input || !out || !alias || !other || !expected || !instance) { status = 2; goto cleanup; }
  f0r_get_plugin_info(&info);
  for (index = 0; index < info.num_params; ++index)
    f0r_get_param_value(instance, &defaults[index], index);
  for (phase = 0; phase < 8; ++phase) {
    f0r_instance_t fresh = f0r_construct(width, height);
    unsigned char *src = (unsigned char *)input;
    if (!fresh) { status = 2; break; }
    memcpy(values, defaults, sizeof(values));
    if (phase > 0 && phase < 7) {
      if (levels) {
        static const double active[8] = { 0.3, 0.1, 0.9, 0.35, 0.05, 0.95, 0, 0.3 };
        for (index = 0; index < 8; ++index) values[index].number = active[index];
        values[0].number = 0.1*((phase-1)%4);
        values[6].number = phase >= 5 ? 1 : 0;
        if (phase == 6) { values[1].number = values[2].number = 0.2; values[3].number = 0; }
      } else {
        f0r_param_color_t black = { 0.1, 0.2, 0.3 }, white = { 0.9, 0.8, 0.7 };
        values[0].color = black; values[1].color = white;
        values[2].number = (phase-1)*0.2;
        if (phase == 6) {
          values[0].color.r = 0.123456789; values[1].color.r = 0.987654321; values[2].number = 0.617;
        }
      }
    }
    if (phase) for (index = 0; index < info.num_params; ++index) {
      f0r_set_param_value(instance, &values[index], index);
      f0r_set_param_value(fresh, &values[index], index);
    }
    for (i = 0; i < pixels; ++i, src += 4) {
      src[0] = (unsigned char)(i+13*phase); src[1] = (unsigned char)(7*i+73*phase);
      src[2] = (unsigned char)(19*i+199*phase); src[3] = (unsigned char)(127*i+phase);
    }
    memcpy(alias, input, bytes);
    f0r_update(instance, phase/25.0, input, out);
    compare("input-unchanged", phase, alias, input, bytes);
    f0r_update(fresh, phase/25.0, input, other);
    compare("parameter-refresh", phase, other, out, bytes);
    ++checks;
    for (i = 0; i < pixels; ++i)
      if (((unsigned char *)out)[i*4+3] != ((unsigned char *)input)[i*4+3]) { ++failures; break; }
    if (!levels || values[6].number == 0) {
      reference(values, (unsigned char *)input, (unsigned char *)expected, pixels, levels);
      compare("byte-reference", phase, expected, out, bytes);
    }
    if (dump && fwrite(out, 1, bytes, dump) != bytes) status = 2;
    f0r_update(instance, phase/25.0, alias, alias);
    if (!levels || values[6].number == 0)
      compare("in-place", phase, out, alias, bytes);
    if (dump && fwrite(alias, 1, bytes, dump) != bytes) status = 2;
    f0r_destruct(fresh);
  }
cleanup:
  if (instance) f0r_destruct(instance);
  free(input); free(out); free(alias); free(other); free(expected);
  return status;
}

int main(int argc, char **argv)
{
  static const unsigned int sizes[][2] = { {7, 5}, {32, 24}, {320, 240} };
  unsigned int i;
  int status = 0;
  FILE *dump = NULL;
  if (argc != 1 && (argc != 3 || strcmp(argv[1], "--dump"))) return 2;
  if (argc == 3 && !(dump = fopen(argv[2], "wb"))) return 2;
  if (!f0r_init()) return 2;
  for (i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
    if (exercise(sizes[i][0], sizes[i][1], dump)) status = 2;
  f0r_deinit();
  if (dump && fclose(dump)) status = 2;
  printf("plugin=%s checks=%u failed=%u\n", TONAL_PLUGIN, checks, failures);
  return status ? status : failures ? 1 : 0;
}
