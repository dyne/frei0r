/* Pixel compatibility contracts. Inputs use bytes, never native word shifts.
 * Optional --dump captures named frames for comparisons with another revision.
 * Keep those differential captures outside the source tree. */
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <frei0r.h>
#include <frei0r/blur.h>

typedef struct {
  int (*init)(void);
  void (*deinit)(void);
  void (*info)(f0r_plugin_info_t *);
  f0r_instance_t (*construct)(unsigned int, unsigned int);
  void (*destruct)(f0r_instance_t);
  void (*set)(f0r_instance_t, f0r_param_t, int);
  void (*get)(f0r_instance_t, f0r_param_t, int);
  void (*update)(f0r_instance_t, double, const uint32_t *, uint32_t *);
  void (*update2)(f0r_instance_t, double, const uint32_t *, const uint32_t *,
                  const uint32_t *, uint32_t *);
} plugin_api;

typedef struct {
  void *allocation;
  uint32_t *words;
} aligned_frame;

static const char *plugin_id;
static const char *architecture;
static unsigned int checks, failures;

/* Both radius zero and radii wider than the short side occur on valid frames. */
static int box_filter(void)
{
  return !strcmp(plugin_id, "squareblur") || !strcmp(plugin_id, "softglow");
}

enum blend_mode {
  DIFFERENCE, MULTIPLY, SCREEN, HARDLIGHT, OVERLAY, SOFTLIGHT, DIVIDE,
  ADDITION, BURN, DODGE, GRAIN_EXTRACT, GRAIN_MERGE, LIGHTEN, SUBTRACT,
  ALPHAOVER, ALPHAATOP, ALPHAIN, ALPHAOUT, ALPHAXOR, ADDITION_ALPHA,
  COMPOSITION, BLEND, XFADE, UNKNOWN_MODE
};
static enum blend_mode selected_mode;

static enum blend_mode blend_mode_for(const char *id)
{
  static const char *const modes[] = {
    "difference", "multiply", "screen", "hardlight", "overlay", "softlight", "divide",
    "addition", "burn", "dodge", "grain_extract", "grain_merge", "lighten", "subtract",
    "alphaover", "alphaatop", "alphain", "alphaout", "alphaxor", "addition_alpha",
    "composition", "blend", "xfade0r"
  };
  for (size_t i = 0; i < sizeof(modes)/sizeof(modes[0]); ++i)
    if (!strcmp(id, modes[i])) return (enum blend_mode)i;
  return UNKNOWN_MODE;
}

static aligned_frame allocate_frame(size_t bytes)
{
  aligned_frame frame;
  frame.allocation = malloc(bytes + 15);
  frame.words = frame.allocation ?
    (uint32_t *)(((uintptr_t)frame.allocation + 15) & ~(uintptr_t)15) : NULL;
  return frame;
}

static void fill_frame(uint32_t *frame, unsigned int width, unsigned int height,
                       unsigned int phase, unsigned int source)
{
  static const unsigned char alpha[] = { 0, 1, 63, 127, 128, 254, 255 };
  unsigned int x, y;
  unsigned char *p = (unsigned char *)frame;
  for (y = 0; y < height; ++y) {
    for (x = 0; x < width; ++x, p += 4) {
      p[0] = (unsigned char)(13 + 19*x + 3*y + 11*phase + 101*source);
      p[1] = (unsigned char)(73 + 7*x + 17*y + 23*phase + 47*source);
      p[2] = (unsigned char)(199 + 11*x + 5*y + 31*phase + 29*source);
      p[3] = alpha[(x + 3*y + phase + 2*source) % 7];
    }
  }
}

