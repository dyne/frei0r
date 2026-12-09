/* Ordered-byte color, histogram and temporal-history contracts.
 * --dump retains self-describing cases for immutable source comparisons. */
#include <frei0r.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef union {
  double number;
  f0r_param_color_t color;
  f0r_param_string string;
} parameter;

static unsigned int checks, failures;

static void compare(const char *mode, unsigned int width, unsigned int height,
                    unsigned int scenario, unsigned int frame,
                    const void *expected, const void *actual)
{
  const unsigned char *a = expected, *b = actual;
  size_t offset, bytes = (size_t)width*height*4;
  ++checks;
  for (offset = 0; offset < bytes; ++offset) if (a[offset] != b[offset]) {
    ++failures;
    fprintf(stderr, "%s size=%ux%u scenario=%u frame=%u %s pixel=%zu channel=%c expected=%u actual=%u\n",
            COLOR_PLUGIN, width, height, scenario, frame, mode, offset/4, "RGBA"[offset%4], a[offset], b[offset]);
    return;
  }
}

static void configure(f0r_instance_t instance, const parameter *defaults,
                      unsigned int scenario, unsigned int frame, int count)
{
  parameter p[5];
  int index;
  if (!frame && !scenario) return;
  memcpy(p, defaults, sizeof(p));
  if (!strcmp(COLOR_PLUGIN, "colordistance")) {
    f0r_param_color_t color = { 0.1f, 0.8f, 0.25f };
    p[0].color = color;
    if (frame%3 == 0) { p[0].color.r = 0.12345678f; p[0].color.g = 0.87654321f; p[0].color.b = 0.3456789f; }
    if (frame == 13) p[0] = defaults[0];
  } else if (!strcmp(COLOR_PLUGIN, "colorize")) {
    static const double values[][3] = {
      {0.5,0.5,0.5}, {0,0,0.5}, {0.25,1,0.5}, {0.125,0.7,0.8},
      {0.3,0.2,0.2}, {0.5,1,0.5}, {0.7,0.7,0.6}, {1,0.5,0.5},
      {1.0/3,2.0/3,0.5}, {0.9,0,1}, {0.1,1,0}, {0.6,0.25,0.5},
      {0.4,0.75,0.75}, {0.5,0.5,0.5}
    };
    for (index = 0; index < 3; ++index) p[index].number = values[frame%14][index];
  } else if (!strcmp(COLOR_PLUGIN, "colortap")) {
    static const char *names[] = { "esses", "xpro", "sepia", "heat", "red_green",
      "old_photo", "xray", "yellow_blue", "unknown-table", "sepia", "esses", "xpro", "heat", "esses" };
    p[0].string = (char *)names[frame%14];
  } else if (!strcmp(COLOR_PLUGIN, "normaliz0r")) {
    f0r_param_color_t black = {0.1f,0.05f,0.2f}, white = {0.9f,0.95f,0.8f};
    p[0].color = black; p[1].color = white;
    if (scenario) {
      p[2].number = frame < 145 ? 1 : 7.0/127.0;
      p[3].number = frame < 140 ? 0.35 : 0.8;
      p[4].number = frame < 140 ? 0.65 : 0.4;
    } else {
      p[2].number = 0;
      p[3].number = frame%3/2.0;
      p[4].number = frame%4 == 1 ? 0 : frame%4 == 2 ? 0.6 : 1;
      if (frame%4 == 3) { p[0].color = white; p[1].color = black; }
      if (frame == 15) memcpy(p, defaults, sizeof(p));
    }
  }
  for (index = 0; index < count; ++index) f0r_set_param_value(instance, &p[index], index);
}

static void fill(uint32_t *input, unsigned int pixels, unsigned int scenario,
                 unsigned int frame)
{
  static const unsigned char alpha[] = {0,1,63,127,128,254,255};
  unsigned char *p = (unsigned char *)input;
  unsigned int i;
  for (i = 0; i < pixels; ++i, p += 4) {
    if (!strcmp(COLOR_PLUGIN, "normaliz0r")) {
      p[0] = (unsigned char)((frame*7)%120+(frame%9 ? i%81 : 0));
      p[1] = (unsigned char)(30+(frame*11)%100+(frame%9 ? (i*7)%61 : 0));
      p[2] = (unsigned char)(70+(frame*13)%60+(frame%9 ? (i*19)%91 : 0));
    } else {
      p[0] = (unsigned char)(13+i+19*frame);
      p[1] = (unsigned char)(73+i*7+17*frame);
      p[2] = (unsigned char)(199+i*19+11*frame);
      if (frame%4 == 0) { p[0] = 17; p[1] = 128; p[2] = 224; }
    }
    p[3] = alpha[(i+frame+scenario)%7];
  }
}