static void compare(const uint32_t *expected, const uint32_t *actual,
                    unsigned int width, unsigned int height,
                    unsigned int phase, const char *mode, int alpha_only)
{
  const unsigned char *a = (const unsigned char *)expected;
  const unsigned char *b = (const unsigned char *)actual;
  size_t i, bytes = (size_t)width * height * 4;
  ++checks;
  for (i = alpha_only ? 3 : 0; i < bytes; i += alpha_only ? 4 : 1) {
    if (a[i] != b[i]) {
      ++failures;
      fprintf(stderr, "arch=%s plugin=%s size=%ux%u phase=%u mode=%s "
              "pixel=%zu,%zu channel=%c expected=%u actual=%u\n",
              architecture, plugin_id, width, height, phase, mode,
              (i/4) % width, (i/4) / width, "RGBA"[i % 4], a[i], b[i]);
      return;
    }
  }
}

static int dump_frame(FILE *dump, const uint32_t *frame, unsigned int width,
                      unsigned int height, unsigned int phase, const char *mode)
{
  size_t bytes = (size_t)width * height * 4;
  if (!dump) return 0;
  return fprintf(dump, "%u %u %u %s\n", width, height, phase, mode) < 0 ||
    fwrite(frame, 1, bytes, dump) != bytes;
}

static void parameters(const plugin_api *api, f0r_instance_t instance,
                       const double *defaults, int count, unsigned int phase)
{
  int index;
  if (phase == 0) return; /* Exercise the actual constructor defaults first. */
  if (!strcmp(plugin_id, "IIRblur")) {
    /* Select every recurrence with and without edge compensation. Explicit
     * active presets avoid round-tripping the constructor's internal state. */
    const double presets[][3] = {
      {0.0, 0.0, 0.0}, {0.4, 0.0, 1.0}, {0.4, 0.5, 0.0},
      {0.25, 0.5, 1.0}, {0.4, 0.8, 1.0}, {0.25, 0.8, 0.0}, {0.25, 0.0, 0.0}
    };
    for (index = 0; index < count; ++index) {
      double value = presets[phase-1][index];
      api->set(instance, &value, index);
    }
    return;
  }
  if (!strcmp(plugin_id, "sharpness")) {
    const double presets[][2] = {{0.6, 0.0}, {0.6, 0.25}, {0.7, 0.5}, {0.0, 1.0}};
    for (index = 0; index < count; ++index) {
      double value = presets[phase-1][index];
      api->set(instance, &value, index);
    }
    return;
  }
  for (index = 0; index < count; ++index) {
    double value = defaults[index];
    if (phase != 3) {
      if (selected_mode == BLEND || selected_mode == XFADE)
        value = phase == 1 ? 0.0 : phase == 2 ? 1.0 : 0.3125;
      if (!strcmp(plugin_id, "gamma")) value = phase == 1 ? 0.25 : 0.5;
      if (!strcmp(plugin_id, "premultiply")) value = phase == 1 ? 1.0 : 0.0;
      if (!strcmp(plugin_id, "squareblur")) value = phase == 1 ? 0.125 : phase == 2 ? 0.5 : 1.0;
      if (!strcmp(plugin_id, "glow")) value = phase == 1 ? 0.5 : 1.0;
      if (!strcmp(plugin_id, "mask0mate") && index == 5) value = phase == 1 ? 0.125 : 1.0;
      if (!strcmp(plugin_id, "vignette")) value = phase == 1 ? 0.25 : 0.75;
      if (!strcmp(plugin_id, "softglow")) {
        static const double values[][4] = {
          { 0.125, 0.4, 0.6, 0.5 }, { 0.5, 0.8, 0.2, 1.0 },
          { 1.0, 0.4, 0.6, 0.0 }
        };
        value = values[phase == 4 ? 2 : phase-1][index];
      }
    }
    api->set(instance, &value, index);
  }
}

/* Independent direct box average: clip the footprint at frame borders,
 * average all four stored bytes, and truncate the integer quotient. This
 * intentionally avoids the production summed-area table and blur.h. */
static void reference_blur(const uint32_t *input, uint32_t *output,
                           unsigned int width, unsigned int height, double amount)
{
  unsigned int x, y, channel;
  unsigned int radius = (unsigned int)(amount * (width > height ? width : height) / 2);
  const unsigned char *src = (const unsigned char *)input;
  unsigned char *dst = (unsigned char *)output;
  for (y = 0; y < height; ++y) {
    for (x = 0; x < width; ++x) {
      unsigned int x0 = x > radius ? x-radius : 0;
      unsigned int y0 = y > radius ? y-radius : 0;
      unsigned int x1 = x+radius+1 < width ? x+radius+1 : width;
      unsigned int y1 = y+radius+1 < height ? y+radius+1 : height;
      for (channel = 0; channel < 4; ++channel) {
        unsigned int xx, yy, sum = 0;
        for (yy = y0; yy < y1; ++yy)
          for (xx = x0; xx < x1; ++xx)
            sum += src[((size_t)yy*width+xx)*4+channel];
        dst[((size_t)y*width+x)*4+channel] = sum / ((x1-x0)*(y1-y0));
      }
    }
  }
}

static unsigned int multiply255(unsigned int a, unsigned int b)
{
  unsigned int product = a*b + 128;
  return (product + (product >> 8)) >> 8;
}

static int reference_glow(const plugin_api *api, f0r_instance_t instance,
                          const uint32_t *input, uint32_t *output,
                          unsigned int width, unsigned int height, unsigned int phase)
{
  size_t i, bytes = (size_t)width*height*4;
  const unsigned char *src = (const unsigned char *)input;
  unsigned char *dst = (unsigned char *)output;
  uint32_t *sigmoid = malloc(bytes), *blurred = malloc(bytes);
  unsigned char *s = (unsigned char *)sigmoid, *b = (unsigned char *)blurred;
  double amount, brightness, sharpness, blend;
  if (!sigmoid || !blurred) { free(sigmoid); free(blurred); return -1; }
  api->get(instance, &amount, 0); api->get(instance, &brightness, 1);
  api->get(instance, &sharpness, 2); api->get(instance, &blend, 3);
  if (phase == 0) amount = 0; /* Constructor leaves the blur engine at zero. */
  for (i = 0; i < bytes; i += 4) {
    unsigned int high = src[i], low = src[i], channel;
    double light;
    for (channel = 1; channel < 3; ++channel) {
      if (src[i+channel] > high) high = src[i+channel];
      if (src[i+channel] < low) low = src[i+channel];
    }
    light = ((high+low+1)/2)/255.0;
    light = (255.0/(1.0+exp(-(2.0+sharpness*20.0)*(light-0.5))))*brightness;
    if (light > 255) light = 255;
    if (light < 0) light = 0;
    s[i] = s[i+1] = s[i+2] = (unsigned char)light;
    s[i+3] = src[i+3];
  }
  reference_blur(sigmoid, blurred, width, height, amount);
  for (i = 0; i < bytes; ++i) {
    unsigned int value;
    if (i%4 == 3) value = b[i] < src[i] ? b[i] : src[i];
    else if (blend <= 0.33) value = 255-multiply255(255-b[i], 255-src[i]);
    else if (blend <= 0.66) value = multiply255(b[i], b[i]+multiply255(2*src[i], 255-b[i]));
    else { value = b[i]+src[i]; if (value > 255) value = 255; }
    dst[i] = (unsigned char)value;
  }
  free(sigmoid); free(blurred);
  return 1;
}