static int reference(f0r_instance_t instance, const uint32_t *input,
                     uint32_t *output, unsigned int pixels)
{
  const unsigned char *src = (const unsigned char *)input;
  unsigned char *dst = (unsigned char *)output;
  unsigned int i, c;
  if (!strcmp(COLOR_PLUGIN, "equaliz0r")) {
    unsigned int hist[3][256] = {{0}}, cumulative[3] = {0};
    unsigned char map[3][256];
    for (i = 0; i < pixels; ++i)
      for (c = 0; c < 3; ++c) ++hist[c][src[i*4+c]];
    for (i = 0; i < 256; ++i) for (c = 0; c < 3; ++c) {
      unsigned int value;
      cumulative[c] += hist[c][i]; value = cumulative[c]*256/pixels;
      map[c][i] = value > 255 ? 255 : (unsigned char)value;
    }
    for (i = 0; i < pixels*4; ++i) dst[i] = i%4 == 3 ? src[i] : map[i%4][src[i]];
    return 1;
  }
  if (!strcmp(COLOR_PLUGIN, "luminance") || !strcmp(COLOR_PLUGIN, "colordistance")) {
    f0r_param_color_t color;
    if (!strcmp(COLOR_PLUGIN, "colordistance")) f0r_get_param_value(instance, &color, 0);
    for (i = 0; i < pixels; ++i, src += 4, dst += 4) {
      int value;
      if (!strcmp(COLOR_PLUGIN, "luminance")) value = (30*src[0]+59*src[1]+11*src[2])/100;
      else {
        float target[3] = { color.r*255.0, color.g*255.0, color.b*255.0 };
        float dr = target[0]-src[0], dg = target[1]-src[1], db = target[2]-src[2];
        const float scale = 0.705724361914764;
        value = (int)rint(sqrtf(powf(dr,2)+powf(dg,2)+powf(db,2))*scale);
        if (value > 255) value = 255;
        if (value < 0) value = 0;
      }
      dst[0] = dst[1] = dst[2] = (unsigned char)value; dst[3] = src[3];
    }
    return 1;
  }
  return 0;
}

static int dump_frame(FILE *dump, const uint32_t *data, unsigned int width,
                      unsigned int height, unsigned int scenario,
                      unsigned int frame, const char *mode)
{
  size_t bytes = (size_t)width*height*4;
  if (!dump) return 0;
  return fprintf(dump, "%u %u %u %u %s\n", width,height,scenario,frame,mode) < 0 ||
    fwrite(data, 1, bytes, dump) != bytes;
}

static int exercise(unsigned int width, unsigned int height, unsigned int scenario, FILE *dump)
{
  f0r_plugin_info_t info;
  parameter defaults[5] = {0};
  f0r_instance_t instance[2] = {f0r_construct(width,height),f0r_construct(width,height)};
  unsigned int pixels = width*height, frame, i, frames = 14;
  int index, status = 0, temporal = !strcmp(COLOR_PLUGIN,"normaliz0r") && scenario;
  size_t bytes = (size_t)pixels*4;
  uint32_t *input = malloc(bytes), *out = malloc(bytes), *alias = malloc(bytes), *expected = malloc(bytes);
  char *default_string = NULL;
  if (!instance[0] || !instance[1] || !input || !out || !alias || !expected) { status = 2; goto cleanup; }
  f0r_get_plugin_info(&info);
  for (index = 0; index < info.num_params; ++index) {
    f0r_param_info_t param;
    f0r_get_param_info(&param,index); f0r_get_param_value(instance[0],&defaults[index],index);
    if (param.type == F0R_PARAM_STRING) {
      size_t n = strlen(defaults[index].string)+1;
      default_string = malloc(n); if (!default_string) { status = 2; goto cleanup; }
      memcpy(default_string,defaults[index].string,n); defaults[index].string = default_string;
    }
  }
  if (!strcmp(COLOR_PLUGIN,"normaliz0r")) frames = temporal ? (width > 32 ? 20 : 160) : 16;
  for (frame = 0; frame < frames; ++frame) {
    f0r_instance_t fresh = temporal ? NULL : f0r_construct(width,height);
    if (!temporal && !fresh) { status = 2; break; }
    for (i = 0; i < 2; ++i) configure(instance[i],defaults,scenario,frame,info.num_params);
    if (fresh) configure(fresh,defaults,scenario,frame,info.num_params);
    fill(input,pixels,scenario,frame); memcpy(alias,input,bytes);
    f0r_update(instance[0],frame/25.0,input,out);
    compare("input-unchanged",width,height,scenario,frame,alias,input);
    if (fresh) {
      f0r_update(fresh,frame/25.0,input,expected);
      compare("parameter-refresh",width,height,scenario,frame,expected,out);
      f0r_destruct(fresh);
    }
    if (reference(instance[0],input,expected,pixels))
      compare("byte-reference",width,height,scenario,frame,expected,out);
    ++checks;
    for (i = 0; i < pixels; ++i) if (((unsigned char *)out)[i*4+3] != ((unsigned char *)input)[i*4+3]) {
      ++failures; fprintf(stderr,"%s size=%ux%u scenario=%u frame=%u alpha pixel=%u\n",COLOR_PLUGIN,width,height,scenario,frame,i); break;
    }
    f0r_update(instance[1],frame/25.0,alias,alias);
    compare("in-place",width,height,scenario,frame,out,alias);
    if (dump_frame(dump,out,width,height,scenario,frame,"separate") ||
        dump_frame(dump,alias,width,height,scenario,frame,"in-place")) status = 2;
  }
cleanup:
  for (i = 0; i < 2; ++i) if (instance[i]) f0r_destruct(instance[i]);
  free(default_string); free(input); free(out); free(alias); free(expected);
  return status;
}

int main(int argc, char **argv)
{
  static const unsigned int sizes[][2] = {{1,1},{3,1},{7,1},{32,24},{321,240}};
  unsigned int i, scenario;
  FILE *dump = NULL;
  int status = 0;
  if (argc != 1 && (argc != 3 || strcmp(argv[1],"--dump"))) return 2;
  if (argc == 3 && !(dump = fopen(argv[2],"wb"))) return 2;
  if (!f0r_init()) return 2;
  for (i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
    for (scenario = 0; scenario < (!strcmp(COLOR_PLUGIN,"normaliz0r") ? 2u : 1u); ++scenario)
      if (exercise(sizes[i][0],sizes[i][1],scenario,dump)) status = 2;
  f0r_deinit(); if (dump && fclose(dump)) status = 2;
  printf("plugin=%s checks=%u failed=%u\n",COLOR_PLUGIN,checks,failures);
  return status ? status : failures ? 1 : 0;
}