static void reference_mix(enum blend_mode mode, const unsigned char *a,
                          const unsigned char *b, unsigned char *out, size_t pixels,
                          unsigned int factor)
{
  for (size_t i = 0; i < pixels; ++i, a += 4, b += 4, out += 4) {
    unsigned int alpha = a[3] < b[3] ? a[3] : b[3];
    if (mode == ALPHAOVER) {
      /* Preserve the original three-factor rounding used by this plugin. */
      unsigned int t = b[3]*b[3]*(255-a[3]) + 0x7f5b;
      alpha = multiply255(a[3], a[3]) + ((t + (t >> 7)) >> 16);
    }
    if (mode == ALPHAATOP) alpha = b[3];
    if (mode == ALPHAIN || mode == ALPHAOUT)
      alpha = multiply255(a[3], mode == ALPHAIN ? b[3] : 255-b[3]);
    if (mode == ALPHAXOR)
      alpha = multiply255(a[3],255-b[3]) + multiply255(b[3],255-a[3]);
    if (mode == ADDITION_ALPHA) alpha = 255;
    if (mode == COMPOSITION) alpha = a[3]+b[3] > 255 ? 255 : a[3]+b[3];
    if (mode == BLEND || mode == XFADE)
      alpha = ((255-factor)*a[3] + factor*b[3]) / (mode == BLEND ? 255 : 256);
    out[3] = alpha;
    for (unsigned int k = 0; k < 3; ++k) {
      unsigned int x = a[k], y = b[k], v = 0;
      switch (mode) {
      case DIFFERENCE: v = x < y ? y-x : x-y; break;
      case MULTIPLY: v = multiply255(x,y); break;
      case SCREEN: v = 255-multiply255(255-x,255-y); break;
      case HARDLIGHT:
        v = y > 128 ? 255-(255-x)*(511-2*y)/256 : x*(2*y)/256;
        break;
      case OVERLAY: v = multiply255(x,x+multiply255(2*y,255-x)); break;
      case SOFTLIGHT:
        v = multiply255(255-x,multiply255(x,y)) +
            multiply255(x,255-multiply255(255-x,255-y));
        break;
      case DIVIDE: v = x*256/(1+y); break;
      case ALPHAOVER:
        v = alpha ? (x*a[3]+multiply255(y,b[3])*(255-a[3]))/alpha : 0;
        break;
      case ALPHAATOP:
        v = alpha ? (multiply255(x,a[3])*b[3] + multiply255(y,b[3])*(255-a[3]))/alpha : 0;
        break;
      case ALPHAIN: case ALPHAOUT:
        v = alpha ? multiply255(x,a[3])*(mode == ALPHAIN ? b[3] : 255-b[3])/alpha : 0;
        break;
      case ALPHAXOR:
        v = alpha ? (multiply255(x,a[3])*(255-b[3]) + multiply255(y,b[3])*(255-a[3]))/alpha : 0;
        break;
      case ADDITION: v = x+y; break;
      case ADDITION_ALPHA: v = x+y*b[3]/256; break;
      case BLEND: case XFADE:
        v = ((255-factor)*x + factor*y)/(mode == BLEND ? 255 : 256);
        break;
      case BURN: {
        unsigned int q = (255-x)*256/(y+1);
        v = q < 255 ? 255-q : 0;
        break;
      }
      case DODGE: v = x*256/(256-y); break;
      case GRAIN_EXTRACT: v = x+128 < y ? 0 : x+128-y; break;
      case GRAIN_MERGE: v = x+y < 128 ? 0 : x+y-128; break;
      case LIGHTEN: v = x > y ? x : y; break;
      case SUBTRACT: v = x > y ? x-y : 0; break;
      case COMPOSITION: {
        int weighted = ((int)y-(int)x)*255*b[3];
        int offset = weighted < 0 ? -((-weighted+65535)/65536) : weighted/65536;
        v = (int)x + offset;
        break;
      }
      case UNKNOWN_MODE: abort();
      }
      out[k] = v > 255 ? 255 : v;
    }
  }
}

static int reference(const plugin_api *api, f0r_instance_t instance,
                      const uint32_t *input1, const uint32_t *input2,
                      uint32_t *output, unsigned int width, unsigned int height,
                      unsigned int phase)
{
  const unsigned char *a = (const unsigned char *)input1;
  const unsigned char *b = (const unsigned char *)input2;
  unsigned char *dst = (unsigned char *)output;
  size_t i, pixels = (size_t)width * height;
  double value;
  if (!strcmp(plugin_id, "glow") && width <= 64) {
    api->get(instance, &value, 0);
    reference_blur(input1, output, width, height, value / 20);
    for (i = 0; i < pixels*4; ++i)
      dst[i] = 255 - ((255 - a[i]) * (255 - dst[i])) / 255;
    return 1;
  }
  if (!strcmp(plugin_id, "softglow")) {
    if (width > 32) return 0;
    return reference_glow(api, instance, input1, output, width, height, phase);
  }
  if (!strcmp(plugin_id, "squareblur")) {
    /* The direct oracle is intentionally small; the ordinary 320x240 case
     * still exercises complete parameter-refresh and alias comparisons. */
    if (width > 32) return 0;
    api->get(instance, &value, 0);
    reference_blur(input1, output, width, height, value);
    return 1;
  }
  if (!strcmp(plugin_id, "gamma")) {
    unsigned char lut[256];
    api->get(instance, &value, 0);
    lut[0] = 0;
    for (i = 1; i < 256; ++i)
      lut[i] = (unsigned char)(255.0 * pow(i/255.0, 1.0/(4.0*value)) + 0.5);
    for (i = 0; i < pixels*4; ++i) dst[i] = i%4 == 3 ? a[i] : lut[a[i]];
    return 1;
  }
  if (!strcmp(plugin_id, "premultiply")) {
    api->get(instance, &value, 0);
    for (i = 0; i < pixels*4; ++i) {
      unsigned int alpha = a[(i/4)*4+3], result;
      if (i%4 == 3) result = alpha;
      else if (value < 0.5) result = a[i] * alpha / 256;
      else if (alpha > 0 && alpha < 255) {
        result = a[i] * 256 / alpha;
        if (result > 255) result = 255;
      } else result = a[i];
      dst[i] = (unsigned char)result;
    }
    return 1;
  }
  if (selected_mode != UNKNOWN_MODE) {
    unsigned int factor = 0;
    if (selected_mode == BLEND || selected_mode == XFADE) {
      api->get(instance, &value, 0);
      factor = (unsigned int)(value*255);
    }
    reference_mix(selected_mode, a, b, dst, pixels, factor);
    return 1;
  }
  return 0;
}

static void update(const plugin_api *api, int mixer, f0r_instance_t instance,
                    unsigned int phase, const uint32_t *a, const uint32_t *b,
                    uint32_t *out)
{
  if (mixer) api->update2(instance, phase/25.0, a, b, NULL, out);
  else api->update(instance, phase/25.0, a, out);
}

static int exercise(const plugin_api *api, const f0r_plugin_info_t *info,
                     unsigned int width, unsigned int height, FILE *dump)
{
  aligned_frame frame[7];
  f0r_instance_t instance[3] = { NULL, NULL, NULL };
  double defaults[6];
  size_t bytes = (size_t)width * height * 4;
  unsigned int i, phase;
  int index, status = 1, mixer = info->plugin_type == F0R_PLUGIN_TYPE_MIXER2;
  uint32_t *a, *b, *out, *alias1, *alias2, *expected, *fresh_out;
  for (i = 0; i < 7; ++i) frame[i] = allocate_frame(bytes);
  for (i = 0; i < 7; ++i) if (!frame[i].words) goto cleanup;
  for (i = 0; i < 3; ++i) {
    instance[i] = api->construct(width, height);
    if (!instance[i]) goto cleanup;
  }
  a = frame[0].words; b = frame[1].words; out = frame[2].words;
  alias1 = frame[3].words; alias2 = frame[4].words;
  expected = frame[5].words; fresh_out = frame[6].words;
  for (index = 0; index < info->num_params; ++index)
    api->get(instance[0], &defaults[index], index);
  unsigned int phases = (selected_mode == BLEND || selected_mode == XFADE) ? 5 : 4;
  if (box_filter() || !strcmp(plugin_id, "sharpness")) phases = 5;
  if (!strcmp(plugin_id, "IIRblur")) phases = 8;
  for (phase = 0; phase < phases; ++phase) {
    int reference_status;
    f0r_instance_t fresh = api->construct(width, height);
    if (!fresh) goto cleanup;
    for (i = 0; i < 3; ++i)
      parameters(api, instance[i], defaults, info->num_params, phase);
    parameters(api, fresh, defaults, info->num_params, phase);
    fill_frame(a, width, height, phase, 0);
    fill_frame(b, width, height, phase, 1);
    if (mixer && width == 256 && height == 256) {
      /* All byte pairs occur in each color lane and in alpha. Vary their
       * correlations between phases for the multi-channel alphaover rule. */
      unsigned char *aa = (unsigned char *)a, *bb = (unsigned char *)b;
      for (i = 0; i < width*height; ++i) {
        for (unsigned int k = 0; k < 4; ++k) {
          aa[4*i+k] = i/256 + k*(31+phase*37);
          bb[4*i+k] = i%256 + k*(53+phase*19);
        }
      }
    }
    memcpy(alias1, a, bytes); memcpy(alias2, b, bytes);
    memset(out, 0xa5, bytes); memset(fresh_out, 0x5a, bytes);
    update(api, mixer, instance[0], phase, a, b, out);
    compare(alias1, a, width, height, phase, "input1-unchanged", 0);
    compare(alias2, b, width, height, phase, "input2-unchanged", 0);
    update(api, mixer, fresh, phase, a, b, fresh_out);
    compare(fresh_out, out, width, height, phase, "parameter-refresh", 0);
    api->destruct(fresh);
    reference_status = reference(api, instance[0], a, b, expected, width, height, phase);
    if (reference_status < 0) goto cleanup;
    if (reference_status > 0)
      compare(expected, out, width, height, phase, "byte-reference", 0);
    if (!strcmp(plugin_id, "IIRblur") || !strcmp(plugin_id, "sharpness") ||
        !strcmp(plugin_id, "vignette"))
      compare(a, out, width, height, phase, "preserve-alpha", 1);
    if (mixer && selected_mode < ALPHAOVER) {
      unsigned char *e = (unsigned char *)expected;
      const unsigned char *aa = (const unsigned char *)a, *bb = (const unsigned char *)b;
      for (i = 0; i < bytes/4; ++i) e[i*4+3] = aa[i*4+3] < bb[i*4+3] ? aa[i*4+3] : bb[i*4+3];
      compare(expected, out, width, height, phase, "minimum-alpha", 1);
    }
    update(api, mixer, instance[1], phase, alias1, b, alias1);
    compare(out, alias1, width, height, phase, "output=input1", 0);
    if (dump_frame(dump, out, width, height, phase, "separate") ||
        dump_frame(dump, alias1, width, height, phase, "output=input1")) goto cleanup;
    if (mixer) {
      update(api, mixer, instance[2], phase, a, alias2, alias2);
      compare(out, alias2, width, height, phase, "output=input2", 0);
      if (dump_frame(dump, alias2, width, height, phase, "output=input2")) goto cleanup;
    }
  }
  status = 0;
cleanup:
  for (i = 0; i < 3; ++i) if (instance[i]) api->destruct(instance[i]);
  for (i = 0; i < 7; ++i) free(frame[i].allocation);
  return status;
}

int main(int argc, char **argv)
{
  plugin_api api;
  f0r_plugin_info_t info;
  const unsigned int dimensions[][2] = { {8, 8}, {32, 24}, {320, 240} };
  void *module;
  FILE *dump = NULL;
  unsigned int i;
  int status = 0;
  uint16_t endian = 1;
#if defined(__s390x__)
  const char *cpu = "s390x";
#elif defined(__x86_64__)
  const char *cpu = "x86_64";
#else
  const char *cpu = "other";
#endif
  int shared = argc == 2 && !strcmp(argv[1], "--shared-blur");
  if (!shared && argc != 3 && (argc != 5 || strcmp(argv[3], "--dump"))) {
    fprintf(stderr, "usage: %s plugin-id module [--dump frames] | --shared-blur\n", argv[0]);
    return 2;
  }
  plugin_id = argv[1];
  selected_mode = blend_mode_for(plugin_id);
  architecture = *(unsigned char *)&endian ? "little-endian" : "big-endian";
  if (shared) {
    /* Exercise the summed-area helper directly, independent of the plugin's
     * streamed squareblur implementation. Both use the same direct oracle. */
    plugin_id = "squareblur";
    memset(&api, 0, sizeof(api));
    api.construct = blur_construct;
    api.destruct = blur_destruct;
    api.set = blur_set_param_value;
    api.get = blur_get_param_value;
    api.update = blur_update;
    memset(&info, 0, sizeof(info));
    info.plugin_type = F0R_PLUGIN_TYPE_FILTER;
    info.num_params = 1;
    if (exercise(&api, &info, 8, 8, NULL) || exercise(&api, &info, 32, 24, NULL) ||
        exercise(&api, &info, 8, 264, NULL)) return 2;
    printf("cpu=%s shared blur checks=%u failed=%u\n", cpu, checks, failures);
    return failures ? 1 : 0;
  }
  module = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
  if (!module) { fprintf(stderr, "%s\n", dlerror()); return 2; }
  memset(&api, 0, sizeof(api));
#define LOAD(field, name, type) api.field = (type)dlsym(module, name)
  LOAD(init, "f0r_init", int (*)(void));
  LOAD(deinit, "f0r_deinit", void (*)(void));
  LOAD(info, "f0r_get_plugin_info", void (*)(f0r_plugin_info_t *));
  LOAD(construct, "f0r_construct", f0r_instance_t (*)(unsigned int, unsigned int));
  LOAD(destruct, "f0r_destruct", void (*)(f0r_instance_t));
  LOAD(set, "f0r_set_param_value", void (*)(f0r_instance_t, f0r_param_t, int));
  LOAD(get, "f0r_get_param_value", void (*)(f0r_instance_t, f0r_param_t, int));
  LOAD(update, "f0r_update", void (*)(f0r_instance_t, double, const uint32_t *, uint32_t *));
  LOAD(update2, "f0r_update2", void (*)(f0r_instance_t, double, const uint32_t *,
                                      const uint32_t *, const uint32_t *, uint32_t *));
#undef LOAD
  if (!api.init || !api.deinit || !api.info || !api.construct || !api.destruct ||
      !api.set || !api.get || !api.init()) { dlclose(module); return 2; }
  memset(&info, 0, sizeof(info));
  api.info(&info);
  if (info.color_model != (selected_mode == XFADE ? F0R_COLOR_MODEL_BGRA8888 : F0R_COLOR_MODEL_RGBA8888) ||
      info.num_params > 6 ||
      info.num_params < 0 ||
      (info.plugin_type != F0R_PLUGIN_TYPE_FILTER && info.plugin_type != F0R_PLUGIN_TYPE_MIXER2) ||
      (info.plugin_type == F0R_PLUGIN_TYPE_FILTER ? !api.update : !api.update2)) {
    fprintf(stderr, "unsupported fixture plugin metadata: %s\n", plugin_id);
    status = 2;
  } else {
    if (argc == 5 && !(dump = fopen(argv[4], "wb"))) status = 2;
    if (!status) {
      for (i = 0; i < sizeof(dimensions)/sizeof(dimensions[0]); ++i)
        if (exercise(&api, &info, dimensions[i][0], dimensions[i][1], dump)) status = 2;
      if (box_filter() && (exercise(&api, &info, 8, 264, dump) ||
                           exercise(&api, &info, 264, 8, dump))) status = 2;
      if (info.plugin_type == F0R_PLUGIN_TYPE_MIXER2 &&
          exercise(&api, &info, 256, 256, dump)) status = 2;
    }
  }
  if (dump && fclose(dump)) status = 2;
  api.deinit();
  dlclose(module);
  printf("cpu=%s arch=%s plugin=%s checks=%u failed=%u\n",
         cpu, architecture, plugin_id, checks, failures);
  return status ? status : failures ? 1 : 0;
}
